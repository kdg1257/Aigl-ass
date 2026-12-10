"""가장 작은 앱 (Python).  실행: python hello.py   (시뮬레이터: AIGLASS_URL=ws://localhost:8765/sdk python hello.py)"""
import asyncio

from aiglass import Glasses, ui


async def main():
    g = await Glasses.connect(app_id="dev.example.hellopy", name="안녕(py)")
    taps = 0
    await g.render(**ui.center("안녕하세요!\n탭해 보세요"))
    await g.launch()

    @g.on("input")
    async def on_input(ev):
        nonlocal taps
        if ev["g"] == "tap":
            taps += 1
            await g.update(id="msg", text=f"탭 {taps}번")

    await g.run_forever()


asyncio.run(main())
