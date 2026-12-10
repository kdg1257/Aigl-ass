"""사진 AI: 탭 = 안경 카메라로 찍고 Claude 에게 물어보기, 두 번 탭 = 찍은 사진을 HUD 에 디더링해서 보기.

    pip install pillow
    python camera_ai.py ["질문"]

AI 는 안경에 저장된 사용자 키로 안경이 직접 호출합니다(권한 ai). 촬영 LED 와 셔터음은 끌 수 없습니다.
"""
import asyncio
import io
import sys

from PIL import Image

from aiglass import AiGlassError, Glasses, ui

QUESTION = sys.argv[1] if len(sys.argv) > 1 else "이 사진에 뭐가 보여? 한두 문장으로."


async def main():
    g = await Glasses.connect(app_id="dev.example.camera", name="사진 AI", permissions=["camera", "ai", "sound"])
    await g.render(**ui.card("사진 AI", "탭: 찍고 물어보기\n두 번 탭: 사진 보기"))
    await g.launch()
    busy = False

    async def ask():
        answer = ""

        async def chunk(t):
            nonlocal answer
            answer += t
            await g.update(id="body", text=answer)
        await g.update({"id": "title", "text": "생각 중…"}, {"id": "body", "text": ""})
        try:
            await g.ask(QUESTION, photo=True, on_chunk=chunk)
            await g.update(id="title", text="사진 AI")
        except AiGlassError as e:
            await g.update({"id": "title", "text": "오류"}, {"id": "body", "text": e.code})

    async def show_photo():
        jpeg = await g.capture(max_side=640)
        im = Image.open(io.BytesIO(jpeg))
        data, w, h = ui.from_pil(im, 128, 64)
        await g.render([ui.image("photo", data, w, h, x=(128 - w) // 2)])
        await g.sound("ok")

    @g.on("input")
    async def on_input(ev):
        nonlocal busy
        if busy or ev["g"] not in ("tap", "double"):
            return
        busy = True
        try:
            if ev["g"] == "tap":
                await g.render(**ui.card("사진 AI", ""))
                await ask()
            else:
                await show_photo()
        except AiGlassError as e:
            print("실패:", e)
            await g.update(id="title", text=f"실패: {e.code}")
        finally:
            busy = False

    await g.run_forever()


asyncio.run(main())
