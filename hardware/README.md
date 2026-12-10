# AiGlass 하드웨어 (aiglass_v1)

오른쪽 안경다리에 들어가는 커스텀 PCB, 양쪽 OLED 어댑터 PCB, 그리고 한 대를 만드는 데 필요한 부품 전체입니다.
명세 기준: [`docs/ARCHITECTURE.md`](../docs/ARCHITECTURE.md) v1.10 (예산 US$180, 개발 키트 생략, 기판 부품 전부 JLC 조립, MAX17048 실장, 프레임 MJF PA12, 양안 128×64).
조립 전체 흐름은 [`docs/BUILD_GUIDE.md`](../docs/BUILD_GUIDE.md), 안전 수칙은 [`docs/SAFETY.md`](../docs/SAFETY.md)를 먼저 보세요.

## 폴더

| 경로 | 내용 |
|---|---|
| `aiglass_v1/aiglass_v1.kicad_pro`, `.kicad_sch`, `.kicad_pcb` | KiCad 7 프로젝트(회로도 + 패널 PCB: 메인 88 × 11 mm + OLED 어댑터 23 × 11.5 mm × 2) |
| `aiglass_v1/aiglass_v1_schematic.pdf` | 회로도 PDF |
| `aiglass_v1/jlcpcb/aiglass_v1_gerbers.zip` | **JLCPCB에 올릴 거버·드릴 zip** |
| `aiglass_v1/jlcpcb/aiglass_v1_bom_jlc.csv` | JLC 조립용 BOM (LCSC 부품번호 포함) |
| `aiglass_v1/jlcpcb/aiglass_v1_cpl_jlc.csv` | JLC 조립용 부품 좌표(CPL) |
| `aiglass_v1/drc_report.txt` | KiCad DRC 결과 |
| `aiglass_v1/render_*.png` | 층별 미리보기 |
| `aiglass_v1/tools/` | 배치·배선·GND 연결·거버/BOM 생성 스크립트(KiCad 7 Python) |
| `dimensions.md` | 프레임 설계(WS2)용 치수: PCB 외형, 커넥터·패드 위치, 힌지 배선 |
| `devkit_xiao/` | (선택) XIAO ESP32S3 Sense 개발 키트 배선도. v1.9에서 사용자는 이 단계를 생략 |
| `archive_v0/` | 이전 Pi Zero 설계(보관용) |

## 1. 한 대 총액 (US$, 배송 포함)

추정치입니다. JLC 견적은 파일을 올리는 순간 확정되니, 주문 화면 금액이 아래 표와 많이 다르면 4절의 조정 방법을 보세요.

| 구분 | 내용 | 금액 |
|---|---|---|
| JLCPCB PCB | 4층, 1.0 mm, 94 × 38.5 mm 패널 5장, LeadFree HASL. 기본 약 7 + 소형 비아(0.15 mm 홀) 추가금 약 3 + 주문번호 제거 1.5 포함 | 약 12 |
| JLCPCB 조립(PCBA, Economic) | 2장 조립. 셋업 8.0 + Extended 부품 16종 × 3.0 = 48 + 부품 2세트 약 30 + 납땜점 약 1 | 약 87 |
| JLC3DP 프레임 출력 | MJF PA12, 필수 10개 38.6 cm³, 검정 염색 ([`mechanical/docs/PRINTING.md`](../mechanical/docs/PRINTING.md)) | 약 25 |
| JLC 묶음 배송 | PCB + PCBA + 3D 출력 한 상자(한국, Global Standard 기준) | 약 16 |
| AliExpress 부품 | 2절 표 합계(대부분 무료배송) | 약 38.5 |
| **합계** | | **약 178.5** (예산 180 이하) |

공구(인두, 멀티미터 등)는 예산 밖입니다. 남는 PCB 3장과 조립 기판 1장은 예비입니다.

