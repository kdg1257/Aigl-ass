# AiGlass — 전체 아키텍처 & 인터페이스 명세 (v0.4)

> 이 문서가 모든 작업 쓰레드의 **단일 기준(source of truth)** 입니다.
> 변경이 필요하면 직접 고치지 말고 설계 총괄 쓰레드("AI 안경 전체 설계와 통합")에 요청하세요.
> 변경 시 하단 "변경 이력"에 기록합니다.

## 1. 제품 개요

- **양안(두 눈) 모노크롬 시스루 HUD**(초록 또는 흰색 단색, Even Realities G2 느낌) + 전면 카메라 + 마이크 + 스피커를 갖춘 DIY AI 안경
- 예산이 넘치면 단안(오른쪽)으로 축소 — 하드웨어·코드 모두 `display.mode = "right"` 설정만으로 단안 동작 가능해야 함
- 사용 흐름: 버튼 누르고 말하기 → 음성 인식 → (선택) 사진 촬영 → Claude(비전 LLM)에게 질문 → 답을 HUD 텍스트 + 음성으로 출력
- 네트워크: Wi-Fi (집 공유기 또는 휴대폰 핫스팟). 휴대폰 전용 앱은 v1 범위 밖
- 목표: 무게 ≤ 95 g, 사용시간 ≥ 2 시간(일반 사용)
- **예산: 하드웨어 총액 US$100 미만** (AliExpress 기준가, 배송비 포함 목표). 3D 프린터·공구·납땜 장비, Claude/STT API 사용료는 별도

### 1.1 사용자 확정 사양 (2026-12-10, 사용자가 "기본값으로" 승인)
- 도수 안경 **안 씀** → 프론트에 도수 렌즈 홈 불필요 (평면 보호 렌즈 홈은 선택)
- 3D 프린터 **있음**, 재료 **PETG**
- 구매처 **AliExpress** 기준 (국내가는 참고용으로만 병기)
- 음성 인식(STT) **클라우드 API** (기본 provider `openai`), 음성 출력(TTS) **오프라인 espeak-ng** (기계음, 무료)
- 동공간 거리(IPD) **63 mm** 기본, 파라미터로 조정

## 2. 핵심 부품 결정 (확정)

| 블록 | 선택 부품 | 인터페이스 | 비고 |
|---|---|---|---|
| 메인 보드 | Raspberry Pi Zero 2 W (RP3A0, 512 MB) | — | 65 × 30 × 5 mm, M2.5 홀 58 × 23 mm |
| 디스플레이 ×2 | 0.96" 모노 OLED 128×64, **SSD1306, 7핀 SPI 모듈** (색: 초록 있으면 초록, 없으면 흰색) | SPI0 CE0(왼쪽) / CE1(오른쪽) | 활성영역 ≈ 21.7 × 10.9 mm, 검정=투명이라 HUD에 유리. 모듈 ≈ 27 × 27 mm |
| 광학 ×2 | 볼록렌즈(Ø 20~25 mm, f = 30~45 mm, 예: 카드보드 VR 렌즈 세트) + 45° 하프미러(빔스플리터 유리 25 × 25 × 1 mm, 50R/50T 또는 30R/70T) | — | 디스플레이를 초점거리 약간 안쪽에 둬서 1~2 m 거리에 허상. 경로 접기(거울 추가)는 WS2 재량 |
| 카메라 | **OV5647 Pi Zero 전용 카메라**(5 MP, Zero용 22핀 FPC 일체형, 케이블 ≥ 15 cm) | CSI | 업그레이드 옵션: Camera Module 3 (+US$25, 오토포커스) |
| 마이크 | INMP441 I2S MEMS 마이크 모듈 | I2S (in) | |
| 스피커 앰프 | MAX98357A I2S 3 W 앰프 모듈 + 8 Ω 0.5~1 W 마이크로 스피커(≈ 15 × 11 mm) | I2S (out) | 볼륨은 소프트웨어로 제한 |
| 배터리 | 1S LiPo 3.7 V 1200 mAh (603450, 보호회로 내장) | — | ≈ 6 × 34 × 50 mm, ≈ 22 g, KC 인증품 권장 |
| 충전/승압 | IP5306 충전+5 V 승압 모듈 (USB-C 입력) | — | 대안: Adafruit PowerBoost 1000C |
| 연료게이지(선택) | MAX17048 모듈 | I2C1 | 없으면 배터리 % 표시 생략 (예산 부족 시 제외) |
| 버튼 | 6 × 6 mm 택트 스위치 3개 | GPIO | |
| 전원 | 슬라이드 스위치 (배터리 + 라인) | — | |
| 저장장치 | microSD 16 GB 이상 (A1 등급) | — | |

