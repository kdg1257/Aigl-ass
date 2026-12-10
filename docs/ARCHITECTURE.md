# AiGlass — 전체 아키텍처 & 인터페이스 명세 (v1.10, 제품급)

> 모든 작업 쓰레드의 **단일 기준(source of truth)**. 변경은 설계 총괄 쓰레드 "AI 안경 전체 설계와 통합"에 요청.
> v0.x(Raspberry Pi Zero 2 W + 모듈 조립 방식)는 `ARCHITECTURE_v0.4_pi-zero_archive.md`로 보관. **v1.0부터 플랫폼이 바뀌었으니 v0.x 기준 작업은 중단하고 이 문서로 전환.**

## 0. 왜 바뀌었나 (v0 → v1)

사용자 요구가 "시제품"에서 **"킥스타터 펀딩 수준의 제품 품질"** 로 올라감. 단 **판매 계획 없음 — 본인 사용용 1대**. 품질 기준(완성도·마감·UX)만 제품급이고, 인증·양산 준비는 범위 밖. Pi Zero 2 W(65×30 mm, 리눅스, 평균 1.5 W)로는 다리 두께 12 mm 이상, 배터리 2~3시간이 한계 → 제품 느낌 불가.
→ **ESP32-S3 커스텀 PCB + 실시간 OS 펌웨어**로 전환: 다리 두께 ≤ 8 mm 목표, 하루 사용, 즉시 켜짐(< 1초), OTA 업데이트.

## 1. 제품 정의

- 이름(가칭): **AiGlass**. 양안 모노크롬(초록 우선) 시스루 HUD + 전면 카메라 + 마이크 + 소형 스피커 + 터치 다리 + 고개 들기 제스처
- 핵심 경험: 다리 터치 길게 누르고 말하기 → 클라우드 음성인식 → (선택) 사진 → Claude(비전 LLM) → HUD에 짧은 답. 고개를 살짝 들면 대시보드(시간·배터리·마지막 답) 표시 (Even Realities G2 방식)
- 네트워크: Wi-Fi(휴대폰 핫스팟/공유기). 설정은 안경이 띄우는 설정용 Wi-Fi에 휴대폰으로 접속해 웹페이지에서(앱 설치 불필요). v2: 휴대폰 동반 앱(BLE로 휴대폰 인터넷 사용)
- **예산(사용자 확정, 2026-12-10 상향)**: 1대 하드웨어 실지출 **US$180 이하**(PCB 최소주문·JLC 전체 조립·MJF 출력 대행·배송 포함, AliExpress/JLCPCB 기준). 인두 등 공구는 별도
- 사용자 선택 구성: 양안 128×64 유지, **개발 키트 단계 생략**(브라우저·QEMU 에뮬레이터로 소프트웨어 검증), 기판 부품 전부 JLC 조립, MAX17048 실장, 프레임 MJF PA12
- **용도: 본인 사용(판매 안 함)** → KC/FCC/CE·UN38.3 인증, 양산 원가·사출 금형·공장 펌웨어 공정은 다루지 않음
- 목표 사양

| 항목 | 목표 |
|---|---|
| 무게 | ≤ 75 g (최적화 시 ≈ 65 g: 앞 렌즈 생략·벽 1.0 mm·아크릴 렌즈) — 접이 광학 + 3D 출력 기준 |
| 다리 두께 / 높이 | ≤ 8 mm / ≤ 14 mm (배터리 귀걸이 부분 제외) |
| 광학 포드 돌출 | 0 mm (광학부가 앞 렌즈 안쪽), 프론트 폭 138 mm(카메라 코 포함 ≈ 152 mm) |
| 배터리 | 일반 사용(5분에 1회 질문, 화면 대부분 꺼짐) ≥ 8 시간, 대기 ≥ 3 일 |
| 첫 화면까지 | 전원 → 화면 < 1 초, Wi-Fi 연결 < 3 초 |
| 질문 → 첫 글자 | ≤ 4 초 (네트워크 양호 시) |
| 충전 | USB-C, 250 mA(0.5C, 셀 수명·안전 우선) → 0→80% 약 100 분, 완충 약 2시간 30분 (v1.10: 60분은 0.8C가 필요해 철회) |

### 1.1 사용자 확정 사양
- 도수 안경 안 씀 / **3D 프린터 없음**(사용자 정정) → 프레임은 전부 **출력 대행**(JLC3DP **MJF PA12 확정**, v1.9). 출력비는 US$180 예산에 포함. JLCPCB PCB 주문과 같이 주문해 배송비 절약
- **개발 키트 단계 생략**(v1.9 사용자 결정): 소프트웨어는 브라우저 에뮬레이터(`firmware/sim/web`)와 QEMU 에뮬레이터(`firmware/EMULATOR.md`)로 미리 확인 → 출력은 제품 프레임 한 번만
- 구매처: AliExpress + PCB는 JLCPCB(조립 서비스 PCBA)
- STT 클라우드(기본 openai), IPD 기본 63 mm(파라미터)
- TTS: v0에서 오프라인 espeak였으나 **ESP32에선 오프라인 한국어 TTS 불가** → 기본은 **화면 + 효과음만**(G2도 스피커 없음), 클라우드 TTS는 설정으로 켜는 옵션

## 2. 하드웨어 구성

### 2.1 보드 프로필 (같은 펌웨어, 보드 프로필만 다름)

