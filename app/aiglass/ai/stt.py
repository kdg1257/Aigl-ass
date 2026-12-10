"""음성 인식(STT) — provider 교체 가능. 기본 openai(클라우드, 명세 v0.3 §1.1).

새 provider 추가: STT 를 상속하고 @register("이름") 데코레이터를 붙이면 [stt] provider="이름" 으로 선택됨.
"""
from __future__ import annotations

import base64
import json
import logging
import wave
import io
from typing import Callable

log = logging.getLogger(__name__)

_REGISTRY: dict[str, Callable[..., "STT"]] = {}


class STTError(Exception):
    pass


def register(name: str):
    def deco(cls):
        _REGISTRY[name] = cls
        return cls
    return deco


class STT:
    def transcribe(self, wav: bytes, language: str = "ko") -> str:
        raise NotImplementedError


@register("openai")
class OpenAISTT(STT):
    URL = "https://api.openai.com/v1/audio/transcriptions"

    def __init__(self, api_key: str, model: str = "", **_):
        if not api_key:
            raise STTError("STT 키 없음")
        self.api_key = api_key
        self.model = model or "gpt-4o-mini-transcribe"

    def transcribe(self, wav, language="ko"):
        import httpx2 as httpx
        try:
            r = httpx.post(self.URL, headers={"Authorization": f"Bearer {self.api_key}"},
                           data={"model": self.model, "language": language, "response_format": "json"},
                           files={"file": ("speech.wav", wav, "audio/wav")}, timeout=30)
        except httpx.HTTPError as e:
            raise STTError("네트워크 연결 안 됨") from e
        if r.status_code != 200:
            log.error("OpenAI STT %s: %s", r.status_code, r.text[:300])
            raise STTError(f"음성인식 오류 {r.status_code}")
        return r.json().get("text", "").strip()


@register("google")
class GoogleSTT(STT):
    URL = "https://speech.googleapis.com/v1/speech:recognize"

    def __init__(self, api_key: str, model: str = "", **_):
        if not api_key:
            raise STTError("STT 키 없음")
        self.api_key = api_key
        self.model = model or "latest_short"

    def transcribe(self, wav, language="ko"):
        import httpx2 as httpx
        with wave.open(io.BytesIO(wav)) as w:
            rate = w.getframerate()
        body = {"config": {"encoding": "LINEAR16", "sampleRateHertz": rate,
                           "languageCode": {"ko": "ko-KR", "en": "en-US", "ja": "ja-JP"}.get(language, language),
                           "model": self.model},
                "audio": {"content": base64.b64encode(wav).decode("ascii")}}
        try:
            r = httpx.post(self.URL, params={"key": self.api_key}, json=body, timeout=30)
        except httpx.HTTPError as e:
            raise STTError("네트워크 연결 안 됨") from e
        if r.status_code != 200:
            log.error("Google STT %s: %s", r.status_code, r.text[:300])
            raise STTError(f"음성인식 오류 {r.status_code}")
        res = r.json().get("results", [])
        return " ".join(x["alternatives"][0]["transcript"] for x in res if x.get("alternatives")).strip()


@register("vosk")
class VoskSTT(STT):
    """오프라인. pip install vosk + 한국어 모델(vosk-model-small-ko) 압축 해제 경로를 [stt] vosk_model 에."""

    def __init__(self, vosk_model: str = "/opt/aiglass/vosk-model", **_):
        try:
            import vosk
        except ImportError as e:
            raise STTError("vosk 미설치") from e
        vosk.SetLogLevel(-1)
        self._vosk = vosk
        self._model = vosk.Model(vosk_model)

    def transcribe(self, wav, language="ko"):
        with wave.open(io.BytesIO(wav)) as w:
            rec = self._vosk.KaldiRecognizer(self._model, w.getframerate())
            while True:
                data = w.readframes(4000)
                if not data:
                    break
                rec.AcceptWaveform(data)
        return json.loads(rec.FinalResult()).get("text", "").strip()


class MockSTT(STT):
    def __init__(self, text: str = "안녕, 지금 몇 시야?"):
        self.text = text
        self.calls = 0

    def transcribe(self, wav, language="ko"):
        self.calls += 1
        return self.text


def create(cfg) -> STT:
    s = cfg.section("stt")
    name = s.get("provider", "openai")
    if name == "mock":
        return MockSTT()
    if name not in _REGISTRY:
        raise STTError(f"STT provider 없음: {name}")
    return _REGISTRY[name](api_key=s.get("api_key", ""), model=s.get("model", ""),
                           vosk_model=s.get("vosk_model", ""))