여유가 약 1.5달러뿐이라, 실제 장바구니가 180을 넘으면 4절 표의 첫 번째 방법(쿠폰) → 두 번째(MAX17048 미실장) 순서로 맞추세요. JLC 금액은 공개 단가표가 없어 같은 규모 주문 사례 기준 추정입니다.

## 2. 부품표 (BOM)

### 2-1. JLC가 조립하는 부품 (기판 1장 기준)

`aiglass_v1_bom_jlc.csv`와 같은 내용입니다. "구분"의 Extended는 JLC가 부품 종류마다 약 US$3의 장착비를 받는 부품입니다.

| 부품 | 위치 | 값 / 품번 | LCSC | 구분 | 단가 약 |
|---|---|---|---|---|---|
| SoC | U1 | ESP32-S3R8 (QFN56, PSRAM 8 MB) | C2913194 | Extended | 2.6 |
| 플래시 16 MB | U2 | W25Q128JVSIQ | C97521 | Extended | 0.9 |
| 크리스털 40 MHz 10 pF | Y1 | JGHC S3240000101040 | C426988 | Extended | 0.05 |
| 칩 안테나 2.4 GHz | AE1 | Johanson 2450AT18A100E | C89334 | Extended | 0.4 |
| 충전 IC | U4 | TI BQ25186DLHR | C44639442 | Extended | 1.0 |
| 3.3 V 벅부스트 | U6 | TI TPS63001DRCR | C28060 | Extended | 1.6 |
| 인덕터 1.5 µH | L1 | FHD252012S1R5MT | C602013 | Extended | 0.1 |
| 연료게이지 | U5 | MAX17048G+T10 | C2682616 | Extended | 1.8 |
| 오디오 앰프 | U9 | MAX98357AETE+T | C910544 | Extended | 1.3 |
| 가속도계 | U10 | LIS2DH12TR | C110926 | Extended | 0.5 |
| PDM 마이크 | MK1 | Knowles SPH0641LM4H-1 | C497724 | Extended | 1.1 |
| 카메라 LDO 2.8 V | U7 | XC6206P282MR | C347374 | Extended | 0.05 |
| 카메라 LDO 1.5 V | U8 | XC6206P152MR | C56110 | Extended | 0.05 |
| USB-C | J1 | HRO TYPE-C-31-M-12 | C165948 | Extended | 0.15 |
| 카메라 FPC 24핀 | J2 | Hirose FH12-24S-0.5SH | C202112 | Extended | 0.9 |
| OLED FPC 30핀 | JA1, JB1 | Hirose FH12-30S-0.5SH | C506793 | Extended | 1.0 × 2 |
| USB ESD | U3 | USBLC6-2SC6 | C7519 | Basic | 0.1 |
| 수동소자 | C·R 59개 | 0402/0603 (CSV 참고) | C1525 외 | Basic | 0.3 (합계) |

기판 1장 부품값 ≈ US$15, 2장 ≈ US$30. JLC 부품 최소 구매 수량 때문에 약간 더 나올 수 있습니다.

### 2-2. AliExpress (한 대분)

