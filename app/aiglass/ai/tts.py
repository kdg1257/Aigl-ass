"""음성 합성(TTS) — provider 교체 가능. 기본 espeak(espeak-ng, 오프라인, 명세 v0.3 §1.1)."""
from __future__ import annotations

import base64
import logging
import shutil
import subprocess
from typing import Callable

from ..hal.audio import tone

log = logging.getLogger(__name__)

_REGISTRY: dict[str, Callable[..., "TTS"]] = {}


class TTSError(Exception):
    pass


def register(name: str):
    def deco(cls):
        _REGISTRY[name] = cls
        return cls
    return deco


class TTS:
    def synthesize(self, text: str) -> bytes:  # WAV
        raise NotImplementedError


@register("espeak")
class EspeakTTS(TTS):
    def __init__(self, voice: str = "", language: str = "ko", **_):
        self.bin = shutil.which("espeak-ng") or shutil.which("espeak")
        if not self.bin:
            raise TTSError("espeak-ng 미설치")
        self.voice = voice or language or "ko"

    def synthesize(self, text):
        r = subprocess.run([self.bin, "-v", self.voice, "-s", "165", "--stdout", text],
                           capture_output=True, timeout=60)
        if r.returncode != 0 or not r.stdout:
            raise TTSError("음성합성 실패")
        return r.stdout


@register("openai")
class OpenAITTS(TTS):
    URL = "https://api.openai.com/v1/audio/speech"

    def __init__(self, api_key: str = "", voice: str = "", model: str = "", **_):
        if not api_key:
            raise TTSError("TTS 키 없음")
        self.api_key, self.voice, self.model = api_key, voice or "alloy", model or "gpt-4o-mini-tts"

    def synthesize(self, text):
        import httpx2 as httpx
        try:
            r = httpx.post(self.URL, headers={"Authorization": f"Bearer {self.api_key}"},
                           json={"model": self.model, "voice": self.voice, "input": text,
                                 "response_format": "wav"}, timeout=60)
        except httpx.HTTPError as e:
            raise TTSError("네트워크 연결 안 됨") from e
        if r.status_code != 200:
            log.error("OpenAI TTS %s: %s", r.status_code, r.text[:300])
            raise TTSError(f"음성합성 오류 {r.status_code}")
        return r.content


@register("google")
class GoogleTTS(TTS):
    URL = "https://texttospeech.googleapis.com/v1/text:synthesize"

    def __init__(self, api_key: str = "", voice: str = "", language: str = "ko", **_):
        if not api_key:
            raise TTSError("TTS 키 없음")
        self.api_key = api_key
        self.lang = {"ko": "ko-KR", "en": "en-US", "ja": "ja-JP"}.get(language, language)
        self.voice = voice

    def synthesize(self, text):
        import httpx2 as httpx
        v = {"languageCode": self.lang}
        if self.voice:
            v["name"] = self.voice
        try:
            r = httpx.post(self.URL, params={"key": self.api_key}, timeout=60, json={
                "input": {"text": text}, "voice": v,
                "audioConfig": {"audioEncoding": "LINEAR16", "sampleRateHertz": 16000}})
        except httpx.HTTPError as e:
            raise TTSError("네트워크 연결 안 됨") from e
        if r.status_code != 200:
            log.error("Google TTS %s: %s", r.status_code, r.text[:300])
            raise TTSError(f"음성합성 오류 {r.status_code}")
        return base64.b64decode(r.json()["audioContent"])  # LINEAR16 = WAV 헤더 포함


@register("none")
class SilentTTS(TTS):
    def synthesize(self, text):
        return tone([(0, 0.05)])


class MockTTS(TTS):
    def __init__(self):
        self.texts: list[str] = []

    def synthesize(self, text):
        self.texts.append(text)
        return tone([(0, 0.1)])


def create(cfg) -> TTS:
    t = cfg.section("tts")
    name = t.get("provider", "espeak")
    if name == "mock":
        return MockTTS()
    if name not in _REGISTRY:
        raise TTSError(f"TTS provider 없음: {name}")
    return _REGISTRY[name](api_key=t.get("api_key", ""), voice=t.get("voice", ""),
                           model=t.get("model", ""), language=cfg.section("ai").get("language", "ko"))
