"""128×64 모노 HUD 화면들. 검정 배경 + 흰(=초록) 글자만 (명세 §10 흰 배경 금지).
모든 함수는 PIL Image(mode "1")를 돌려주며 하드웨어와 무관 → 단위 테스트/Mock에서 그대로 사용."""
from __future__ import annotations

import io
import math
from datetime import datetime

from PIL import Image, ImageDraw, ImageOps

from .fonts import get_font
from .text import paginate, wrap

W, H = 128, 64
LINE_H = 12
LINES_PER_PAGE = 5
TEXT_W = W - 4  # 오른쪽 3px 스크롤바


def _canvas():
    img = Image.new("1", (W, H), 0)
    d = ImageDraw.Draw(img)
    d.fontmode = "1"  # 안티에일리어싱 끔
    return img, d


def _center(d, y, text, font):
    w = d.textlength(text, font=font)
    d.text(((W - w) // 2, y), text, font=font, fill=1)


# ── 아이콘 ──────────────────────────────────────────────
def draw_battery(d, x, y, percent):
    d.rectangle((x, y, x + 12, y + 6), outline=1)
    d.rectangle((x + 13, y + 2, x + 14, y + 4), fill=1)
    if percent is not None:
        fill = round(10 * max(0, min(100, percent)) / 100)
        if fill:
            d.rectangle((x + 2, y + 2, x + 1 + fill, y + 4), fill=1)


def draw_wifi(d, x, y, ok):
    if ok:
        for i, r in enumerate((7, 4)):
            d.arc((x + 7 - r, y + 8 - r, x + 7 + r, y + 8 + r), 225, 315, fill=1)
        d.point((x + 7, y + 7), fill=1)
    else:
        d.line((x + 2, y + 1, x + 10, y + 7), fill=1)
        d.line((x + 2, y + 7, x + 10, y + 1), fill=1)


def draw_mic(d, x, y, s=1):
    d.rounded_rectangle((x + 4 * s, y, x + 10 * s, y + 11 * s), radius=3 * s, outline=1, fill=1)
    d.arc((x + 1 * s, y + 4 * s, x + 13 * s, y + 15 * s), 0, 180, fill=1, width=s)
    d.line((x + 7 * s, y + 15 * s, x + 7 * s, y + 18 * s), fill=1, width=s)
    d.line((x + 4 * s, y + 18 * s, x + 10 * s, y + 18 * s), fill=1, width=s)


def draw_camera(d, x, y):
    d.rectangle((x, y + 2, x + 12, y + 9), outline=1)
    d.rectangle((x + 4, y, x + 8, y + 2), fill=1)
    d.ellipse((x + 4, y + 3, x + 8, y + 7), outline=1)


# ── 화면 ──────────────────────────────────────────────
def idle(now: datetime | None = None, battery: int | None = None, wifi: bool = True,
         notice: str = "", hot: bool = False) -> Image.Image:
    """시계 + 배터리 + Wi-Fi. 최소 픽셀만 켬."""
    img, d = _canvas()
    now = now or datetime.now()
    big = get_font(2.0)
    _center(d, 14, now.strftime("%H:%M"), big)
    small = get_font(1.0)
    d.text((0, 0), now.strftime("%m/%d") + " " + "월화수목금토일"[now.weekday()], font=small, fill=1)
    draw_wifi(d, 96, 0, wifi)
    draw_battery(d, 112, 1, battery)
    if battery is not None and battery <= 20:
        d.text((86, 52), f"{battery}%", font=small, fill=1)
    if hot:
        d.text((0, 52), "고온!", font=small, fill=1)
    if notice:
        _center(d, 52, notice, small)
    return img


def listening(level: float = 0.0, seconds: float = 0.0, with_photo: bool = False,
              armed: bool = True, countdown: float | None = None) -> Image.Image:
    img, d = _canvas()
    f = get_font(1.0)
    draw_mic(d, 4, 10, 2)
    if with_photo:
        draw_camera(d, 2, 50)
    if armed:
        d.text((40, 4), "듣는 중", font=f, fill=1)
        d.text((40, 18), f"{seconds:4.1f}초", font=f, fill=1)
        # 레벨바
        d.rectangle((40, 36, 124, 44), outline=1)
        n = int(82 * max(0.0, min(1.0, level)))
        if n:
            d.rectangle((42, 38, 41 + n, 42), fill=1)
        d.text((40, 50), "A를 떼면 전송", font=f, fill=1)
    else:
        d.text((40, 4), "사진 질문", font=f, fill=1)
        d.text((40, 20), "A 누르고 말하기", font=f, fill=1)
        if countdown is not None:
            d.text((40, 36), f"{max(0, math.ceil(countdown))}초 후 자동", font=f, fill=1)
    return img


def capture(jpeg: bytes | None = None) -> Image.Image:
    """찰칵 미리보기 — 사진을 디더링해서 왼쪽에, '찰칵' 표시 (촬영 사실을 화면에 알림, 명세 §10)."""
    img, d = _canvas()
    f = get_font(1.0)
    if jpeg:
        try:
            ph = Image.open(io.BytesIO(jpeg)).convert("L")
            ph = ImageOps.fit(ph, (85, 64))
            ph = ImageOps.autocontrast(ph).convert("1")  # Floyd–Steinberg 디더링
            img.paste(ph, (0, 0))
        except Exception:  # noqa: BLE001
            pass
    draw_camera(d, 100, 8)
    d.text((92, 26), "찰칵", font=f, fill=1)
    return img


def thinking(frame: int = 0, label: str = "생각 중", question: str = "") -> Image.Image:
    img, d = _canvas()
    f = get_font(1.0)
    cx, cy, r = 20, 32, 12
    for i in range(8):
        a = 2 * math.pi * i / 8
        on = (i - frame) % 8 < 3
        x, y = cx + r * math.cos(a), cy + r * math.sin(a)
        if on:
            d.ellipse((x - 2, y - 2, x + 2, y + 2), fill=1)
        else:
            d.point((x, y), fill=1)
    d.text((40, 8), label + "." * (frame // 3 % 4), font=f, fill=1)
    if question:
        lines = wrap(question, f, W - 42)[:3]
        for i, ln in enumerate(lines):
            d.text((40, 24 + i * LINE_H), ln, font=f, fill=1)
    return img


def answer_pages(text: str) -> list[list[str]]:
    f = get_font(1.0)
    return paginate(wrap(text, f, TEXT_W), LINES_PER_PAGE)


def answer(pages: list[list[str]], page: int, streaming: bool = False) -> Image.Image:
    img, d = _canvas()
    f = get_font(1.0)
    page = max(0, min(page, len(pages) - 1))
    for i, ln in enumerate(pages[page]):
        d.text((0, i * LINE_H + 1), ln, font=f, fill=1)
    n = len(pages)
    if n > 1:  # 스크롤바
        h = max(4, H // n)
        y0 = round((H - h) * page / (n - 1))
        d.line((W - 1, 0, W - 1, H - 1), fill=1)
        d.rectangle((W - 3, y0, W - 1, y0 + h - 1), fill=1)
    if streaming and pages[page] is pages[-1]:
        d.rectangle((W - 7, H - 3, W - 5, H - 1), fill=1)  # 아직 받는 중 표시
    return img


def message(text: str, title: str = "") -> Image.Image:
    img, d = _canvas()
    f = get_font(1.0)
    y = 0
    if title:
        _center(d, 0, title, f)
        d.line((0, 13, W - 1, 13), fill=1)
        y = 16
    for ln in wrap(text, f, W - 2)[: (H - y) // LINE_H]:
        d.text((1, y), ln, font=f, fill=1)
        y += LINE_H
    return img


def error(msg: str) -> Image.Image:
    img, d = _canvas()
    f = get_font(1.0)
    d.polygon([(10, 18), (0, 36), (20, 36)], outline=1)
    d.line((10, 24, 10, 30), fill=1)
    d.point((10, 33), fill=1)
    d.text((26, 4), "오류", font=f, fill=1)
    for i, ln in enumerate(wrap(msg, f, W - 28)[:4]):
        d.text((26, 18 + i * LINE_H), ln, font=f, fill=1)
    return img


def confirm_shutdown() -> Image.Image:
    return message("C 길게: 전원 끄기\n다른 버튼: 취소", title="종료할까요?")


def status(lines: list[str]) -> Image.Image:
    return message("\n".join(lines), title="상태")
