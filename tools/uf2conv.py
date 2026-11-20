#!/usr/bin/env python3
"""把 App 的 .bin 转换成 UF2 固件包（纯标准库，无需任何第三方依赖）。

App 镜像由 Keil fromelf 生成，起始地址固定为 0x08010000；
生成的 UF2 供 Bootloader 的 C-THERMAL 虚拟 U 盘使用。
"""

from __future__ import annotations

import argparse
import struct
import sys
from pathlib import Path

UF2_MAGIC_START0 = 0x0A324655
UF2_MAGIC_START1 = 0x9E5D5157
UF2_MAGIC_END = 0x0AB16F30
UF2_FLAG_FAMILID_PRESENT = 0x00002000
UF2_FAMILY_ID = 0x43544852

APP_START = 0x08010000
APP_END = 0x080FF800
APP_SIZE = APP_END - APP_START

RAM_START = 0x20000000
RAM_END = 0x2007FFFF

PAYLOAD_SIZE = 256
DATA_FIELD_SIZE = 476


class Uf2Error(ValueError):
    """UF2 生成失败（镜像校验不通过或参数非法）。"""


def validate_app_image(data: bytes, base: int = APP_START) -> None:
    """校验向量表：SP 落在 SRAM，Reset 落在 App 区且为 Thumb 地址。"""
    if len(data) < 8:
        raise Uf2Error(f"镜像太小（{len(data)} 字节），不足 8 字节向量表")

    sp, reset = struct.unpack_from("<II", data, 0)
    if not (RAM_START <= sp <= RAM_END):
        raise Uf2Error(f"SP 0x{sp:08X} 不在 0x{RAM_START:08X}..0x{RAM_END:08X} 范围内")
    if not (base <= reset < APP_END):
        raise Uf2Error(f"Reset 向量 0x{reset:08X} 不在 0x{base:08X}..0x{APP_END:08X} 范围内")
    if (reset & 0x01) == 0:
        raise Uf2Error(f"Reset 向量 0x{reset:08X} 的 bit0 不为 1（不是 Thumb 地址）")
    if len(data) > APP_SIZE:
        raise Uf2Error(f"镜像 {len(data)} 字节超过 App 区上限 {APP_SIZE} 字节")


def bin_to_uf2(bin_path: str | Path, uf2_path: str | Path, base: int = APP_START) -> int:
    """把 .bin 写成 UF2，返回块数。"""
    data = Path(bin_path).read_bytes()
    validate_app_image(data, base)

    block_count = (len(data) + PAYLOAD_SIZE - 1) // PAYLOAD_SIZE
    if block_count == 0:
        raise Uf2Error("镜像为空")

    with open(uf2_path, "wb") as handle:
        for index in range(block_count):
            chunk = data[index * PAYLOAD_SIZE : (index + 1) * PAYLOAD_SIZE]
            payload = chunk + b"\xFF" * (PAYLOAD_SIZE - len(chunk))
            header = struct.pack(
                "<IIIIIIII",
                UF2_MAGIC_START0,
                UF2_MAGIC_START1,
                UF2_FLAG_FAMILID_PRESENT,
                base + index * PAYLOAD_SIZE,
                PAYLOAD_SIZE,
                index,
                block_count,
                UF2_FAMILY_ID,
            )
            handle.write(header)
            handle.write(payload)
            handle.write(b"\x00" * (DATA_FIELD_SIZE - PAYLOAD_SIZE))
            handle.write(struct.pack("<I", UF2_MAGIC_END))

    return block_count


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(
        prog="uf2conv.py",
        description="把 C-thermal App 的 .bin 转换为 UF2 固件包",
    )
    parser.add_argument("bin", help="输入 .bin 路径（fromelf --bin 生成）")
    parser.add_argument("-o", "--out", default=None, help="输出 .uf2 路径（默认与输入同名）")
    parser.add_argument(
        "--base",
        default=f"0x{APP_START:08X}",
        help=f"镜像起始地址 (默认: 0x{APP_START:08X})",
    )
    args = parser.parse_args(argv)

    bin_path = Path(args.bin)
    if not bin_path.exists():
        print(f"[错误] 找不到输入文件: {bin_path}", file=sys.stderr)
        return 2

    uf2_path = Path(args.out) if args.out else bin_path.with_suffix(".uf2")
    try:
        base = int(args.base, 0)
        block_count = bin_to_uf2(bin_path, uf2_path, base)
    except (Uf2Error, ValueError, OSError) as exc:
        print(f"[错误] UF2 生成失败: {exc}", file=sys.stderr)
        return 1

    print(f"[完成] {bin_path} -> {uf2_path}")
    print(f"       基址 0x{base:08X}，{block_count} 块，共 {uf2_path.stat().st_size} 字节")
    return 0


if __name__ == "__main__":
    sys.exit(main())
