#!/usr/bin/env python3
"""펌웨어 hud_font C 소스(font_ko12.c 등) → 시뮬레이터용 바이너리(.bin).

형식(리틀엔디언): b"AGF1", u8 height, u8 ascent, u16 0, u32 count, count × (u32 cp, u32 off, u8 w, u8 adv), 이어서 bits.
펌웨어와 같은 글리프를 그대로 쓰므로 시뮬레이터 화면 = 안경 화면(픽셀 단위).
"""
import pathlib
import re
import struct
import sys


def parse(src):
    t = pathlib.Path(src).read_text(encoding="utf-8")
    bits_m = re.search(r"_bits\[\d+\]\s*=\s*\{(.*?)\};", t, re.S)
    gl_m = re.search(r"_glyphs\[\d+\]\s*=\s*\{(.*?)\};", t, re.S)
    hd = re.search(r"\.height\s*=\s*(\d+),\s*\.ascent\s*=\s*(\d+)", t)
    bits = bytes(int(x, 16) for x in re.findall(r"0x([0-9a-fA-F]{1,2})\b", bits_m.group(1)))
    glyphs = [tuple(int(v, 0) for v in g) for g in re.findall(r"\{\s*(0x[0-9a-fA-F]+|\d+),\s*(\d+),\s*(\d+),\s*(\d+)\s*\}", gl_m.group(1))]
    return int(hd.group(1)), int(hd.group(2)), glyphs, bits


def main():
    src, out = sys.argv[1], sys.argv[2]
    h, a, glyphs, bits = parse(src)
    b = bytearray(b"AGF1" + struct.pack("<BBHI", h, a, 0, len(glyphs)))
    for cp, off, w, adv in glyphs:
        b += struct.pack("<IIBB", cp, off, w, adv)
    b += bits
    pathlib.Path(out).write_bytes(b)
    print(f"{out}: {len(glyphs)} glyphs, {len(bits)} B bits, height {h}")


if __name__ == "__main__":
    main()
