"""hud_gfx(펌웨어 WS4)의 Python 판 — 같은 SSD1306 page 형식 프레임버퍼, 같은 알고리즘.

firmware/components/hud_gfx/hud_gfx.c 를 한 줄씩 옮겼다. 저 파일이 바뀌면 여기도 바꾸고
sdk/tests/test_parity.py 를 돌릴 것.
"""
from __future__ import annotations

import struct
from dataclasses import dataclass
from importlib import resources
from typing import Dict, List, Optional, Tuple

W, H = 128, 64
FB_SIZE = W * H // 8


class Fb:
    __slots__ = ("px",)

    def __init__(self) -> None:
        self.px = bytearray(FB_SIZE)

    def clear(self) -> None:
        self.px[:] = bytes(FB_SIZE)

    def copy(self) -> "Fb":
        f = Fb()
        f.px[:] = self.px
        return f

    # ── 점 ──
    def pixel(self, x: int, y: int, on: bool = True) -> None:
        if not (0 <= x < W and 0 <= y < H):
            return
        m = 1 << (y & 7)
        i = (y >> 3) * W + x
        if on:
            self.px[i] |= m
        else:
            self.px[i] &= ~m & 0xFF

    def get(self, x: int, y: int) -> bool:
        if not (0 <= x < W and 0 <= y < H):
            return False
        return bool(self.px[(y >> 3) * W + x] & (1 << (y & 7)))

    def hline(self, x0: int, x1: int, y: int) -> None:
        if x0 > x1:
            x0, x1 = x1, x0
        for x in range(x0, x1 + 1):
            self.pixel(x, y, True)

    def vline(self, x: int, y0: int, y1: int) -> None:
        if y0 > y1:
            y0, y1 = y1, y0
        for y in range(y0, y1 + 1):
            self.pixel(x, y, True)

    def line(self, x0: int, y0: int, x1: int, y1: int) -> None:
        dx, sx = abs(x1 - x0), (1 if x0 < x1 else -1)
        dy, sy = -abs(y1 - y0), (1 if y0 < y1 else -1)
        e = dx + dy
        while True:
            self.pixel(x0, y0, True)
            if x0 == x1 and y0 == y1:
                break
            e2 = 2 * e
            if e2 >= dy:
                e += dy
                x0 += sx
            if e2 <= dx:
                e += dx
                y0 += sy

    def rect(self, x: int, y: int, w: int, h: int) -> None:
        if w <= 0 or h <= 0:
            return
        self.hline(x, x + w - 1, y)
        self.hline(x, x + w - 1, y + h - 1)
        self.vline(x, y, y + h - 1)
        self.vline(x + w - 1, y, y + h - 1)

    def fill(self, x: int, y: int, w: int, h: int, on: bool = True) -> None:
        for j in range(y, y + h):
            for i in range(x, x + w):
                self.pixel(i, j, on)

    def invert(self, x: int, y: int, w: int, h: int) -> None:
        for j in range(y, y + h):
            for i in range(x, x + w):
                self.pixel(i, j, not self.get(i, j))

    def circle(self, cx: int, cy: int, r: int, fill: bool) -> None:
        for y in range(-r, r + 1):
            for x in range(-r, r + 1):
                d = x * x + y * y
                if (d <= r * r + r) if fill else (r * r - r <= d <= r * r + r):
                    self.pixel(cx + x, cy + y, True)

    def round_rect(self, x: int, y: int, w: int, h: int, r: int, fill: bool) -> None:
        if fill:
            self.fill(x + r, y, w - 2 * r, h, True)
            self.fill(x, y + r, w, h - 2 * r, True)
            self.circle(x + r, y + r, r, True)
            self.circle(x + w - 1 - r, y + r, r, True)
            self.circle(x + r, y + h - 1 - r, r, True)
            self.circle(x + w - 1 - r, y + h - 1 - r, r, True)
            return
        self.hline(x + r, x + w - 1 - r, y)
        self.hline(x + r, x + w - 1 - r, y + h - 1)
        self.vline(x, y + r, y + h - 1 - r)
        self.vline(x + w - 1, y + r, y + h - 1 - r)
        for i in range(r + 1):
            for j in range(r + 1):
                d = i * i + j * j
                if r * r - r <= d <= r * r + r:
                    self.pixel(x + r - i, y + r - j, True)
                    self.pixel(x + w - 1 - r + i, y + r - j, True)
                    self.pixel(x + r - i, y + h - 1 - r + j, True)
                    self.pixel(x + w - 1 - r + i, y + h - 1 - r + j, True)

    def count_on(self) -> int:
        return sum(bin(b).count("1") for b in self.px)

    # ── 변환 ──
    def rows(self) -> List[List[int]]:
        return [[1 if self.get(x, y) else 0 for x in range(W)] for y in range(H)]

    def to_rowmajor(self) -> bytes:
        """행 우선 1bpp(MSB=왼쪽) 1024 B — 뷰어 전송용."""
        out = bytearray(FB_SIZE)
        for y in range(H):
            for x in range(W):
                if self.get(x, y):
                    out[y * 16 + (x >> 3)] |= 0x80 >> (x & 7)
        return bytes(out)


@dataclass
class Glyph:
    off: int
    w: int
    adv: int


