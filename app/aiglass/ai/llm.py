"""Claude 비서 — 공식 anthropic SDK, 스트리밍, 카메라 JPEG 비전 입력 (명세 §8 Assistant).

- 모델 기본 claude-opus-5-5, effort 기본 "low" (안경은 응답속도 우선)
- Opus 5.5는 thinking을 끌 수 없음 → effort로만 조절, adaptive 사용
- 거절(refusal) 대비 서버측 fallbacks="default" 사용 (beta server-side-fallback-2026-07-01)
- 대화 기록은 텍스트만 유지(thinking 블록은 재전송하지 않음) → 앞쪽 턴을 잘라도 안전.
  사진은 질문한 그 턴에만 보내고 기록에는 "[사진]" 표시로 대체 (업로드 용량 절약)
"""
from __future__ import annotations

import base64
import logging
import threading
from typing import Callable

from .prompts import DEFAULT_SYSTEM_PROMPT, LANG_HINT

log = logging.getLogger(__name__)

FALLBACK_BETA = "server-side-fallback-2026-07-01"


class AssistantError(Exception):
    """HUD에 한 줄로 보여 줄 사용자용 메시지를 담는다."""


class Assistant:
    def __init__(self, api_key: str, model: str = "claude-opus-5-5", effort: str = "low",
                 language: str = "ko", system_prompt: str = "", history_turns: int = 6,
                 max_tokens: int = 2048, client=None, use_fallbacks: bool = True):
        self.model = model
        self.effort = effort
        self.history_turns = history_turns
        self.max_tokens = max_tokens
        self.use_fallbacks = use_fallbacks
        sp = system_prompt.strip() or DEFAULT_SYSTEM_PROMPT
        hint = LANG_HINT.get(language, f"Answer in language '{language}'.")
        self.system = sp + ("\n" + hint if hint else "")
        self._history: list[dict] = []
        self._lock = threading.Lock()
        if client is None:
            import anthropic
            client = anthropic.Anthropic(api_key=api_key or None, timeout=60.0, max_retries=2)
        self._client = client

    @property
    def history(self) -> list[dict]:
        return list(self._history)

    def reset(self) -> None:
        with self._lock:
            self._history.clear()

    def _user_content(self, text: str, image_jpeg: bytes | None) -> list[dict]:
        content: list[dict] = []
        if image_jpeg:
            content.append({"type": "image", "source": {
                "type": "base64", "media_type": "image/jpeg",
                "data": base64.standard_b64encode(image_jpeg).decode("ascii")}})
        content.append({"type": "text", "text": text})
        return content

    def ask(self, text: str, image_jpeg: bytes | None = None,
            on_text: Callable[[str], None] | None = None,
            cancel: threading.Event | None = None) -> str:
        import anthropic

        with self._lock:
            messages = self._history + [{"role": "user", "content": self._user_content(text, image_jpeg)}]
            kwargs = dict(
                model=self.model,
                max_tokens=self.max_tokens,
                system=self.system,
                thinking={"type": "adaptive"},
                output_config={"effort": self.effort},
                messages=messages,
            )
            if self.use_fallbacks:
                kwargs.update(betas=[FALLBACK_BETA], fallbacks="default")
            parts: list[str] = []
            try:
                with self._client.beta.messages.stream(**kwargs) as stream:
                    for chunk in stream.text_stream:
                        if cancel is not None and cancel.is_set():
                            break
                        parts.append(chunk)
                        if on_text:
                            on_text(chunk)
                    final = None if (cancel is not None and cancel.is_set()) else stream.get_final_message()
            except anthropic.AuthenticationError as e:
                raise AssistantError("API 키 오류") from e
            except anthropic.PermissionDeniedError as e:
                raise AssistantError("API 권한 없음") from e
            except anthropic.RateLimitError as e:
                raise AssistantError("요청 한도 초과") from e
            except anthropic.BadRequestError as e:
                log.error("Claude 400: %s", e)
                raise AssistantError("요청 오류") from e
            except anthropic.APIStatusError as e:
                log.error("Claude %s: %s", e.status_code, e)
                raise AssistantError(f"서버 오류 {e.status_code}") from e
            except anthropic.APIConnectionError as e:
                raise AssistantError("네트워크 연결 안 됨") from e

            answer = "".join(parts).strip()
            if final is not None and final.stop_reason == "refusal" and not answer:
                answer = "그 질문에는 답할 수 없어요."
            if not answer:
                answer = "(답 없음)"

            # 기록: 텍스트만, 사진은 표시로 대체
            hist_user = ("[사진] " if image_jpeg else "") + text
            self._history += [
                {"role": "user", "content": hist_user},
                {"role": "assistant", "content": answer},
            ]
            keep = self.history_turns * 2
            if keep == 0:
                self._history.clear()
            elif len(self._history) > keep:
                self._history = self._history[-keep:]
            return answer


def from_config(cfg) -> Assistant:
    ai = cfg.section("ai")
    return Assistant(api_key=cfg.api_key, model=ai.get("model") or "claude-opus-5-5",
                     effort=ai.get("effort", "low"), language=ai.get("language", "ko"),
                     system_prompt=ai.get("system_prompt", ""),
                     history_turns=ai.get("history_turns", 6))
