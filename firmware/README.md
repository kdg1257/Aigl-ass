# AiGlass 펌웨어 — AiGlass OS 플랫폼 (WS3)

ESP32-S3용 AiGlass OS입니다. ESP-IDF **v5.5.6**(고정) 위에 하드웨어 계층 `aiglass_bsp`와 시스템 서비스 `aiglass_sys`를 올리고, 그 위에서 WS4의 앱(`main/`, `components/aiglass_ai`)이 돌아갑니다. 기준 명세는 `docs/ARCHITECTURE.md` v1.6의 §4, §5, §7입니다.

```
main/ (WS4)  상태머신 · HUD 화면          components/aiglass_ai (WS4)  Claude · STT · TTS
───────────────────────────────────────────────────────────────────────────────
components/aiglass_sys (WS3)  설정(NVS) · 이벤트 · Wi-Fi 5개 + 빠른 재연결 · 설정 웹(SoftAP 캡티브 포털,
                              aiglass.local + PIN) · mDNS · SNTP · OTA(온라인/업로드, 롤백) · 제스처 ·
                              고개 들기 · 배터리 · 자동 꺼짐 · Wi-Fi 절전 · 발열 보호 · SDK용 httpd
components/aiglass_bsp (WS3)  보드 프로필 2종 · SSD1306 ×2 · 카메라 · PDM 마이크 · I2S 스피커 · 터치 ·
                              LIS2DH12 · MAX17048 · BQ25186 · 촬영 LED · 전원 끄기
third_party (WS3)            esp32-camera 2.2.0 · esp_jpeg 1.3.2 · mdns 1.15.1 · littlefs 1.23.4 (버전 고정 사본)
ESP-IDF v5.5.6 (FreeRTOS)
```

## 빌드

Docker만 있으면 됩니다(레지스트리 접속 불필요, 컴포넌트 매니저 꺼짐).

```bash
cd firmware
tools/build.sh                # 두 보드 모두
tools/build.sh devkit_xiao    # 하나만
```

결과물 `dist/`:

| 파일 | 용도 |
|---|---|
| `aiglass-<보드>-<버전>.bin` | 전체 이미지 (0x0에 굽기, 웹 플래셔용) |
| `aiglass-<보드>-app-<버전>.bin` | 앱만 (OTA 또는 설정 웹페이지 업로드용) |
| `SHA256SUMS-<버전>.txt` | 체크섬 |

ESP-IDF가 이미 설치돼 있으면 `NO_DOCKER=1 tools/build.sh` 또는 직접:
```bash
idf.py -B build/devkit_xiao -DAIGLASS_BOARD=devkit_xiao build flash monitor
```
보드는 `-DAIGLASS_BOARD=aiglass_v1|devkit_xiao`로 고르고, 빌드 폴더마다 sdkconfig가 따로 생깁니다. 버전은 `version.txt`에서 정합니다.

## 굽기

**웹 플래셔(권장)**: `firmware/` 폴더에서 `python3 -m http.server 8000`을 실행하고 데스크톱 Chrome/Edge로 `http://localhost:8000/web-flasher/`를 연 뒤 보드를 고르고 "USB로 설치"를 누르세요. 처음엔 "기기 지우기"를 체크합니다. GitHub Pages 같은 https 주소에 올려도 됩니다.

**esptool**:
```bash
python -m esptool --chip esp32s3 write_flash 0x0 dist/aiglass-devkit_xiao-1.0.0.bin
```
- 연결이 안 되면 BOOT를 누른 채 USB를 다시 꽂으세요(XIAO는 B 버튼, v1은 BOOT 패드).
- 콘솔/로그는 네이티브 USB(USB-Serial-JTAG)로 나옵니다. GPIO43/44는 OLED CS라서 UART0은 쓰지 않습니다.

## 처음 켜기 / 설정