| 품목 | 규격·검색어 | 수량 | 약 US$ |
|---|---|---|---|
| OLED 베어 패널 | "0.96 OLED 30pin SSD1306 bare panel" 128×64, **30핀 FPC 납땜 없는 패널**, 초록 권장 | 2 (+1 예비) | 5.4 |
| 카메라 | "OV5640 DVP 24pin 0.5mm FPC" 고정초점, 화각 약 70°, **FPC 길이 21 mm 이상**, 금속 접점이 커넥터 방향과 맞는 것 | 1 | 9 |
| LiPo 배터리 | "402030 3.7V 250mAh" **보호회로(PCM) 내장**, 선 출력, 0.5C 이상 충전 허용, KC 또는 UN38.3 표기 판매자 | 2 (같은 판매자·같은 제품) | 5 |
| 스피커 | 8 Ω 0.5~1 W, 약 10 × 15 × 3 mm, 선 출력 | 1 | 1.5 |
| 전원 버튼 | 3 × 4 mm 또는 3 × 6 mm 측면 택트 스위치 | 1 (+예비) | 0.8 |
| 촬영 LED | **선이 미리 달린 0603 LED**("pre-wired micro LED", 빨강). **3 V용(저항 없는 것)**을 고르세요. 12 V용은 저항이 내장돼 어둡습니다 | 2 (1 예비) | 1 |
| 연결선 | 36 AWG 에나멜·실리콘 극세선 여러 색, 30 AWG 2색(배터리용), Ø1~2 mm 열수축튜브 | 1 세트 | 3 |
| 볼록렌즈 | Ø25 mm, f = 35 mm 양볼록 | 2 | 6 |
| 하프미러 | 아크릴 하프미러(투웨이 미러) 1 mm 판 | 1 판 | 2 |
| 표면반사 거울 | front-surface mirror 1 mm 판 | 1 판 | 2 |
| 황동 파이프 | 외경 3.0 / 내경 2.4 mm, 길이 30 mm 이상 | 1 | 1 |
| 나사·와셔 | M2 × 4 셀프탭 6개, M2 DIN9021 와셔 4개 | 1 세트 | 1.5 |
| **합계** | | | **약 38.5** |

## 3. JLCPCB 주문 방법

