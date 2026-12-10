"""HUD 텍스트 줄바꿈/페이지 나누기 (픽셀 폭 기준, 한글은 글자 단위로 끊을 수 있음)."""
from __future__ import annotations

import re


def clean_for_hud(text: str) -> str:
    """마크다운 잔재 제거, 공백 정리."""
    t = re.sub(r"[*_`#>]+", "", text)
    t = re.sub(r"^\s*[-•]\s*", "", t, flags=re.M)
    t = re.sub(r"[ \t]+", " ", t)
    return t.strip()


def wrap(text: str, font, width: int) -> list[str]:
    lines: list[str] = []
    for para in text.split("\n"):
        para = para.strip()
        if not para:
            if lines and lines[-1] != "":
                lines.append("")
            continue
        cur = ""
        for word in re.split(r"(\s+)", para):
            if not word:
                continue
            if word.isspace():
                if cur:
                    cur += " "
                continue
            if font.getlength(cur + word) <= width:
                cur += word
                continue
            # 단어 전체를 다음 줄로 (짧은 단어일 때)
            if cur.strip() and font.getlength(word) <= width and len(word) <= 6:
                lines.append(cur.rstrip())
                cur = word
                continue
            # 글자 단위로 끊기
            for ch in word:
                if font.getlength(cur + ch) <= width:
                    cur += ch
                else:
                    lines.append(cur.rstrip())
                    cur = ch
        if cur.strip():
            lines.append(cur.rstrip())
    while lines and lines[-1] == "":
        lines.pop()
    return lines


def paginate(lines: list[str], per_page: int) -> list[list[str]]:
    if not lines:
        return [[]]
    return [lines[i:i + per_page] for i in range(0, len(lines), per_page)]
