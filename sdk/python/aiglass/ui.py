"""화면 요소 만들기 도우미 (PROTOCOL.md §5). 결과는 그냥 dict 라서 직접 써도 됨.

    ui.text("title", "할 일", h=13)
    ui.list_("todo", ["우유", "운동"], y=14, h=50)
    ui.card("알림", "본문 텍스트가 길면 스와이프로 넘김")   # 요소 목록 + focus 를 돌려줌
"""
from __future__ import annotations

import base64
from typing import Any, Dict, Iterable, List, Optional, Sequence, Tuple

W, H = 128, 64
LINE = 12          # normal 글꼴 줄 간격
TITLE_H = 13       # 제목 줄 높이(card/menu 레이아웃)

ICONS = ["mic", "camera", "battery", "wifi", "check", "cross", "up", "down", "left", "right", "play", "pause",
         "stop", "star", "heart", "bell", "clock", "music", "msg", "home", "gear", "warn", "info", "dot", "pin",
         "sun", "cloud", "rain"]

El = Dict[str, Any]


def _el(id: str, type: str, props: Dict[str, Any]) -> El:
    d: El = {"id": id, "type": type}
    d.update({k: v for k, v in props.items() if v is not None})
    return d


def text(id: str, text: str = "", **props: Any) -> El:
    """글. props: x y w h border round pad opaque invert hidden font align valign scroll"""
    return _el(id, "text", {"text": text, **props})


def list_(id: str, items: Sequence[str], selected: int = 0, **props: Any) -> El:
    """선택 목록(≤ 20개). focus 로 지정하면 스와이프 이동·탭 선택을 안경이 처리."""
    return _el(id, "list", {"items": list(items), "selected": selected, **props})


def progress(id: str, value: int, **props: Any) -> El:
    return _el(id, "progress", {"value": max(0, min(100, int(value))), **props})


def icon(id: str, name: str, **props: Any) -> El:
    """내장 12×12 아이콘 (ICONS 참고). 상자 가운데에 그려짐."""
    return _el(id, "icon", {"name": name, **props})


def image(id: str, data: str, iw: int, ih: int, **props: Any) -> El:
    """1비트 이미지. data = pack_bits() 결과(base64). 상자 크기 기본 = 이미지 크기."""
    props.setdefault("w", iw)
    props.setdefault("h", ih)
    return _el(id, "image", {"data": data, "iw": iw, "ih": ih, **props})


def menu_item(id: str, label: str) -> Dict[str, str]:
    """앱 메뉴 항목(뒤쪽 패드 두 번 탭) — render(menu=[...])."""
    return {"id": id, "label": label}


# ── 이미지 변환 ───────────────────────────────────────────
def pack_bits(rows: Sequence[Sequence[Any]]) -> Tuple[str, int, int]:
    """2차원 배열(참=켜짐) → (base64, w, h). 프로토콜 형식: 행 우선, MSB=왼쪽, 행마다 바이트 채움."""
    h = len(rows)
    w = len(rows[0]) if h else 0
    rb = (w + 7) // 8
    out = bytearray(rb * h)
    for y, row in enumerate(rows):
        for x, v in enumerate(row):
            if v:
                out[y * rb + x // 8] |= 0x80 >> (x & 7)
    return base64.b64encode(bytes(out)).decode("ascii"), w, h


def from_pil(img: Any, max_w: int = W, max_h: int = H, *, dither: bool = True, threshold: int = 128,
             invert: bool = False) -> Tuple[str, int, int]:
    """Pillow 이미지 → (base64, w, h). 비율 유지해서 max 안에 맞춤. 밝은 곳 = 켜짐(초록)."""
    from PIL import Image, ImageOps  # 선택 의존성

    im = img.convert("L")
    im.thumbnail((max_w, max_h), Image.LANCZOS)
    if invert:
        im = ImageOps.invert(im)
    if dither:
        bw = im.convert("1")  # Floyd–Steinberg
    else:
        bw = im.point(lambda v: 255 if v >= threshold else 0, "1")
    w, h = bw.size
    px = bw.load()
    return pack_bits([[px[x, y] != 0 for x in range(w)] for y in range(h)])


def from_rgba(rgba: bytes, w: int, h: int, *, dither: bool = True) -> Tuple[str, int, int]:
    """RGBA 바이트 → (base64, w, h). w ≤ 128, h ≤ 64 이어야 함. Floyd–Steinberg 디더링."""
    lum = [0.0] * (w * h)
    for i in range(w * h):
        r, g, b, a = rgba[i * 4:i * 4 + 4]
        lum[i] = (0.299 * r + 0.587 * g + 0.114 * b) * a / 255
    rows = [[False] * w for _ in range(h)]
    for y in range(h):
        for x in range(w):
            i = y * w + x
            old = lum[i]
            new = 255.0 if old >= 128 else 0.0
            rows[y][x] = new > 0
            if dither:
                e = old - new
                if x + 1 < w:
                    lum[i + 1] += e * 7 / 16
                if y + 1 < h:
                    if x > 0:
                        lum[i + w - 1] += e * 3 / 16
                    lum[i + w] += e * 5 / 16
                    if x + 1 < w:
                        lum[i + w + 1] += e * 1 / 16
    return pack_bits(rows)


# ── 레이아웃 (자주 쓰는 화면) ──────────────────────────────
def title_bar(title: str, *, right: Optional[str] = None, id: str = "title") -> List[El]:
    """맨 위 제목 줄(13 px) + 아래 점선. right = 오른쪽 작은 글(예: '3/5')."""
    els = [text(id, title, h=TITLE_H - 1, w=W if right is None else W - 40)]
    if right is not None:
        els.append(text(id + "_r", right, x=W - 40, w=40, h=TITLE_H - 1, align="right"))
    dots = [[(x % 2 == 0) for x in range(W)]]
    data, w, h = pack_bits(dots)
    els.append(image(id + "_line", data, w, h, y=TITLE_H - 1))
    return els


def card(title: str, body: str, *, id: str = "body") -> Dict[str, Any]:
    """제목 + 스크롤되는 본문. g.render(**ui.card(...)) 로 사용."""
    return {"elements": title_bar(title) + [text(id, body, y=TITLE_H + 1, h=H - TITLE_H - 1)], "focus": id}


def menu(title: str, items: Sequence[str], selected: int = 0, *, id: str = "menu") -> Dict[str, Any]:
    """제목 + 선택 목록. 탭하면 list.select 이벤트."""
    return {"elements": title_bar(title) + [list_(id, items, selected, y=TITLE_H + 1, h=H - TITLE_H - 1)], "focus": id}


def big_number(value: str, caption: str = "", *, id: str = "num") -> Dict[str, Any]:
    """큰 숫자(시계·타이머·점수) + 아래 설명. large 글꼴은 숫자 : % - . / 만."""
    els = [text(id, value, font="large", align="center", valign="middle", h=H - (LINE + 2 if caption else 0))]
    if caption:
        els.append(text(id + "_cap", caption, y=H - LINE - 1, h=LINE + 1, align="center"))
    return {"elements": els}


def center(message: str, *, id: str = "msg") -> Dict[str, Any]:
    """가운데 한 마디."""
    return {"elements": [text(id, message, align="center", valign="middle")]}


def chunk_text(s: str, width_chars: int = 10) -> List[str]:
    """아주 단순한 글자 수 기준 나누기(미리보기용). 실제 줄바꿈은 안경이 픽셀 기준으로 함."""
    return [s[i:i + width_chars] for i in range(0, len(s), width_chars)]
