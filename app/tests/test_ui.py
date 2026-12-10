from datetime import datetime

from aiglass.ui import screens
from aiglass.ui.fonts import get_font
from aiglass.ui.text import clean_for_hud, paginate, wrap


def test_wrap_fits_width():
    f = get_font(1.0)
    text = "안녕하세요. 이것은 아주 긴 한국어 문장으로 HUD 화면 폭에 맞게 줄바꿈이 되어야 합니다. supercalifragilistic"
    lines = wrap(text, f, 124)
    assert len(lines) > 2
    for ln in lines:
        assert f.getlength(ln) <= 124
    assert "".join(lines).replace(" ", "") == text.replace(" ", "")


def test_paginate():
    pages = paginate([str(i) for i in range(12)], 5)
    assert [len(p) for p in pages] == [5, 5, 2]
    assert paginate([], 5) == [[]]


def test_clean():
    assert clean_for_hud("**굵게** 그리고 `코드`\n- 항목") == "굵게 그리고 코드\n항목"


def test_screens_render():
    pages = screens.answer_pages("짧은 답입니다. " * 10)
    imgs = [
        screens.idle(datetime(2026, 12, 10, 9, 5), 55, True),
        screens.idle(battery=None, wifi=False, notice="설정 필요"),
        screens.listening(0.5, 2.3),
        screens.listening(armed=False, with_photo=True, countdown=3.2),
        screens.capture(None),
        screens.thinking(3, "생각 중", "이게 뭐야?"),
        screens.answer(pages, 0),
        screens.answer(pages, len(pages) - 1, streaming=True),
        screens.error("네트워크 연결 안 됨"),
        screens.confirm_shutdown(),
        screens.status(["IP 1.2.3.4"]),
    ]
    for im in imgs:
        assert im.size == (128, 64) and im.mode == "1"
        assert im.getbbox() is not None  # 뭔가 그려짐
    # 검정 배경: 켜진 픽셀 비율이 낮아야 함 (흰 배경 금지)
    for im in imgs:
        on = im.convert("L").histogram()[255]
        assert on / (128 * 64) < 0.5


def test_capture_preview_with_photo():
    from aiglass.hal.camera import MockCamera
    im = screens.capture(MockCamera().capture_jpeg())
    assert im.getbbox() is not None
