"""从 NotoSansSC-Medium.otf 生成 Bootloader 用的 ASCII 4bpp 字库。

用法：
    python tools/gen_boot_font.py
"""

from __future__ import annotations

import argparse
import pathlib

from PIL import Image, ImageDraw, ImageFont

FIRST_CHAR = 0x20
LAST_CHAR = 0x7E
FONT_SIZE = 16
FONT_BPP = 4
LINE_HEIGHT = 20
ASCENT = 14
SUPERSAMPLE = 4
CANVAS_W = 64
CANVAS_H = 48
BASELINE = 32
PAD = 16


def quantize(value: int) -> int:
    return (value * 15 + 127) // 255


def build_glyphs(font_path: pathlib.Path):
    font = ImageFont.truetype(str(font_path), FONT_SIZE * SUPERSAMPLE)
    canvas = Image.new("L", (CANVAS_W * SUPERSAMPLE, CANVAS_H * SUPERSAMPLE), 0)
    glyphs = []
    bitmap = bytearray()
    max_top = 0
    max_bottom = 0

    for codepoint in range(FIRST_CHAR, LAST_CHAR + 1):
        ch = chr(codepoint)
        canvas.paste(0, (0, 0, canvas.width, canvas.height))
        draw = ImageDraw.Draw(canvas)
        draw.text(
            (PAD * SUPERSAMPLE, BASELINE * SUPERSAMPLE),
            ch,
            font=font,
            fill=255,
            anchor="ls",
        )
        bbox = canvas.getbbox()

        if bbox is None:
            width = 0
            height = 0
            bearing_x = 0
            bearing_y = 0
            pixels = []
        else:
            x0, y0, x1, y1 = bbox
            width = max(1, (x1 - x0 + SUPERSAMPLE - 1) // SUPERSAMPLE)
            height = max(1, (y1 - y0 + SUPERSAMPLE - 1) // SUPERSAMPLE)
            bearing_x = int(round(x0 / SUPERSAMPLE)) - PAD
            bearing_y = int(round((BASELINE * SUPERSAMPLE - y0) / SUPERSAMPLE))
            max_top = max(max_top, bearing_y)
            max_bottom = max(max_bottom, height - bearing_y)

            pad_w = width * SUPERSAMPLE - (x1 - x0)
            pad_h = height * SUPERSAMPLE - (y1 - y0)
            crop = canvas.crop((x0, y0, x1 + pad_w, y1 + pad_h))
            pixels = list(crop.resize((width, height), Image.BOX).tobytes())

        advance = int(round(font.getlength(ch) / SUPERSAMPLE))
        offset = len(bitmap)

        if width and height:
            row_bits = []
            for y in range(height):
                for x in range(width):
                    row_bits.append(quantize(pixels[y * width + x]))
            for i in range(0, len(row_bits), 2):
                high = row_bits[i]
                low = row_bits[i + 1] if i + 1 < len(row_bits) else 0
                bitmap.append((high << 4) | low)

        glyphs.append(
            {
                "codepoint": codepoint,
                "width": width,
                "height": height,
                "advance": advance,
                "bearing_x": bearing_x,
                "bearing_y": bearing_y,
                "offset": offset,
            }
        )

    if (max_top + max_bottom) > LINE_HEIGHT or max_top != ASCENT:
        raise SystemExit(
            "字体垂直度量与 BOOT_FONT_ASCENT/LINE_HEIGHT 不一致: top=%d bottom=%d"
            % (max_top, max_bottom)
        )

    return glyphs, bytes(bitmap)


def format_bytes(data: bytes) -> str:
    lines = []
    for i in range(0, len(data), 16):
        chunk = data[i : i + 16]
        lines.append("    " + ", ".join("0x%02X" % b for b in chunk) + ",")
    return "\n".join(lines)


def format_glyphs(glyphs) -> str:
    lines = []
    for g in glyphs:
        lines.append(
            "    { 0x%02X, %2d, %2d, %2d, %3d, %2d, %5d },"
            % (
                g["codepoint"],
                g["width"],
                g["height"],
                g["advance"],
                g["bearing_x"],
                g["bearing_y"],
                g["offset"],
            )
        )
    return "\n".join(lines)


def write_header(path: pathlib.Path, font_path: pathlib.Path) -> None:
    text = """/* 由 tools/gen_boot_font.py 自动生成，勿手工修改。
 * 来源字体: src/UI/NotoSansSC-Medium.otf（Noto Sans SC Medium, OFL）
 * 字号: {size} px, 位深: {bpp} bpp, 字符集: 可打印 ASCII 0x20~0x7E
 * 生成命令: python tools/gen_boot_font.py
 */
#ifndef __BOOT_FONT_H_
#define __BOOT_FONT_H_

#include <stdint.h>
#include <stddef.h>

#define BOOT_FONT_GLYPH_COUNT {count}
#define BOOT_FONT_FIRST_CHAR  0x20
#define BOOT_FONT_LAST_CHAR   0x7E
#define BOOT_FONT_LINE_HEIGHT {line_height}
#define BOOT_FONT_ASCENT      {ascent}

typedef struct {{
    uint8_t codepoint;
    uint8_t width;
    uint8_t height;
    uint8_t advance;
    int8_t bearing_x;
    int8_t bearing_y;
    uint16_t offset;
}} boot_font_glyph_t;

extern const boot_font_glyph_t boot_font_glyphs[BOOT_FONT_GLYPH_COUNT];
extern const uint8_t boot_font_bitmap[];
extern const uint32_t boot_font_bitmap_size;

const boot_font_glyph_t *boot_font_find(char ch);
uint16_t boot_font_text_width(const char *text);

#endif
""".format(
        size=FONT_SIZE,
        bpp=FONT_BPP,
        count=LAST_CHAR - FIRST_CHAR + 1,
        line_height=LINE_HEIGHT,
        ascent=ASCENT,
    )
    path.write_text(text, encoding="utf-8", newline="\n")


def write_source(path: pathlib.Path, glyphs, bitmap: bytes, font_rel: str) -> None:
    text = """/* 由 tools/gen_boot_font.py 自动生成，勿手工修改。
 * 来源字体: {font}（Noto Sans SC Medium, OFL）
 * 字号: {size} px, 位深: {bpp} bpp, 比例宽度, 字符集: 可打印 ASCII 0x20~0x7E
 * 生成命令: python tools/gen_boot_font.py
 */
#include "boot_font.h"

const uint32_t boot_font_bitmap_size = {bitmap_size}u;

const uint8_t boot_font_bitmap[] = {{
{bitmap}
}};

const boot_font_glyph_t boot_font_glyphs[BOOT_FONT_GLYPH_COUNT] = {{
{glyphs}
}};

const boot_font_glyph_t *boot_font_find(char ch) {{
    uint8_t code = (uint8_t)ch;

    if ((code < BOOT_FONT_FIRST_CHAR) || (code > BOOT_FONT_LAST_CHAR)) {{
        return NULL;
    }}
    return &boot_font_glyphs[code - BOOT_FONT_FIRST_CHAR];
}}

uint16_t boot_font_text_width(const char *text) {{
    uint16_t width = 0;

    while ((text != NULL) && (*text != '\\0')) {{
        const boot_font_glyph_t *glyph = boot_font_find(*text);

        if (glyph != NULL) {{
            width += glyph->advance;
        }}
        text++;
    }}
    return width;
}}
""".format(
        font=font_rel,
        size=FONT_SIZE,
        bpp=FONT_BPP,
        bitmap_size=len(bitmap),
        bitmap=format_bytes(bitmap),
        glyphs=format_glyphs(glyphs),
    )
    path.write_text(text, encoding="utf-8", newline="\n")


def main() -> None:
    root = pathlib.Path(__file__).resolve().parent.parent
    parser = argparse.ArgumentParser(description="生成 Bootloader ASCII 4bpp 字库")
    parser.add_argument(
        "--font",
        default=str(root / "src" / "UI" / "NotoSansSC-Medium.otf"),
        help="源字体路径",
    )
    parser.add_argument(
        "--out-dir",
        default=str(root / "bootloader" / "src"),
        help="输出目录",
    )
    args = parser.parse_args()

    font_path = pathlib.Path(args.font).resolve()
    out_dir = pathlib.Path(args.out_dir).resolve()
    out_dir.mkdir(parents=True, exist_ok=True)

    glyphs, bitmap = build_glyphs(font_path)
    font_rel = font_path.relative_to(root).as_posix()

    write_header(out_dir / "boot_font.h", font_path)
    write_source(out_dir / "boot_font.c", glyphs, bitmap, font_rel)

    print("字形数: %d, 位图: %d 字节" % (len(glyphs), len(bitmap)))
    print("输出: %s, %s" % (out_dir / "boot_font.h", out_dir / "boot_font.c"))


if __name__ == "__main__":
    main()