| 단계 | 보드 프로필 | 용도 |
|---|---|---|
| A. 개발 키트 | `devkit_xiao` | **Seeed XIAO ESP32S3 Sense**(카메라 + PDM 마이크 + 충전회로 내장) + 디스플레이·앰프 모듈. 펌웨어 개발·검증용, 커스텀 PCB 도착 전 바로 동작 확인 |
| B. 제품 시제품 | `aiglass_v1` | **커스텀 PCB**(오른쪽 다리) + FPC 카메라·OLED 패널 + 배터리. 최종 결과물 |
| C. 에뮬레이터 | `emulator` | Espressif QEMU 가상 ESP32-S3 + 브라우저 패널. 부품 없이 같은 펌웨어 실행 |

v1.9: 사용자는 A를 **만들지 않고** C(와 브라우저 에뮬레이터)로 소프트웨어를 확인한 뒤 B를 바로 만든다. B 한 대의 실지출(배송 포함)이 US$180 이하가 되도록 WS1이 BOM 검증. A 프로필은 펌웨어 개발자용 선택 사항으로 남겨 둔다.

### 2.2 제품 시제품(aiglass_v1) 부품

| 블록 | 부품 | 비고 |
|---|---|---|
| SoC | **ESP32-S3R8** (QFN56, 8 MB Octal PSRAM 내장) + 16 MB QSPI 플래시(W25Q128JV) + 40 MHz 크리스털 | Wi-Fi 4 + BLE 5, 2.4 GHz 칩 안테나 또는 FPC 안테나(다리 바깥쪽) |
| 카메라 | **OV5640** 24핀 DVP FPC 모듈(고정초점, 화각 ≈ 70°), 커넥터 0.5 mm 24핀. 전원 AVDD 2.8 V / DVDD 1.5 V LDO, DOVDD 3.3 V | 대안 OV2640(저가). 촬영 후 1024 px JPEG로 전송 |
| 디스플레이 ×2 | **0.96" SSD1306 128×64 모노 OLED 베어 패널**(30핀 FPC), 초록 우선 | 두께 1.4 mm. 포드마다 **어댑터 PCB(23 × 11.5 mm, 차지펌프 커패시터)**, 메인 PCB와 한 패널(94 × 38.5 mm)로 제작. 힌지 통과: 36AWG 8가닥(공통 6 + CS 2) + 왼쪽 배터리 30AWG 2가닥, 배선 표는 `hardware/README.md` 5절 |
| 광학 ×2 (확정) | 브로우 바깥 끝 OLED(아래 향함) → 45° **표면반사 접이 거울** → **볼록렌즈 Ø25 f35** → 45° **하프미러**. 버드배스는 너무 어두워(밝기 12%) 기각 | 허상 1.5~2 m, **FOV 수평 35.3° / 수직 18.0° / 대각 ≈ 39.5°** (3.6 px/°). 상세 `mechanical/docs/OPTICS.md` |
| 마이크 | PDM MEMS 마이크(Knowles **SPH0641LM4H-1**, JLC 조립) ×1, 다리 앞쪽 하단 음향 구멍 | v2: 2개(빔포밍) |
| 스피커 | **MAX98357A**(칩, PCB 실장) + 8 Ω 마이크로 스피커(≈ 10 × 15 × 3 mm), 귀 방향 | 효과음·선택적 TTS. SD_MODE는 저항으로 "(L+R)/2" 모드 고정 |
| 터치 | ESP32-S3 정전식 터치 3패드(PCB 바깥면 구리, 벽 두께 ≤ 1.2 mm) + 감도 부족 시 외부 동박 전극용 패드 | 탭 / 더블탭 / 길게 / 앞↔뒤 스와이프 |
| IMU | **LIS2DH12**(3축 가속도) | 고개 들기 → 대시보드, 착용 감지 |
| 전원 | 1S LiPo **2셀**(좌우 귀걸이부 각 ≈ 200~300 mAh, 보호회로 내장, 동일 셀) → 메인 PCB에서 병렬 | 무게 균형 |
| 충전 | **BQ25186**(WSON-10, I2C 0x6A, 전원경로 + ship mode), USB-C(5.1 kΩ CC 저항). TS는 NTC 없이 10 kΩ → GND | 충전 중 동작 가능. BQ25180(DSBGA)은 JLC Economic 조립 불가라 교체 |
| 레귤레이터 | **TPS63001** 3.3 V 고정 벅-부스트(VSON-10, 1.5 µH) | 배터리 3.0 V까지 사용. v1.10: WS1 BOM 기준으로 TPS63802 → TPS63001 |
| 연료게이지 | **MAX17048** | 배터리 % |
| 버튼 | 측면 전원 버튼 1개 → BQ25186 /MR. **켜기 = 약 2초 누름**(ship mode 해제), **끄기 = 메뉴 '끄기'**(펌웨어가 I2C로 ship mode) 또는 **5초 누름**(펌웨어가 부팅 시 MR_LPRESS=5 s 설정). ESP32 GPIO 미사용, /INT 미연결. BOOT 패드 | |
| USB | ESP32-S3 네이티브 USB(GPIO19/20) → 펌웨어 업로드·로그·충전 | USB-UART 칩 없음 |
| PCB | 4층, 1.0 mm, **88 mm 길이**(다리 내부, WS1·WS2 합의), JLCPCB PCBA 가능 부품 우선 | 힌지는 36AWG 극세선, 황동 힌지 핀 속을 통과 |

### 2.3 개발 키트(devkit_xiao) 부품 — 선택 사항(v1.9부터 기본 경로에서 제외)
XIAO ESP32S3 Sense, 0.96" SSD1306 SPI 7핀 모듈 ×2, MAX98357A 모듈 + 스피커, 6×6 버튼 2개(+ 터치 1패드), LiPo 400 mAh(XIAO 배터리 패드), 렌즈/하프미러 1~2세트. IMU·연료게이지는 생략(XIAO에 I2C 핀이 남지 않음). 프레임은 두꺼운 개발용 버전(WS2).

