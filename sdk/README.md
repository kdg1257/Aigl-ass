# AiGlass Hub SDK — 내 안경에 내 앱 올리기

AiGlass 안경용 앱을 직접 코딩해서 쓰기 위한 SDK입니다. Even Realities의 Even Hub처럼
**앱은 PC·폰·홈서버에서 돌고, 안경은 화면·터치·마이크·카메라를 빌려주는 단말**입니다.
앱은 같은 Wi-Fi에서 `ws://aiglass.local/sdk` 로 붙고, 처음 한 번 안경에 뜨는 PIN으로 페어링합니다.
본인 사용 목적이라 앱 스토어·심사·배포 패키지는 없습니다. 코드를 실행하면 그게 설치입니다.

```
 내 앱 (Python / TypeScript / 브라우저)          안경 (AiGlass OS)
 ┌─────────────────────────┐   WebSocket   ┌──────────────────────────┐
 │ g.render([...요소])     │ ────────────▶ │ 128×64 초록 화면 (양안)    │
 │ g.on("input", ...)      │ ◀──────────── │ 터치 3개 · 고개 들기       │
 │ g.mic() / g.capture()   │ ◀──────────── │ 마이크 16 kHz · 카메라 JPEG │
 │ g.ask("이게 뭐야?")      │ ◀──────────── │ 안경의 AI(Claude) 답       │
 └─────────────────────────┘               └──────────────────────────┘
```

| 폴더 | 내용 |
|---|---|
| [`PROTOCOL.md`](PROTOCOL.md) | 프로토콜 명세 v1 (모든 메시지·한도·오류 코드) |
| [`docs/DESIGN.md`](docs/DESIGN.md) | 화면·제스처 디자인 가이드 (Even G2 UX 벤치마킹) |
| [`docs/API.md`](docs/API.md) | Python·TypeScript API 요약 |
| [`python/`](python/) | Python 라이브러리 `aiglass` + 시뮬레이터 `aiglass-sim` |
| [`js/`](js/) | TypeScript/JavaScript 라이브러리 `@aiglass/sdk` (Node 22+, 브라우저) |
| [`examples/`](examples/) | 예제 앱 7개 |
| [`schema/`](schema/) | JSON Schema (다른 언어로 클라이언트를 만들 때) |
| [`tests/`](tests/) | 펌웨어 코어 호스트 테스트, C↔Python 픽셀 일치 테스트 |
| `../firmware/components/aiglass_sdk/` | 안경 쪽 서버(ESP-IDF 컴포넌트) |

## 1. 시뮬레이터 띄우기 (안경 없어도 됨)

```bash
cd sdk/python
python -m venv .venv && . .venv/bin/activate      # Windows: .venv\Scripts\activate
pip install -e ".[sim]"
aiglass-sim                                        # → http://localhost:8765 열기
```

브라우저에 안경 화면과 터치 패드 버튼이 나옵니다. 키보드: `1` `2` `3` 패드 탭(Shift = 두 번 탭),
`Space` 길게 누르기, `←` `→` 스와이프, `↑` `↓` 고개 들기/내리기, `H` 홈, `M` 앱 메뉴.
PC 마이크를 안경 마이크처럼 쓸 수 있고(`🎤` 버튼), `--camera 사진.jpg` 로 카메라를 흉내 냅니다.

시뮬레이터 화면은 펌웨어와 **같은 렌더러 규칙**(같은 폰트, 같은 줄바꿈, 픽셀 단위 일치 테스트)이라
시뮬레이터에서 맞게 보이면 실제 안경에서도 똑같이 보입니다.

## 2. 첫 앱 (Python)

```python
# hello.py
import asyncio
from aiglass import Glasses, ui

async def main():
    g = await Glasses.connect(app_id="dev.me.hello", name="안녕")
    taps = 0
    await g.render(**ui.center("안녕하세요!\n탭해 보세요"))
    await g.launch()                       # 화면 가져오기

    @g.on("input")
    async def on_input(ev):
        nonlocal taps
        if ev["g"] == "tap":
            taps += 1
            await g.update(id="msg", text=f"탭 {taps}번")

    await g.run_forever()

asyncio.run(main())
```

```bash
AIGLASS_URL=ws://localhost:8765/sdk python hello.py
```

처음 실행하면 시뮬레이터(또는 안경) 화면에 6자리 PIN이 뜨고 터미널이 PIN을 묻습니다.
입력하면 토큰이 `~/.config/aiglass/tokens.json` 에 저장돼 다음부터는 바로 붙습니다.