### 2.1 예산 추정 (WS1이 실제 링크·가격으로 검증)

| 항목 | 추정가(US$) |
|---|---|
| Raspberry Pi Zero 2 W | 15~18 |
| OV5647 Zero 카메라 | 6~9 |
| microSD 16 GB | 4 |
| SSD1306 0.96" SPI ×2 | 4~6 |
| 렌즈 ×2 + 하프미러 ×2 | 6~10 |
| INMP441 + MAX98357A + 스피커 | 4~5 |
| LiPo 1200 mAh + IP5306 + 스위치 | 6~8 |
| 버튼·전선·헤더·나사·열수축 | 3~5 |
| PETG 필라멘트(≈ 60 g) | 2 |
| MAX17048(선택) | 2 |
| **합계** | **≈ 52~75** (배송비 포함 < 100 목표) |

- 양안이 예산 안에 들어감 → **v1은 양안 기본**. 단안 축소 시 디스플레이·광학 1세트 절감(≈ US$5~8)
- 국내 구매(디바이스마트·엘레파츠 등)는 빠르지만 비싸서 US$100을 넘을 수 있음 → BOM에 국내/해외 가격 둘 다 표기

## 3. 시스템 블록도

```
                 ┌──────────────────── 오른쪽 다리(템플) ───────────────────┐
 [Camera Mod 3]──CSI──┐                                                    │
                      │   ┌───────────────────────┐ SPI0 CE1┌──────────┐   │
 [INMP441 mic]──I2S──►├──►│  Raspberry Pi Zero 2W │────────►│SSD1306 R │──► 렌즈 ──► 45° 하프미러 ──► 오른눈
 [MAX98357A]◄─I2S─────┤   │  (AiGlass OS)         │─┐       └──────────┘   │
                      │   └───────────────────────┘ │ SPI0 CE0 (브리지 통과)  │
                      │                             └──►[SSD1306 L]──► 렌즈 ──► 하프미러 ──► 왼눈
   └─►[Speaker]       │   └───────────────────────┘         └──────────┘   │
 [Buttons x3]──GPIO───┘         ▲ 5V                                       │
                                │                                          │
 ─── 프론트 브리지를 통과하는 케이블: 전원(5V/GND) + 왼쪽 OLED(3V3/GND/CLK/MOSI/CS0/DC/RST) ───
                                │
                 ┌──────── 왼쪽 다리(템플) — 무게 균형 ─────────┐
                 │ [LiPo 1200mAh]──[스위치]──[IP5306 충전/승압]──USB-C │
                 │ [MAX17048 (선택)]                              │
                 └────────────────────────────────────────────────┘
```

## 4. 핀맵 (확정 — Pi Zero 2 W 40핀 헤더, BCM 번호)