## 3. 시스템 블록도 (aiglass_v1)

```
 왼쪽 다리                     프론트 프레임                           오른쪽 다리 (메인 PCB)
 ┌─────────────┐   ┌───────────────────────────────────────┐   ┌───────────────────────────────────────┐
 │ LiPo #2     │═══╪══ VBAT2, GND ══════════════════════════╪══►│ BQ25186 ◄─ USB-C                       │
 │ (귀걸이부)  │   │                                         │   │   │  VSYS → TPS63001 → 3V3              │
 └─────────────┘   │ [OLED-L]◄─ SPI(CS_L) ══════════════════╪═══│ ESP32-S3R8 + 16MB Flash                │
                   │   ↓ 하프미러/컴바이너 → 왼눈             │   │  ├─SPI──►[OLED-R] → 하프미러 → 오른눈  │
                   │                         [OV5640]◄─DVP══╪═══│  ├─DVP/SCCB─► 카메라 (오른쪽 포드 전면) │
                   │                                         │   │  ├─PDM◄── 마이크                       │
                   └─────────────────────────────────────────┘   │  ├─I2S──► MAX98357A → 스피커          │
                                                                 │  ├─Touch×3 (다리 바깥면)              │
                                                                 │  ├─I2C──► LIS2DH12, MAX17048, BQ25186 │
                                                                 │  └─USB (D-/D+)                         │
                                                                 │ LiPo #1 (귀걸이부)                     │
                                                                 └───────────────────────────────────────┘
```

## 4. 핀맵 (ESP32-S3, 확정)

사용 불가: GPIO26~32(플래시), 33~37(Octal PSRAM). 스트래핑 주의: 0, 3, 45, 46.

| 기능 | aiglass_v1 | devkit_xiao | 비고 |
|---|---|---|---|
| CAM XCLK | 10 | 10 (내장) | 20 MHz |
| CAM PCLK | 13 | 13 | |
| CAM VSYNC / HREF | 38 / 47 | 38 / 47 | |
| CAM D0..D7 | 15,17,18,16,14,12,11,48 | 동일 | XIAO Sense와 동일 배치 (WS3가 esp32-camera 예제로 재확인) |
| CAM SIOD / SIOC (= I2C 버스) | 40 / 39 | 40 / 39 (내장) | v1: IMU(0x18)·MAX17048(0x36)·BQ25186(0x6A)와 **공유**, 카메라(OV5640 0x3C / OV2640 0x30)와 충돌 없음 |
| CAM PWDN | 46 | — | 부팅 시 LOW(카메라 켜짐) — 스트래핑 안전 |
| MIC PDM CLK / DATA | 42 / 41 | 42 / 41 (내장) | |
| USB D- / D+ | 19 / 20 | 19 / 20 | |
| TOUCH 1 / 2 / 3 | 1 / 2 / 3 (T1~T3) | 1 (T1) | 앞 → 뒤 순서 |
| 버튼 | 전원 버튼은 BQ25186 /MR (GPIO 미사용) | 2 = 버튼A(말하기), 3 = 버튼B(촬영) | devkit은 내부 풀업, 누르면 GND |
| I2S BCLK / LRCLK / DOUT | 4 / 5 / 6 | 4 / 5 / 6 | MAX98357A |
| SPI SCLK / MOSI | 7 / 9 | 7 / 9 | 두 OLED 공유, **클럭 ≤ 8 MHz**(왼쪽 배선 길이) |
| OLED DC | 8 | 8 | 공유 |
| OLED CS_L / CS_R | 43 / 44 | 43 / 44 | |
| OLED RST | 21 | — (RC 리셋 10 kΩ/1 µF) | v1 공유 리셋 1회 |
| 촬영 LED | **0, 액티브 LOW** (3V3 → 1 kΩ → LED → GPIO0). 부팅 시 풀업 상태라 LED 꺼짐·스트래핑 안전 | XIAO 사용자 LED(GPIO21, 액티브 LOW) | ※ devkit에서 GPIO21은 SD CS와도 공유 |
| IMU INT | 사용 안 함(I2C 25 Hz 폴링) | — | GPIO0 스트래핑 회피 |

- devkit에서 GPIO7/8/9는 XIAO의 microSD와 공유 → SD 카드 넣지 말 것
- 펌웨어의 보드 프로필은 `components/aiglass_bsp/boards/<profile>.h` 한 곳에서만 핀을 정의

## 5. 전원 예산 (aiglass_v1, 추정)

| 상태 | 전류 (배터리 측) |
|---|---|
| 꺼짐(ship mode) | < 10 µA |
| 대기(화면 꺼짐, Wi-Fi 끊김, IMU 감시, 라이트슬립) | 2~4 mA |
| 대시보드 표시(Wi-Fi modem sleep 연결 유지) | 30~45 mA |
| 녹음+업로드 | 110~140 mA |
| 카메라 촬영+업로드 | 200~250 mA (2~3 초) |
| 피크(Wi-Fi TX + 카메라 + 스피커) | ≈ 450 mA |

- 배터리 2 × 250 mAh = 500 mAh. 일반 사용 평균 ≈ 45~55 mA → **9~11 시간**, 대기 ≈ 5 일
- Wi-Fi 정책: 화면 꺼진 지 2분 지나면 Wi-Fi 끊고 라이트슬립, 터치/고개 들기에 재연결(< 2 초, 채널·BSSID 캐시)

## 6. 기구·광학 (WS2 기준값)

