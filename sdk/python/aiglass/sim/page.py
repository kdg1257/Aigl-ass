"""AiGlass Hub 페이지 모델 + 렌더러 — firmware/components/aiglass_sdk/sdk_page.c 의 Python 판.

규칙은 sdk/PROTOCOL.md §5·§6. C 와 같은 순서로 검사하고 같은 픽셀을 그린다
(sdk/tests/test_parity.py 가 두 구현을 비교).
"""
from __future__ import annotations

import copy
import re
from dataclasses import dataclass, field
from importlib import resources
from typing import Any, Dict, List, Optional, Tuple

from . import gfx
from .gfx import FONT_KO12, FONT_NUM30, Fb, Font, H, W

MAX_EL, MAX_IMG, MAX_ITEMS, MAX_MENU = 12, 4, 20, 6
TEXT_MAX, PAGE_TEXT_MAX, ITEM_MAX, MENU_LABEL_MAX = 1000, 2000, 40, 12
IMG_MAX_BYTES, WRAP_MAX = 1024, 128
TEXT_PITCH = LIST_PITCH = 12
ICON_SIZE = 12

TYPES = ["text", "list", "image", "progress", "icon"]
FONTS = ["normal", "large"]
ALIGNS = ["left", "center", "right"]
VALIGNS = ["top", "middle", "bottom"]
_ID_RE = re.compile(r"^[A-Za-z0-9_-]{1,16}$")


class PageError(Exception):
    def __init__(self, code: str, msg: str) -> None:
        super().__init__(msg)
        self.code = code
        self.msg = msg


def _load_icons() -> Tuple[List[str], List[List[int]]]:
    txt = resources.files("aiglass.sim").joinpath("assets", "icons.txt").read_text(encoding="utf-8")
    lines = [l for l in txt.splitlines() if l and not l.startswith(";")]
    names, bits = [], []
    for i in range(0, len(lines), 13):
        names.append(lines[i])
        bits.append([int(r.replace("#", "1").replace(".", "0"), 2) for r in lines[i + 1:i + 13]])
    return names, bits


ICON_NAMES, ICON_BITS = _load_icons()
ICON_DOT = ICON_NAMES.index("dot")


def icon_index(name: str) -> int:
    return ICON_NAMES.index(name) if name in ICON_NAMES else ICON_DOT


def fdiv(a: int, b: int) -> int:
    return a // b


def utf8_len(s: str) -> int:
    return len(s)  # 파이썬 str = 코드포인트


def _b64_decode(s: str) -> bytes:
    """sdk_page.c b64_decode 와 같음(표준/URL 알파벳, '=' 에서 멈춤, 공백 무시). 오류 → PageError."""
    out = bytearray()
    bits = acc = 0
    for ch in s:
        if ch == "=":
            break
        if ch in "\n\r ":
            continue
        o = ord(ch)
        if 65 <= o <= 90:
            v = o - 65
        elif 97 <= o <= 122:
            v = o - 71
        elif 48 <= o <= 57:
            v = o + 4
        elif ch in "+-":
            v = 62
        elif ch in "/_":
            v = 63
        else:
            raise ValueError("bad")
        acc = (acc << 6) | v
        bits += 6
        if bits >= 8:
            bits -= 8
            if len(out) >= IMG_MAX_BYTES:
                raise OverflowError
            out.append((acc >> bits) & 0xFF)
            acc &= (1 << bits) - 1
    return bytes(out)


