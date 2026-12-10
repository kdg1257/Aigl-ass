"""실시간 자막(+번역): 안경 마이크 → 음성 인식 → 화면 아래쪽에 자막.

    OPENAI_API_KEY=sk-... python captions.py              # 한국어 자막
    OPENAI_API_KEY=sk-... python captions.py --translate 영어   # 안경 내장 Claude 로 번역해서 표시

탭 = 일시정지/계속, 앱 메뉴(뒤 패드 두 번) = 자막 지우기.
키가 없으면 음량 막대만 보여 줍니다(연결·마이크 확인용). 음성 인식은 PC 에서 OpenAI API 로 합니다.
"""
import argparse
import array
import asyncio
import io
import json
import math
import os
import urllib.request
import uuid
import wave

from aiglass import Glasses, ui

RATE = 16000
STT_MODEL = os.environ.get("AIGLASS_STT_MODEL", "gpt-4o-mini-transcribe")


def to_wav(pcm: bytes) -> bytes:
    b = io.BytesIO()
    with wave.open(b, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(pcm)
    return b.getvalue()


def transcribe(pcm: bytes, lang: str, key: str) -> str:
    """OpenAI 음성 인식 (표준 라이브러리만 사용)."""
    boundary = uuid.uuid4().hex
    parts = []
    for name, val in (("model", STT_MODEL), ("language", lang), ("response_format", "json")):
        parts.append(f'--{boundary}\r\nContent-Disposition: form-data; name="{name}"\r\n\r\n{val}\r\n'.encode())
    parts.append(f'--{boundary}\r\nContent-Disposition: form-data; name="file"; filename="a.wav"\r\nContent-Type: audio/wav\r\n\r\n'.encode())
    parts.append(to_wav(pcm) + b"\r\n" + f"--{boundary}--\r\n".encode())
    req = urllib.request.Request("https://api.openai.com/v1/audio/transcriptions", data=b"".join(parts), method="POST",
                                 headers={"Authorization": f"Bearer {key}", "Content-Type": f"multipart/form-data; boundary={boundary}"})
    with urllib.request.urlopen(req, timeout=30) as r:
        return json.loads(r.read()).get("text", "").strip()


def rms(pcm: bytes) -> float:
    a = array.array("h", pcm)
    return math.sqrt(sum(x * x for x in a) / max(1, len(a))) if a else 0.0


async def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--lang", default="ko", help="말하는 언어 (ISO 코드)")
    ap.add_argument("--translate", help="이 언어로 번역해서 표시 (안경 내장 Claude 사용, 권한 ai)")
    ap.add_argument("--threshold", type=float, default=500, help="말소리로 볼 음량(RMS)")
    a = ap.parse_args()
    key = os.environ.get("OPENAI_API_KEY", "")

    perms = ["mic"] + (["ai"] if a.translate else [])
    g = await Glasses.connect(app_id="dev.example.captions", name="자막", permissions=perms)
    await g.render([
        ui.icon("mic", "mic", w=14, h=13),
        ui.text("status", "듣는 중" if key else "키 없음: 음량만", x=16, w=62, h=13),
        ui.progress("level", 0, x=80, y=3, w=32, h=7),   # 오른쪽 위 13px 는 시스템 마이크 표시 자리
        ui.text("cap", "", y=14, h=50, valign="bottom"),
    ], menu=[ui.menu_item("clear", "자막 지우기")])
    await g.launch(awake="always")

    paused = False
    lines: list = []

    @g.on("input")
    async def on_input(ev):
        nonlocal paused
        if ev["g"] == "tap":
            paused = not paused
            await g.update(id="status", text="일시정지" if paused else "듣는 중")

    @g.on("menu.select")
    async def on_menu(ev):
        lines.clear()
        await g.update(id="cap", text="")

    async def show(text: str):
        lines.append(text)
        caption = " ".join(lines)[-160:]
        await g.update(id="cap", text=caption)

    async def handle(seg: bytes):
        if not key:
            return
        loop = asyncio.get_running_loop()
        try:
            text = await loop.run_in_executor(None, transcribe, seg, a.lang, key)
        except Exception as e:  # 네트워크 오류 등
            await g.update(id="status", text="인식 오류")
            print("STT 오류:", e)
            return
        if not text:
            return
        if a.translate:
            text = await g.ask(f"다음 문장을 {a.translate}로만 번역해. 설명 없이 번역문만: {text}")
        await show(text)

    seg = bytearray()
    silent_ms = 0
    last_level = -1
    async with g.mic(frame_ms=40) as mic:
        async for pcm in mic:
            level = rms(pcm)
            pct = min(100, int(level / 30))
            if abs(pct - last_level) >= 10:   # 화면 갱신은 필요할 때만
                last_level = pct
                await g.update(id="level", value=pct)
            if paused:
                seg.clear()
                continue
            if level > a.threshold:
                seg += pcm
                silent_ms = 0
            elif seg:
                seg += pcm
                silent_ms += 40
            if seg and (silent_ms >= 600 or len(seg) >= RATE * 2 * 6):   # 말 끝(0.6초 조용) 또는 6초
                asyncio.create_task(handle(bytes(seg)))
                seg.clear()
                silent_ms = 0


asyncio.run(main())