- 형태: 일반 뿔테/웰링턴형, **접히는 3마디 힌지**(프레임 위·아래 + 다리 가운데), 핀 = 황동 파이프 Ø3.0/2.4, 배선은 핀 속 → 가운데 옆창(Ø2)으로 다리 진입(비틀림만 발생)
- 다리 두께 7.0 mm / 높이 14 mm, 마이크 구멍은 다리 바깥면 아래(PCB 기준 x = 23.4 mm, 아래 변에서 2.0 mm, v1.10 최종 배치)
- 도수: 앞 렌즈는 안경원 가공 홈 방식(DXF 제공) + 광학컵 뒤 클립식 도수 인서트(`rx_insert.stl`) — 필요할 때만
- 광학 포드: 좌우 대칭(`mirror()` 재사용), 위 광학 확정안. 상하·좌우 ±1.5 mm 정렬 조정 + 소프트웨어 픽셀 오프셋
- IPD 58~70 mm 파라미터(기본 63)
- 카메라: **오른쪽 다리 앞쪽 '코'**(힌지 앞으로 연장된 블록, 펼치면 포드 바깥면에 붙음) 앞면 — DVP 배선이 힌지를 지나지 않음. 국부 단면 10 × 14 mm(FPC 12 mm 폭 때문에 내부 높이 12.4). **촬영 LED 필수**(카메라 옆)
- 오른쪽 다리: 메인 PCB, 마이크 구멍(앞쪽 아래), 스피커 구멍(귀 쪽), 터치 영역 표시(살짝 오목한 점 3개), USB-C(다리 끝 아래), 전원 버튼
- 귀걸이부(좌우): 배터리, 팽창 여유 0.5 mm, 열 차단 공기층 ≥ 1.5 mm
- 출력: **출력 대행 전용**(JLC3DP MJF PA12 기본 — 튼튼·가벼움, 외관 매끈함이 더 필요하면 SLA 레진). 출력비를 BOM에 포함, 부품 수·부피 최소화. MJF/SLA 설계 규칙(최소 벽 두께, 공차, 이스케이프 홀)만 준수 — 사출 금형 규칙은 불필요
- 전 부품 OpenSCAD 파라메트릭, STL + 렌더 이미지. devkit용 프레임은 만들지 않음(책상 지그용 간단한 2D 도면 정도만 선택)

## 7. 소프트웨어: AiGlass OS (펌웨어)

```
┌──────────────────────────────────────────────────────────────┐
│ main/ app (WS4)  : 상태머신, UI(hud_gfx 1bpp 렌더러), 제스처    │
│ components/aiglass_ai (WS4) : claude, stt, tts 클라이언트       │
├──────────────────────────────────────────────────────────────┤
│ components/aiglass_sys (WS3): 설정(NVS), Wi-Fi·프로비저닝 웹,   │
│   OTA, 전원관리, 이벤트버스, 로그, 시간(SNTP)                   │
│ components/aiglass_bsp (WS3): 보드 프로필, 디스플레이 ×2,        │
│   카메라, 마이크, 스피커, 터치, IMU, 배터리, LED                │
├──────────────────────────────────────────────────────────────┤
│ ESP-IDF v5.x (FreeRTOS), esp32-camera, esp_http_client         │
│ (TLS, 인증서 번들), cJSON, esp_https_ota                        │
└──────────────────────────────────────────────────────────────┘
```

- 언어: C (ESP-IDF). Claude 호출은 **REST(HTTPS + SSE 스트리밍)** 직접 구현 — C용 공식 SDK가 없음
- UI 렌더링: **LVGL 미사용**. WS4의 자체 1bpp 렌더러 `hud_gfx`(128×64 SSD1306 page 형식 프레임버퍼에 직접 그림 → `bsp_display_flush`). 기기와 PC 시뮬레이터가 픽셀 단위로 같은 화면
- PC 시뮬레이터(WS4): Mock BSP + hud_gfx로 PC에서 UI·상태머신 실행, 화면을 PNG로 저장, 호스트 단위테스트
- 빌드: `idf.py set-target esp32s3`, 보드 선택 Kconfig `AIGLASS_BOARD_AIGLASS_V1 | AIGLASS_BOARD_DEVKIT_XIAO`. Docker(`espressif/idf`)로 재현 가능한 빌드. ESP-IDF 버전은 WS3가 웹으로 최신 안정판 확인 후 고정
- 배포: 사용자는 **웹 브라우저 플래셔(ESP Web Tools)** 또는 `esptool.py`로 `aiglass-<board>-<ver>.bin` 한 번에 굽기. 이후 OTA
- 파티션(16 MB): `nvs`, `otadata`, `ota_0`(4 MB), `ota_1`(4 MB), `storage`(폰트·효과음·웹 UI, LittleFS). devkit XIAO는 8 MB 플래시 → WS3가 devkit용 파티션 별도 정의
- 보안: NVS·Flash 암호화는 끔(본인 사용, 재플래시 편의 우선 — 원하면 켜는 방법만 문서화). API 키는 NVS 저장, 웹 설정 페이지는 키를 다시 보여주지 않음

### 7.1 설정 (NVS 네임스페이스 `aiglass`) — WS3 소유, WS4 읽기