@dataclass
class El:
    id: str
    type: int
    x: int = 0
    y: int = 0
    w: int = W
    h: int = H
    border: int = 0
    round: int = 0
    pad: int = 0
    opaque: bool = False
    invert: bool = False
    hidden: bool = False
    text: Optional[str] = None
    font: int = 0
    align: int = 0
    valign: int = 0
    scroll: int = 0
    items: List[str] = field(default_factory=list)
    selected: int = 0
    list_top: int = 0
    img: Optional[bytes] = None
    iw: int = 0
    ih: int = 0
    iw_set: bool = False
    ih_set: bool = False
    value: int = 0
    icon: int = 0

    def to_json(self) -> Dict[str, Any]:
        """디버그/뷰어용 — 현재 상태."""
        d: Dict[str, Any] = {"id": self.id, "type": TYPES[self.type], "x": self.x, "y": self.y, "w": self.w, "h": self.h}
        if self.type == 0:
            d.update(text=self.text or "", scroll=self.scroll)
        elif self.type == 1:
            d.update(items=self.items, selected=self.selected)
        elif self.type == 3:
            d.update(value=self.value)
        elif self.type == 4:
            d.update(name=ICON_NAMES[self.icon])
        return d


@dataclass
class MenuItem:
    id: str
    label: str


@dataclass
class Page:
    el: List[El] = field(default_factory=list)
    focus: int = -1
    raw: bool = False
    menu: List[MenuItem] = field(default_factory=list)

    def find(self, id_: str) -> int:
        for i, e in enumerate(self.el):
            if e.id == id_:
                return i
        return -1


# ── 필드 읽기 (sdk_page.c get_* 와 같은 규칙) ──
def _is_num(v: Any) -> bool:
    return isinstance(v, (int, float)) and not isinstance(v, bool)


def _get_int(o: Dict[str, Any], k: str, lo: int, hi: int, cur: int) -> int:
    if k not in o:
        return cur
    v = o[k]
    if not _is_num(v) or float(v) != float(int(v)):
        raise PageError("bad_request", f"'{k}' must be an integer")
    v = int(v)
    if v < lo or v > hi:
        raise PageError("bad_request", f"'{k}' out of range")
    return v


def _get_bool(o: Dict[str, Any], k: str, cur: bool) -> bool:
    if k not in o:
        return cur
    if not isinstance(o[k], bool):
        raise PageError("bad_request", f"'{k}' must be a boolean")
    return o[k]


def _get_enum(o: Dict[str, Any], k: str, names: List[str], cur: int) -> int:
    if k not in o:
        return cur
    v = o[k]
    if not isinstance(v, str) or v not in names:
        raise PageError("bad_request", f"bad value for '{k}'")
    return names.index(v)