| 기능 | BCM GPIO | 물리 핀 | 연결 대상 |
|---|---|---|---|
| 5 V 입력 | — | 2, 4 | IP5306 5V OUT |
| GND | — | 6, 9, 14, 20, 25, 30, 34, 39 | 공통 GND |
| 3.3 V | — | 1, 17 | OLED ×2 VCC, INMP441 VDD, MAX17048 VCC |
| I2C1 SDA | 2 | 3 | MAX17048 SDA (선택) |
| I2C1 SCL | 3 | 5 | MAX17048 SCL (선택) |
| SPI0 MOSI/SCLK | 10 / 11 | 19 / 23 | **두 OLED 공유** (DIN, CLK) |
| SPI0 CE0 | 8 | 24 | 왼쪽 OLED CS |
| SPI0 CE1 | 7 | 26 | 오른쪽 OLED CS |
| OLED DC | 25 | 22 | 두 OLED DC 공유 (CS로 구분되므로 안전) |
| OLED RST | 27 | 13 | 두 OLED RST 공유 — **앱은 리셋을 한 번만** 수행(두 번째 장치는 RST 없이 초기화) |
| I2S BCLK | 18 | 12 | INMP441 SCK + MAX98357A BCLK (공유) |
| I2S LRCLK/WS | 19 | 35 | INMP441 WS + MAX98357A LRC (공유) |
| I2S DIN (mic→Pi) | 20 | 38 | INMP441 SD |
| I2S DOUT (Pi→amp) | 21 | 40 | MAX98357A DIN |
| 버튼 A: 말하기(PTT) | 5 | 29 | 버튼 → GND (내부 풀업) |
| 버튼 B: 촬영/비전 질문 | 6 | 31 | 버튼 → GND |
| 버튼 C: 메뉴/뒤로 (길게=종료) | 13 | 33 | 버튼 → GND |
| 앰프 SD(셧다운) | 16 | 36 | MAX98357A SD — **googlevoicehat 커널 드라이버가 자동 제어**(재생 시 HIGH, 정지 시 LOW). 앱은 GPIO16을 절대 잡지 않음 |
| 배터리 저전압 경고(선택) | 26 | 37 | (예약) |

- INMP441 L/R 핀 → GND (왼쪽 채널). MAX98357A GAIN 핀 미연결(9 dB) 또는 GND 연결(12 dB) — 기본은 **미연결**.
- 카메라는 CSI 커넥터 사용(GPIO 미사용).

### config.txt 필수 항목 (OS 쓰레드가 이미지에 반영)

```
dtparam=spi=on
dtparam=i2c_arm=on
dtparam=audio=off
dtoverlay=googlevoicehat-soundcard   # I2S 마이크+앰프 동시 지원 (BCM 18/19/20/21)
camera_auto_detect=1                 # Camera Module 3 자동 인식
gpu_mem=64
disable_splash=1
boot_delay=0
dtoverlay=disable-bt                 # 전력 절약(블루투스 v1 미사용)
```

## 5. 전원 예산

| 상태 | 5 V 소비전류(추정) |
|---|---|
| 대기 (Wi-Fi 연결, 화면 시계) | 150~200 mA |
| 녹음 + 업로드 | 300 mA |
| 카메라 촬영 | +250 mA (순간) |
| 스피커 출력 | +100~300 mA (볼륨 의존) |
| OLED ×2 (텍스트, 20% 픽셀) | 20~40 mA 합계 (3.3 V) |

- 평균 ≈ 300 mA @5 V ≈ 1.5 W → 1200 mAh × 3.7 V = 4.4 Wh × 효율 0.85 ≈ **2.5 시간**
- 피크 ≈ 1 A @5 V → IP5306(2.1 A) 여유 충분. 배터리 측 피크 ≈ 1.6 A → 1C 이상 방전 가능한 셀 사용
- 저전압: 앱이 배터리 ≤ 10% 시 경고, ≤ 5% 시 `systemctl poweroff`

## 6. 기구 레이아웃 (프레임 쓰레드 기준값)

