"""AiGlass 앱 — 상태머신 (명세 §8.1) + 메인 루프.

스레드 구조
- 메인 스레드: 이벤트 처리 + 화면 그리기 (Tk Mock도 메인 스레드라 안전)
- 버튼 콜백(gpiozero 스레드): bus.post() 만 함
- 작업 스레드: 녹음 / 촬영 / STT→Claude 스트리밍 / TTS 재생. 결과는 bus.post()로 돌아옴
  각 작업은 job 번호를 달고 오며, 취소되었거나 오래된 job의 이벤트는 무시한다.
"""
from __future__ import annotations

import argparse
import json
import logging
import os
import threading
import time
from datetime import datetime
from enum import Enum
from pathlib import Path
from typing import Callable

from . import __version__
from . import config as config_mod
from .ai.prompts import DEFAULT_VISION_QUESTION
from .events import Event, EventBus
from .ui import screens
from .ui.text import clean_for_hud

log = logging.getLogger("aiglass")


class State(str, Enum):
    IDLE = "IDLE"
    LISTENING = "LISTENING"
    CAPTURE = "CAPTURE"
    THINKING = "THINKING"
    ANSWER = "ANSWER"
    ERROR = "ERROR"
    CONFIRM_OFF = "CONFIRM_OFF"
    STATUS = "STATUS"


# 시간 상수 (초)
CAPTURE_PREVIEW_S = 0.5
PHOTO_QUESTION_WAIT_S = 4.0      # 촬영 후 A를 기다리는 시간, 지나면 "이게 뭐야?"
ANSWER_IDLE_S = 60.0              # ANSWER 무입력 → IDLE
ANSWER_PAGE_S = 4.0               # 자동 스크롤 간격
ERROR_S = 3.0
CONFIRM_S = 5.0
STATUS_S = 8.0
DIM_AFTER_S = 60.0                # IDLE 60초 → 밝기 30%
OFF_AFTER_S = 300.0               # 5분 → 화면 OFF
NEW_CONVERSATION_S = 300.0        # 마지막 대화 후 5분 지나면 새 대화
MIN_RECORD_S = 0.3
MAX_RECORD_S = 15.0
BATTERY_WARN, BATTERY_OFF = 10, 5
CPU_HOT_C = 70.0
FRAME_S = 0.1


def state_dir() -> Path:
    d = os.environ.get("STATE_DIRECTORY") or os.environ.get("AIGLASS_STATE_DIR")
    if not d:
        d = "mock_out" if os.environ.get("AIGLASS_MOCK") else "/var/lib/aiglass"
    p = Path(d.split(":")[0])
    try:
        p.mkdir(parents=True, exist_ok=True)
    except OSError:
        p = Path("/tmp/aiglass")
        p.mkdir(parents=True, exist_ok=True)
    return p