1. [jlcpcb.com](https://jlcpcb.com) → "Order now" → `aiglass_v1_gerbers.zip`을 올립니다.
2. 설정
   - Layers **4**, PCB Thickness **1.0 mm**, Dimensions는 자동(94 × 38.5 mm), PCB Qty **5**
   - Surface Finish: **LeadFree HASL 기본**(1절 총액 기준). ENIG는 선택(추가금)으로, 0.4 mm 피치 칩 납땜 평탄도가 조금 더 좋지만 예산 여유가 있을 때만 고르세요
   - **Min via hole size/diameter: 0.15 mm / (0.25~0.35 mm)** 선택. 이 기판은 0.35/0.15 mm 비아를 씁니다
   - Impedance control 없음, Layer stackup은 기본(JLC04101H-7628 계열)
   - "Remove Order Number": Specify a location 또는 유료 제거(작은 기판이라 위치 지정이 어려우니 유료 옵션 권장, 약 $1.5)
3. **PCB Assembly** 켜기 → **Economic**, Assembly Side **Top**, Qty **2**, Tooling holes "Added by Customer"(패널에 이미 있음)
4. BOM에 `aiglass_v1_bom_jlc.csv`, CPL에 `aiglass_v1_cpl_jlc.csv`를 올립니다. CPL 좌표는 거버와 같은 원점(KiCad 페이지 원점, Y는 음수)이라 미리보기에서 부품이 통째로 밀리지 않습니다.
5. 부품 확인 화면에서 모든 줄이 체크되어 있는지 봅니다. 재고 없음이 뜨면 같은 값·같은 크기로 바꿔 고르면 됩니다(수동소자). IC가 재고 없으면 주문을 미루고 알려 주세요.
6. **부품 방향 미리보기**에서 1번 핀 표시(점)가 실크의 1번 표시와 맞는지 봅니다. 특히 U1(ESP32), U4, U6, U9, U10, J1, J2, JA1, JB1. 틀어진 것은 그 화면에서 90°씩 돌려 맞춥니다.
7. 장바구니에서 JLC3DP 출력물과 같이 결제하면 배송이 합쳐집니다. 배송은 Global Standard Direct Line(약 1~2주)이 가장 쌉니다.

## 4. 금액이 표보다 많이 나오면

| 방법 | 줄어드는 금액 |
|---|---|
| JLC 신규 가입·PCBA 쿠폰 적용 | 쿠폰 금액만큼 |
| MAX17048 미실장(BOM에서 U5 줄 삭제. 펌웨어가 부하 모델로 % 추정) | 약 −5 |
| 프레임 출력을 MJF 대신 SLA 레진으로(다리는 휠 수 있어 비추천) | 약 −15 |
| 손납땜 변형(부록 A) | 약 −9 |

## 5. 배선 표 (기판 밖 연결)

메인 PCB 앞끝의 힌지 패드 H1~H10(1.0 mm 피치, 위에서 아래로)과 기타 패드입니다.

**OLED 선은 이어 붙이기(데이지 체인) 방식입니다.** H3~H8은 각각 선 한 가닥만 힌지를 지나 오른쪽 어댑터 WB 패드에 붙고, 같은 WB 패드에서 두 번째 선이 브로우 채널을 따라 왼쪽 어댑터 WA로 이어집니다. 그래서 오른쪽 힌지를 지나는 선은 H1~H10 열 가닥(36 AWG 8 + 30 AWG 2)뿐입니다. 위치는 [`dimensions.md`](dimensions.md)에 있습니다. 어댑터 A = 왼쪽 눈, B = 오른쪽 눈입니다.

| 메인 PCB 패드 | 신호 | 연결 대상 | 선 |
|---|---|---|---|
| H1 | VBAT | 왼쪽 배터리 + | 30 AWG 빨강 |
| H2 | GND | 왼쪽 배터리 − | 30 AWG 검정 |
| H3 | 3V3 | WB1 → WA1 (O3V3) | 36 AWG |
| H4 | GND | WB2 → WA2 | 36 AWG |
| H5 | OLED_SCLK | WB3 → WA3 | 36 AWG |
| H6 | OLED_MOSI | WB4 → WA4 | 36 AWG |
| H7 | OLED_DC | WB5 → WA5 | 36 AWG |
| H8 | OLED_RST | WB6 → WA6 | 36 AWG |
| H9 | OLED_CS_L | WA7 (왼쪽만, WB7에는 연결하지 않음) | 36 AWG |
| H10 | OLED_CS_R | WB7 (오른쪽만) | 36 AWG |
| BT1 / BT2 | VBAT / GND | 오른쪽 배터리 + / − | 30 AWG |
| SP1 / SP2 | SPK+ / SPK− | 스피커 | 36 AWG |
| SW1 / SW2 | 전원 버튼 | 택트 스위치 양쪽(극성 없음) | 36 AWG |
| LD1 / LD2 | LED 애노드(+) / 캐소드(−) | 선이 달린 촬영 LED의 빨강(+) / 검정(−) 선(1 kΩ 직렬 저항은 기판에 있음) | — |
| J2 | 카메라 | OV5640 FPC (접점 면은 실크 표시대로) | — |
| JA1 / JB1 | OLED | 각 어댑터에 OLED 패널 FPC | — |

### 테스트 패드와 BOOT 패드 (기판 바깥면, x 5~16 mm)

| 패드 | 신호 | 용도 |
|---|---|---|
| TP4 | GPIO0 (**BOOT**) | 펌웨어 굽기가 안 될 때: 핀셋으로 TP4를 TP7(GND)에 대고 있는 채로 USB-C를 꽂으면 다운로드 모드로 켜집니다. 꽂은 뒤 떼면 됩니다 |
| TP5 | CHIP_PU (리셋) | TP7에 잠깐 대면 리셋 |
| TP6 | 3V3 | 3.3 V 확인 |
| TP7 | GND | 기준 |
| TP8 | VSYS | 충전 IC 출력(시스템 전원, 3.5~4.6 V 범위) |
| TP9 | CHG_INT | 충전 IC 인터럽트(점검용) |

ESP32-S3 내장 USB를 쓰므로 보통은 BOOT 패드 없이도 웹 플래셔가 자동으로 다운로드 모드에 들어갑니다.

두 배터리는 **병렬**(H1–H2와 BT1–BT2가 기판 안에서 연결)입니다. 연결 전 두 셀 전압을 0.05 V 이내로 맞추세요([`SAFETY.md`](../docs/SAFETY.md) 1절).

## 6. 조립·납땜 순서

모든 칩은 JLC가 납땜해 오므로, 사용자가 하는 납땜은 선 연결뿐입니다.

1. **받자마자 점검**: 루페로 U1·U4·U6 주변 납땜 다리(쇼트)를 봅니다. 멀티미터로 3V3–GND, VSYS–GND, VBAT–GND 저항이 수백 Ω 이상인지 확인합니다(테스트 패드 TP6 3V3, TP7 GND, TP8 VSYS는 기판 바깥면에 있음).
2. **패널에서 분리**: 마우스바이트(작은 구멍 줄)를 니퍼로 끊고, 남은 돌기를 줄로 다듬습니다. 메인 기판 가장자리를 너무 깎으면 안쪽 배선이 상하니 돌기만 없앱니다.
3. **USB만 연결해 1차 확인**: 배터리 없이 USB-C를 꽂고 TP6가 3.3 V(±0.1)인지 봅니다. 정상이면 펌웨어를 굽습니다([`BUILD_GUIDE.md`](../docs/BUILD_GUIDE.md) 3절).
4. **OLED 패널 → 어댑터**: FPC를 끝까지 넣고 잠금 레버를 닫습니다.
5. **임시 배선(약 25 cm)**: 5절 표대로 H3~H10 → 어댑터 WA/WB, 스피커, 버튼, LED를 납땜합니다. 인두 330~350 °C, 패드에 플럭스를 바르고 선 끝을 먼저 예비 납땜한 뒤 1~2초에 붙입니다.
6. **카메라 FPC** 연결 → 책상 위 동작 확인(BUILD_GUIDE 3절 표).
7. **배터리**: USB를 빼고, 두 셀 전압이 0.05 V 이내인지 확인한 뒤 **한 가닥씩** BT1→BT2, H1→H2 순서로 납땜하고 바로 열수축튜브로 덮습니다. +/− 반대로 붙이면 보호회로가 막아도 충전 IC가 손상될 수 있으니 두 번 확인합니다.
8. **프레임 조립 때 최종 배선**: 힌지를 통과할 길이로 다시 자르고, 루프 여유 15 mm를 남깁니다.

### 충전

- 충전 IC(BQ25186)는 펌웨어가 켜질 때 **250 mA(2 × 250 mAh = 0.5C)**로 설정하고 I2C 워치독을 끕니다(6시간 안전 타이머는 유지). 따라서 배터리는 **0.5C 이상 충전을 허용하는 보호회로 내장 셀**이어야 합니다.
- 펌웨어를 굽기 전(공장 상태)에는 IC 기본값으로 충전 전류가 아주 작습니다. 정상이니 펌웨어를 먼저 굽고 충전하세요.
- 0 → 100% 약 2시간 30분(250 mA), 0 → 80% 약 1시간 40분입니다.
- 전원 켜기: 버튼 약 2초. 끄기: 메뉴 → 전원 끄기(ship mode) 또는 버튼 5초.

## 7. 회로 요약

| 블록 | 구성 |
|---|---|
| 전원 | USB-C(5.1 kΩ CC, USBLC6 ESD) → BQ25186(전원경로, ship mode, TS/MR에 10 kΩ + 버튼) → VSYS → TPS63001(3.3 V 벅부스트, 1.5 µH) → 3V3. 카메라는 3V3 → XC6206 2.8 V(AVDD) / 1.5 V(DVDD) |
| SoC | ESP32-S3R8 + W25Q128 16 MB QSPI + 40 MHz 크리스털(12 pF ×2), CHIP_PU RC(10 kΩ/1 µF), GPIO45 풀다운, 안테나 π 매칭(0 Ω + 미실장 2개) |
| I2C (GPIO40 SDA / 39 SCL, 4.7 kΩ) | LIS2DH12 0x18, MAX17048 0x36, BQ25186 0x6A, OV5640 SCCB 0x3C |
| 디스플레이 | SPI(SCLK GPIO7, MOSI GPIO9, DC GPIO8, RST GPIO21, CS_L GPIO43, CS_R GPIO44) → 힌지 → 어댑터(SSD1306 차지펌프 1 µF ×2, VCC·VCOMH 4.7 µF, IREF 390 kΩ, BS0~2 = 4선 SPI) |
| 카메라 | OV5640 DVP 8비트, XCLK GPIO10, PWDN GPIO46(10 kΩ 풀다운), RST RC |
| 오디오 | PDM 마이크(CLK GPIO42 / DATA GPIO41), MAX98357A(I2S BCLK GPIO4, LRCLK GPIO5, DIN GPIO6, SD_MODE 680 kΩ → (L+R)/2) |
| 입력 | 정전식 터치 3패드(GPIO1~3, 기판 바깥면 8 × 6 mm), 가속도계 제스처, 전원 버튼 |

핀 배치는 [`ARCHITECTURE.md`](../docs/ARCHITECTURE.md) 4절 핀맵과 같습니다.

## 8. 설계 검증

- 회로도 ↔ 넷리스트 대조: 핀–넷 연결 370개, 불일치 0
- PCB DRC: `aiglass_v1/drc_report.txt` (KiCad 7, 2026-12-10, GND 면 채운 뒤 실행)
- 설계 규칙: 트랙 0.09 mm, 간격 0.10 mm, 비아 0.35/0.15 mm(전원 0.40/0.20), 동박–외곽 0.2 mm, JLC 4층 최소 규격 이내
- GND 면: 4개 층 모두 GND 면, 면 간격 0.10 mm, 최소 폭 0.10 mm

### 검증 결과

| 항목 | 결과 |
|---|---|
| 미배선 신호 넷 | **0** (전원·신호 넷 전부 연결) |
| 간격·구멍 간격·외곽 간격 위반 | **0** |
| 메인 기판 GND | **한 덩어리**(4층 면 + 비아). ESP32 바닥 GND 패드는 안쪽 층 출구 4곳 + 비아로 연결 |
| DRC "미연결" 2건 | 의도된 것. OLED 어댑터 2장의 GND는 다른 기판이라 KiCad가 따로 보고, 실제로는 5절 배선(H 패드 ↔ WA/WB)으로 연결 |
| DRC 코트야드 겹침 1건 | L1(인덕터)–U6(TPS63001) 여유 테두리끼리 겹침. 실제 부품 몸체 사이는 약 0.5 mm 떨어져 있어 JLC 조립에 문제 없음 |
| DRC 실크 경고 10건 | 실크가 외곽·마스크에 걸침. JLC가 자동으로 잘라 내므로 기능 영향 없음 |
| 거버 | 13개 파일(동박 4층, 마스크·실크·페이스트 앞뒤, 외곽, PTH/NPTH 드릴), 비아는 덮개(tented) 처리 |
| JLC 조립 파일 | 부품 좌표 66개, BOM 31줄, LCSC 번호 누락 0 (C10·C11은 안테나 정합용 빈자리) |
| 규모 | 비아 425개, 트랙 1,849개, 최소 트랙 0.09 mm |

참고: C7(ESP32 3.3 V 디커플링) GND 비아는 패드 가장자리에 걸쳐 있습니다(0.15 mm 홀이라 납 빨림은 무시할 수준). C5·C6·C15 GND는 기판 윗변을 따라가는 0.1 mm GND 선으로 C7 비아에 묶여 있습니다.

배선·정리 스크립트(넷리스트 단일 소스, 라우터, GND 연결 도구)는 `aiglass_v1/tools/`에 있습니다. 넷리스트를 바꿀 때는 `tools/netlist.py`부터 고치세요.

## 부록 A. 손납땜 변형 (선택, 약 −US$9)

JLC 조립에서 U7, U8, AE1, L1을 빼고(BOM에서 해당 줄 삭제) AliExpress에서 사서 직접 납땜하는 방법입니다. 기본안은 아닙니다.
L1이 없으면 3.3 V가 나오지 않으므로 **L1부터 납땜 → USB 연결 → TP6가 3.3 V인지 확인** → U7·U8 → AE1 순서로 합니다. SOT-23과 2핀 칩은 가는 팁 인두와 플럭스로 초보도 할 수 있습니다.
