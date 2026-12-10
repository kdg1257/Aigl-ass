"""디스플레이 HAL — SSD1306 128×64 ×2 (SPI0 CE0=왼쪽, CE1=오른쪽, DC=BCM25, RST=BCM27 공유).

앱은 논리 영상 한 장만 show() 하고, 눈별 mirror/rotate/offset 과 단안/양안은 여기서 처리.
"""
from __future__ import annotations

import logging
import os
import threading
from pathlib import Path

from PIL import Image, ImageChops

log = logging.getLogger(__name__)

WIDTH, HEIGHT = 128, 64
BRIGHTNESS_MAX = 200
PIN_DC, PIN_RST = 25, 27


def to_mono(img: Image.Image) -> Image.Image:
    if img.size != (WIDTH, HEIGHT):
        img = img.resize((WIDTH, HEIGHT))
    if img.mode == "1":
        return img
    return img.convert("L").point(lambda p: 255 if p >= 128 else 0, mode="1")


def transform_for_eye(img: Image.Image, eye_cfg: dict) -> Image.Image:
    """하프미러 반사(좌우반전), 포드 장착 방향(0/180), 양안 정렬 픽셀 오프셋."""
    out = img
    if eye_cfg.get("mirror", True):
        out = out.transpose(Image.Transpose.FLIP_LEFT_RIGHT)
    if eye_cfg.get("rotate", 0) == 180:
        out = out.transpose(Image.Transpose.ROTATE_180)
    dx, dy = int(eye_cfg.get("offset_x", 0)), int(eye_cfg.get("offset_y", 0))
    if dx or dy:
        canvas = Image.new("1", out.size, 0)
        canvas.paste(out, (dx, dy))
        out = canvas
    return out


def eyes_for_mode(mode: str) -> tuple[str, ...]:
    return {"left": ("left",), "right": ("right",)}.get(mode, ("left", "right"))


class Display:
    WIDTH = WIDTH
    HEIGHT = HEIGHT

    def __init__(self, cfg: dict):
        self.cfg = cfg
        self.eyes = eyes_for_mode(cfg.get("mode", "binocular"))
        self.brightness = min(BRIGHTNESS_MAX, int(cfg.get("brightness", 128)))
        self.is_on = True
        self._lock = threading.Lock()
        self.last_frame: Image.Image | None = None

    def show(self, img: Image.Image) -> None:
        mono = to_mono(img)
        with self._lock:
            self.last_frame = mono
            for eye in self.eyes:
                self._write(eye, transform_for_eye(mono, self.cfg.get(eye, {})))

    def set_brightness(self, level: int) -> None:
        self.brightness = max(0, min(BRIGHTNESS_MAX, int(level)))
        self._apply_brightness()

    def off(self) -> None:
        self.is_on = False
        self._power(False)

    def on(self) -> None:
        self.is_on = True
        self._power(True)

    def close(self) -> None:
        pass

    # 구현체가 채움
    def _write(self, eye: str, img: Image.Image) -> None: ...
    def _apply_brightness(self) -> None: ...
    def _power(self, on: bool) -> None: ...


class LgpioShim:
    """luma.core 가 기대하는 RPi.GPIO 최소 API(setup/output/cleanup)를 lgpio로 구현.
    trixie에는 RPi.GPIO가 없고, 두 디스플레이가 DC 핀을 공유하므로 한 핸들로 중복 claim을 막는다."""
    OUT, IN, HIGH, LOW, BCM = 0, 1, 1, 0, 11

    def __init__(self, chip: int = 0):
        import lgpio  # apt python3-lgpio
        self._lg = lgpio
        self._h = lgpio.gpiochip_open(chip)
        self._claimed: set[int] = set()

    def setmode(self, *_):
        pass

    def setwarnings(self, *_):
        pass

    def setup(self, pin, direction, **_):
        if pin not in self._claimed:
            self._lg.gpio_claim_output(self._h, pin, 1)
            self._claimed.add(pin)

    def output(self, pin, value):
        self._lg.gpio_write(self._h, pin, 1 if value else 0)

    def cleanup(self, *_):
        pass

    def close(self):
        try:
            self._lg.gpiochip_close(self._h)
        except Exception:  # noqa: BLE001
            pass