1. 설정이 안 된 상태로 켜면 **설정모드**가 됩니다. 화면(앱)에 `AiGlass-XXXX`와 8자리 비밀번호가 표시돼요.
2. 휴대폰으로 그 Wi-Fi에 접속하면 설정 페이지가 자동으로 뜹니다(안 뜨면 `http://192.168.4.1`).
3. Wi-Fi(최대 5개), Anthropic API 키, STT 키, 밝기·볼륨 등을 넣고 **저장 후 재시작**.
4. 이후엔 집 Wi-Fi에서도 `http://aiglass.local`로 설정을 바꿀 수 있어요. 이때는 화면에 뜬 6자리 PIN이 필요합니다(앱의 설정모드/정보 화면).
- 비밀값(Wi-Fi 비밀번호, API 키)은 웹페이지가 다시 보여주지 않고 "저장됨"만 표시합니다.
- 펌웨어 업데이트: 설정 페이지 맨 아래에서 `aiglass-<보드>-app-<버전>.bin` 업로드. 새 펌웨어가 정상 부팅해서 `sys_app_ready()`를 부르지 않으면 다음 리셋 때 이전 버전으로 자동 복귀(롤백)합니다.
- 온라인 업데이트: `ota.url`에 매니페스트 주소를 넣으면 Wi-Fi 연결 때 확인합니다(`CONFIG_KEYS.md`).

## 앱(WS4)이 쓰는 법

```c
#include "aiglass_sys.h"   // aiglass_cfg.h, aiglass_events.h 포함
#include "aiglass_bsp.h"

void app_main(void) {
    ESP_ERROR_CHECK(aiglass_sys_init());   // lwIP가 sys_init을 이미 써서 이 이름
    esp_event_handler_register(AIGLASS_EVT, ESP_EVENT_ANY_ID, on_evt, NULL);
    sys_app_ready();                        // OTA 확정
}
```
- 화면: `bsp_display_flush(fb)` — 1024바이트 SSD1306 page 형식. 눈별 좌우반전·회전·정렬, 단안 모드는 sys가 설정에서 읽어 자동 적용.
- 입력: 제스처는 이벤트로 옴(`AIGLASS_EVT_TOUCH_*`, `HEAD_UP/DOWN` 등). 앱은 화면 끌 때 `sys_screen_state(false)`, 사용자 입력마다 `sys_activity()`.
- 네트워크: AI 요청 전 `sys_wifi_wait_up(ms)`. 화면이 2분 꺼져 있으면 Wi-Fi가 자동으로 잠들고, 다시 켜면 캐시된 BSSID/채널로 빠르게 재연결합니다.
- 전원: `POWER_OFF_REQUEST`(자동 꺼짐 value=1, 과열 value=2)를 받으면 인사 화면 후 `sys_power_off()`. 앱이 15초 안에 안 하면 sys가 끕니다. 배터리 5% 이하가 되면 `BATT_CRITICAL` 10초 뒤 자동으로 꺼집니다.
- 설정 키 전체: [`components/aiglass_sys/CONFIG_KEYS.md`](components/aiglass_sys/CONFIG_KEYS.md)

## 부품 없이 돌려 보기 (하드웨어 에뮬레이터)

```bash
bash tools/emulate.sh     # Docker만 있으면 됨. 패널 http://localhost:8081, 설정 http://localhost:8080
```
같은 펌웨어를 가상 ESP32-S3(QEMU)에서 돌리고, 브라우저 패널에서 양쪽 화면을 보며 터치·고개·배터리·PC 마이크·웹캠으로 조작합니다. 자세한 내용과 실기와 다른 점은 [EMULATOR.md](EMULATOR.md).

## 보드 프로필

핀 번호는 `components/aiglass_bsp/boards/<보드>.h` 한 곳에만 있습니다(명세 §4 그대로). 세 번째 프로필 `emulator`는 aiglass_v1과 같은 기능을 가상 부품으로 제공합니다(EMULATOR.md).

| | aiglass_v1 | devkit_xiao |
|---|---|---|
| 플래시 / 파티션 | 16 MB: OTA 4 MB ×2, storage 7.8 MB | 8 MB: OTA 3 MB ×2, storage 1.8 MB |
| 입력 | 터치 3패드 (탭/더블/길게/스와이프) + IMU 고개 들기 | 버튼 A(말하기) · B(촬영) + 터치 T1 (탭, 2초 = 메뉴) |
| 배터리 % / 충전 | MAX17048 / BQ25186. 게이지를 안 달면(DNP) 부하 모델로 추정 (`bsp_battery_is_estimate()`) | 없음 (-1) |
| 끄기 | BQ25186 ship mode (전원 버튼 5초 = 하드웨어 강제 끄기, 부팅 시 설정) | 딥슬립, 버튼 A로 깨움 |
| 촬영 LED | GPIO0 (액티브 LOW) | XIAO 사용자 LED GPIO21 |