- 프론트: 일반 안경 형태, 렌즈 없음(또는 도수/평면 렌즈 끼움 홈), 브리지 내부에 케이블 채널(Ø 3 mm)
- **좌/우 광학 포드**(프론트 양 끝, 눈 앞, 좌우 대칭 — OpenSCAD `mirror()`로 하나의 모듈 재사용): 기본안은 OLED를 바깥쪽(관자놀이 쪽)에 두고 코 방향을 향하게 → 렌즈 → 45° 하프미러가 동공 정면. 하프미러 중심은 시선 위 5~10°
- **양안 정렬**: 포드에 상하·좌우 ±2 mm 조정 슬롯 + 소프트웨어 픽셀 오프셋(§7.1 `offset_x/y`). 상하 어긋남은 눈 피로가 크므로 조립 가이드에 정렬 절차 포함
- 동공간 거리(IPD) 기본 63 mm, 파라미터 `ipd`로 58~70 mm 조정
- 카메라: 오른쪽 포드 바깥면(전방) 또는 브리지 중앙, 렌즈 구멍 Ø 8 mm, 사용자 시선과 평행 (WS2 결정)
- **오른쪽 템플**: Pi Zero 2 W(세로 방향으로 템플 따라), 마이크(앞쪽 아래 구멍), 앰프+스피커(귀 근처, 스피커 구멍이 귀 방향), 버튼 3개(템플 위쪽면)
- **왼쪽 템플**: 배터리, IP5306 모듈, 전원 스위치, USB-C 구멍(템플 끝 아래)
- 힌지: v1은 **고정(접히지 않음)** — 케이블 단선 방지. v2에서 접이식 검토
- 재료: PETG 권장(PLA는 여름 차 안 등에서 변형), 노즐 0.4 mm, 레이어 0.2 mm
- 모든 부품은 OpenSCAD 파라미터로 치수 조정 가능해야 함 (실제 구매 부품 실측 후 수정)

## 7. 소프트웨어 스택

```
┌───────────────────────────────────────────────────────────┐
│ aiglass 앱 (Python 3, systemd 서비스 aiglass.service)      │
│  core: 상태머신 / 이벤트버스 / 설정                          │
│  ui:   화면 렌더러 (Pillow, 128×64 모노, 한글 픽셀폰트)       │
│  ai:   llm(Claude) / stt / tts                               │
│  hal:  display / camera / audio / buttons / power            │
├───────────────────────────────────────────────────────────┤
│ 라이브러리: luma.oled, picamera2, gpiozero(lgpio), alsa-utils, │
│            anthropic(Python SDK), Pillow, httpx              │
├───────────────────────────────────────────────────────────┤
│ AiGlass OS: pi-gen 커스텀 이미지                              │
│  (Raspberry Pi OS Lite 기반, Debian trixie arm64, 데스크톱 X) │
│  - stage-aiglass: 패키지·오버레이·서비스·폰트·첫부팅 설정      │
│  - 부팅 최적화, 선택적 읽기전용 루트(overlayfs)               │
└───────────────────────────────────────────────────────────┘
```

**왜 Buildroot가 아니라 pi-gen인가**: Claude Python SDK의 의존성(pydantic-core, jiter = Rust 확장)과 picamera2/libcamera가 Raspberry Pi OS에서 공식 지원되어 안정적. Buildroot는 부팅이 빠르지만 이 의존성 빌드가 매우 어려움. 결과물은 동일하게 "플래시하면 바로 켜지는 전용 OS 이미지(.img.xz)".

### 7.1 설정 파일 (OS ↔ 앱 계약)

경로: `/boot/firmware/aiglass.toml` — 사용자가 SD카드를 PC에 꽂아 직접 편집 (FAT 파티션)

```toml
[wifi]
country = "KR"
ssid = "MyPhoneHotspot"
password = "********"
# 여러 개 필요하면 [[wifi.networks]] 배열도 허용 (OS가 처리)

[ai]
anthropic_api_key = "sk-ant-..."
model = "claude-opus-5-5"
effort = "low"              # 안경은 응답속도 우선
language = "ko"
system_prompt = ""          # 비우면 기본 프롬프트

[stt]
provider = "openai"          # "openai" | "google" | "vosk"(오프라인)
api_key = ""

[tts]
provider = "espeak"          # "espeak"(오프라인) | "openai" | "google"
api_key = ""
voice = ""

[display]
mode = "binocular"           # "binocular" | "left" | "right" (단안)
brightness = 128             # SSD1306 contrast 0~255, 상한 200 (눈 보호)

[display.left]
rotate = 0                   # 0/180 (포드 장착 방향)
mirror = true                # 하프미러 반사 때문에 좌우반전
offset_x = 0                 # 양안 정렬용 픽셀 이동 (-8 ~ 8)
offset_y = 0

[display.right]
rotate = 0
mirror = true
offset_x = 0
offset_y = 0

[audio]
volume = 60                  # 0~100, 상한 80

[power]
auto_off_minutes = 30
```

