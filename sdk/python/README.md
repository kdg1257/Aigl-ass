# aiglass (Python)

AiGlass 안경 앱 SDK + 시뮬레이터. 자세한 안내는 저장소의 `sdk/README.md`, API는 `sdk/docs/API.md`.

```bash
pip install -e ".[sim]"      # 라이브러리 + 시뮬레이터(Pillow)
aiglass-sim                  # http://localhost:8765  (--lan, --trust, --camera img.jpg, --mic voice.wav)
```

```python
import asyncio
from aiglass import Glasses, ui

async def main():
    g = await Glasses.connect(app_id="dev.me.hello", name="안녕")   # AIGLASS_URL 또는 ws://aiglass.local/sdk
    await g.render(**ui.center("안녕하세요!"))
    await g.launch()
    await g.run_forever()

asyncio.run(main())
```

Python 3.10+, 의존성 `websockets>=13`. 시뮬레이터 폰트 비트맵은 NanumGothic(SIL OFL 1.1).
`AIGLASS_SIM_TRACE=파일` 로 시뮬레이터가 주고받은 JSON을 한 줄씩 기록합니다(스키마 검사용).
