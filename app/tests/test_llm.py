import threading
from types import SimpleNamespace

import anthropic
import httpx2 as httpx
import pytest

from aiglass.ai.llm import Assistant, AssistantError


class FakeStream:
    def __init__(self, chunks, stop_reason="end_turn"):
        self.text_stream = iter(chunks)
        self._stop = stop_reason

    def __enter__(self):
        return self

    def __exit__(self, *a):
        return False

    def get_final_message(self):
        return SimpleNamespace(stop_reason=self._stop)


class FakeClient:
    def __init__(self, chunks=("안녕", "하세요"), exc=None, stop_reason="end_turn"):
        self.calls = []
        self.chunks, self.exc, self.stop_reason = chunks, exc, stop_reason
        self.beta = SimpleNamespace(messages=SimpleNamespace(stream=self._stream))

    def _stream(self, **kw):
        self.calls.append(kw)
        if self.exc:
            raise self.exc
        return FakeStream(self.chunks, self.stop_reason)


def test_request_shape_and_stream():
    c = FakeClient()
    a = Assistant("k", client=c)
    got = []
    out = a.ask("이게 뭐야?", image_jpeg=b"\xff\xd8jpeg", on_text=got.append)
    assert out == "안녕하세요" and got == ["안녕", "하세요"]
    kw = c.calls[0]
    assert kw["model"] == "claude-opus-5-5"
    assert kw["output_config"] == {"effort": "low"}
    assert kw["thinking"] == {"type": "adaptive"}
    assert kw["fallbacks"] == "default" and kw["betas"] == ["server-side-fallback-2026-07-01"]
    assert "temperature" not in kw
    content = kw["messages"][-1]["content"]
    assert content[0]["type"] == "image" and content[0]["source"]["media_type"] == "image/jpeg"
    assert content[1] == {"type": "text", "text": "이게 뭐야?"}
    assert "HUD" in kw["system"]


def test_history_text_only_and_trim():
    c = FakeClient(chunks=("답",))
    a = Assistant("k", client=c, history_turns=2)
    for i in range(4):
        a.ask(f"질문{i}", image_jpeg=b"x" if i == 3 else None)
    h = a.history
    assert len(h) == 4
    assert h[0] == {"role": "user", "content": "질문2"}
    assert h[2]["content"] == "[사진] 질문3"
    assert all(isinstance(m["content"], str) for m in h)  # 사진·thinking 재전송 없음
    # 다음 요청은 기록 + 새 질문
    a.ask("다음")
    assert len(c.calls[-1]["messages"]) == 5
    a.reset()
    assert a.history == []


def test_refusal_message():
    a = Assistant("k", client=FakeClient(chunks=(), stop_reason="refusal"))
    assert "답할 수 없" in a.ask("x")


def test_cancel_stops_stream():
    cancel = threading.Event()
    cancel.set()
    a = Assistant("k", client=FakeClient(chunks=("a", "b")))
    assert a.ask("x", cancel=cancel) == "(답 없음)"


def _status_err(cls, code):
    req = httpx.Request("POST", "https://api.anthropic.com/v1/messages")
    return cls("err", response=httpx.Response(code, request=req), body=None)


@pytest.mark.parametrize("exc,msg", [
    (lambda: _status_err(anthropic.AuthenticationError, 401), "API 키 오류"),
    (lambda: _status_err(anthropic.RateLimitError, 429), "요청 한도 초과"),
    (lambda: _status_err(anthropic.InternalServerError, 500), "서버 오류 500"),
    (lambda: anthropic.APIConnectionError(request=httpx.Request("POST", "https://x")), "네트워크 연결 안 됨"),
])
def test_errors(exc, msg):
    a = Assistant("k", client=FakeClient(exc=exc()))
    with pytest.raises(AssistantError, match=msg):
        a.ask("x")
    assert a.history == []


def test_real_sdk_client_constructs():
    a = Assistant("sk-ant-test")  # 실제 SDK 객체 생성만 (네트워크 없음)
    assert hasattr(a._client.beta.messages, "stream")