| 키 | 타입 | 기본값 |
|---|---|---|
| `wifi.N.ssid`, `wifi.N.pass` (N=0..4) | str | — |
| `ai.key` | str | — (Anthropic API 키) |
| `ai.model` | str | `claude-opus-5-5` |
| `ai.effort` | str | `low` |
| `ai.lang` | str | `ko` |
| `ai.sys` | str | "" (비면 기본 프롬프트) |
| `stt.provider` / `stt.key` | str | `openai` / — |
| `tts.provider` / `tts.key` | str | `none` / — (`openai`, `google` 선택) |
| `disp.mode` | str | `binocular` (`left`/`right`) |
| `disp.bright` | u8 | 128 (상한 200) |
| `disp.L.mirror`,`disp.L.rot`,`disp.L.dx`,`disp.L.dy` | u8/i8 | **1**,0,0,0 |
| `disp.R.mirror`,`disp.R.rot`,`disp.R.dx`,`disp.R.dy` | u8/i8 | **0**,0,0,0 (반사 2번이라 오른쪽은 거울상 아님, rot는 조립 후 정렬 메뉴로 확인) |
| `aud.vol` | u8 | 50 (상한 80) |
| `pwr.autooff` | u16 분 | 30 |
| `cam.keep` | u8 | 0 (사진 보관 안 함) |

| `sys.tz` | str | `KST-9` |
| `ota.url` | str | — |
| `sys.setup` | u8 | 0 (설정모드 진입 플래그) |

(모든 키가 NVS 15자 제한 이하라 **축약 없음**. 목록은 `firmware/components/aiglass_sys/CONFIG_KEYS.md`)

- 웹 설정(프로비저닝): 처음 켜거나 메뉴 "설정모드"에서 SoftAP `AiGlass-XXXX`(WPA2, 화면에 비번 표시) + 캡티브 포털 `http://192.168.4.1` → Wi-Fi·키·설정 입력. 일반 Wi-Fi에서도 `http://aiglass.local`(mDNS, 화면 PIN 확인)로 접근
- API(헤더 `components/aiglass_sys/include/aiglass_cfg.h`): `const char *cfg_get_str(const char *key, const char *def)`, `int32_t cfg_get_int(const char *key, int32_t def)`, `esp_err_t cfg_set_str/cfg_set_int(...)`, 변경 시 `CFG_CHANGED` 이벤트. 앱 쪽 키 이름은 WS4의 `main/app/app_keys.h` 한 곳에서 `CONFIG_KEYS.md` 축약 키에 맞춤

### 7.2 이벤트 (esp_event, base `AIGLASS_EVT`) — WS3 발행, WS4 구독

`TOUCH_TAP(pad)`, `TOUCH_DOUBLE(pad)`, `TOUCH_LONG_START(pad)`, `TOUCH_LONG_END(pad)`, `TOUCH_SWIPE_FWD`, `TOUCH_SWIPE_BACK`, `HEAD_UP`, `HEAD_DOWN`, `WORN`, `REMOVED`, `BATT_LOW(pct)`, `BATT_CRITICAL`, `CHARGING(bool)`, `WIFI_UP`, `WIFI_DOWN`, `CFG_CHANGED`, `OTA_AVAILABLE`, `POWER_OFF_REQUEST`
- enum 끝에 추가(기존 순서 불변): `SETUP_STARTED`, `SETUP_STOPPED`, `TIME_SYNCED`, `OTA_PROGRESS(value=%)`
- 헤더 `components/aiglass_sys/include/aiglass_events.h`: `ESP_EVENT_DECLARE_BASE(AIGLASS_EVT);` + `typedef enum { AIGLASS_EVT_TOUCH_TAP, AIGLASS_EVT_TOUCH_DOUBLE, … } aiglass_evt_id_t;` (위 이름 앞에 `AIGLASS_EVT_` 접두사, 위 순서 그대로), 이벤트 데이터 `typedef struct { int32_t pad; int32_t value; } aiglass_evt_data_t;` (pad = 터치 패드 번호, value = 배터리 %·bool 등)
- devkit 매핑: 버튼A 누름/뗌 = `TOUCH_LONG_START/END(0)`, 버튼B = `TOUCH_DOUBLE(0)`, 터치 T1 탭 = `TOUCH_TAP(0)`, T1 길게(2초) = `TOUCH_SWIPE_FWD`(메뉴 진입용)

### 7.3 BSP API (WS3 구현, WS4 사용) — `aiglass_bsp.h`

```c
esp_err_t bsp_init(void);
/* 디스플레이: 128x64 1bpp 프레임버퍼 한 장을 양안에 출력. 눈별 mirror/rot/dx/dy, mode는 내부 처리 */
#define BSP_DISP_W 128
#define BSP_DISP_H 64
esp_err_t bsp_display_flush(const uint8_t *fb_1bpp /* 128*64/8 bytes, SSD1306 page 형식 */);
esp_err_t bsp_display_set_brightness(uint8_t level);   /* 상한 200 클램프 */
esp_err_t bsp_display_power(bool on);
/* 카메라 */
esp_err_t bsp_camera_capture_jpeg(uint16_t max_side, uint8_t quality, uint8_t **out, size_t *len); /* PSRAM 버퍼, 호출자가 free */
/* 오디오: 16 kHz mono S16 */
esp_err_t bsp_mic_start(void);
size_t    bsp_mic_read(int16_t *buf, size_t samples, TickType_t timeout);
esp_err_t bsp_mic_stop(void);
esp_err_t bsp_speaker_play_pcm(const int16_t *pcm, size_t samples, uint32_t rate);
esp_err_t bsp_speaker_play_sound(const char *name);     /* "start","ok","error","shutter" (storage 파티션) */
esp_err_t bsp_speaker_set_volume(uint8_t pct);          /* 상한 80 */
/* 기타 */
int       bsp_battery_percent(void);                    /* -1 = 알 수 없음 */
bool      bsp_is_charging(void);
float     bsp_temperature_c(void);                      /* 칩 온도 */
esp_err_t bsp_led_capture(bool on);                     /* 촬영 LED */
void      bsp_power_off(void);                          /* v1: BQ25186 I2C ship mode 명령, devkit: 딥슬립 */
/* raw 입력 — aiglass_sys 전용(앱은 쓰지 말고 §7.2 이벤트 사용) */
bool      bsp_touch_pressed(int pad);
bool      bsp_button_pressed(int idx);
esp_err_t bsp_imu_read(float *ax, float *ay, float *az);
```
- 초기화 순서: `bsp_init()` → **`aiglass_sys_init()`**(lwIP의 `sys_init`과 링크 충돌을 피해 이 이름으로 확정) → 앱
- BQ25186: 부팅 시 MR_LPRESS = 5 s, 길게 누름 = ship mode. USB 연결 중에는 분리 후 ship mode 진입
- 배터리 %: MAX17048이 있으면 그 값, **없으면(DNP) 부하 모델 기반 쿨롱 카운팅 추정**(충전 완료 = 100%, BUVLO = 0%, 하한 6%, 단조 필터). `bool bsp_battery_is_estimate(void)` 추가 — UI는 추정이면 "~80%"로 표시
- BQ25186 펌웨어 설정: 충전 전류 250 mA(0.5C, Kconfig `AIGLASS_CHG_MA`), I2C 워치독 끔(6 h 안전 타이머는 유지)
- **계층 규칙**: BSP는 하드웨어만. 제스처 인식, 고개 들기, 배터리 이벤트, 전원 정책은 `aiglass_sys`가 담당(BSP → sys 의존 없음). 전체 헤더: `aiglass_bsp.h`, `aiglass_events.h`, `aiglass_cfg.h`, `aiglass_sys.h` (WS3 공개본이 기준)