## 3. 첫 앱 (TypeScript / Node)

```bash
cd sdk/js && npm install && npm run build
```

```js
// hello.mjs
import { Glasses, ui } from '@aiglass/sdk';          // 이 저장소에서는 '../../js/dist/index.js'
import { fileTokenStore, terminalPin } from '@aiglass/sdk/node';

const g = await Glasses.connect({
  app: { id: 'dev.me.hello', name: '안녕' },
  tokenStore: fileTokenStore(), onPin: terminalPin,
});
let taps = 0;
await g.render(ui.center('안녕하세요!\n탭해 보세요'));
await g.launch();
g.on('input', async (e) => { if (e.g === 'tap') await g.update({ id: 'msg', text: `탭 ${++taps}번` }); });
await g.closed;
```

브라우저에서도 같은 라이브러리가 돌아갑니다(`examples/web-memo/index.html`, 토큰은 localStorage,
PIN은 `prompt` 창). 폰 브라우저에서 열면 폰이 그대로 앱 호스트가 됩니다.

## 4. 실제 안경에서 실행

1. 안경을 집 Wi-Fi에 연결합니다(안경 설정 페이지, 펌웨어 README 참고).
2. PC·폰이 **같은 Wi-Fi**인지 확인하고 `AIGLASS_URL` 없이 실행합니다. 기본 주소는 `ws://aiglass.local/sdk`.
   mDNS가 안 되는 네트워크면 안경 IP로: `AIGLASS_URL=ws://192.168.0.23/sdk`.
3. 안경에 PIN이 뜨면 입력합니다. 거절하려면 안경에서 두 번 탭.
4. 앱이 `launch()` 하면 바로 화면에 나옵니다. 앱이 백그라운드일 때는 안경 메뉴
   (대시보드에서 밀기 → `앱`)에 연결된 앱 이름이 보이고, 탭하면 앱으로 들어갑니다.
   앱이 `g.widget("...")`으로 보낸 한 줄은 대시보드 아래 카드(`앱` 태그)에 나옵니다.

| 안경 조작 | 동작 |
|---|---|
| 뒤 패드 길게 | 홈(대시보드)으로. 앱은 background가 됨 |
| 뒤 패드 두 번 탭 | 앱 메뉴(앱이 정한 항목 + 홈 · 앱 종료) |
| 나머지 탭·스와이프·고개 | 앱으로 전달 (`input`, `head`, 포커스 list/text는 안경이 바로 처리) |

안경은 앱 토큰을 4개까지 기억합니다. 5번째 앱을 페어링하면 가장 오래 안 쓴 앱이 지워집니다.
보안: 사설 IP(같은 LAN)에서 온 연결만 받고, 권한(`mic`, `camera` 등)은 페어링 때 안경 화면에 표시됩니다.

## 5. 예제

| 예제 | 보여 주는 것 |
|---|---|
| `hello/` | 최소 앱 (Python, Node) |
| `teleprompter/` | 긴 글 스크롤, `awake:"always"`, 레이아웃 정보로 진행률 |
| `todo/` | 포커스 list, 앱 메뉴, 대시보드 위젯, 파일 저장 |
| `captions/` | 마이크 스트림 → OpenAI STT → 실시간 자막(+번역은 `ask`) |
| `camera-ai/` | 탭 = 사진 찍고 AI에게 질문, 두 번 탭 = 사진 디더링해서 보기 |
| `stopwatch/` | 큰 숫자 폰트, 주기 갱신 |
| `web-memo/` | 브라우저(폰)에서 바로 쓰는 메모 앱 |

## 6. 테스트

```bash
cd sdk/python && pip install -e ".[dev]" && pytest -q        # Python 클라이언트 + 시뮬레이터 + 스키마
cd sdk/js && npm test                                        # TS 클라이언트 (Python 시뮬레이터 사용)
make -C sdk/tests/fw run                                     # 펌웨어 프로토콜 코어 (ASAN/UBSAN)
make -C sdk/tests/parity && (cd sdk/tests/parity && ./dump cases.json > c.txt && python run_py.py cases.json > p.txt && cmp c.txt p.txt)
```

## 라이선스 메모
시뮬레이터의 `ko12.bin`, `num30.bin` 은 펌웨어와 같은 NanumGothic(SIL OFL 1.1) 비트맵입니다.
Even Realities의 코드·브랜드·자산은 쓰지 않았고, 사용 경험(앱 모델, 화면 원칙)만 참고했습니다.
