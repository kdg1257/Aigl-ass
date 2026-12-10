"""하드웨어 추상화 계층. create_hal()이 실제/Mock 구현을 골라 준다 (AIGLASS_MOCK=1 이면 Mock)."""
from __future__ import annotations

import logging
import os
from dataclasses import dataclass
from typing import Any

log = logging.getLogger(__name__)


def is_mock() -> bool:
    return os.environ.get("AIGLASS_MOCK", "") not in ("", "0", "false", "no")


@dataclass
class HAL:
    display: Any
    camera: Any
    audio: Any
    buttons: Any
    power: Any

    def close(self) -> None:
        for part in (self.buttons, self.camera, self.display):
            try:
                part.close()
            except Exception:  # noqa: BLE001
                log.exception("HAL close 실패: %r", part)


def create_hal(cfg, mock: bool | None = None, out_dir: str | None = None) -> HAL:
    mock = is_mock() if mock is None else mock
    dcfg = cfg.section("display")
    vol = cfg.section("audio").get("volume", 60)
    if mock:
        from .audio import MockAudio
        from .buttons import MockButtons
        from .camera import MockCamera
        from .display import MockDisplay
        from .power import MockPower
        out = out_dir or os.environ.get("AIGLASS_MOCK_DIR", "mock_out")
        return HAL(MockDisplay(dcfg, out_dir=out, tk=os.environ.get("AIGLASS_MOCK_TK") == "1"),
                   MockCamera(), MockAudio(volume=vol, out_dir=out), MockButtons(), MockPower())
    from .audio import AlsaAudio
    from .buttons import GpioButtons
    from .camera import PiCamera
    from .display import SSD1306Display
    from .power import PiPower
    try:
        cam = PiCamera()
    except Exception as e:  # noqa: BLE001  카메라 없이도 앱은 돈다
        log.error("카메라 초기화 실패: %s", e)
        from .camera import NullCamera
        cam = NullCamera(str(e))
    return HAL(SSD1306Display(dcfg), cam, AlsaAudio(volume=vol), GpioButtons(), PiPower())
