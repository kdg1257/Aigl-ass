#!/usr/bin/env python3
"""TTF → AiGlass HUD 1bpp 비트맵 폰트 C 소스 (hud_font_t).

기본: NanumGothic 12px (OFL, 12px 임베디드 비트맵이라 선명). Galmuri11.ttf 등 픽셀 폰트 경로를 --ttf 로 줄 수 있음.
  python3 gen_font.py --ttf /usr/share/fonts/truetype/nanum/NanumGothic.ttf --size 12 --name font_ko12 --set ko \
      --out fonts/font_ko12.c
  python3 gen_font.py --ttf /usr/share/fonts/truetype/nanum/NanumGothicBold.ttf --size 30 --name font_num30 --set num \
      --out fonts/font_num30.c
글리프 형식: 행 우선, 한 행 = ceil(w/8) 바이트, MSB = 왼쪽. 높이는 폰트 공통(line height).
"""
import argparse
import sys

from PIL import Image, ImageDraw, ImageFont

SETS = {
    "ko": [(0x20, 0x7E), (0xA0, 0xFF), (0x2010, 0x2027), (0x2030, 0x203B), (0x2190, 0x2193), (0x2103, 0x2103),
           (0x2460, 0x2473), (0x25A0, 0x25CF), (0x2605, 0x2606), (0x3000, 0x3011), (0x3131, 0x318E),
           (0xAC00, 0xD7A3), (0xFF01, 0xFF5E)],
    "num": [(0x20, 0x20), (0x25, 0x25), (0x2D, 0x3A)],
}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--ttf", required=True)
    ap.add_argument("--size", type=int, default=12)
    ap.add_argument("--name", required=True)
    ap.add_argument("--set", choices=SETS, default="ko")
    ap.add_argument("--line-height", type=int, default=0, help="0 = 폰트 ascent+descent")
    ap.add_argument("--out", required=True)
    a = ap.parse_args()

    font = ImageFont.truetype(a.ttf, a.size)
    ascent, descent = font.getmetrics()
    lh = a.line_height or (ascent + descent)
    glyphs = []
    bits = bytearray()
    for lo, hi in SETS[a.set]:
        for cp in range(lo, hi + 1):
            ch = chr(cp)
            try:
                if font.getmask(ch).getbbox() is None and ch != " " and cp != 0x3000 and cp != 0xA0:
                    continue  # 폰트에 없는 글자
            except Exception:
                continue
            adv = int(round(font.getlength(ch)))
            if adv <= 0:
                continue
            w = adv
            im = Image.new("1", (w + 2, lh), 0)
            d = ImageDraw.Draw(im)
            d.fontmode = "1"
            d.text((0, 0), ch, font=font, fill=1)
            # 오른쪽으로 삐져나온 픽셀 포함
            bbox = im.getbbox()
            if bbox and bbox[2] > w:
                w = bbox[2]
            off = len(bits)
            rb = (w + 7) // 8
            px = im.load()
            for y in range(lh):
                row = 0
                for x in range(rb * 8):
                    row <<= 1
                    if x < w and px[x, y]:
                        row |= 1
                for k in range(rb - 1, -1, -1):
                    bits.append((row >> (8 * k)) & 0xFF)
            glyphs.append((cp, off, w, adv))
    with open(a.out, "w", encoding="utf-8") as f:
        f.write(f"/* 자동 생성: tools/gen_font.py --ttf {a.ttf.split('/')[-1]} --size {a.size} --set {a.set}\n"
                f" * 글리프 {len(glyphs)}개, 비트맵 {len(bits)} B. 폰트 라이선스: SIL OFL 1.1 (NanumGothic) — 수정 금지, 다시 생성할 것 */\n")
        f.write('#include "hud_font.h"\n\n')
        f.write(f"static const uint8_t {a.name}_bits[{len(bits)}] = {{\n")
        for i in range(0, len(bits), 24):
            f.write("    " + ",".join(f"0x{b:02x}" for b in bits[i:i + 24]) + ",\n")
        f.write("};\n\n")
        f.write(f"static const hud_glyph_t {a.name}_glyphs[{len(glyphs)}] = {{\n")
        for cp, off, w, adv in glyphs:
            f.write(f"    {{0x{cp:04x}, {off}, {w}, {adv}}},\n")
        f.write("};\n\n")
        f.write(f"const hud_font_t {a.name} = {{ .height = {lh}, .ascent = {ascent}, .count = {len(glyphs)},\n"
                f"    .glyphs = {a.name}_glyphs, .bits = {a.name}_bits }};\n")
    print(f"{a.out}: {len(glyphs)} glyphs, {len(bits)} bytes, line height {lh}", file=sys.stderr)


if __name__ == "__main__":
    main()