def _el_apply(e: Optional[El], j: Any, create: bool) -> El:
    if not isinstance(j, dict):
        raise PageError("bad_request", "element must be an object")
    jt = j.get("type")
    if create:
        jid = j.get("id")
        if not isinstance(jid, str) or not _ID_RE.match(jid):
            raise PageError("bad_request", "bad element id")
        if not isinstance(jt, str) or jt not in TYPES:
            raise PageError("bad_request", f"bad element type for '{jid}'")
        e = El(id=jid, type=TYPES.index(jt))
    else:
        assert e is not None
        if "type" in j and (not isinstance(jt, str) or jt != TYPES[e.type]):
            raise PageError("bad_request", f"cannot change type of '{e.id}'")

    e.x = _get_int(j, "x", -128, 255, e.x)
    e.y = _get_int(j, "y", -128, 255, e.y)
    e.w = _get_int(j, "w", 0, W, e.w)
    e.h = _get_int(j, "h", 0, H, e.h)
    e.border = _get_int(j, "border", 0, 1, e.border)
    e.round = _get_int(j, "round", 0, 6, e.round)
    e.pad = _get_int(j, "pad", 0, 8, e.pad)
    e.opaque = _get_bool(j, "opaque", e.opaque)
    e.invert = _get_bool(j, "invert", e.invert)
    e.hidden = _get_bool(j, "hidden", e.hidden)

    if e.type == 0:
        if "text" in j:
            t = j["text"]
            if not isinstance(t, str):
                raise PageError("bad_request", "'text' must be a string")
            if utf8_len(t) > TEXT_MAX:
                raise PageError("too_large", f"text of '{e.id}' too long")
            e.text = t
            if not create and "scroll" not in j:
                e.scroll = 0
        e.font = _get_enum(j, "font", FONTS, e.font)
        e.align = _get_enum(j, "align", ALIGNS, e.align)
        e.valign = _get_enum(j, "valign", VALIGNS, e.valign)
        e.scroll = _get_int(j, "scroll", 0, 10000, e.scroll)
    elif e.type == 1:
        if "items" in j:
            it = j["items"]
            if not isinstance(it, list):
                raise PageError("bad_request", "'items' must be an array")
            if len(it) > MAX_ITEMS:
                raise PageError("too_large", f"too many items in '{e.id}'")
            for c in it:
                if not isinstance(c, str):
                    raise PageError("bad_request", "items must be strings")
                if utf8_len(c) > ITEM_MAX:
                    raise PageError("too_large", f"item too long in '{e.id}'")
            e.items = list(it)
        e.selected = _get_int(j, "selected", 0, MAX_ITEMS - 1, e.selected)
    elif e.type == 2:
        if create and "data" not in j:
            raise PageError("bad_request", f"image '{e.id}' needs data")
        if "data" in j:
            d = j["data"]
            if not isinstance(d, str):
                raise PageError("bad_request", "'data' must be base64")
            try:
                e.img = _b64_decode(d)
            except OverflowError:
                raise PageError("too_large", f"image '{e.id}' over 1024 bytes")
            except ValueError:
                raise PageError("bad_request", f"bad base64 in '{e.id}'")
        iw = _get_int(j, "iw", 1, W, e.iw)
        ih = _get_int(j, "ih", 1, H, e.ih)
        if "iw" in j:
            e.iw, e.iw_set = iw, True
        if "ih" in j:
            e.ih, e.ih_set = ih, True
    elif e.type == 3:
        e.value = _get_int(j, "value", 0, 100, e.value)
    elif e.type == 4:
        if "name" in j:
            if not isinstance(j["name"], str):
                raise PageError("bad_request", "'name' must be a string")
            e.icon = icon_index(j["name"])
    return e


# ── 레이아웃 ──
def content_box(e: El) -> Tuple[int, int, int, int]:
    b = e.border + e.pad
    return e.x + b, e.y + b, max(0, e.w - 2 * b), max(0, e.h - 2 * b)


def image_dims(e: El) -> Tuple[int, int]:
    _, _, cw, ch = content_box(e)
    iw = e.iw if e.iw_set else max(1, min(cw, W))
    ih = e.ih if e.ih_set else max(1, min(ch, H))
    return iw, ih


_NUM_CHARS = set("0123456789:%-./ \n")


def text_font(e: El) -> Font:
    if e.font == 1 and e.text is not None and all(c in _NUM_CHARS for c in e.text):
        return FONT_NUM30
    return FONT_KO12


def font_pitch(f: Font) -> int:
    return f.height if f is FONT_NUM30 else TEXT_PITCH


def visible_lines(ch: int, f: Font) -> int:
    if ch < f.height:
        return 1
    return (ch - f.height) // font_pitch(f) + 1


@dataclass
class TextLayout:
    f: Font
    tb: bytes
    lines: List[Tuple[int, int]]
    n: int
    visible: int
    tw: int
    top: int
    bar: bool


def layout_text(e: El) -> TextLayout:
    _, _, cw, ch = content_box(e)
    tb = (e.text or "").encode("utf-8")
    f = text_font(e)
    vis = visible_lines(ch, f)
    tw, bar = cw, False
    lines = gfx.wrap_b(f, tb, tw, WRAP_MAX)
    if len(lines) > vis and cw > 6:
        bar, tw = True, cw - 3
        lines = gfx.wrap_b(f, tb, tw, WRAP_MAX)
    n = len(lines)
    top = min(max(e.scroll, 0), max(0, n - vis))
    return TextLayout(f, tb, lines, n, vis, tw, top, bar)


