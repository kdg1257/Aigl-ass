"""스레드 안전 이벤트 큐. 버튼 콜백·백그라운드 작업은 여기에 넣고, 메인 루프 하나가 처리한다."""
from __future__ import annotations

import queue
import time
from dataclasses import dataclass, field
from typing import Any


@dataclass
class Event:
    name: str
    data: Any = None
    t: float = field(default_factory=time.monotonic)


class EventBus:
    def __init__(self) -> None:
        self._q: "queue.Queue[Event]" = queue.Queue()

    def post(self, name: str, data: Any = None) -> None:
        self._q.put(Event(name, data))

    def get(self, timeout: float | None = None) -> Event | None:
        try:
            return self._q.get(timeout=timeout)
        except queue.Empty:
            return None

    def drain(self) -> list[Event]:
        out = []
        while True:
            try:
                out.append(self._q.get_nowait())
            except queue.Empty:
                return out
