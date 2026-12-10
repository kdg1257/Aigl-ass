import io
import threading
import wave

from aiglass.hal.audio import MockAudio, rms_level, tone, wav_info
from aiglass.hal.buttons import MockButtons
from aiglass.hal.camera import MockCamera
from aiglass.hal.power import MockPower


def test_tone_and_info():
    w = tone([(440, 0.1)])
    rate, ch, secs = wav_info(w)
    assert rate == 16000 and ch == 1 and abs(secs - 0.1) < 0.01


def test_rms():
    assert rms_level(b"") == 0
    with wave.open(io.BytesIO(tone([(440, 0.1)], amp=0.5))) as w:
        assert rms_level(w.readframes(1600)) > 0.5


def test_mock_audio_record_and_volume(tmp_path):
    a = MockAudio(volume=95, out_dir=tmp_path)
    assert a.volume == 80
    stop = threading.Event()
    threading.Timer(0.3, stop.set).start()
    wav = a.record(stop, max_seconds=5)
    assert wav_info(wav)[2] >= 0.2
    a.play_wav(wav)
    assert (tmp_path / "last_play.wav").exists()


def test_mock_buttons_toggle():
    b = MockButtons()
    got = []
    for ev in ("a_down", "a_up", "b_press", "c_press", "c_long"):
        b.on(ev, lambda ev=ev: got.append(ev))
    for k in "abcCa":
        b.handle_key(k)
    assert got == ["a_down", "b_press", "c_press", "c_long", "a_up"]


def test_camera_jpeg():
    j = MockCamera().capture_jpeg(max_side=320)
    from PIL import Image
    im = Image.open(io.BytesIO(j))
    assert im.format == "JPEG" and max(im.size) == 320


def test_power():
    p = MockPower(42)
    assert p.battery_percent() == 42
    p.shutdown()
    assert p.shutdown_called
