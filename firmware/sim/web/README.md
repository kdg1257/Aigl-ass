# AiGlass 브라우저 에뮬레이터 (베타 테스트용)

개발 키트 없이 PC 브라우저에서 AiGlass를 써 볼 수 있어요. **실제 펌웨어 C 코드**(상태머신 `main/app/app_sm.c`, 화면 `main/ui/screens.c`, 렌더러 `hud_gfx`, Claude 요청·스트림 해석 `aiglass_ai`)를 WebAssembly로 빌드해서 그대로 돌리기 때문에, 여기서 보이는 화면·제스처·타이머·오류 메시지는 기기와 같아요.

두 에뮬레이터 중 고르기: 이 브라우저 에뮬레이터는 Python만 있으면 바로 열리는 가벼운 베타 테스트용이에요. 실제 컴파일된 펌웨어 전체(Wi-Fi, 설정 웹, 드라이버 포함)를 ESP32 QEMU로 돌려 보려면 WS3의 하드웨어 에뮬레이터 [../../EMULATOR.md](../../EMULATOR.md)를 쓰세요 (Docker 필요).

기기와 다른 부분: FreeRTOS 태스크·BSP 자리를 `emu.js`가 맡아요. 마이크는 노트북 마이크, 카메라는 웹캠, 효과음은 WebAudio, 촬영 LED는 화면 테두리 깜박임, 설정 웹은 오른쪽 패널이에요.

## 실행 (Python 3만 있으면 됨)

```sh
cd firmware/sim/web
python3 serve.py          # Windows: py serve.py
```

브라우저가 `http://localhost:8080`을 열어요. 웹캠·마이크는 보안 규칙상 `localhost`나 https에서만 동작해서, `index.html`을 파일로 바로 열면 안 돼요. Chrome, Edge, Safari, Firefox 최신 버전에서 동작해요.

처음엔 **가짜 AI** 모드라서 키 없이 화면 흐름을 볼 수 있어요. 실제로 쓰려면 오른쪽 "AI 설정"에 키를 넣으세요.

- Anthropic API 키: Claude 답변용 (모델 기본 `claude-opus-5-5`, effort `low`)
- OpenAI API 키: 음성인식용 (`gpt-4o-mini-transcribe`)
- 키는 이 브라우저의 localStorage에만 저장되고, 브라우저에서 Anthropic·OpenAI로 직접 보내요. Claude 요청에는 브라우저 직접 호출용 헤더 `anthropic-dangerous-direct-browser-access: true`가 붙어요. 본인 PC에서 본인 키로만 쓰세요.

## 조작

| 동작 | 마우스 (터치바) | 키보드 |
|---|---|---|
| 말로 질문 | 앞 패드 0.45초 이상 누르고 말하기, 떼면 전송 | `Space` 누르고 있기 |
| 빠른 메모 / 앱 화면에서 홈 | 뒤 패드 길게 | `N` 누르고 있기 |
| 탭 (켜기, 카드 넘기기, 다음 쪽, 고르기) | 패드 누르기 | `T` |
| 두 번 탭 (사진 질문, 닫기) | 빠르게 두 번 | `D` (뒤 패드는 `B`를 누른 채 `D`) |
| 밀기 (메뉴, 이동, 쪽 넘기기) | 터치바를 좌우로 끌기 | `←` `→` |
| 고개 들기 (대시보드, 답 중에는 질문 보기) | "고개 들기" 버튼 누르고 있기 | `↑` 누르고 있기 |

자세한 제스처와 화면 설명은 [../../main/UX.md](../../main/UX.md)에 있어요.

오른쪽 패널에서 Wi-Fi 끊김, 배터리(15% 이하 경고, 3% 이하 종료), 충전, 칩 온도(70°C 이상 사진 축소, 80°C 이상 과열), 착용·벗기, 업데이트 알림, 전원 끄기 요청, 웹캠 대신 테스트 사진을 시험할 수 있어요. "겹쳐 보기"는 양안 정렬(메뉴 > 양안 정렬) 결과를 한 화면에 겹쳐 보여 줘요. "화면 PNG 저장"은 지금 HUD를 캡처해요.

## SDK 앱 (AiGlass Hub)

예제 앱으로 바로 해 보기 (터미널 3개):

```sh
cd sdk/python && pip install -e .[sim] && python -m aiglass.sim     # 1. 개발 서버 (ws://localhost:8765)
cd firmware/sim/web && python3 serve.py                             # 2. 에뮬레이터 → 패널에서 "SDK 앱 연결" > 연결
AIGLASS_URL=ws://localhost:8765/sdk python sdk/examples/hello/hello.py   # 3. 앱 (첫 연결 때 안경 화면의 PIN 입력)
```

(2026-12-10 실제 개발 서버 + hello 예제로 앱 실행, 탭 전달, 홈, 메뉴 > 앱에서 다시 실행까지 확인)

WS5의 Python 개발 서버를 켜고 "SDK 앱 연결"에서 `ws://localhost:8765/glass`로 연결하면, SDK 앱이 이 에뮬레이터를 실제 안경처럼 써요 (메뉴 > 앱, 대시보드 위젯, 알림 오버레이, 뒤 패드 길게 = 홈). 브라우저는 WebSocket 서버가 될 수 없어서 개발 서버가 중계해요. 메시지 형식은 펌웨어의 `sdk_*` 함수와 1:1이에요.

| 방향 | 메시지 |
|---|---|
| 에뮬레이터 → 서버 | `{"t":"input","evt":"tap…head_down","pad":n}`, `{"t":"foreground","on":bool}`, `{"t":"launch","i":n}` |
| 서버 → 에뮬레이터 | `apps`, `widget`, `want_fg`, `frame`(1024바이트 base64), `exit`, `keep_awake`, `overlay`(`fb`+`mask`, 합성 = (화면 & ~mask) \| fb) |

## 다시 빌드 (C 코드를 고쳤을 때만)

`aiglass.wasm`은 미리 빌드돼 있어요. 펌웨어 C 코드를 바꿨다면:

```sh
./build.sh      # clang + wasi-libc 필요 (스크립트 안에 Ubuntu/macOS 설치법)
```

## 자동 점검

`tests/`의 Playwright 스크립트 3개로 가짜 AI 흐름, 실제 API 경로(응답을 가로채서 헤더·본문·스트림·HTTP 429·Wi-Fi 끊김), SDK 중계를 확인해요.

```sh
python3 serve.py --no-open &
npm i -D playwright && npx playwright install chromium
mkdir -p out && node tests/fake_ai_flow.mjs && node tests/real_api_mocked.mjs && node tests/sdk_bridge.mjs
```

## 파일

| 파일 | 역할 |
|---|---|
| `emu_wasm.c` | WASM 접착 코드: 상태머신 ops, 설정 캐시, Claude 세션(본문·헤더는 C, fetch는 JS, 스트림 해석은 다시 C) |
| `emu.js` | 입력 제스처 인식, 마이크(16 kHz), 웹캠 JPEG, OpenAI 음성인식, Claude fetch 스트리밍, 효과음, HUD 그리기, SDK 중계 |
| `index.html`, `style.css` | 화면 |
| `serve.py` | 로컬 서버 |
| `build.sh` | WASM 빌드 |
| `aiglass.wasm` | 빌드 결과 (약 650 KB, 한글 폰트 포함) |
| `test_photo.jpg` | 웹캠 대신 쓰는 테스트 사진 |