- OS 첫부팅 서비스(`aiglass-firstboot.service`)가 `[wifi]`를 읽어 NetworkManager 연결 생성. 앱은 `[wifi]` 외 섹션만 사용.
- 앱은 키가 없으면 HUD에 "설정 필요: aiglass.toml" 표시.

### 7.2 파일 시스템 계약

| 경로 | 소유 | 내용 |
|---|---|---|
| `/opt/aiglass/app/` | 앱 쓰레드 산출물, OS 쓰레드가 설치 | `aiglass` 파이썬 패키지 |
| `/opt/aiglass/venv/` | OS | `python3 -m venv --system-site-packages` (picamera2·libcamera는 apt, 나머지는 pip) |
| `/opt/aiglass/app/requirements.txt` | 앱 | pip 의존성 목록 (OS가 빌드 시 설치) |
| `/usr/share/fonts/truetype/aiglass/` | OS | 한글 폰트 (NanumGothic 또는 Noto Sans KR, OFL) |
| `/var/lib/aiglass/` | 앱 | 사진, 대화 로그 (읽기전용 모드에서도 쓰기 가능하게 OS가 처리) |
| `/etc/systemd/system/aiglass.service` | OS | `ExecStart=/opt/aiglass/venv/bin/python -m aiglass`, `User=aiglass`, `Restart=always` |
| 사용자 | OS | `aiglass` 사용자(로그인 사용자 = 서비스 사용자, 첫 로그인 시 비번 변경 강제), 그룹: `video gpio spi i2c audio` |
| `/etc/asound.conf` | OS | 하드웨어는 48 kHz / 2ch / S32_LE만 지원 → OS가 기본 PCM `default`(plug + dmix/dsnoop)와 softvol 컨트롤 `Master` 제공 |

### 7.3 오디오 계약 (OS ↔ 앱)
- 녹음: `arecord -D default -r 16000 -c 1 -f S16_LE -t wav` (포맷 변환은 ALSA plug가 처리)
- 재생: `aplay -D default <file.wav>` (임의 샘플레이트 WAV 가능)
- 볼륨: `amixer -q sset Master <0~80>%` (앱이 상한 80% 클램프)
- 앰프 켜기/끄기는 커널 드라이버가 자동으로 하므로 앱은 신경 쓰지 않음
- 기타 OS 결정: pi-gen `arm64` 브랜치(trixie arm64), cloud-init 비활성(`ENABLE_CLOUD_INIT=0`), 첫부팅 Wi-Fi는 `aiglass-firstboot`가 담당

- apt 패키지(최소): `python3-picamera2 python3-libcamera python3-venv python3-pil python3-lgpio alsa-utils espeak-ng fonts-nanum (또는 fonts-noto-cjk) network-manager`

## 8. 앱 모듈 경계 & API (앱 쓰레드 구현 기준)

패키지 이름: `aiglass` (실행: `python -m aiglass`). 모든 HAL은 **Mock 구현**을 함께 제공해서 PC에서 `AIGLASS_MOCK=1 python -m aiglass`로 실행·테스트 가능해야 함 (Mock 디스플레이는 PNG 저장 또는 Tk 창).

