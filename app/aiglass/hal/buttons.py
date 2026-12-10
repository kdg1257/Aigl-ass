"""버튼 HAL — A=BCM5(말하기 PTT), B=BCM6(촬영), C=BCM13(메뉴/뒤로, 길게=종료). 버튼→GND, 내부 풀업.

이벤트: "a_down","a_up","b_press","c_press","c_long"
"""
from __future__ import annotations

import logging
import sys
import threading
from collections import defaultdict
from typing import Callable

log = logging.getLogger(__name__)

PIN_A, PIN_B, PIN_C = 5, 6, 13
EVENTS = ("a_down", "a_up", "b_press", "c_press", "c_long")
LONG_PRESS_S = 1.5


class Buttons:
    def __init__(self):
        self._cbs: dict[str, list[Callable[[], None]]] = defaultdict(list)

    def on(self, event: str, callback: Callable[[], None]) -> None:
        if event not in EVENTS:
            raise ValueError(f"알 수 없는 버튼 이벤트: {event}")
        self._cbs[event].append(callback)

    def _emit(self, event: str) -> None:
        for cb in list(self._cbs.get(event, [])):
            try:
                cb()
            except Exception:  # noqa: BLE001
                log.exception("버튼 콜백 오류 (%s)", event)

    def close(self) -> None:
        pass


class GpioButtons(Buttons):
    def __init__(self):
        super().__init__()
        from gpiozero import Button  # lgpio 백엔드
        self._a = Button(PIN_A, pull_up=True, bounce_time=0.03)
        self._b = Button(PIN_B, pull_up=True, bounce_time=0.05)
        self._c = Button(PIN_C, pull_up=True, bounce_time=0.05, hold_time=LONG_PRESS_S)
        self._c_held = False
        self._a.when_pressed = lambda: self._emit("a_down")
        self._a.when_released = lambda: self._emit("a_up")
        self._b.when_pressed = lambda: self._emit("b_press")
        self._c.when_pressed = self._c_down
        self._c.when_held = self._c_hold
        self._c.when_released = self._c_up

    def _c_down(self):
        self._c_held = False

    def _c_hold(self):
        self._c_held = True
        self._emit("c_long")

    def _c_up(self):
        if not self._c_held:
            self._emit("c_press")

    def close(self):
        for b in (self._a, self._b, self._c):
            b.close()


class MockButtons(Buttons):
    """테스트는 press()로, 사람은 터미널에 a/b/c/C/q + Enter.
    a 는 토글: 첫 a = 누름(a_down), 다음 a = 뗌(a_up). Tk 창이 있으면 a 키 누름/뗌 그대로."""

    KEYMAP = {"b": "b_press", "c": "c_press", "C": "c_long"}

    def __init__(self):
        super().__init__()
        self._a_held = False
        self.on_quit: Callable[[], None] | None = None
        self._thread: threading.Thread | None = None

    def press(self, event: str) -> None:
        self._emit(event)

    def handle_key(self, key: str) -> None:
        if key == "a":
            self._a_held = not self._a_held
            self._emit("a_down" if self._a_held else "a_up")
        elif key in self.KEYMAP:
            self._emit(self.KEYMAP[key])
        elif key == "q" and self.on_quit:
            self.on_quit()

    def start_stdin(self) -> None:
        if not sys.stdin or not sys.stdin.isatty():
            return

        def loop():
            for line in sys.stdin:
                for key in line.strip():
                    self.handle_key(key)

        self._thread = threading.Thread(target=loop, daemon=True, name="mock-stdin")
        self._thread.start()

    def bind_tk(self, root) -> None:
        def down(e):
            if e.char == "a" and not self._a_held:
                self._a_held = True
                self._emit("a_down")
            elif e.char in self.KEYMAP:
                self._emit(self.KEYMAP[e.char])
            elif e.char == "q" and self.on_quit:
                self.on_quit()

        def up(e):
            if e.char == "a" and self._a_held:
                self._a_held = False
                self._emit("a_up")

        root.bind("<KeyPress>", down)
        root.bind("<KeyRelease>", up)