class App:
    def __init__(self, cfg, hal, assistant=None, stt=None, tts=None,
                 clock: Callable[[], float] = time.monotonic, threaded: bool = True,
                 setup_error: str = ""):
        self.cfg = cfg
        self.hal = hal
        self.assistant = assistant
        self.stt = stt
        self.tts = tts
        self.clock = clock
        self.threaded = threaded          # 테스트에서는 False → 작업을 즉시 동기 실행
        self.setup_error = setup_error
        self.bus = EventBus()
        self.state = State.IDLE
        self.entered = clock()
        self.last_input = clock()
        self.last_conversation = 0.0
        self.running = True
        self.job = 0
        self.dirty = True
        self.frame_n = 0
        self._last_frame_bytes: bytes | None = None
        self._dimmed = False
        self._battery_warned = False
        self._hot = False
        self._last_poll = -1e9
        self.battery: int | None = None
        # 상태별 데이터
        self.photo: bytes | None = None
        self.photo_armed = False
        self.rec_stop: threading.Event | None = None
        self.rec_started = 0.0
        self.question = ""
        self.answer_text = ""
        self.answer_done = False
        self.pages: list[list[str]] = [[]]
        self.page = 0
        self.page_flip_at = 0.0
        self.error_msg = ""
        self.cancel: threading.Event | None = None
        self.sdir = state_dir()
        self.brightness = cfg.section("display").get("brightness", 128)
        for ev in ("a_down", "a_up", "b_press", "c_press", "c_long"):
            hal.buttons.on(ev, lambda ev=ev: self.bus.post(ev))

    # ── 공통 ──────────────────────────────────────────
    def goto(self, st: State) -> None:
        log.info("상태 %s → %s", self.state.value, st.value)
        self.state = st
        self.entered = self.clock()
        self.dirty = True

    def elapsed(self) -> float:
        return self.clock() - self.entered

    def _spawn(self, fn: Callable, *args) -> None:
        if self.threaded:
            threading.Thread(target=fn, args=args, daemon=True).start()
        else:
            fn(*args)

    def new_job(self) -> int:
        self.job += 1
        if self.cancel:
            self.cancel.set()
        self.cancel = threading.Event()
        return self.job

    def fail(self, msg: str) -> None:
        self.error_msg = msg
        try:
            self.hal.audio.beep("error")
        except Exception:  # noqa: BLE001
            pass
        self.goto(State.ERROR)

    def to_idle(self) -> None:
        self.new_job()  # 진행 중 작업 무효화
        self.hal.audio.stop_playback()
        if self.rec_stop:
            self.rec_stop.set()
        self.photo = None
        self.goto(State.IDLE)

    # ── 이벤트 처리 ────────────────────────────────────
    def handle(self, ev: Event) -> None:
        name = ev.name
        if name in ("a_down", "a_up", "b_press", "c_press", "c_long"):
            self.last_input = self.clock()
            if self._wake_display():
                if name != "a_up":
                    return  # 꺼진 화면을 깨우는 첫 누름은 소비
        if isinstance(ev.data, dict) and "job" in ev.data and ev.data["job"] != self.job:
            return  # 오래된 작업 결과
        h = getattr(self, f"on_{self.state.value.lower()}", None)
        if name == "c_long" and self.state not in (State.CONFIRM_OFF,):
            self.goto(State.CONFIRM_OFF)
            return
        if h:
            h(name, ev.data)

    def on_idle(self, name, data):
        if self.setup_error and name in ("a_down", "b_press"):
            self.fail(self.setup_error)
            return
        if self.clock() - self.last_conversation > NEW_CONVERSATION_S and self.assistant:
            self.assistant.reset()
        if name == "a_down":
            self.photo = None
            self.start_listening()
        elif name == "b_press":
            self.start_capture()
        elif name == "c_press":
            self.goto(State.STATUS)

    def on_status(self, name, data):
        if name == "b_press" and self.assistant:
            self.assistant.reset()
            self.goto(State.IDLE)
        elif name in ("c_press", "a_down"):
            self.goto(State.IDLE)

    def on_confirm_off(self, name, data):
        if name == "c_long":
            self.shutdown()
        elif name in ("a_down", "b_press", "c_press"):
            self.goto(State.IDLE)

    # LISTENING ----------------------------------------------------
    def start_listening(self) -> None:
        self.hal.audio.stop_playback()
        job = self.new_job()
        self.rec_stop = threading.Event()
        self.rec_started = self.clock()
        self.photo_armed = True
        self.goto(State.LISTENING)
        try:
            self.hal.audio.beep("start")
        except Exception:  # noqa: BLE001
            pass
        stop = self.rec_stop

        def rec():
            try:
                wav = self.hal.audio.record(stop, max_seconds=MAX_RECORD_S)
                self.bus.post("rec_done", {"job": job, "wav": wav})
            except Exception as e:  # noqa: BLE001
                log.exception("녹음 실패")
                self.bus.post("fail", {"job": job, "msg": f"녹음 실패: {e}"[:40]})

        # 녹음은 a_up 전까지 블로킹이므로 테스트에서도 스레드 사용
        threading.Thread(target=rec, daemon=True, name="record").start()

    def on_listening(self, name, data):
        if not self.photo_armed:  # 촬영 후 A 대기 중
            if name == "a_down":
                photo = self.photo
                self.start_listening()
                self.photo = photo
            elif name == "c_press":
                self.to_idle()
            elif name == "b_press":
                self.start_capture()
            return
        if name == "a_up":
            if self.rec_stop:
                self.rec_stop.set()
            self.question = ""
            self.goto(State.THINKING)
        elif name == "c_press":
            self.to_idle()
        elif name == "rec_done":  # 최대 녹음시간 도달
            self._after_record(data)
        elif name == "fail":
            self.fail(data["msg"])

    # CAPTURE ------------------------------------------------------
    def start_capture(self) -> None:
        self.hal.audio.stop_playback()
        job = self.new_job()
        self.photo = None
        self.goto(State.CAPTURE)
        try:
            self.hal.audio.beep("shutter")  # 촬영 알림음 (명세 §10)
        except Exception:  # noqa: BLE001
            pass

        def shoot():
            try:
                jpeg = self.hal.camera.capture_jpeg(max_side=1024, quality=80)
                self.bus.post("photo", {"job": job, "jpeg": jpeg})
            except Exception as e:  # noqa: BLE001
                log.exception("촬영 실패")
                self.bus.post("fail", {"job": job, "msg": "카메라 오류"})

        self._spawn(shoot)

    def on_capture(self, name, data):
        if name == "photo":
            self.photo = data["jpeg"]
            self._save_photo(self.photo)
            self.entered = self.clock()  # 미리보기 0.5초 시작
            self.dirty = True
        elif name == "fail":
            self.fail(data["msg"])
        elif name == "c_press":
            self.to_idle()
        elif name == "a_down" and self.photo:
            photo = self.photo
            self.start_listening()
            self.photo = photo

    # THINKING / ANSWER --------------------------------------------
    def on_thinking(self, name, data):
        if name == "rec_done":
            self._after_record(data)
        elif name == "stt_done":
            self.question = data["text"]
            self.dirty = True
        elif name == "llm_text":
            self._append_answer(data["text"])
            self.goto(State.ANSWER)
        elif name == "llm_done":
            self._finish_answer(data["text"])
            self.goto(State.ANSWER)
        elif name == "fail":
            self.fail(data["msg"])
        elif name == "c_press":
            self.to_idle()
        elif name == "a_down":
            self.photo = None
            self.start_listening()

    def on_answer(self, name, data):
        if name == "llm_text":
            self._append_answer(data["text"])
        elif name == "llm_done":
            self._finish_answer(data["text"])
        elif name == "fail":
            self.fail(data["msg"])
        elif name == "a_down":  # 후속 질문
            self.photo = None
            self.start_listening()
        elif name == "b_press":  # 사진 후속 질문
            self.start_capture()
        elif name == "c_press":
            if self.page < len(self.pages) - 1:
                self.page += 1
                self.page_flip_at = self.clock() + ANSWER_PAGE_S * 2
                self.dirty = True
            else:
                self.to_idle()

    def on_error(self, name, data):
        if name in ("a_down", "b_press", "c_press"):
            self.goto(State.IDLE)
            if name == "a_down" and not self.setup_error:
                self.start_listening()

    # ── 파이프라인 ──────────────────────────────────────
    def _after_record(self, data) -> None:
        wav = data["wav"]
        from .hal.audio import wav_info
        try:
            _, _, secs = wav_info(wav)
        except Exception:  # noqa: BLE001
            secs = 0.0
        photo = self.photo
        if self.state == State.LISTENING:
            self.goto(State.THINKING)
        if secs < MIN_RECORD_S and not photo:
            self.to_idle()  # 실수로 짧게 누름
            return
        job = self.job
        cancel = self.cancel
        self._spawn(self._pipeline, job, cancel, wav if secs >= MIN_RECORD_S else None, photo)

    def _pipeline(self, job, cancel, wav, photo) -> None:
        post = lambda n, **kw: self.bus.post(n, {"job": job, **kw})  # noqa: E731
        try:
            text = ""
            if wav is not None:
                text = self.stt.transcribe(wav, language=self.cfg.section("ai").get("language", "ko"))
            text = text.strip()
            if not text:
                if photo:
                    text = DEFAULT_VISION_QUESTION
                else:
                    post("fail", msg="말소리를 못 들었어요")
                    return
            post("stt_done", text=text)
            if cancel.is_set():
                return
            answer = self.assistant.ask(text, image_jpeg=photo,
                                        on_text=lambda t: post("llm_text", text=t), cancel=cancel)
            if cancel.is_set():
                return
            post("llm_done", text=answer)
            self._log_turn(text, answer, bool(photo))
        except Exception as e:  # noqa: BLE001
            msg = str(e) if e.__class__.__name__ in ("STTError", "AssistantError", "TTSError") else "처리 실패"
            if msg == "처리 실패":
                log.exception("파이프라인 오류")
            post("fail", msg=msg)

    def _append_answer(self, chunk: str) -> None:
        if self.state != State.ANSWER:
            self.answer_text = ""
            self.answer_done = False
            self.page = 0
            self.page_flip_at = self.clock() + ANSWER_PAGE_S
        self.answer_text += chunk
        self.pages = screens.answer_pages(clean_for_hud(self.answer_text))
        self.dirty = True

    def _finish_answer(self, text: str) -> None:
        if self.state != State.ANSWER:
            self.page = 0
            self.page_flip_at = self.clock() + ANSWER_PAGE_S
        self.answer_text = text
        self.answer_done = True
        self.last_conversation = self.clock()
        clean = clean_for_hud(text)
        self.pages = screens.answer_pages(clean)
        self.dirty = True
        self.photo = None  # 사진은 질문 후 폐기 (명세 §10)
        self._speak(clean)

    def _speak(self, text: str) -> None:
        if not self.tts:
            return
        job = self.job

        def run():
            try:
                wav = self.tts.synthesize(text)
                if job == self.job:
                    self.hal.audio.play_wav(wav)
            except Exception as e:  # noqa: BLE001  음성은 실패해도 화면 답은 유지
                log.warning("TTS 실패: %s", e)

        self._spawn(run)

    def _save_photo(self, jpeg: bytes) -> None:
        if not self.cfg.section("privacy").get("keep_photos", False):
            return
        d = self.sdir / "photos"
        d.mkdir(exist_ok=True)
        (d / datetime.now().strftime("%Y%m%d-%H%M%S.jpg")).write_bytes(jpeg)

    def _log_turn(self, q: str, a: str, photo: bool) -> None:
        try:
            with open(self.sdir / "conversation.jsonl", "a", encoding="utf-8") as f:
                f.write(json.dumps({"t": datetime.now().isoformat(timespec="seconds"),
                                    "q": q, "a": a, "photo": photo}, ensure_ascii=False) + "\n")
        except OSError:
            pass

    # ── 주기 작업 (타임아웃·절전·배터리) ─────────────────
    def tick(self) -> None:
        now = self.clock()
        st, el = self.state, self.elapsed()
        if st == State.CAPTURE and self.photo and el >= CAPTURE_PREVIEW_S:
            self.photo_armed = False
            self.goto(State.LISTENING)
        elif st == State.LISTENING and not self.photo_armed and el >= PHOTO_QUESTION_WAIT_S:
            # A 안 누름 → 기본 질문으로 바로 전송
            self.goto(State.THINKING)
            job, cancel, photo = self.new_job(), self.cancel, self.photo
            self._spawn(self._pipeline, job, cancel, None, photo)
        elif st == State.ANSWER:
            if self.answer_done and now - self.last_input > ANSWER_IDLE_S and now - self.entered > ANSWER_IDLE_S:
                self.to_idle()
            elif now >= self.page_flip_at and self.page < len(self.pages) - 1:
                self.page += 1
                self.page_flip_at = now + ANSWER_PAGE_S
                self.dirty = True
        elif st == State.ERROR and el >= ERROR_S:
            self.goto(State.IDLE)
        elif st == State.CONFIRM_OFF and el >= CONFIRM_S:
            self.goto(State.IDLE)
        elif st == State.STATUS and el >= STATUS_S:
            self.goto(State.IDLE)
        elif st == State.THINKING and el >= 90:
            self.new_job()
            self.fail("응답 시간 초과")

        # 화면 절전 (IDLE에서만)
        idle_for = now - max(self.last_input, self.entered)
        if self.state == State.IDLE:
            if idle_for >= OFF_AFTER_S and self.hal.display.is_on:
                self.hal.display.off()
            elif idle_for >= DIM_AFTER_S and not self._dimmed:
                self._dimmed = True
                self.hal.display.set_brightness(int(self.brightness * 0.3))
            auto_off = self.cfg.section("power").get("auto_off_minutes", 30)
            if auto_off and idle_for >= auto_off * 60:
                log.warning("자동 전원 끄기 (%d분 무사용)", auto_off)
                self.shutdown()

        # 배터리/온도는 10초마다
        if now - self._last_poll >= 10:
            self._last_poll = now
            self.battery = self.hal.power.battery_percent()
            if self.battery is not None:
                if self.battery <= BATTERY_OFF:
                    log.warning("배터리 %d%% → 종료", self.battery)
                    self.shutdown()
                elif self.battery <= BATTERY_WARN and not self._battery_warned:
                    self._battery_warned = True
                    self.hal.audio.beep("error")
            temp = self.hal.power.cpu_temp_c()
            hot = temp is not None and temp >= CPU_HOT_C
            if hot != self._hot:
                self._hot = hot
                self.dirty = True
                if hot:
                    log.warning("CPU %.1f°C — 고온", temp)

    def _wake_display(self) -> bool:
        """꺼졌거나 어두워진 화면을 복귀. 꺼져 있었으면 True."""
        was_off = not self.hal.display.is_on
        if was_off:
            self.hal.display.on()
        if self._dimmed or was_off:
            self._dimmed = False
            self.hal.display.set_brightness(self.brightness)
            self.dirty = True
        return was_off

    def shutdown(self) -> None:
        self.hal.display.show(screens.message("전원을 끕니다", title="AiGlass"))
        self.running = False
        self.hal.power.shutdown()

    # ── 그리기 ────────────────────────────────────────
    def render(self):
        st = self.state
        if st == State.IDLE:
            notice = "설정 필요" if self.setup_error else ""
            if self.battery is not None and self.battery <= BATTERY_WARN:
                notice = "배터리 부족"
            return screens.idle(datetime.now(), self.battery, wifi_up(), notice, self._hot)
        if st == State.LISTENING:
            if self.photo_armed:
                return screens.listening(self.hal.audio.level, self.clock() - self.rec_started,
                                         with_photo=self.photo is not None)
            return screens.listening(with_photo=True, armed=False,
                                     countdown=PHOTO_QUESTION_WAIT_S - self.elapsed())
        if st == State.CAPTURE:
            return screens.capture(self.photo)
        if st == State.THINKING:
            return screens.thinking(self.frame_n, "듣는 중" if not self.question else "생각 중", self.question)
        if st == State.ANSWER:
            return screens.answer(self.pages, self.page, streaming=not self.answer_done)
        if st == State.ERROR:
            return screens.error(self.error_msg)
        if st == State.CONFIRM_OFF:
            return screens.confirm_shutdown()
        if st == State.STATUS:
            return screens.status(status_lines(self))
        return screens.message(st.value)

    def draw(self, force: bool = False) -> None:
        animated = self.state in (State.LISTENING, State.THINKING) or (
            self.state == State.IDLE and self.frame_n % 50 == 0)
        if not (self.dirty or animated or force) or not self.hal.display.is_on:
            return
        img = self.render()
        b = img.tobytes()
        if b != self._last_frame_bytes or force:
            self.hal.display.show(img)
            self._last_frame_bytes = b
        self.dirty = False

    def step(self, timeout: float = FRAME_S) -> None:
        ev = self.bus.get(timeout=timeout)
        while ev is not None:
            self.handle(ev)
            ev = self.bus.get(timeout=0)
        self.tick()
        self.frame_n += 1
        self.draw()

    def run(self, until: Callable[[], bool] | None = None) -> None:
        self.draw(force=True)
        while self.running and not (until and until()):
            self.step()