### 7.4 AI API (WS4) — `aiglass_ai.h`

```c
typedef void (*ai_text_cb)(const char *chunk, void *ctx);
esp_err_t ai_claude_ask(const char *question, const uint8_t *jpeg, size_t jpeg_len,
                        ai_text_cb on_text, void *ctx, char **full_answer); /* SSE 스트리밍, 최근 3턴 기억 */
void      ai_claude_reset(void);
esp_err_t ai_stt_transcribe(const int16_t *pcm, size_t samples, char **text);  /* WAV 변환 후 업로드 */
esp_err_t ai_tts_speak(const char *text);                                   /* tts.provider=none이면 즉시 리턴 */
```
- Claude 요청: `POST https://api.anthropic.com/v1/messages`, 모델 `claude-opus-5-5`, `output_config.effort = "low"`, `stream: true`, 이미지 base64 JPEG. 거절 대비 서버측 fallback(`anthropic-beta: server-side-fallback-2026-07-01`, `"fallbacks": "default"`), `stop_reason == "refusal"` 처리. 헤더·필드는 WS4가 공식 문서로 재확인
- 시스템 프롬프트: 한국어, HUD용 2~3문장(≤ 80자 권장), 마크다운 금지

### 7.5 UX / 상태머신 (WS4)

> 아래 표는 큰 틀. **세부 제스처·화면의 기준 문서는 `firmware/main/UX.md`**(WS4, Even Realities 벤치마크 반영: 대시보드 카드, 뒤쪽 패드 길게 = 빠른 메모, 답 보기 중 탭 = 다음 쪽·두 번 탭 = 닫기 등).

| 상태 | 화면 | 입력 → 전이 |
|---|---|---|
| OFF_SCREEN | 꺼짐 | HEAD_UP 또는 TAP → DASHBOARD |
| DASHBOARD | 시간, 배터리, Wi-Fi, 마지막 답 1줄, **앱 위젯 슬롯 2개**(각 ≤ 20자, `dashboard.widget`) | 5초 무입력/HEAD_DOWN → OFF_SCREEN, LONG_START → LISTENING, DOUBLE → CAPTURE, SWIPE → MENU |
| LISTENING | 마이크 아이콘 + 레벨 | LONG_END → THINKING (최대 15초) |
| CAPTURE | 셔터음 + LED + "찰칵" 0.4초 | → LISTENING(사진+질문), 3초 내 말 없으면 기본 질문 "이게 뭐야?" |
| THINKING | 점 애니메이션 | 첫 텍스트 도착 → ANSWER |
| ANSWER | 답 텍스트(스트리밍, 자동 스크롤, SWIPE로 페이지) | TAP → 닫기, LONG_START → 후속 질문, 20초 → OFF_SCREEN |
| MENU | 앱 / 밝기 / 볼륨 / 화면 모드 / 양안 정렬 / 새 대화 / 설정 모드 / 정보 / 끄기 (이 순서) | SWIPE 이동, TAP 선택, DOUBLE 뒤로 |
| SETUP | SoftAP 이름·비번 | 설정 저장 → 재시작 |
| ERROR | 한 줄 메시지 (예: "Wi-Fi 없음", "API 키 필요") | 3초 → OFF_SCREEN |
| APP | SDK 앱이 보낸 화면(§7.6 컨테이너) | 입력은 앱으로 전달. **시스템 예약 제스처: 뒤쪽 패드(3) 길게 = 홈(앱 일시정지 → DASHBOARD), 뒤쪽 패드(3) 더블탭 = 앱 메뉴**(앱이 선언한 항목 ≤ 6개 + 시스템 공통 '홈'/'앱 종료'), 앱 연결 끊김 → DASHBOARD |

- 폰트: 한글 12 px 비트맵(Galmuri11/NanumGothic 등 OFL), 스크립트로 C 배열 변환 — 한 화면 10자 × 5줄
- 부팅 로고 0.5초, 효과음 짧고 작게
- "정렬" 메뉴: 양안 십자선 표시 → 스와이프로 dx/dy 조정 → 저장
- 열: 칩 온도 70 °C 이상이면 카메라 해상도·Wi-Fi TX 전력 낮춤, 80 °C 이상이면 경고 후 절전

