# 병렬 작업 지시서 v1.0 (설계 총괄 → 각 쓰레드)

> **v1.9 갱신 (2026-12-10)**: 사용자 결정 — 예산 **US$180**(aiglass_v1 한 대, 배송 포함), 개발 키트 단계 생략, 기판 부품 전부 JLC 조립(DNP 없음), MAX17048 실장, 프레임 MJF PA12, 양안 128×64 유지. 아래 v1.0 지시 중 예산·devkit 관련 문구는 이 공지가 우선.

> **v1.0 전환 공지 (2026-12-10)**: 사용자가 "킥스타터 펀딩 수준 제품 품질" + 예산 US$150을 요구 → 플랫폼이 Raspberry Pi Zero 2 W에서 **ESP32-S3 커스텀 PCB + ESP-IDF 기반 AiGlass OS**로 바뀜. `docs/ARCHITECTURE.md` v1.0을 처음부터 다시 읽을 것. v0.x 기준 산출물(Pi 배선, pi-gen, Python 앱)은 보관만 하고 더 개발하지 않음.

공통 규칙
- 기준: `docs/ARCHITECTURE.md` v1.0. 인터페이스(핀, 치수, 설정 키, API, 파일 경로) 변경은 총괄 쓰레드 "AI 안경 전체 설계와 통합"에 요청
- 자기 폴더에만 쓴다. 끝나면 그 폴더에 `README.md`
- 품질 기준: "펀딩 페이지에 올릴 수 있는 제품" 수준의 완성도 — 깔끔한 외관 렌더, 재현 가능한 빌드, 문서화, 테스트. **단 판매 안 함(본인 1대 사용)** → 인증(KC/FCC/CE/UN38.3)·양산 원가·사출 금형 규칙은 다루지 않음
- 사용자 제약: 시제품 하드웨어 실지출 ≤ US$180(v1.9: aiglass_v1 한 대, 개발 키트 생략), 모노(초록 선호) 양안, 도수 없음, **프린터 없음 → 프레임은 출력 대행(JLC3DP MJF/SLA), 출력비 예산 포함**, AliExpress + JLCPCB, STT 클라우드, TTS 기본 끔
- `/mnt/project-files`는 네트워크 마운트: 경로 끝 `/`, 전체 폴더 검색 금지, 공유 파일은 쓰기 약 10초 후 다시 읽어 확인

## WS1 하드웨어 → `hardware/`
- aiglass_v1 커스텀 PCB: KiCad 프로젝트(회로도 + 배치 + 배선), DRC/ERC 통과, JLCPCB PCBA용 BOM·CPL·거버 (배선 자동화 필요 시 Freerouting 등), 4층 1.0 mm, 다리 내부 ≈ 60 × 11 mm 목표 — 크기는 WS2와 협의
- 회로: ESP32-S3R8 + W25Q128 + 크리스털 + 안테나 매칭, BQ25180 + USB-C, TPS63802, MAX17048, LIS2DH12, MAX98357A, PDM 마이크, OV5640 24핀 FPC 커넥터, OLED 30핀 FPC ×2(오른쪽 직결, 왼쪽은 프레임 관통 배선용 커넥터) + SSD1306 외부 부품, 터치 패드 3개, 촬영 LED(GPIO0 액티브 LOW), 전원 버튼, ESD 보호
- devkit_xiao 배선도(SVG) + 배선 표
- aiglass_v1 단일 BOM(JLC 전체 조립, MJF 출력, 배송 포함) ≤ US$180 증명 (v1.9)
- `dimensions.md` 갱신(베어 OLED 패널, OV5640 FPC 모듈, 배터리 후보, PCB 외곽) — WS2가 바로 쓰도록 먼저 공개

## WS2 기구·광학 → `mechanical/`
- 제품형 접이식 프레임(OpenSCAD 파라메트릭): 앞판, 좌우 대칭 광학 포드(눈썹 라인 디스플레이 → 하프미러/버드배스 컴바이너, 돌출 ≤ 15 mm, ±1.5 mm 정렬), 힌지(배선 통로), 다리(메인 PCB·터치 영역·스피커·마이크·USB-C·전원 버튼), 귀걸이부 배터리
- devkit용 프레임은 만들지 않음(출력비 절약)
- MJF/SLA 출력 규칙 준수(사출 규칙 불필요), STL + 고품질 렌더(펀딩 페이지용 각도 3~4장), 광학 계산서, 출력 대행 주문 설정(MJF PA12 / SLA 레진)

## WS3 AiGlass OS 플랫폼 → `firmware/` (루트 빌드 파일, `components/aiglass_bsp`, `components/aiglass_sys`)
- ESP-IDF 프로젝트 골격, Kconfig 보드 선택, 파티션(16 MB / devkit 8 MB), `sdkconfig.defaults`
- `aiglass_bsp`: 명세 §7.3 API, 두 보드 프로필, 듀얼 SSD1306 (LVGL 없음, bsp_display_flush), esp32-camera, PDM 마이크, I2S 스피커, 터치 제스처, IMU, 배터리, LED
- `aiglass_sys`: NVS 설정(§7.1, `CONFIG_KEYS.md`), Wi-Fi 다중 SSID + 빠른 재연결, SoftAP 캡티브 포털 설정 웹, mDNS, SNTP, OTA, 전원 정책(§5), 이벤트(§7.2)
- Docker 빌드 스크립트, 웹 플래셔(ESP Web Tools manifest), 컨테이너에서 실제 `idf.py build` 통과 확인

## WS4 앱·AI → `firmware/main`, `firmware/components/aiglass_ai`, `firmware/sim`
- 상태머신·hud_gfx UI(§7.5), 한글 비트맵 폰트 변환, 메뉴·정렬 화면
- `aiglass_ai`: Claude REST + SSE 스트리밍 + 비전(§7.4), STT(openai), TTS 옵션
- PC 시뮬레이터(hud_gfx + Mock BSP) — UI 스크린샷을 PNG로 뽑아 펀딩 페이지·문서용으로 제공
- 호스트 단위테스트(SSE 파서, JSON 빌더, 상태머신)

## WS5 개발자 SDK "AiGlass Hub" → `sdk/`, `firmware/components/aiglass_sdk`
- Even Realities Even Hub/G1 SDK 구조 조사(웹 검색) 후 벤치마킹: 앱은 휴대폰·PC에서 실행, 안경은 화면·입력·마이크·카메라 단말 (명세 §7.6)
- `sdk/PROTOCOL.md` + JSON Schema(WebSocket JSON + 바이너리), 페어링(PIN → 토큰), 권한, 화면 소유권
- 펌웨어 컴포넌트 `aiglass_sdk`: WS3 HTTP 서버(`sys_httpd()`)에 `/sdk` 등록, WS4 `hud_gfx`로 컨테이너 렌더, WS4 상태머신 APP 상태와 연동
- 클라이언트: TypeScript(npm 패키지 구조, 브라우저·Node) + Python, 예제 앱 3개 이상, API 문서, 시뮬레이터(`ws://localhost:8765/sdk`)로 하드웨어 없이 테스트, 호스트 테스트
