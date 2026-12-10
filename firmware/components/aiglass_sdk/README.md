# aiglass_sdk — AiGlass Hub 펌웨어 서버 (WS5)

안경에서 `ws://aiglass.local/sdk` WebSocket 서버를 열어, 폰·PC에서 돌아가는 내 앱이
화면·터치·마이크·카메라·IMU·AI를 쓰게 해 주는 컴포넌트입니다. 프로토콜은 `sdk/PROTOCOL.md`.

| 파일 | 역할 |
|---|---|
| `include/aiglass_sdk.h` | 공개 API (WS4 app_ctrl이 부름) |
| `include/sdk_page.h`, `sdk_page.c` | 페이지 모델·JSON 검증·1bpp 렌더러. 시뮬레이터(Python)와 픽셀 동일 |
| `sdk_core.h`, `sdk_core.c` | 플랫폼 독립 프로토콜 코어(페어링, 권한, 수명주기, 한도). 하드웨어는 `sdk_port_t`로만 접근 |
| `sdk_esp.c` | ESP-IDF 연결부: httpd WS(`sys_httpd()`의 `/sdk`), 마이크/IMU 태스크, 카메라·AI 작업 큐, NVS 토큰 `sdk.tok.0..3` |
| `sdk_icons.h` | `sdk/tools/gen_icons.py`가 `sdk/assets/icons.txt`에서 생성 (직접 고치지 말 것) |

## 연결
- `app_main()`에서 `aiglass_sys_init()`·`app_ctrl_start()` 다음에 `sdk_start()` 호출.
- main 컴포넌트 `PRIV_REQUIRES`에 `aiglass_sdk` 추가.
- 나머지(`sdk_set_app_cb`, `sdk_foreground`, `sdk_input`, `sdk_render`, `sdk_overlay`,
  `sdk_keep_awake`, `sdk_app_*`, `sdk_widget_text`)는 app_ctrl.c가 이미 weak 심볼로 부름.
- 보안: 같은 LAN(사설 IP)에서만 접속, 처음엔 안경에 뜨는 6자리 PIN으로 페어링, 토큰은 NVS.

## 검증
- ESP-IDF v5.5.6 (Docker `espressif/idf:v5.5.6`) devkit_xiao·aiglass_v1 빌드, 경고 0.
- 호스트 테스트: `make -C sdk/tests/fw run` (ASAN/UBSAN, 프로토콜 53개 메시지 시나리오),
  `make -C sdk/tests/parity` 후 `./dump cases.json` 와 `python run_py.py cases.json` 출력 비교.
- 실기(안경 하드웨어) 검증은 아직 안 함.
