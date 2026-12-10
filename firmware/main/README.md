# firmware/main — AiGlass 앱 (WS4)

ESP-IDF `main` 컴포넌트. aiglass_sys(WS3)가 올려 주는 이벤트를 받아 화면, 녹음, 촬영, Claude 질문을 돌린다.
UX 설계와 Even Realities 벤치마크: [UX.md](UX.md)

## 구조

| 파일 | 역할 |
|---|---|
| `main.c` | `aiglass_sys_init()` → `app_ctrl_start()` → `AIGLASS_EVT` 핸들러 등록 → `sys_app_ready()` |
| `app/app_sm.{h,c}` | **순수 상태머신** (하드웨어, 네트워크, RTOS 없음). 입력 `app_ev_t` → 상태 변경, 부수효과는 `app_ops_t` 콜백. 기기, 시뮬레이터, 테스트가 같은 코드를 씀 |
| `app/app_ctrl.{h,c}` | 컨트롤러. FreeRTOS 큐 3개(ui 48, job 8, sound 8)와 태스크 3개(ai_worker 12KB, ai_sound 8KB, ui 6KB). 녹음, 촬영, STT, Claude 스트리밍을 작업 태스크에서 돌리고 결과를 job 번호와 함께 상태머신에 돌려줌. 늦게 온 결과는 job 번호가 달라 무시됨 |
| `app/app_keys.h` | 앱이 읽고 쓰는 설정 키 (명세 키 이름 그대로) |
| `app/app_port.h`, `port/app_port_esp.c` | 큐, 태스크, 시간 추상화 (시뮬레이터는 pthread 버전) |
| `ui/screens.{h,c}` | 상태별 화면 그리기 (128×64 1bpp, `hud_gfx` 사용) |

## 연결 규칙

- 입력은 aiglass_sys 이벤트만 쓴다 (`bsp_touch_*`, `bsp_imu_read` 직접 호출 없음). 터치 패드 번호는 `aiglass_evt_data_t.pad`로 전달되고 뒤쪽 패드(2) 길게 = 빠른 메모, SDK 앱 화면에서는 홈.
- 메뉴 "끄기" → `sys_power_off()` (안에서 `bsp_power_off`).
- 화면이 꺼질 때 `sys_screen_state(false)`, 사용자 입력마다 `sys_activity()`.
- 사진은 답을 받은 뒤 버린다 (`cam.keep=1`이면 유지). 셔터음과 LED는 끌 수 없다.
- WS5 SDK(AiGlass Hub)와는 약한 심볼로 연결된다: `sdk_set_app_cb`, `sdk_foreground`, `sdk_input`, `sdk_render`, `sdk_app_count`, `sdk_app_name`, `sdk_launch`, `sdk_widget_text`. SDK 컴포넌트가 없으면 메뉴 "앱"은 "연결된 앱 없음"을 띄운다.

## 의존성

`hud_gfx`, `aiglass_ai` (WS4), `aiglass_sys`, `aiglass_bsp` (WS3), `esp_timer`, `esp_event`.
PSRAM 필요 (녹음 버퍼 15초 = 480KB, 사진 JPEG).

## 테스트

호스트에서 상태머신 테스트 189개와 AI 컴포넌트 테스트 610개를 돌린다. 방법은 [../sim/README.md](../sim/README.md).
