"""한글 폰트 탐색. OS가 /usr/share/fonts/truetype/aiglass/ 에 Galmuri11(픽셀) 또는 NanumGothic 설치 (명세 §7.2).
$AIGLASS_FONT 로 강제 지정 가능. 비트맵 느낌을 위해 안티에일리어싱 없이(1비트) 그린다."""
from __future__ import annotations

import functools
import logging
import os
from pathlib import Path

from PIL import ImageFont

log = logging.getLogger(__name__)

FONT_DIRS = [Path("/usr/share/fonts/truetype/aiglass"), Path(__file__).resolve().parent.parent / "fonts"]
# (파일명, 이 폰트의 12px 대응 크기) — 픽셀 폰트는 고유 크기에서 가장 선명
CANDIDATES = [
    ("Galmuri11.ttf", 12), ("Galmuri11-Regular.ttf", 12), ("Galmuri9.ttf", 10),
    ("NanumGothic.ttf", 12), ("NanumBarunGothic.ttf", 12),
]
SYSTEM_FALLBACKS = [
    ("/usr/share/fonts/truetype/nanum/NanumGothic.ttf", 12),
    ("/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc", 12),
    ("/usr/share/fonts/truetype/wqy/wqy-zenhei.ttc", 12),
    ("/usr/share/fonts/opentype/unifont/unifont.otf", 16),
    ("/usr/share/fonts/truetype/unifont/unifont.ttf", 16),
]


def find_font_path() -> tuple[str | None, int]:
    env = os.environ.get("AIGLASS_FONT")
    if env and Path(env).is_file():
        return env, int(os.environ.get("AIGLASS_FONT_SIZE", "12"))
    for d in FONT_DIRS:
        for name, size in CANDIDATES:
            p = d / name
            if p.is_file():
                return str(p), size
    for p, size in SYSTEM_FALLBACKS:
        if Path(p).is_file():
            return p, size
    return None, 12


@functools.lru_cache(maxsize=16)
def get_font(scale: float = 1.0):
    """scale=1 → 본문(약 12px), 2 → 큰 시계 등."""
    path, base = find_font_path()
    if path is None:
        log.warning("한글 폰트를 찾지 못함 — 기본 폰트(한글 깨짐)")
        return ImageFont.load_default(size=int(11 * scale))
    return ImageFont.truetype(path, int(round(base * scale)))
