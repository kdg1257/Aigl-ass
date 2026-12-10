# 배선 표 & 전선 규칙 (명세 v0.4 §4 그대로)

배선도: [wiring.svg](wiring.svg) (미리보기 [wiring.png](wiring.png)). 아래 표가 기준이고, 그림과 다르면 이 표가 맞습니다.

## 전선 색 규칙 (30 AWG 6색 키트 + 28 AWG 빨강/검정)

| 색 | 용도 | 비고 |
|---|---|---|
| 빨강 28 AWG | 5 V 전원 | 굵은 선 = 5 V |
| 빨강 30 AWG | 3.3 V | 양 끝에 흰 열수축 띠 + 펜으로 "3" 표시 |
| 검정 | GND (28 AWG = 전원 GND, 30 AWG = 신호 GND) | |
| 노랑 | 클럭: SPI SCLK, I2S BCLK | |
| 파랑 | 데이터: SPI MOSI, I2S DIN/DOUT, I2C SDA | |
| 초록 | 선택/프레임: CE0, CE1, I2S LRCLK, I2C SCL | |
| 흰색 | 제어: OLED DC/RST, 앰프 SD, 버튼 A/B/C, IP5306 KEY | 양 끝에 마스킹테이프 라벨(DC, RST, A, B …) |

- 같은 색이 여러 개인 곳(흰색 제어선 등)은 **납땜 전에 양 끝에 라벨**부터 붙입니다.
- 브리지 통과 9가닥은 나란히 두고 SCLK(노랑) 바로 옆에 GND(검정)가 오게 해서 느슨하게 꼽니다(노이즈 감소).
- 브리지 채널이 Ø 3 mm로 확정되면 왼쪽 OLED 7가닥은 PTFE 30 AWG(OD 0.5)를 쓰세요(색이 한 가지면 라벨 필수).

## 배선 표

| # | 신호 | Pi 물리핀 (BCM) | 연결 대상 | 전선 색 | 굵기 |
|---|---|---|---|---|---|
| 1 | 5 V (28 AWG) | 2 (5V), 4 (5V) | IP5306 5V OUT, MAX98357A VIN | 빨강 | 28 AWG |
| 2 | GND 전원 (28 AWG) | 6 (GND) | IP5306 GND OUT | 검정 | 28 AWG |
| 3 | 3V3 → OLED (30 AWG, '3V3' 표시) | 1 (3V3) | 왼쪽 OLED VCC, 오른쪽 OLED VCC | 빨강 | 30 AWG |
| 4 | 3V3 → 마이크/게이지 | 17 (3V3) | INMP441 VDD, MAX17048 VIN | 빨강 | 30 AWG |
| 5 | GND 왼쪽 OLED | 9 (GND) | 왼쪽 OLED GND | 검정 | 30 AWG |
| 6 | GND 오른쪽 OLED | 20 (GND) | 오른쪽 OLED GND | 검정 | 30 AWG |
| 7 | GND 마이크 (+L/R 점퍼) | 34 (GND) | INMP441 GND, INMP441 L/R | 검정 | 30 AWG |
| 8 | GND 앰프 | 39 (GND) | MAX98357A GND | 검정 | 30 AWG |
| 9 | GND 버튼 공통 | 30 (GND) | 버튼 COM(GND) | 검정 | 30 AWG |
| 10 | GND 게이지 | 14 (GND) | MAX17048 GND | 검정 | 30 AWG |
| 11 | SPI0 SCLK (공유) | 23 (GPIO11) | 왼쪽 OLED D0, 오른쪽 OLED D0 | 노랑 | 30 AWG |
| 12 | SPI0 MOSI (공유) | 19 (GPIO10) | 왼쪽 OLED D1, 오른쪽 OLED D1 | 파랑 | 30 AWG |
| 13 | SPI0 CE0 → 왼쪽 CS | 24 (GPIO8) | 왼쪽 OLED CS | 초록 | 30 AWG |
| 14 | SPI0 CE1 → 오른쪽 CS | 26 (GPIO7) | 오른쪽 OLED CS | 초록 | 30 AWG |
| 15 | OLED DC (공유) | 22 (GPIO25) | 왼쪽 OLED DC, 오른쪽 OLED DC | 흰색 | 30 AWG |
| 16 | OLED RST (공유) | 13 (GPIO27) | 왼쪽 OLED RES, 오른쪽 OLED RES | 흰색 | 30 AWG |
| 17 | I2S BCLK (공유) | 12 (GPIO18) | INMP441 SCK, MAX98357A BCLK | 노랑 | 30 AWG |
| 18 | I2S LRCLK/WS (공유) | 35 (GPIO19) | INMP441 WS, MAX98357A LRC | 초록 | 30 AWG |
| 19 | I2S DIN ← 마이크 SD | 38 (GPIO20) | INMP441 SD | 파랑 | 30 AWG |
| 20 | I2S DOUT → 앰프 DIN | 40 (GPIO21) | MAX98357A DIN | 파랑 | 30 AWG |
| 21 | 앰프 SD (드라이버 제어) | 36 (GPIO16) | MAX98357A SD | 흰색 | 30 AWG |
| 22 | 버튼 A (PTT) | 29 (GPIO5) | 버튼 A | 흰색 | 30 AWG |
| 23 | 버튼 B (촬영) | 31 (GPIO6) | 버튼 B | 흰색 | 30 AWG |
| 24 | 버튼 C (메뉴) | 33 (GPIO13) | 버튼 C | 흰색 | 30 AWG |
| 25 | I2C1 SDA (선택) | 3 (GPIO2) | MAX17048 SDA | 파랑 | 30 AWG |
| 26 | I2C1 SCL (선택) | 5 (GPIO3) | MAX17048 SCL | 초록 | 30 AWG |
추가 연결 (Pi를 거치지 않음)

