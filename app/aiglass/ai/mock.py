"""API 키 없이 Mock 모드를 돌리기 위한 가짜 Claude (스트리밍 흉내)."""
from __future__ import annotations

import time


class MockAssistant:
    def __init__(self, delay: float = 0.03):
        self.delay = delay
        self.calls: list[tuple[str, bool]] = []

    def reset(self):
        self.calls.clear()

    def ask(self, text, image_jpeg=None, on_text=None, cancel=None):
        self.calls.append((text, image_jpeg is not None))
        if image_jpeg:
            ans = "파란 배경에 빨간 사각형과 노란 원이 보여요. 테스트용 카메라 화면 같아요."
        else:
            ans = f"'{text}'라고 들었어요. 지금은 Mock 모드라서 진짜 Claude 대신 제가 답하고 있어요. 설정 파일에 API 키를 넣으면 실제로 답해요."
        out = []
        for i in range(0, len(ans), 4):
            if cancel is not None and cancel.is_set():
                break
            piece = ans[i:i + 4]
            out.append(piece)
            if on_text:
                on_text(piece)
            time.sleep(self.delay)
        return "".join(out)
