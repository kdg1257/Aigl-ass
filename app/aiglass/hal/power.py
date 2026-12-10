"""전원 HAL — MAX17048 연료게이지(I2C1, 주소 0x36, 선택), CPU 온도, 종료."""
from __future__ import annotations

import logging
import subprocess
from pathlib import Path

log = logging.getLogger(__name__)

MAX17048_ADDR = 0x36
REG_SOC = 0x04
THERMAL = Path("/sys/class/thermal/thermal_zone0/temp")


class Power:
    def battery_percent(self) -> int | None:
        return None

    def cpu_temp_c(self) -> float | None:
        try:
            return int(THERMAL.read_text().strip()) / 1000.0
        except (OSError, ValueError):
            return None

    def shutdown(self) -> None:
        raise NotImplementedError

    def close(self) -> None:
        pass


class PiPower(Power):
    def __init__(self, bus: int = 1):
        self._bus = None
        try:
            from smbus2 import SMBus
            b = SMBus(bus)
            b.read_word_data(MAX17048_ADDR, REG_SOC)  # 존재 확인
            self._bus = b
            log.info("MAX17048 감지")
        except Exception as e:  # noqa: BLE001  게이지는 선택 부품
            log.info("MAX17048 없음 → 배터리 %% 표시 생략 (%s)", e)

    def battery_percent(self):
        if self._bus is None:
            return None
        try:
            raw = self._bus.read_word_data(MAX17048_ADDR, REG_SOC)
            raw = ((raw & 0xFF) << 8) | (raw >> 8)  # SMBus는 리틀엔디안, 칩은 빅엔디안
            return max(0, min(100, round(raw / 256)))
        except OSError:
            return None

    def shutdown(self):
        # aiglass 사용자는 polkit 규칙(OS 제공)으로 logind 전원 끄기 허용
        subprocess.run(["systemctl", "poweroff"], check=False)


class MockPower(Power):
    def __init__(self, percent: int | None = 87):
        self.percent = percent
        self.shutdown_called = False

    def battery_percent(self):
        return self.percent

    def cpu_temp_c(self):
        return 45.0

    def shutdown(self):
        self.shutdown_called = True
