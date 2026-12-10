import json

import httpx2 as httpx
import pytest

from aiglass import config
from aiglass.ai import stt, tts
from aiglass.hal.audio import tone


class Resp:
    def __init__(self, code=200, js=None, content=b""):
        self.status_code, self._js, self.content, self.text = code, js or {}, content, json.dumps(js or {})

    def json(self):
        return self._js


def test_openai_stt(monkeypatch):
    seen = {}

    def post(url, **kw):
        seen.update(url=url, **kw)
        return Resp(js={"text": " 안녕 "})
    monkeypatch.setattr(httpx, "post", post)
    s = stt.OpenAISTT(api_key="k")
    assert s.transcribe(tone([(440, 0.1)])) == "안녕"
    assert seen["data"]["language"] == "ko" and seen["files"]["file"][2] == "audio/wav"


def test_openai_stt_error(monkeypatch):
    monkeypatch.setattr(httpx, "post", lambda url, **kw: Resp(code=401))
    with pytest.raises(stt.STTError, match="401"):
        stt.OpenAISTT(api_key="k").transcribe(b"")


def test_google_stt(monkeypatch):
    monkeypatch.setattr(httpx, "post", lambda url, **kw: Resp(js={"results": [{"alternatives": [{"transcript": "네"}]}]}))
    assert stt.GoogleSTT(api_key="k").transcribe(tone([(440, 0.1)])) == "네"


def test_stt_registry_and_missing_key(tmp_path):
    cfg = config.load(tmp_path / "none.toml")
    with pytest.raises(stt.STTError):
        stt.create(cfg)  # 기본 openai, 키 없음
    cfg.data["stt"]["provider"] = "nope"
    with pytest.raises(stt.STTError):
        stt.create(cfg)


def test_custom_provider_registration(tmp_path):
    @stt.register("dummy")
    class Dummy(stt.STT):
        def __init__(self, **_):
            pass

        def transcribe(self, wav, language="ko"):
            return "ok"
    cfg = config.load(tmp_path / "none.toml")
    cfg.data["stt"]["provider"] = "dummy"
    assert stt.create(cfg).transcribe(b"") == "ok"


def test_tts_openai(monkeypatch):
    monkeypatch.setattr(httpx, "post", lambda url, **kw: Resp(content=b"RIFFxxxx"))
    assert tts.OpenAITTS(api_key="k").synthesize("hi") == b"RIFFxxxx"


def test_tts_espeak_missing(monkeypatch):
    monkeypatch.setattr(tts.shutil, "which", lambda n: None)
    with pytest.raises(tts.TTSError):
        tts.EspeakTTS()


def test_tts_espeak_cmd(monkeypatch):
    monkeypatch.setattr(tts.shutil, "which", lambda n: "/usr/bin/espeak-ng")
    called = {}

    class R:
        returncode, stdout = 0, b"RIFF..."

    def run(cmd, **kw):
        called["cmd"] = cmd
        return R()
    monkeypatch.setattr(tts.subprocess, "run", run)
    assert tts.EspeakTTS().synthesize("안녕") == b"RIFF..."
    assert called["cmd"][:3] == ["/usr/bin/espeak-ng", "-v", "ko"]
