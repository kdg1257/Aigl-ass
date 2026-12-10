# firmware/sim — PC 시뮬레이터와 호스트 테스트 (WS4)

> **베타 테스트는 [web/](web/README.md)의 브라우저 에뮬레이터를 쓰세요.** `python3 serve.py` 하나로 실행되고, 웹캠·마이크·실제 Claude를 써요. 아래 네이티브 시뮬레이터는 개발자용(스크린샷 자동 생성, 호스트 테스트)이에요.

실제 펌웨어의 `main/app`(상태머신, 컨트롤러), `main/ui`, `hud_gfx`, `aiglass_ai`를 PC에서 그대로 돌린다. BSP와 aiglass_sys는 Mock(`src/mock_bsp.c`, `src/mock_sys.c`)이 대신한다.

## 빌드 (Linux/macOS)

필요: CMake 3.16+, C 컴파일러, libcurl 개발 패키지, (선택) SDL2.

```sh
cmake -S firmware/sim -B build-sim
cmake --build build-sim
ctest --test-dir build-sim          # 상태머신 189개 + AI 610개 검사
```

## 실행

```sh
cd firmware/sim
../../build-sim/aiglass_sim --shots shots     # 데모 시나리오를 돌리며 화면 27장을 PNG로 저장
../../build-sim/aiglass_sim                   # SDL 창 (키: 스페이스 길게=질문, N 길게=메모, T 탭, D 두 번 탭, ←→ 밀기, ↑↓ 고개, Q 종료)
../../build-sim/aiglass_sim --script "tap;wait 500;shot dash;long 1500;wait 4000;shot answer"
```

- API 키가 없거나 `--fake-ai`면 가짜 답을 쓴다 (네트워크 안 씀). 실제 Claude로 해 보려면 `ANTHROPIC_API_KEY`, `OPENAI_API_KEY` 환경변수나 `sim.ini`(`key=value`)를 쓴다.
- 스크립트 명령: `tap`, `double`, `long <ms>`, `note <ms>`(뒤 패드), `press <pad>`, `release <pad>`, `fwd`, `back`, `up`, `down`, `wait <ms>`, `shot <이름>`, `evt <id> <value>`, `say <문장>`(가짜 음성인식 결과)
- 환경변수: `AIGLASS_SIM_TIME="2026-12-10 09:41"`, `AIGLASS_SIM_BATT`, `AIGLASS_SIM_CHARGING`, `AIGLASS_SIM_TEMP`
- `--photo x.jpg`로 카메라 사진을 바꿀 수 있다 (기본 `assets/test_photo.jpg`).

## 파일

| 파일 | 역할 |
|---|---|
| `src/sim_main.c` | 실행 파일, 데모 스크립트, SDL 창 |
| `src/mock_bsp.c`, `src/mock_sys.c` | BSP / aiglass_sys Mock (설정 테이블, 이벤트 전달) |
| `src/app_port_sim.c`, `src/ai_port_host.c` | pthread 큐, libcurl HTTP + 가짜 AI |
| `src/png.c` | 초록 OLED 느낌 PNG 저장 |
| `compat/` | ESP-IDF 헤더 최소 스텁 |
| `tests/test_app.c`, `tests/test_ai.c` | 호스트 테스트 |
| `shots/` | 데모 스크린샷 (펀딩 페이지, 문서용) |

SDK 앱(WS5)은 WS5의 Python 시뮬레이터(`ws://localhost:8765/sdk`)에서 따로 시험한다.