class SSD1306Display(Display):
    def __init__(self, cfg: dict):
        super().__init__(cfg)
        from luma.core.interface.serial import spi
        from luma.oled.device import ssd1306

        self._gpio = LgpioShim()
        self._devs = {}
        did_reset = False
        for eye in ("left", "right"):
            if eye not in self.eyes:
                continue
            # 공유 RST: 첫 장치만 리셋 펄스, 두 번째는 RST 없이 초기화 (명세 §4)
            rst = None if did_reset else PIN_RST
            serial = spi(gpio=self._gpio, port=0, device=0 if eye == "left" else 1,
                         gpio_DC=PIN_DC, gpio_RST=rst, bus_speed_hz=8_000_000,
                         reset_hold_time=0.01, reset_release_time=0.01)
            did_reset = True
            self._devs[eye] = ssd1306(serial, width=WIDTH, height=HEIGHT, rotate=0)
        self._apply_brightness()

    def _write(self, eye, img):
        dev = self._devs.get(eye)
        if dev is not None and self.is_on:
            dev.display(img)

    def _apply_brightness(self):
        for dev in self._devs.values():
            dev.contrast(self.brightness)

    def _power(self, on):
        for dev in self._devs.values():
            dev.show() if on else dev.hide()

    def close(self):
        for dev in self._devs.values():
            try:
                dev.hide()
            except Exception:  # noqa: BLE001
                pass
        self._gpio.close()


class MockDisplay(Display):
    """PC용. 프레임을 PNG로 저장(양안은 나란히 + 눈별 변환 결과 확인 가능), 선택적으로 Tk 창."""

    def __init__(self, cfg: dict, out_dir: str | os.PathLike = "mock_out", tk: bool = False, scale: int = 4):
        super().__init__(cfg)
        self.out_dir = Path(out_dir)
        self.out_dir.mkdir(parents=True, exist_ok=True)
        self.frames: dict[str, Image.Image] = {}
        self.count = 0
        self.scale = scale
        self._tk = _TkView(scale) if tk else None

    def _write(self, eye, img):
        self.frames[eye] = img

    def show(self, img):
        super().show(img)
        self.count += 1
        prev = self.preview()
        prev.save(self.out_dir / "display.png")
        if os.environ.get("AIGLASS_MOCK_FRAMES") == "1":
            prev.save(self.out_dir / f"frame_{self.count:05d}.png")
        if self._tk:
            self._tk.update(prev)

    def preview(self) -> Image.Image:
        """사용자 시점(논리 영상)과 각 눈 패널 원본을 초록색으로 보여 주는 미리보기."""
        logical = self.last_frame or Image.new("1", (WIDTH, HEIGHT))
        panels = [logical] + [self.frames.get(e, Image.new("1", (WIDTH, HEIGHT))) for e in self.eyes]
        gap = 4
        W = len(panels) * WIDTH + (len(panels) - 1) * gap
        sheet = Image.new("RGB", (W, HEIGHT), (40, 40, 40))
        level = self.brightness if self.is_on else 0
        green = (0, max(60, level + 55) if level else 0, 0)
        for i, p in enumerate(panels):
            rgb = Image.new("RGB", (WIDTH, HEIGHT), (0, 0, 0))
            rgb.paste(Image.new("RGB", (WIDTH, HEIGHT), green), mask=p.convert("L"))
            sheet.paste(rgb, (i * (WIDTH + gap), 0))
        return sheet.resize((W * self.scale, HEIGHT * self.scale), Image.Resampling.NEAREST)

    def _apply_brightness(self):
        pass

    def _power(self, on):
        if self.last_frame is not None:
            self.preview().save(self.out_dir / "display.png")


class _TkView:
    def __init__(self, scale):
        import tkinter as tk
        from PIL import ImageTk
        self._ImageTk = ImageTk
        self.root = tk.Tk()
        self.root.title("AiGlass Mock HUD  [a/A: 말하기(누름/뗌 토글) b: 촬영 c: 메뉴 C: 길게]")
        self.label = tk.Label(self.root, bg="black")
        self.label.pack()
        self._img = None

    def update(self, img):
        self._img = self._ImageTk.PhotoImage(img)
        self.label.configure(image=self._img)
        self.root.update_idletasks()
        self.root.update()


def frames_equal(a: Image.Image, b: Image.Image) -> bool:
    return ImageChops.difference(a.convert("1"), b.convert("1")).getbbox() is None
