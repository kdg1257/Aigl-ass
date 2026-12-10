"""오디오 HAL — 명세 §7.3: ALSA default PCM(OS가 plug/dmix/dsnoop/softvol 구성).

녹음: arecord -D default -r 16000 -c 1 -f S16_LE -t wav
재생: aplay -D default
볼륨: amixer -q sset Master N% (상한 80). 앰프 SD(GPIO16)는 커널 드라이버 담당 — 앱은 건드리지 않음.
"""
from __future__ import annotations

import io
import logging
import math
import os
import shutil
import struct
import subprocess
import tempfile
import threading
import time
import wave
from pathlib import Path

log = logging.getLogger(__name__)

RATE = 16000
VOLUME_MAX = 80


def pcm_to_wav(pcm: bytes, rate: int = RATE, channels: int = 1) -> bytes:
    buf = io.BytesIO()
    with wave.open(buf, "wb") as w:
        w.setnchannels(channels)
        w.setsampwidth(2)
        w.setframerate(rate)
        w.writeframes(pcm)
    return buf.getvalue()


def wav_info(wav: bytes) -> tuple[int, int, float]:
    with wave.open(io.BytesIO(wav)) as w:
        return w.getframerate(), w.getnchannels(), w.getnframes() / w.getframerate()


def tone(freqs: list[tuple[float, float]], rate: int = RATE, amp: float = 0.3) -> bytes:
    """(주파수 Hz, 길이 s) 목록 → WAV. 0 Hz는 무음."""
    frames = bytearray()
    for f, dur in freqs:
        n = int(rate * dur)
        for i in range(n):
            env = min(1.0, i / 160, (n - i) / 160)  # 클릭 방지
            v = amp * env * math.sin(2 * math.pi * f * i / rate) if f else 0.0
            frames += struct.pack("<h", int(v * 32767))
    return pcm_to_wav(bytes(frames), rate)


BEEPS = {
    "start": [(880, 0.07)],
    "ok": [(660, 0.06), (0, 0.03), (990, 0.08)],
    "error": [(330, 0.12), (0, 0.04), (220, 0.18)],
    "shutter": [(2000, 0.02), (0, 0.02), (1400, 0.04)],
}


def rms_level(pcm: bytes) -> float:
    """S16LE PCM → 0..1 레벨 (레벨바 표시용)."""
    n = len(pcm) // 2
    if n == 0:
        return 0.0
    samples = struct.unpack(f"<{n}h", pcm[: n * 2])
    step = max(1, n // 400)
    acc = sum(s * s for s in samples[::step]) / len(samples[::step])
    return min(1.0, math.sqrt(acc) / 8000)


class Audio:
    def __init__(self, volume: int = 60):
        self.volume = 0
        self.level = 0.0  # 녹음 중 현재 레벨 (UI가 읽음)
        self._play_proc: subprocess.Popen | None = None
        self._play_stop = threading.Event()
        self.set_volume(volume)

    def record(self, stop: threading.Event, max_seconds: float = 15) -> bytes: ...
    def play_wav(self, wav: bytes) -> None: ...

    def beep(self, kind: str = "ok") -> None:
        self.play_wav(tone(BEEPS.get(kind, BEEPS["ok"])))

    def set_volume(self, percent: int) -> None:
        self.volume = max(0, min(VOLUME_MAX, int(percent)))
        self._apply_volume()

    def stop_playback(self) -> None:
        """재생 중단(답변 중 A를 눌러 후속 질문할 때)."""
        self._play_stop.set()
        p = self._play_proc
        if p and p.poll() is None:
            p.terminate()

    def _apply_volume(self) -> None: ...


class AlsaAudio(Audio):
    def __init__(self, volume: int = 60, device: str = "default"):
        self.device = device
        self._vol_ok = False
        super().__init__(volume)
        for tool in ("arecord", "aplay"):
            if not shutil.which(tool):
                log.error("%s 없음 (alsa-utils 설치 필요)", tool)

    def _apply_volume(self):
        # Master softvol 컨트롤은 첫 재생 후 생긴다 → 실패해도 무시, 재생 때마다 재시도
        try:
            r = subprocess.run(["amixer", "-q", "sset", "Master", f"{self.volume}%"],
                               capture_output=True, timeout=3)
            self._vol_ok = r.returncode == 0
        except (OSError, subprocess.TimeoutExpired):
            self._vol_ok = False

    def record(self, stop, max_seconds=15):
        cmd = ["arecord", "-D", self.device, "-q", "-t", "raw", "-r", str(RATE), "-c", "1", "-f", "S16_LE"]
        proc = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        chunks: list[bytes] = []
        t0 = time.monotonic()
        chunk = RATE * 2 // 20  # 50 ms
        try:
            assert proc.stdout is not None
            os.set_blocking(proc.stdout.fileno(), True)
            while not stop.is_set() and time.monotonic() - t0 < max_seconds:
                data = proc.stdout.read(chunk)
                if not data:
                    break
                chunks.append(data)
                self.level = rms_level(data)
        finally:
            proc.terminate()
            try:
                rest, err = proc.communicate(timeout=2)
                if rest:
                    chunks.append(rest)
            except subprocess.TimeoutExpired:
                proc.kill()
            self.level = 0.0
        return pcm_to_wav(b"".join(chunks))

    def play_wav(self, wav):
        if not self._vol_ok:
            self._apply_volume()
        self._play_stop.clear()
        with tempfile.NamedTemporaryFile(suffix=".wav", delete=False) as f:
            f.write(wav)
            path = f.name
        try:
            self._play_proc = subprocess.Popen(["aplay", "-D", self.device, "-q", path],
                                               stderr=subprocess.DEVNULL)
            self._play_proc.wait()
        finally:
            self._play_proc = None
            os.unlink(path)
        if not self._vol_ok:
            self._apply_volume()


class MockAudio(Audio):
    """녹음은 사인파/무음 WAV(또는 AIGLASS_MOCK_WAV 파일), 재생은 mock_out/last_play.wav 로 저장."""

    def __init__(self, volume=60, out_dir="mock_out", realtime: bool = False):
        self.out_dir = Path(out_dir)
        self.out_dir.mkdir(parents=True, exist_ok=True)
        self.played: list[bytes] = []
        self.beeps: list[str] = []
        self.realtime = realtime
        super().__init__(volume)

    def _apply_volume(self):
        pass

    def beep(self, kind="ok"):
        self.beeps.append(kind)

    def record(self, stop, max_seconds=15):
        src = os.environ.get("AIGLASS_MOCK_WAV")
        t0 = time.monotonic()
        while not stop.is_set() and time.monotonic() - t0 < max_seconds:
            self.level = 0.3 + 0.3 * math.sin(time.monotonic() * 8)
            stop.wait(0.05)
        self.level = 0.0
        if src and Path(src).is_file():
            return Path(src).read_bytes()
        dur = max(0.2, min(max_seconds, time.monotonic() - t0))
        return tone([(440, dur)], amp=0.05)

    def play_wav(self, wav):
        self._play_stop.clear()
        self.played.append(wav)
        (self.out_dir / "last_play.wav").write_bytes(wav)
        if self.realtime:
            try:
                _, _, secs = wav_info(wav)
            except Exception:  # noqa: BLE001
                secs = 0
            self._play_stop.wait(min(secs, 30))
