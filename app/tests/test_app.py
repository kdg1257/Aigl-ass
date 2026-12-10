import time

import pytest

from aiglass import app as app_mod
from aiglass import config
from aiglass.ai.mock import MockAssistant
from aiglass.ai.stt import MockSTT
from aiglass.ai.tts import MockTTS
from aiglass.app import App, State
from aiglass.hal import create_hal


@pytest.fixture
def env(tmp_path, clock):
    cfg = config.load(tmp_path / "none.toml")
    hal = create_hal(cfg, mock=True, out_dir=str(tmp_path / "out"))
    a = App(cfg, hal, MockAssistant(delay=0), MockSTT("오늘 날씨 어때?"), MockTTS(),
            clock=clock, threaded=False)
    return a, hal, clock


def pump(a, until, n=200):
    for _ in range(n):
        a.step(timeout=0.01)
        if until():
            return True
    return False


def test_push_to_talk_flow(env):
    a, hal, clock = env
    a.draw(force=True)
    assert a.state == State.IDLE
    hal.buttons.press("a_down")
    a.step(0)
    assert a.state == State.LISTENING
    time.sleep(0.4)          # 실제 녹음 스레드 (MockAudio)
    hal.buttons.press("a_up")
    assert pump(a, lambda: a.state == State.ANSWER and a.answer_done)
    assert "오늘 날씨 어때?" in a.answer_text
    assert a.assistant.calls == [("오늘 날씨 어때?", False)]
    assert a.tts.texts and hal.audio.played  # TTS 재생
    assert "start" in hal.audio.beeps
    # C → (페이지 남았으면 다음, 마지막이면) IDLE
    for _ in range(len(a.pages)):
        hal.buttons.press("c_press")
        a.step(0)
    assert a.state == State.IDLE


def test_short_press_ignored(env):
    a, hal, clock = env
    hal.buttons.press("a_down")
    a.step(0)
    hal.buttons.press("a_up")
    assert pump(a, lambda: a.state == State.IDLE)
    assert a.assistant.calls == []


def test_photo_default_question(env):
    a, hal, clock = env
    hal.buttons.press("b_press")
    a.step(0)
    assert a.state == State.CAPTURE and a.photo
    assert "shutter" in hal.audio.beeps
    clock.advance(0.6)
    a.step(0)
    assert a.state == State.LISTENING and not a.photo_armed
    clock.advance(4.1)
    assert pump(a, lambda: a.state == State.ANSWER and a.answer_done)
    assert a.assistant.calls == [("이게 뭐야?", True)]
    assert a.photo is None   # 질문 후 사진 폐기


def test_photo_then_voice_question(env):
    a, hal, clock = env
    hal.buttons.press("b_press")
    a.step(0)
    clock.advance(0.6)
    a.step(0)
    hal.buttons.press("a_down")
    a.step(0)
    assert a.state == State.LISTENING and a.photo_armed and a.photo
    time.sleep(0.4)
    hal.buttons.press("a_up")
    assert pump(a, lambda: a.state == State.ANSWER and a.answer_done)
    assert a.assistant.calls == [("오늘 날씨 어때?", True)]


def test_followup_from_answer(env):
    a, hal, clock = env
    a.state = State.ANSWER
    a.answer_done = True
    hal.buttons.press("a_down")
    a.step(0)
    assert a.state == State.LISTENING


def test_answer_timeout_and_autoscroll(env):
    a, hal, clock = env
    a.bus.post("llm_done", {"job": a.job, "text": "가나다라마바사 " * 30})
    a.state = State.THINKING
    a.step(0)
    assert a.state == State.ANSWER and len(a.pages) > 1
    clock.advance(4.1)
    a.step(0)
    assert a.page == 1
    clock.advance(61)
    a.step(0)
    assert a.state == State.IDLE


def test_error_returns_to_idle(env):
    a, hal, clock = env
    a.fail("네트워크 연결 안 됨")
    assert a.state == State.ERROR and "error" in hal.audio.beeps
    clock.advance(3.1)
    a.step(0)
    assert a.state == State.IDLE


def test_stale_job_ignored(env):
    a, hal, clock = env
    a.state = State.THINKING
    a.bus.post("llm_done", {"job": a.job - 1, "text": "옛날 답"})
    a.step(0)
    assert a.state == State.THINKING


def test_cancel_thinking(env):
    a, hal, clock = env
    a.goto(State.THINKING)
    hal.buttons.press("c_press")
    a.step(0)
    assert a.state == State.IDLE


def test_shutdown_confirm(env):
    a, hal, clock = env
    hal.buttons.press("c_long")
    a.step(0)
    assert a.state == State.CONFIRM_OFF
    hal.buttons.press("c_press")
    a.step(0)
    assert a.state == State.IDLE and not hal.power.shutdown_called
    hal.buttons.press("c_long")
    hal.buttons.press("c_long")
    a.step(0)
    assert hal.power.shutdown_called and not a.running


def test_display_sleep_and_wake(env):
    a, hal, clock = env
    a.cfg.data["power"]["auto_off_minutes"] = 0
    clock.advance(61)
    a.step(0)
    assert hal.display.brightness == int(128 * 0.3)
    clock.advance(300)
    a.step(0)
    assert not hal.display.is_on
    hal.buttons.press("a_down")   # 첫 누름은 깨우기만
    a.step(0)
    assert hal.display.is_on and hal.display.brightness == 128 and a.state == State.IDLE


def test_low_battery_shutdown(env):
    a, hal, clock = env
    hal.power.percent = 4
    clock.advance(11)
    a.step(0)
    assert hal.power.shutdown_called


def test_auto_off(env):
    a, hal, clock = env
    a.cfg.data["power"]["auto_off_minutes"] = 1
    clock.advance(61)
    a.step(0)
    assert hal.power.shutdown_called


def test_setup_needed(tmp_path, clock):
    cfg = config.load(tmp_path / "none.toml")
    hal = create_hal(cfg, mock=True, out_dir=str(tmp_path / "o"))
    a = App(cfg, hal, None, None, None, clock=clock, threaded=False, setup_error="설정 필요: aiglass.toml")
    hal.buttons.press("a_down")
    a.step(0)
    assert a.state == State.ERROR and "aiglass.toml" in a.error_msg


def test_main_build_mock(tmp_path, monkeypatch):
    cfg = config.load(tmp_path / "none.toml")
    hal = create_hal(cfg, mock=True, out_dir=str(tmp_path / "o"))
    a = app_mod.build(cfg, hal, mock=True)
    assert isinstance(a.assistant, MockAssistant) and not a.setup_error