```python
# hal/display.py
class Display:
    WIDTH = 128; HEIGHT = 64
    def show(self, img: "PIL.Image.Image") -> None: ...   # 128x64 모드 "1"(또는 "L"→임계값), 양안 모두 같은 영상.
                                                          # 눈별 mirror/rotate/offset, mode(단안/양안)는 내부 처리
    def set_brightness(self, level: int) -> None: ...      # 0~255, 상한 200 클램프
    def off(self) -> None: ...
    def on(self) -> None: ...

# hal/camera.py
class Camera:
    def capture_jpeg(self, max_side: int = 1024, quality: int = 80) -> bytes: ...

# hal/audio.py
class Audio:
    def record(self, stop: "threading.Event", max_seconds: float = 15) -> bytes: ...  # 16 kHz mono 16-bit WAV
    def play_wav(self, wav: bytes) -> None: ...
    def beep(self, kind: str = "ok") -> None: ...  # "ok" | "start" | "error"
    def set_volume(self, percent: int) -> None: ... # 상한 80, 구현은 §7.3 (arecord/aplay -D default, amixer Master)

# hal/buttons.py
class Buttons:
    # 이벤트 이름: "a_down","a_up","b_press","c_press","c_long"
    def on(self, event: str, callback: "Callable[[], None]") -> None: ...

# hal/power.py
class Power:
    def battery_percent(self) -> "int | None": ...   # 게이지 없으면 None
    def shutdown(self) -> None: ...

# ai/llm.py
class Assistant:
    def ask(self, text: str, image_jpeg: "bytes | None" = None,
            on_text: "Callable[[str], None] | None" = None) -> str: ...  # 스트리밍 조각 콜백, 최근 대화 N턴 유지
    def reset(self) -> None: ...

# ai/stt.py
class STT:
    def transcribe(self, wav: bytes, language: str = "ko") -> str: ...

# ai/tts.py
class TTS:
    def synthesize(self, text: str) -> bytes: ...   # WAV
```

### 8.1 상태머신 / 조작

| 상태 | 화면 | 입력 → 전이 |
|---|---|---|
| IDLE | 시계, 배터리, Wi-Fi 아이콘 (최소 픽셀만 켬) | A 누름 → LISTENING / B → CAPTURE / C길게 → 종료 확인 |
| LISTENING | 마이크 아이콘 + 레벨바 | A 뗌 → THINKING (녹음 종료) |
| CAPTURE | "찰칵" 미리보기 0.5초 | 자동 → LISTENING (사진+음성 질문) — 질문 없이 A 안 누르면 "이게 뭐야?" 기본 질문 |
| THINKING | 스피너 | STT → LLM 스트리밍 시작 → ANSWER |
| ANSWER | 답 텍스트 스크롤(자동 + C로 다음 페이지), TTS 재생 | A → LISTENING(후속질문) / C → IDLE / 60초 무입력 → IDLE |
| ERROR | 오류 한 줄 | 3초 후 IDLE |

- 화면 폰트: 한글 12 px 비트맵급(예: 둥근모/Galmuri 등 OFL 픽셀 폰트 권장), 한 화면 약 10자 × 5줄. 긴 답은 LLM 프롬프트로 "HUD용 2~3문장, 짧게" 요청하고 자동 스크롤.
- 화면 절전: IDLE 60초 후 밝기 30%, 5분 후 OFF(버튼 누르면 복귀).

## 9. OS 이미지 산출물 (OS 쓰레드 기준)

- `os/pi-gen/stage-aiglass/` (pi-gen 스테이지), `os/build.sh` (Docker로 pi-gen 실행, 결과 `deploy/aiglass-os-<date>.img.xz`)
- 앱 소스는 빌드 시 `app/`을 `/opt/aiglass/app`으로 복사
- 호스트명 `aiglass`, SSH 활성(키 또는 첫부팅 시 비밀번호 변경 강제), 기본 사용자 `pi`는 만들지 않음
- 부팅 목표: 전원 → HUD 첫 화면 ≤ 25초. 초기 부팅 즉시 "부팅 중" 화면은 앱이 뜨기 전이라 v1은 생략 가능
- 선택: `aiglass-readonly` 스크립트로 overlayfs 읽기전용 전환(갑작스런 전원 차단 시 SD 손상 방지)

