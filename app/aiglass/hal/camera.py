"""카메라 HAL — OV5647 (picamera2/libcamera). Mock은 테스트 패턴 JPEG."""
from __future__ import annotations

import io
import logging
import threading
import time

from PIL import Image, ImageDraw

log = logging.getLogger(__name__)


def _encode(img: Image.Image, max_side: int, quality: int) -> bytes:
    img = img.convert("RGB")
    img.thumbnail((max_side, max_side))
    buf = io.BytesIO()
    img.save(buf, format="JPEG", quality=quality)
    return buf.getvalue()


class Camera:
    def capture_jpeg(self, max_side: int = 1024, quality: int = 80) -> bytes:
        raise NotImplementedError

    def close(self) -> None:
        pass


class PiCamera(Camera):
    """촬영할 때만 센서를 켠다(전력 절약 — 명세 §5 카메라 +250 mA 순간)."""

    def __init__(self):
        from picamera2 import Picamera2  # apt python3-picamera2
        self._Picamera2 = Picamera2
        if not Picamera2.global_camera_info():
            raise RuntimeError("카메라가 감지되지 않음 (FPC 케이블 확인)")
        self._lock = threading.Lock()

    def capture_jpeg(self, max_side=1024, quality=80):
        with self._lock:
            cam = self._Picamera2()
            try:
                cfg = cam.create_still_configuration(main={"size": (1296, 972), "format": "RGB888"})
                cam.configure(cfg)
                cam.start()
                time.sleep(0.4)  # AE/AWB 수렴
                arr = cam.capture_array("main")
            finally:
                cam.stop()
                cam.close()
        # RGB888 은 메모리상 BGR 순서
        img = Image.fromarray(arr[:, :, ::-1])
        return _encode(img, max_side, quality)


class NullCamera(Camera):
    def __init__(self, reason: str = ""):
        self.reason = reason

    def capture_jpeg(self, max_side=1024, quality=80):
        raise RuntimeError(f"카메라 없음: {self.reason}")


class MockCamera(Camera):
    def __init__(self, image_path: str | None = None):
        self.image_path = image_path
        self.shots = 0

    def capture_jpeg(self, max_side=1024, quality=80):
        self.shots += 1
        if self.image_path:
            img = Image.open(self.image_path)
        else:
            img = Image.new("RGB", (640, 480), (90, 140, 200))
            d = ImageDraw.Draw(img)
            d.rectangle((220, 160, 420, 360), fill=(230, 60, 40))
            d.ellipse((60, 60, 160, 160), fill=(250, 220, 40))
            d.text((20, 440), f"MOCK CAMERA #{self.shots}", fill=(255, 255, 255))
        return _encode(img, max_side, quality)
