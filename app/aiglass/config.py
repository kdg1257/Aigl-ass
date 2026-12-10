"""설정 로더 — /boot/firmware/aiglass.toml (명세 §7.1).

앱은 [wifi] 외 섹션만 사용한다. 키가 없으면 기본값, 범위 밖 값은 안전 범위로 클램프.
경로 우선순위: 인자 > $AIGLASS_CONFIG > /boot/firmware/aiglass.toml > ./aiglass.toml
"""
from __future__ import annotations

import copy
import os
import tomllib
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any

DEFAULT_PATHS = [Path("/boot/firmware/aiglass.toml"), Path("aiglass.toml")]

DEFAULTS: dict[str, Any] = {
    "ai": {
        "anthropic_api_key": "",
        "model": "claude-opus-5-5",
        "effort": "low",
        "language": "ko",
        "system_prompt": "",
        "history_turns": 6,        # 선택: 유지할 최근 대화 턴 수
    },
    "stt": {"provider": "openai", "api_key": "", "model": "", "vosk_model": "/opt/aiglass/vosk-model"},
    "tts": {"provider": "espeak", "api_key": "", "voice": "", "model": ""},
    "display": {
        "mode": "binocular",
        "brightness": 128,
        "left": {"rotate": 0, "mirror": True, "offset_x": 0, "offset_y": 0},
        "right": {"rotate": 0, "mirror": True, "offset_x": 0, "offset_y": 0},
    },
    "audio": {"volume": 60},
    "power": {"auto_off_minutes": 30},
    "privacy": {"keep_photos": False},  # 선택: 사진 보관 (명세 §10 기본 삭제)
}

BRIGHTNESS_MAX = 200
VOLUME_MAX = 80
OFFSET_MAX = 8
MODES = ("binocular", "left", "right")
EFFORTS = ("low", "medium", "high", "xhigh", "max")


def _clamp(v: Any, lo: int, hi: int, default: int) -> int:
    try:
        v = int(v)
    except (TypeError, ValueError):
        return default
    return max(lo, min(hi, v))


def _merge(base: dict, over: dict) -> dict:
    out = copy.deepcopy(base)
    for k, v in over.items():
        if isinstance(v, dict) and isinstance(out.get(k), dict):
            out[k] = _merge(out[k], v)
        else:
            out[k] = v
    return out


@dataclass
class Config:
    data: dict = field(default_factory=lambda: copy.deepcopy(DEFAULTS))
    path: Path | None = None
    errors: list[str] = field(default_factory=list)

    # 편의 접근자
    def section(self, name: str) -> dict:
        return self.data.get(name, {})

    @property
    def api_key(self) -> str:
        return (self.data["ai"].get("anthropic_api_key") or os.environ.get("ANTHROPIC_API_KEY", "")).strip()

    @property
    def needs_setup(self) -> bool:
        """API 키가 없거나 예시값이면 HUD에 "설정 필요" 표시 (명세 §7.1)."""
        k = self.api_key
        return not k or k.startswith("sk-ant-...") or "*" in k


def validate(d: dict) -> list[str]:
    """값 정규화(제자리 수정) 후 경고 목록 반환."""
    warn: list[str] = []
    disp = d["display"]
    if disp.get("mode") not in MODES:
        warn.append(f"display.mode={disp.get('mode')!r} → binocular")
        disp["mode"] = "binocular"
    disp["brightness"] = _clamp(disp.get("brightness"), 0, BRIGHTNESS_MAX, 128)
    for eye in ("left", "right"):
        e = disp[eye]
        rot = _clamp(e.get("rotate"), 0, 270, 0)
        e["rotate"] = 180 if rot == 180 else 0
        e["mirror"] = bool(e.get("mirror", True))
        e["offset_x"] = _clamp(e.get("offset_x"), -OFFSET_MAX, OFFSET_MAX, 0)
        e["offset_y"] = _clamp(e.get("offset_y"), -OFFSET_MAX, OFFSET_MAX, 0)
    d["audio"]["volume"] = _clamp(d["audio"].get("volume"), 0, VOLUME_MAX, 60)
    d["power"]["auto_off_minutes"] = _clamp(d["power"].get("auto_off_minutes"), 0, 24 * 60, 30)
    if d["ai"].get("effort") not in EFFORTS:
        warn.append(f"ai.effort={d['ai'].get('effort')!r} → low")
        d["ai"]["effort"] = "low"
    d["ai"]["history_turns"] = _clamp(d["ai"].get("history_turns"), 0, 20, 6)
    return warn


def load(path: str | os.PathLike | None = None) -> Config:
    candidates: list[Path] = []
    if path:
        candidates.append(Path(path))
    elif os.environ.get("AIGLASS_CONFIG"):
        candidates.append(Path(os.environ["AIGLASS_CONFIG"]))
    candidates += DEFAULT_PATHS
    cfg = Config()
    for p in candidates:
        if p.is_file():
            cfg.path = p
            try:
                with open(p, "rb") as f:
                    user = tomllib.load(f)
                user.pop("wifi", None)  # OS 전용
                cfg.data = _merge(DEFAULTS, user)
            except (OSError, tomllib.TOMLDecodeError) as e:
                cfg.errors.append(f"설정 파일 오류: {e}")
            break
    cfg.errors += validate(cfg.data)
    return cfg