## 10. 안전 기준 (모든 쓰레드 공통)

- 배터리: 보호회로(PCM) 내장 셀만, 셀을 납땜 인두로 직접 가열 금지(탭/커넥터 사용), 기구에 셀 팽창 여유 0.5 mm, 날카로운 모서리 금지. 충전 중 착용 금지 안내
- 발열: Pi 하우징 통풍구, 피부 접촉면과 Pi 사이 공기층 ≥ 2 mm. CPU 70 °C 이상이면 앱이 성능 제한/경고
- 눈: 밝기 소프트웨어 상한 200/255, 흰 배경 금지(검정 배경 + 텍스트), 운전·자전거 중 사용 금지 안내
- 청력: 볼륨 상한 80%
- 개인정보: 촬영 시 화면에 표시 + 셔터음, 사진은 기본적으로 질문 후 삭제(설정으로 보관 가능)
- API 키는 SD카드 FAT 파티션에 평문 저장됨을 안내

## 11. 작업 분할 (병렬 쓰레드)

| WS | 이름 | 범위 | 산출물 경로 |
|---|---|---|---|
| WS1 | 하드웨어·회로·BOM | 회로도(KiCad 또는 SVG 배선도), 배선 표, 부품 목록(국내/해외 구매처·가격, **총 US$100 미만 검증**, 초록 SSD1306 구매 가능 여부), 전원 검증, 납땜 순서 | `/mnt/project-files/ai-glasses/hardware/` |
| WS2 | 프레임·광학 | OpenSCAD 파라메트릭 프레임(프론트, 광학 포드, 좌/우 템플, 커버), STL 내보내기, 광학 계산(초점·FOV), 출력 설정 | `/mnt/project-files/ai-glasses/mechanical/` |
| WS3 | AiGlass OS | pi-gen 스테이지, config.txt, systemd 서비스, 첫부팅 Wi-Fi 설정, 빌드 스크립트, 플래시 방법 | `/mnt/project-files/ai-glasses/os/` |
| WS4 | 앱·AI 소프트웨어 | `aiglass` 파이썬 패키지(§8 API), Mock HAL, Claude 연동, STT/TTS, UI, 테스트 | `/mnt/project-files/ai-glasses/app/` |
| 총괄 | 설계 총괄 | 이 명세, 인터페이스 조정, 최종 통합, 조립 가이드, 안전 문서, README | `/mnt/project-files/ai-glasses/docs/`, `README.md` |

### 쓰레드 간 의존성
- WS2 ← WS1: 실제 모듈 외형 치수(§2 표 기준으로 먼저 진행, WS1이 구매 링크 기준 치수표 `hardware/dimensions.md` 공유)
- WS3 ← WS4: `app/requirements.txt`, 서비스 실행 명령(§7.2 기준으로 먼저 진행)
- WS4 ← WS1: 핀맵(§4 확정), WS4 ← WS3: 설정 파일 경로(§7.1 확정)
- 각 쓰레드는 완료 시 자기 폴더에 `README.md`(무엇을 만들었고 어떻게 쓰는지) 작성

## 변경 이력
- v0.1 (2026-12-10): 최초 작성
- v0.4 (2026-12-10): WS3 요청 반영 — GPIO16은 커널 드라이버 자동 제어(앱 사용 금지), §7.3 오디오 계약(ALSA default/Master), 로그인 사용자 aiglass, cloud-init 비활성
- v0.3 (2026-12-10): §1.1 사용자 확정 사양 추가 (도수 없음, 프린터 있음·PETG, AliExpress, STT 클라우드·TTS espeak, IPD 63)
- v0.2 (2026-12-10): 사용자 요구 반영 — 예산 US$100 미만, 모노(초록) 디스플레이 허용, 양안 기본. SSD1351 → SSD1306 ×2, Camera Module 3 → OV5647 Zero 카메라, 핀맵에 CE1 추가, 디스플레이 설정·API 128×64로 변경