class Font:
    def __init__(self, data: bytes) -> None:
        if data[:4] != b"AGF1":
            raise ValueError("not an AGF1 font")
        self.height, self.ascent, _, count = struct.unpack_from("<BBHI", data, 4)
        self.glyphs: Dict[int, Glyph] = {}
        o = 12
        for _ in range(count):
            cp, off, w, adv = struct.unpack_from("<IIBB", data, o)
            self.glyphs[cp] = Glyph(off, w, adv)
            o += 10
        self.bits = data[o:]

    def glyph(self, cp: int) -> Optional[Glyph]:
        return self.glyphs.get(cp)

    def adv_of(self, cp: int) -> int:
        g = self.glyphs.get(cp)
        if g:
            return g.adv
        return 0 if cp == 0x0A else self.height // 2


def _load(name: str) -> Font:
    return Font(resources.files("aiglass.sim").joinpath("assets", name).read_bytes())


FONT_KO12 = _load("ko12.bin")
FONT_NUM30 = _load("num30.bin")


# ── 텍스트 (UTF-8 바이트 오프셋 기준 — C 와 같은 줄 오프셋을 내기 위해) ──
def utf8_next(b: bytes, i: int) -> Tuple[int, int]:
    """b[i:] 에서 코드포인트 하나. 반환 (cp, 다음 i). 끝이면 (0, i). hud_utf8_next 와 같은 오류 처리."""
    if i >= len(b) or b[i] == 0:
        return 0, i
    c = b[i]
    if c < 0x80:
        return c, i + 1
    if (c & 0xE0) == 0xC0:
        cp, n = c & 0x1F, 2
    elif (c & 0xF0) == 0xE0:
        cp, n = c & 0x0F, 3
    elif (c & 0xF8) == 0xF0:
        cp, n = c & 0x07, 4
    else:
        return 0xFFFD, i + 1
    for k in range(1, n):
        if i + k >= len(b) or (b[i + k] & 0xC0) != 0x80:
            return 0xFFFD, i + k
        cp = cp << 6 | (b[i + k] & 0x3F)
    return cp, i + n


def text_width_b(f: Font, b: bytes) -> int:
    w, i = 0, 0
    while i < len(b) and b[i]:
        cp, i = utf8_next(b, i)
        w += f.adv_of(cp)
    return w


def text_width(f: Font, s: str) -> int:
    return text_width_b(f, s.encode("utf-8"))


def _draw_glyph(fb: Fb, f: Font, g: Glyph, x: int, y: int) -> None:
    rb = (g.w + 7) // 8
    p = g.off
    bits = f.bits
    for r in range(f.height):
        for c in range(g.w):
            if bits[p + (c >> 3)] & (0x80 >> (c & 7)):
                fb.pixel(x + c, y + r, True)
        p += rb


def draw_text_b(fb: Fb, f: Font, x: int, y: int, b: bytes) -> int:
    i = 0
    while True:
        cp, i = utf8_next(b, i)
        if cp == 0:
            break
        if cp == 0x0A:
            continue
        g = f.glyph(cp)
        if g:
            _draw_glyph(fb, f, g, x, y)
            x += g.adv
        else:
            w = f.height // 2
            fb.rect(x + 1, y + 2, w - 2, f.height - 4)
            x += w
    return x


def draw_text(fb: Fb, f: Font, x: int, y: int, s: str) -> int:
    return draw_text_b(fb, f, x, y, s.encode("utf-8"))


def text_center(fb: Fb, f: Font, y: int, s: str) -> None:
    draw_text(fb, f, _cdiv(W - text_width(f, s), 2), y, s)


def text_right(fb: Fb, f: Font, xr: int, y: int, s: str) -> None:
    draw_text(fb, f, xr - text_width(f, s), y, s)


def wrap_b(f: Font, text: bytes, width: int, max_lines: int) -> List[Tuple[int, int]]:
    """hud_wrap 와 동일. 반환 [(off, len)] — UTF-8 바이트 단위."""
    lines: List[Tuple[int, int]] = []
    n = len(text)
    s = 0
    while s < n and text[s] and len(lines) < max_lines:
        while s < n and text[s] == 0x20:
            s += 1
        if s >= n or not text[s]:
            break
        if text[s] == 0x0A:
            lines.append((s, 0))
            s += 1
            continue
        start = p = s
        last_space = None
        w = 0
        while p < n and text[p] and text[p] != 0x0A:
            cp, q = utf8_next(text, p)
            a = f.adv_of(cp)
            if w + a > width:
                break
            if cp == 0x20:
                last_space = p
            w += a
            p = q
        end = p
        if p < n and text[p] and text[p] != 0x0A and last_space is not None and last_space > start:
            tail = text_width_b(f, text[last_space:p])
            if tail < _cdiv(width, 3):
                end = last_space
        if end == start:
            _, end = utf8_next(text, start)
        ln = end - start
        while ln and text[start + ln - 1] == 0x20:
            ln -= 1
        lines.append((start, ln))
        s = end
        if s < n and text[s] == 0x0A:
            s += 1
    return lines


def _cdiv(a: int, b: int) -> int:
    """C 의 정수 나눗셈(0 쪽으로 자름)."""
    q = abs(a) // abs(b)
    return q if (a >= 0) == (b >= 0) else -q
