# AiGlass — 직접 만드는 AI 스마트 안경

양안 초록 HUD, 카메라, 마이크, 터치 다리를 갖춘 AI 안경입니다. 다리를 길게 누르고 말하면 Claude가 답을 눈앞에 띄워 주고, 두 번 탭하면 보이는 것을 찍어서 물어볼 수 있어요. 고개를 살짝 들면 시계·배터리·마지막 답이 뜹니다.

부품을 사서 조립만 하면 되도록 회로 기판, 3D 프레임, 전용 OS 펌웨어, 앱, 개발자 SDK까지 모두 들어 있습니다. 판매용이 아니라 **본인이 직접 만들어 쓰는 1대**를 목표로, 완성도는 펀딩 제품 수준으로 맞췄습니다.

![화면 예시](firmware/sim/shots/01_dashboard.png)

## 사양

| 항목 | 내용 |
|---|---|
| 화면 | 0.96" 128×64 모노 OLED ×2 (양안), 접이 거울 + 렌즈 + 하프미러, FOV 대각 약 39.5° |
| 두뇌 | ESP32-S3R8 (Wi-Fi, 8 MB PSRAM), 커스텀 4층 PCB |
| 카메라 | OV5640 5 MP, 촬영 LED |
| 입력 | 정전식 터치 3패드, 고개 들기(가속도 센서), 마이크 |
| 출력 | HUD 텍스트, 효과음 스피커(클라우드 음성은 선택) |
| 배터리 | 좌우 LiPo 2셀, 일반 사용 약 9~11시간, USB-C 충전 |
| 무게 | 약 69 g (최적화 시 약 65 g) |
| OS | AiGlass OS (ESP-IDF v5.5.6 / FreeRTOS), OTA 업데이트 |
| AI | Claude (`claude-opus-5-5`) 비전·대화, 클라우드 음성인식 |
| 예산 | 하드웨어 실지출 US$180 이하 (PCB 부품 전체 조립·MJF 출력 대행·배송 포함, 공구 별도) |

## 폴더

| 폴더 | 내용 |
|---|---|
| [`docs/`](docs/) | 전체 설계 명세 [`ARCHITECTURE.md`](docs/ARCHITECTURE.md), 조립 가이드 [`BUILD_GUIDE.md`](docs/BUILD_GUIDE.md), 안전 수칙 [`SAFETY.md`](docs/SAFETY.md), 검증 기록 [`E2E_REVIEW.md`](docs/E2E_REVIEW.md) |
| [`hardware/`](hardware/) | 커스텀 PCB(KiCad), 거버·BOM·CPL(JLCPCB 주문용), 치수표, 개발 키트 배선도(선택) |
| [`mechanical/`](mechanical/) | 3D 프레임(OpenSCAD 원본 + STL), 광학 계산, 출력 주문 방법, 렌더 |
| [`firmware/`](firmware/) | AiGlass OS 펌웨어, PC 시뮬레이터, 브라우저 에뮬레이터, 웹 플래셔 |
| [`sdk/`](sdk/) | 개발자 SDK "AiGlass Hub" (TypeScript / Python, 예제 앱) |
| `app/`, `os/` | 초기 라즈베리파이 버전(v0) 보관본 — 더 이상 개발하지 않음 |

## 빠른 시작

1. **하드웨어 없이 먼저 써 보기**: `firmware/sim/web`에서 `python3 serve.py` → 브라우저 에뮬레이터 ([설명](firmware/sim/web/README.md))
2. **실제 펌웨어를 가상 기기에서 돌려 보기**: `firmware/`에서 `bash tools/emulate.sh` → 가상 ESP32-S3(QEMU)에서 같은 펌웨어가 부팅되고, 브라우저 패널로 양쪽 화면·터치·고개 들기를 조작 ([EMULATOR.md](firmware/EMULATOR.md)). 부품을 사기 전에 소프트웨어를 여기서 확인합니다
3. **완성품 만들기**: PCB 조립 주문(JLCPCB) + 프레임 출력 주문(JLC3DP) + 부품 구매(AliExpress) → [조립 가이드](docs/BUILD_GUIDE.md)
4. **내 앱 만들기**: [sdk/](sdk/)

시작 전에 [안전 수칙](docs/SAFETY.md)을 꼭 읽어 주세요.