### 7.6 개발자 SDK — "AiGlass Hub" (WS5, Even Realities Even Hub 벤치마킹)

목적: 사용자·개발자가 코딩으로 안경용 앱을 만들어 쓸 수 있게. **앱은 휴대폰·PC·서버에서 실행**되고, 안경은 화면·입력·마이크·카메라를 제공하는 "단말"로 동작(Even Hub와 같은 구조, 안경 펌웨어 안전성 유지).

- 전송(v1): 같은 Wi-Fi(또는 휴대폰 핫스팟)에서 **WebSocket** `ws://aiglass.local/sdk` (mDNS). v2: BLE GATT(휴대폰 동반 앱 경유)
- 페어링: 앱이 연결 요청 → 안경 화면에 6자리 PIN → 앱에 입력 → 토큰 발급(NVS `sdk.tok.N`, 최대 4개). 메뉴에서 연결된 앱 목록·삭제
- 프로토콜: JSON 텍스트 프레임(제어) + 바이너리 프레임(오디오 PCM 16 kHz mono S16, JPEG). 버전 필드 `v`. 정확한 메시지 스키마는 WS5가 `sdk/PROTOCOL.md`(+ JSON Schema)로 확정
  - 화면: `display.render`(컨테이너 목록 전체), `display.update`(id별 부분 갱신), `display.clear`. 컨테이너 타입: `text`(스크롤 가능), `list`(선택 이벤트), `image`(1bpp, ≤ 128×64), `progress`, `icon` — 128×64 좌표, 폰트 크기 small/normal/large
  - 입력 이벤트(안경 → 앱): `input`(tap/double/long_start/long_end/swipe_fwd/swipe_back, pad), `head`(up/down), `list.select`, `lifecycle`(foreground/background/home)
  - 장치 기능(권한 필요, 페어링 시 사용자 승인): `audio.mic.start/stop`(PCM 스트림), `camera.capture`(촬영 LED·셔터음 강제 — 끌 수 없음), `device.info`(배터리·펌웨어 버전), `notify`(시스템 알림 토스트), `ai.ask`(안경 내장 Claude 호출 프록시, 선택)
  - 화면 소유권: 한 번에 하나의 앱만 foreground. 알림·배터리 경고는 시스템이 위에 덮어씀
  - `app.menu`(앱 메뉴 항목 ≤ 6개 선언, 선택 이벤트), `dashboard.widget`(대시보드 한 줄 ≤ 20자, 앱당 1개, 슬롯 2개 — 최근 갱신 순), 런처: MENU "앱"에서 페어링·연결된 앱 선택 → 그 앱에 `lifecycle: launch`
  - `imu.start {hz ≤ 25}` / `imu.stop`: 권한 `imu`. 샘플은 **aiglass_sys가 이미 폴링하는 값을 받아 씀**(WS3가 `sys_imu_latest()` 제공) — SDK가 BSP raw 함수를 직접 호출하지 않음(계층 규칙)
- 클라이언트 라이브러리: **TypeScript/JavaScript**(브라우저·Node, 1순위 — Even Hub처럼 웹앱 개발), **Python**. 예제 앱 3개 이상(예: 텔레프롬프터, 할 일 목록, 실시간 번역 자막), API 문서
- 펌웨어 쪽 구현: `firmware/components/aiglass_sdk`(WS5) — WebSocket 엔드포인트는 WS3의 HTTP 서버에 등록(`aiglass_sys.h`가 `httpd_handle_t sys_httpd(void)` 제공), 화면 그리기는 WS4의 `hud_gfx` 사용 → **hud_gfx는 `firmware/components/hud_gfx`(WS4 소유) 컴포넌트로 분리**해서 공유. 앱 상태 전이는 WS4 상태머신의 APP 상태와 연결(`aiglass_sdk.h`의 콜백/이벤트로)
- PC 시뮬레이터(WS4 `sim/`)도 같은 SDK 서버를 `ws://localhost:8765/sdk`로 열어서 하드웨어 없이 앱 개발 가능
- 보안: 토큰 없는 연결 거부, 같은 네트워크에서만, PIN 5회 실패 시 1분 잠금

## 8. 안전 기준 (공통, 상세는 `SAFETY.md`)
- 보호회로 내장 셀(구매 시 KC·UN38.3 표기가 있는 믿을 만한 제품), 셀 팽창 여유, 충전 온도 제한(0~45 °C)
- 밝기 상한 200/255, 검정 배경, 볼륨 상한 80%, 촬영 LED는 끌 수 없음
- 하프미러·컴바이너는 아크릴 기본
- 운전 중 사용 금지 안내

## 9. 작업 분할 (v1.0)

| WS | 범위 (v1.0) | 폴더 |
|---|---|---|
| WS1 하드웨어 | aiglass_v1 **커스텀 PCB**(KiCad 회로도 + 배치·배선, DRC 통과, JLCPCB BOM/CPL), devkit_xiao 배선도(선택), aiglass_v1 단일 BOM(JLC 전체 조립·MJF·배송 포함 ≤ US$180 증명, v1.9), dimensions.md 갱신, 조립·납땜 순서 | `hardware/` |
| WS2 기구·광학 | 접이식 제품형 프레임, 버드배스/하프미러 광학 포드, 다리 내부 PCB·배터리 수납(devkit 프레임 없음), MJF PA12 STL·렌더, 광학 계산 | `mechanical/` |
| WS3 AiGlass OS 플랫폼 | ESP-IDF 프로젝트 골격, 파티션, `aiglass_bsp`(두 보드), `aiglass_sys`(설정·프로비저닝 웹·OTA·전원·이벤트), 빌드(Docker)·플래시(웹 플래셔) | `firmware/` 루트 빌드 파일, `firmware/components/aiglass_bsp`, `firmware/components/aiglass_sys` |
| WS4 앱·AI | `main/`(상태머신·UI), `components/hud_gfx`(공유 렌더러), `components/aiglass_ai`(Claude·STT·TTS), PC 시뮬레이터, 호스트 테스트 | `firmware/main`, `firmware/components/hud_gfx`, `firmware/components/aiglass_ai`, `firmware/sim` |
| WS5 개발자 SDK | §7.6: 프로토콜 명세, `aiglass_sdk` 펌웨어 컴포넌트, TS/Python 클라이언트, 예제 앱, 개발자 문서 | `sdk/`, `firmware/components/aiglass_sdk` |
| 총괄 | 명세, 통합 빌드, e2e 검증, README, 조립 가이드, 안전, 제품 소개 페이지(완성도 보여주기용) | `docs/`, `README.md` |