| # | 연결 | 전선 | 메모 |
|---|---|---|---|
| 27 | 배터리 + (JST 빨강) → SW1 → IP5306 BAT+ | 빨강 28 AWG | SW1은 배터리 + 라인. **충전하려면 SW1 ON** |
| 28 | 배터리 − (JST 검정) → IP5306 BAT− | 검정 28 AWG | |
| 29 | IP5306 KEY → 전원버튼 → BAT−(GND) | 흰색 30 AWG | 짧게 누르면 켜짐 |
| 30 | MAX98357A OUT+ / OUT− → 스피커 +/− | 빨강/검정 30 AWG | 앰프 출력은 GND와 절대 연결 금지(BTL 출력) |
| 31 | 220 µF 캐패시터: + → Pi 핀 2, − → Pi 핀 6 | 다리 직접 | 극성 주의(띠 쪽이 −) |
| 32 | MAX17048 CELL+ → SW1 뒤 BAT+, CELL− → BAT− (선택) | 30 AWG | |
| 33 | OV5647 카메라 FPC → Pi CSI 커넥터 | FPC | 커넥터 잠금 탭을 살짝 당겨 열고 끼운 뒤 닫기 |

- Pi 5 V는 핀 2에 IP5306에서 오는 선, 핀 4에 앰프 VIN으로 가는 선을 각각 납땜(한 구멍에 두 가닥 넣지 않기).
- MAX98357A **SD 핀은 GPIO16(물리 36)에 연결. 앱(소프트웨어)이 아니라 오디오 드라이버(googlevoicehat)가 자동 제어**합니다. 3.3 V HIGH면 "왼쪽 채널" 모드라서, 소리는 왼쪽 채널(또는 양 채널 동일)로 나가야 합니다.
- MAX98357A GAIN 미연결 = 9 dB. 소리가 작으면 GAIN→GND(12 dB).
- INMP441 L/R → GND(왼쪽 채널). 이 GND는 마이크 GND 핀에서 짧게 점퍼.
- 7핀 OLED는 핀헤더를 납땜하지 말고 전선을 구멍에 직접 납땜(두께 절약).

## 전선 길이 (프레임 폭 140 mm 기준 추정, WS2 경로 확정 시 갱신)

| 구간 | 길이 | 여유 포함 컷 길이 |
|---|---|---|
| Pi → 오른쪽 OLED (7가닥) | ≈ 60 mm | 80 mm |
| Pi → 왼쪽 OLED (7가닥, 브리지 통과) | ≈ 200 mm | 230 mm |
| IP5306(왼쪽 템플) → Pi 5V/GND (브리지 통과) | ≈ 280 mm | 320 mm |
| Pi → 마이크 / 앰프 / 버튼 | 30~60 mm | 각 +20 mm |
| 앰프 → 스피커 | ≈ 20 mm | 40 mm |