def wifi_up() -> bool:
    if os.environ.get("AIGLASS_MOCK"):
        return True
    try:
        return Path("/sys/class/net/wlan0/operstate").read_text().strip() == "up"
    except OSError:
        return False


def _ip() -> str:
    import socket
    try:
        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        s.connect(("10.255.255.255", 1))
        ip = s.getsockname()[0]
        s.close()
        return ip
    except OSError:
        return "-"


def status_lines(app: App) -> list[str]:
    b = app.battery
    t = app.hal.power.cpu_temp_c()
    return [f"IP {_ip()}",
            f"배터리 {'-' if b is None else str(b) + '%'}  {'' if t is None else f'{t:.0f}°C'}",
            f"v{__version__} B:대화초기화"]


# ── 진입점 ────────────────────────────────────────────
def build(cfg, hal, mock: bool):
    from .ai import llm, stt as stt_mod, tts as tts_mod
    setup_error = ""
    assistant = stt = tts = None
    if cfg.needs_setup and not mock:
        setup_error = "설정 필요: aiglass.toml"
    if mock and cfg.needs_setup:
        from .ai.mock import MockAssistant
        assistant = MockAssistant()
        log.warning("API 키 없음 → Mock Claude 사용")
    elif not setup_error:
        assistant = llm.from_config(cfg)
    try:
        if mock and not cfg.section("stt").get("api_key") and cfg.section("stt").get("provider") != "vosk":
            stt = stt_mod.MockSTT(os.environ.get("AIGLASS_MOCK_QUESTION", "안녕, 지금 뭐 하고 있어?"))
            log.warning("STT 키 없음 → Mock STT 사용")
        else:
            stt = stt_mod.create(cfg)
    except Exception as e:  # noqa: BLE001
        setup_error = setup_error or f"STT 설정: {e}"
    try:
        tts = tts_mod.create(cfg)
    except Exception as e:  # noqa: BLE001
        log.warning("TTS 사용 불가(%s) → 무음", e)
        tts = tts_mod.SilentTTS()
    return App(cfg, hal, assistant, stt, tts, setup_error=setup_error)


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(prog="aiglass", description="AiGlass HUD 앱")
    ap.add_argument("--config", help="aiglass.toml 경로")
    ap.add_argument("--mock", action="store_true", help="Mock HAL (AIGLASS_MOCK=1 과 같음)")
    ap.add_argument("--tk", action="store_true", help="Mock 디스플레이를 Tk 창으로")
    ap.add_argument("-v", "--verbose", action="store_true")
    args = ap.parse_args(argv)
    if args.mock:
        os.environ["AIGLASS_MOCK"] = "1"
    if args.tk:
        os.environ["AIGLASS_MOCK_TK"] = "1"
    logging.basicConfig(level=logging.DEBUG if args.verbose else logging.INFO,
                        format="%(asctime)s %(levelname)s %(name)s: %(message)s")
    for noisy in ("httpx", "httpcore", "anthropic"):
        logging.getLogger(noisy).setLevel(logging.WARNING)

    from .hal import create_hal, is_mock
    cfg = config_mod.load(args.config)
    for e in cfg.errors:
        log.warning(e)
    mock = is_mock()
    hal = create_hal(cfg, mock=mock)
    app = build(cfg, hal, mock)
    if mock:
        hal.buttons.on_quit = lambda: setattr(app, "running", False)
        if getattr(hal.display, "_tk", None):
            hal.buttons.bind_tk(hal.display._tk.root)
        else:
            hal.buttons.start_stdin()
            print("Mock 모드: a+Enter=말하기 시작/끝, b=촬영, c=메뉴/다음, C=길게(종료), q=끝내기\n"
                  f"화면: {Path(hal.display.out_dir).resolve() / 'display.png'}")
    try:
        app.run()
    except KeyboardInterrupt:
        pass
    finally:
        hal.close()
    return 0