- 촬영 LED는 `bsp_camera_capture_jpeg()` 안에서 항상 켜집니다(끌 수 없음).
- 밝기 상한 200, 볼륨 상한 80%는 BSP와 설정 양쪽에서 강제합니다.
- 충전 전류는 부팅 때 BQ25186에 250 mA로 씁니다(칩 기본값은 10 mA). 배터리 용량·충전 전류는 `menuconfig → AiGlass board`. 칩의 I2C 워치독(160초 뒤 모든 설정 초기화)은 끕니다. 6시간 안전 타이머는 그대로입니다.
- MAX17048이 응답하지 않으면 배터리 %는 추정값입니다. 켜진 부품(화면, 마이크, 스피커, 카메라)으로 소모량을 세고, 충전 완료에서 100%, 배터리 바닥(BQ25186 BUVLO)에서 0%로 맞추며, 바닥났을 때 용량 계수를 학습합니다. 표시는 방전 중엔 내려가기만, 충전 중엔 올라가기만 하고 한 번에 1%씩 움직이며, 추정만으로는 6% 밑으로 내려가지 않습니다(5% 자동 종료가 추정 오차로 일어나지 않게. 셀 보호는 BUVLO 3.0 V).
- 터치 감도는 `menuconfig → AiGlass board → Touch threshold`(기본 3%)에서 외장 두께에 맞춰 조정하세요.

## 하드웨어 점검 앱

`test_apps/platform/`은 앱 없이 플랫폼만 돌리는 점검용 펌웨어입니다. 양쪽 화면에 테두리와 정렬 십자선을 그리고, 모든 이벤트를 USB 로그로 찍고, 탭하면 효과음, 더블탭(devkit 버튼 B)하면 사진을 찍습니다.
```bash
cd test_apps/platform && idf.py -B build/devkit_xiao -DAIGLASS_BOARD=devkit_xiao build flash monitor
```

## 테스트

```bash
make -C host_tests/platform     # PC에서 실행: 제스처, 고개 들기, 화면 변환, 설정 범위, 캡티브 DNS, 버전 비교, 효과음
```

## 검증 상태 (2026-12-10)

| 항목 | 결과 |
|---|---|
| 플랫폼 단독 빌드 (`test_apps/platform`) | aiglass_v1 · devkit_xiao 둘 다 통과, 우리 코드 경고 0 |
| WS4 앱 포함 전체 빌드 | 세 보드 통과 (aiglass_v1 · devkit_xiao 앱 1.77 MB, 파티션 여유 44~58%; emulator 66%) |
| 하드웨어 에뮬레이터 (QEMU) | 실제 펌웨어 부팅, 설정 모드 → Wi-Fi 저장 → 메뉴·대시보드·사진·듣기 화면, 배터리 종료와 재부팅까지 확인 ([EMULATOR.md](EMULATOR.md)) |
| Docker 빌드 (`espressif/idf:v5.5.6`, `tools/build.sh`) | 두 보드 통과, 웹 플래셔용 합본 이미지 생성 |
| 호스트 테스트 | 91개 통과 (ASan/UBSan) |
| 실기기 | 아직 안 함. 하드웨어가 오면 `test_apps/platform`으로 화면·터치·마이크·카메라부터 확인 |

## 개인 사용 기준 (명세 v1.6)
판매 계획이 없어서 Flash/NVS 암호화와 Secure Boot는 **꺼 둡니다**. 언제든 USB로 다시 구울 수 있게 하기 위해서입니다. 켜려면 `idf.py menuconfig → Security features`에서 Flash Encryption을 켜면 되지만, eFuse가 영구히 바뀌니 권장하지 않습니다.

## 외부 컴포넌트
`third_party/README.md` 참고. 버전 갱신은 `tools/update_third_party.sh`.
