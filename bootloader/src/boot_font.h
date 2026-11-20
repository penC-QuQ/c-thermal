/* 由 tools/gen_boot_font.py 自动生成，勿手工修改。
 * 来源字体: src/UI/NotoSansSC-Medium.otf（Noto Sans SC Medium, OFL）
 * 字号: 16 px, 位深: 4 bpp, 字符集: 可打印 ASCII 0x20~0x7E
 * 生成命令: python tools/gen_boot_font.py
 */
#ifndef __BOOT_FONT_H_
#define __BOOT_FONT_H_

#include <stdint.h>
#include <stddef.h>

#define BOOT_FONT_GLYPH_COUNT 95
#define BOOT_FONT_FIRST_CHAR  0x20
#define BOOT_FONT_LAST_CHAR   0x7E
#define BOOT_FONT_LINE_HEIGHT 20
#define BOOT_FONT_ASCENT      14

typedef struct {
    uint8_t codepoint;
    uint8_t width;
    uint8_t height;
    uint8_t advance;
    int8_t bearing_x;
    int8_t bearing_y;
    uint16_t offset;
} boot_font_glyph_t;

extern const boot_font_glyph_t boot_font_glyphs[BOOT_FONT_GLYPH_COUNT];
extern const uint8_t boot_font_bitmap[];
extern const uint32_t boot_font_bitmap_size;

const boot_font_glyph_t *boot_font_find(char ch);
uint16_t boot_font_text_width(const char *text);

#endif