- 빌드 설정(WS3 `sdkconfig.defaults` 필수): `CONFIG_MBEDTLS_CERTIFICATE_BUNDLE=y`, `CONFIG_ESP_HTTP_CLIENT_ENABLE_HTTPS=y`, PSRAM 사용 + 큰 malloc은 SPIRAM 우선(`CONFIG_SPIRAM=y`, `CONFIG_SPIRAM_USE_MALLOC=y`). `aiglass_ai`는 esp_http_client, esp-tls, mbedtls를 PRIV_REQUIRES로 사용
- **ESP-IDF v5.5.6 고정**(v6.x는 esp32-camera 호환성 때문에 보류). 외부 컴포넌트 esp32-camera v2.2.0, mdns 1.15.1, littlefs는 `firmware/third_party/`에 버전 고정 사본(레지스트리 접근 없이 빌드). `third_party/`는 WS3 소유
- 콘솔은 **USB-Serial-JTAG 고정**(GPIO43/44는 OLED CS로 사용)
- 기존 `os/`(pi-gen), `app/`(Python) 산출물은 v0 보관용으로 두고 더 개발하지 않음
- 공유 트리 `firmware/`는 폴더 소유권을 지켜 쓰기 충돌 방지. 루트 `CMakeLists.txt`, `sdkconfig.defaults`, `partitions*.csv`는 WS3 소유

## 변경 이력
- v1.10 (2026-12-10): WS1 지적 반영 — 충전 목표를 250 mA 기준 0→80% 약 100분으로 정정. 메인 PCB 터치 패드 중심 x = 27.5 / 47 / 60.5 mm(8 × 6 mm, USB-C 쉘 핀·ESP32 팬아웃 비아 회피), 마이크 음향 구멍 x = 23.4 mm → temple_R 터치 점·마이크 구멍 이동(WS2). 레귤레이터 TPS63001, 마이크 SPH0641LM4H-1, 어댑터 23 × 11.5 mm
- v1.9 (2026-12-10): 사용자 결정 — 예산 US$180, 개발 키트 생략, 전부 조립, MAX17048 실장, MJF, 양안 128×64 유지
- v1.8 (2026-12-10): MAX17048 미실장 허용 + 배터리 추정, bsp_battery_is_estimate(), 충전 250 mA·워치독 끔 (WS3)
- v1.7 (2026-12-10): WS3 — 초기화 함수 `aiglass_sys_init()`. WS2 결정 반영 — 접이 거울 + 렌즈 + 하프미러 광학 확정, FOV 39.5° 대각, 무게 목표 ≤ 75 g, 돌출 0 mm, disp.R.mirror=0, 3마디 힌지, 카메라 코, PCB 88 mm, 도수 인서트
- v1.6 (2026-12-10): 사용자 명확화 "판매 안 함, 셀프 사용" → 인증·양산 원가·사출 규칙·암호화 양산 옵션 제거, 품질 기준은 유지
- v1.5 (2026-12-10): WS5 요청 반영 — 앱 메뉴(뒤쪽 패드 더블탭), 대시보드 위젯 2슬롯, MENU 앱 런처, IMU 스트림 권한(sys_imu_latest)
- v1.4 (2026-12-10): 사용자 요청 "앱 SDK (Even Realities 벤치마킹)" → §7.6 AiGlass Hub SDK, APP 상태, WS5 추가, hud_gfx 컴포넌트 분리, sys_httpd()
- v1.3 (2026-12-10): 사용자 정정 "프린터 없음" → 프레임 출력 대행·예산 포함, devkit 프레임 제거. WS1 결정 반영 — BQ25186, 전원 버튼 동작, 카메라 오른쪽 다리 앞끝, OLED 어댑터 PCB, 카메라 전원 레일
- v1.2 (2026-12-10): WS3 결정 반영 — BSP/sys 계층 분리와 raw 입력 함수, 이벤트 4개 추가, 설정 키 축약 없음+3개 추가, ESP-IDF v5.5.6 고정, third_party/, USB-Serial-JTAG 콘솔
- v1.1 (2026-12-10): WS4 요청 반영 — LVGL 제거, 자체 1bpp 렌더러 hud_gfx, `bsp_display_lvgl()` 삭제, 이벤트·설정 헤더 이름 확정, 필수 sdkconfig 항목
- v1.0 (2026-12-10): 사용자 요구 "킥스타터 수준 품질" + 예산 US$150 반영. 플랫폼 Pi Zero 2 W → ESP32-S3 커스텀 PCB, OS → ESP-IDF 기반 AiGlass OS, 두 단계 하드웨어(devkit_xiao / aiglass_v1), 터치·IMU·연료게이지·충전IC 추가, TTS 기본 끔. (v0.x 이력은 보관 문서 참조)