def list_rows(e: El) -> int:
    _, _, _, ch = content_box(e)
    return max(1, ch // LIST_PITCH)


def list_fix(e: El) -> None:
    n, rows = len(e.items), list_rows(e)
    if n == 0:
        e.selected = 0
        e.list_top = 0
        return
    e.selected = min(max(e.selected, 0), n - 1)
    top = e.list_top
    if e.selected < top:
        top = e.selected
    if e.selected >= top + rows:
        top = e.selected - rows + 1
    e.list_top = min(max(top, 0), max(0, n - rows))


# ── 페이지 메시지 ──
def _validate(p: Page) -> None:
    imgs = 0
    chars = 0
    for e in p.el:
        if e.type == 2:
            imgs += 1
            if imgs > MAX_IMG:
                raise PageError("too_large", "more than 4 images")
            iw, ih = image_dims(e)
            need = (iw + 7) // 8 * ih
            if need > IMG_MAX_BYTES:
                raise PageError("too_large", f"image '{e.id}' over 1024 bytes")
            if len(e.img or b"") < need:
                raise PageError("bad_request", f"image '{e.id}' data shorter than iw*ih")
        if e.text:
            chars += utf8_len(e.text)
        for it in e.items:
            chars += utf8_len(it)
        if e.type == 1:
            list_fix(e)
    if chars > PAGE_TEXT_MAX:
        raise PageError("too_large", "page text over 2000 chars")
    if p.focus >= 0 and p.el[p.focus].type not in (0, 1):
        raise PageError("bad_request", "focus must be a text or list element")


def _apply_opts(p: Page, msg: Dict[str, Any], render: bool) -> None:
    if "focus" in msg:
        jf = msg["focus"]
        if jf is None:
            p.focus = -1
        elif isinstance(jf, str):
            i = p.find(jf)
            if i < 0:
                raise PageError("not_found", f"focus '{jf}' not found")
            p.focus = i
        else:
            raise PageError("bad_request", "'focus' must be an id")
    elif render:
        p.focus = -1
    p.raw = _get_bool(msg, "raw", False if render else p.raw)
    if "menu" in msg:
        jm = msg["menu"]
        if not isinstance(jm, list):
            raise PageError("bad_request", "'menu' must be an array")
        if len(jm) > MAX_MENU:
            raise PageError("too_large", "menu over 6 items")
        menu = []
        for c in jm:
            cid = c.get("id") if isinstance(c, dict) else None
            lb = c.get("label") if isinstance(c, dict) else None
            if not isinstance(cid, str) or not _ID_RE.match(cid) or not isinstance(lb, str):
                raise PageError("bad_request", "bad menu item")
            if utf8_len(lb) > MENU_LABEL_MAX or len(lb.encode()) >= MENU_LABEL_MAX * 4 + 1:
                raise PageError("too_large", f"menu label '{cid}' too long")
            menu.append(MenuItem(cid, lb))
        p.menu = menu
    elif render:
        p.menu = []


def render_msg(p: Page, msg: Dict[str, Any]) -> Page:
    """display.render → 새 페이지(실패 시 PageError, 원래 페이지 그대로)."""
    els = msg.get("elements")
    if not isinstance(els, list):
        raise PageError("bad_request", "'elements' must be an array")
    if len(els) > MAX_EL:
        raise PageError("too_large", "more than 12 elements")
    np = Page()
    for c in els:
        e = _el_apply(None, c, True)
        np.el.append(e)
        if np.find(e.id) != len(np.el) - 1:
            raise PageError("bad_request", "duplicate id")
    _apply_opts(np, msg, True)
    _validate(np)
    return np


def update_msg(p: Page, msg: Dict[str, Any]) -> Page:
    st = msg.get("set")
    if st is not None and not isinstance(st, list):
        raise PageError("bad_request", "'set' must be an array")
    np = copy.deepcopy(p)
    for c in st or []:
        jid = c.get("id") if isinstance(c, dict) else None
        if not isinstance(jid, str):
            raise PageError("bad_request", "update needs an id")
        i = np.find(jid)
        if i < 0:
            raise PageError("not_found", f"element '{jid}' not found")
        _el_apply(np.el[i], c, False)
    _apply_opts(np, msg, False)
    _validate(np)
    return np


# ── 그리기 ──
def _blit_clip(dst: Fb, src: Fb, r: Tuple[int, int, int, int]) -> None:
    x, y, w, h = r
    x0, y0, x1, y1 = max(0, x), max(0, y), min(W, x + w), min(H, y + h)
    for yy in range(y0, y1):
        for xx in range(x0, x1):
            if src.get(xx, yy):
                dst.pixel(xx, yy, True)


def _scrollbar(s: Fb, c: Tuple[int, int, int, int], top: int, visible: int, n: int) -> None:
    cx, cy, cw, ch = c
    x = cx + cw - 2
    for y in range(cy, cy + ch, 2):
        s.pixel(x + 1, y, True)
    th = max(3, ch * visible // n)
    ty = cy + (ch - th) * top // max(1, n - visible)
    s.fill(x, ty, 2, th, True)


def _draw_text(s: Fb, e: El) -> None:
    c = content_box(e)
    cx, cy, cw, ch = c
    if cw <= 0 or ch <= 0:
        return
    L = layout_text(e)
    pitch = font_pitch(L.f)
    k = min(L.visible, L.n - L.top)
    if k <= 0:
        return
    height = (k - 1) * pitch + L.f.height
    y0 = cy
    if L.n <= L.visible:
        if e.valign == 1:
            y0 = cy + fdiv(ch - height, 2)
        elif e.valign == 2:
            y0 = cy + ch - height
    for i in range(k):
        off, ln = L.lines[L.top + i]
        seg = L.tb[off:off + ln]
        lw = gfx.text_width_b(L.f, seg)
        x = cx
        if e.align == 1:
            x = cx + max(0, fdiv(L.tw - lw, 2))
        elif e.align == 2:
            x = cx + max(0, L.tw - lw)
        gfx.draw_text_b(s, L.f, x, y0 + i * pitch, seg)
    if L.bar:
        _scrollbar(s, c, L.top, L.visible, L.n)


def ellipsize(f: Font, s: str, width: int) -> str:
    if gfx.text_width(f, s) <= width:
        return s
    ell = "…"
    ew = gfx.text_width(f, ell)
    b = s.encode("utf-8")
    p = last = 0
    w = 0
    while p < len(b):
        cp, q = gfx.utf8_next(b, p)
        g = f.glyph(cp)
        a = g.adv if g else f.height // 2
        if w + a + ew > width:
            break
        w += a
        p = q
        last = p
    return b[:last].decode("utf-8", "replace") + ell


def _draw_list(s: Fb, e: El) -> None:
    c = content_box(e)
    cx, cy, cw, ch = c
    if cw <= 0 or ch <= 0 or not e.items:
        return
    rows, n = list_rows(e), len(e.items)
    bar = n > rows and cw > 6
    tw = cw - (3 if bar else 0)
    r = 0
    while r < rows and e.list_top + r < n:
        idx = e.list_top + r
        y = cy + r * LIST_PITCH
        gfx.draw_text(s, FONT_KO12, cx + 1, y - 1, ellipsize(FONT_KO12, e.items[idx], tw - 2))
        if idx == e.selected:
            s.invert(cx, y, tw, LIST_PITCH)
        r += 1
    if bar:
        _scrollbar(s, c, e.list_top, rows, n)


def _draw_image(s: Fb, e: El) -> None:
    cx, cy, _, _ = content_box(e)
    if e.img is None:
        return
    iw, ih = image_dims(e)
    rb = (iw + 7) // 8
    img = e.img
    for y in range(ih):
        for x in range(iw):
            if img[y * rb + x // 8] & (0x80 >> (x & 7)):
                s.pixel(cx + x, cy + y, True)


def _draw_progress(s: Fb, e: El) -> None:
    cx, cy, cw, ch = content_box(e)
    if cw < 5 or ch < 5:
        return
    s.rect(cx, cy, cw, ch)
    fw = (cw - 4) * e.value // 100
    if fw > 0:
        s.fill(cx + 2, cy + 2, fw, ch - 4, True)


def draw_icon_at(s: Fb, idx: int, ox: int, oy: int) -> None:
    rows = ICON_BITS[idx if 0 <= idx < len(ICON_BITS) else ICON_DOT]
    for y in range(ICON_SIZE):
        for x in range(ICON_SIZE):
            if rows[y] & (0x800 >> x):
                s.pixel(ox + x, oy + y, True)


def _draw_icon(s: Fb, e: El) -> None:
    cx, cy, cw, ch = content_box(e)
    draw_icon_at(s, e.icon, cx + fdiv(cw - ICON_SIZE, 2), cy + fdiv(ch - ICON_SIZE, 2))


_DRAW = [_draw_text, _draw_list, _draw_image, _draw_progress, _draw_icon]


def _draw_el(fb: Fb, e: El) -> None:
    box = (e.x, e.y, e.w, e.h)
    x0, y0, x1, y1 = max(0, e.x), max(0, e.y), min(W, e.x + e.w), min(H, e.y + e.h)
    if e.opaque and x1 > x0 and y1 > y0:
        fb.fill(x0, y0, x1 - x0, y1 - y0, False)
    s = Fb()
    if e.border:
        if e.round:
            s.round_rect(e.x, e.y, e.w, e.h, min(e.round, min(e.w, e.h) // 2), False)
        else:
            s.rect(e.x, e.y, e.w, e.h)
        _blit_clip(fb, s, box)
        s.clear()
    _DRAW[e.type](s, e)
    _blit_clip(fb, s, content_box(e))
    if e.invert and x1 > x0 and y1 > y0:
        fb.invert(x0, y0, x1 - x0, y1 - y0)


def draw(p: Page, fb: Optional[Fb] = None) -> Fb:
    fb = fb or Fb()
    fb.clear()
    for e in p.el:
        if not e.hidden:
            _draw_el(fb, e)
    return fb


# ── 입력 ──
def page_input(p: Page, g: str, pad: int) -> Tuple[Optional[Dict[str, Any]], bool]:
    """반환 (앱에 보낼 이벤트 또는 None, 다시 그려야 하는지)."""
    fwd, back, tap = g == "swipe_fwd", g == "swipe_back", g == "tap"
    if fwd or back:
        pad = -1
    if not p.raw and 0 <= p.focus < len(p.el):
        e = p.el[p.focus]
        if e.type == 1 and e.items and (fwd or back or tap):
            if tap:
                return {"t": "list.select", "id": e.id, "index": e.selected, "item": e.items[e.selected]}, False
            ns = min(max(e.selected + (1 if fwd else -1), 0), len(e.items) - 1)
            if ns == e.selected:
                return None, False
            e.selected = ns
            list_fix(e)
            return {"t": "list.move", "id": e.id, "index": ns}, True
        if e.type == 0 and (fwd or back):
            L = layout_text(e)
            if L.n > L.visible:
                maxtop, step = L.n - L.visible, max(1, L.visible - 1)
                nt = min(max(L.top + (step if fwd else -step), 0), maxtop)
                redraw = nt != L.top
                if redraw:
                    e.scroll = nt
                edge = "top" if nt == 0 else ("bottom" if nt == maxtop else None)
                return {"t": "text.scroll", "id": e.id, "top": nt, "lines": L.n, "visible": L.visible, "edge": edge}, redraw
    ev: Dict[str, Any] = {"t": "input", "g": g}
    if pad >= 0:
        ev["pad"] = pad
    return ev, False
