# 부품 목록 (BOM) — AiGlass v1 양안

> 기준: 명세 v0.4 §2, 사용자 확정(§1.1) **AliExpress 구매 기준**, 국내가는 참고용.
> 가격은 2026-12 웹 검색 기준 **추정가**(알리 상품 페이지는 자동 조회가 막혀 검색 결과·목록가로 산정). 결제 직전에 실제가를 확인하고 `bom.csv`의 값을 고치면 됩니다.
> 환율 가정 US$1 ≈ ₩1,450. 국내 참고가는 대략값(미검증).

## 결론

| 구분 | 금액 |
|---|---|
| 부품 합계 (23개 항목) | **US$ 67.60** |
| 배송비 여유분 | US$ 8.00 |
| **총액 (배송비 포함)** | **≈ US$ 75.60 (≈ ₩110,000)** → **US$100 미만 ✅ (여유 ≈ $24)** |
| 선택 항목(연료게이지·초록필터·PTFE선) 빼면 | ≈ US$ 71.00 |

- 한국 개인 수입 면세 한도(중국발 일반 물품 US$150) 이내라 관세·부가세 없음.
- 여유 $24로 할 수 있는 것: 예비 OLED·IP5306 1개씩(+$3.4), 유리 빔스플리터 플레이트로 업그레이드(+$6~10), 국내 KC 배터리로 교체(+$2), Camera Module 3(+$25, 이건 한도 초과 위험).
- 단안(오른쪽)으로 줄이면 OLED 1개·렌즈·미러 절반 → 약 −$3.

## 상세

| ID | 부품 | 수량 | 구매단위 | 추정가 US$ | 링크 | 국내 참고가 | 메모 |
|---|---|---|---|---|---|---|---|
| M1 | Raspberry Pi Zero 2 W (헤더 없음) | 1 | 1개 | 19.00 | [보기](https://www.aliexpress.com/w/wholesale-raspberry-pi-zero-2-w.html) | 디바이스마트·엘레파츠 ≈ ₩27,000~32,000 | 공식가 $15(2026 가격 동결). 알리 리셀러 $17~22. 'WH(헤더)' 말고 'W' 구매 |
| M2 | microSD 16~32 GB A1 | 1 | 1개 | 5.00 | [보기](https://www.aliexpress.com/w/wholesale-sandisk-micro-sd-32gb.html) | 쿠팡 ≈ ₩6,000~8,000 | 가품 많음 → Choice/공식스토어. 집에 있으면 0원 |
| D1 | 0.96" OLED SSD1306 7핀 SPI 흰색 | 2 | 1개×2 | 4.40 | [보기](https://www.aliexpress.us/item/3256808116625313.html) | ≈ ₩5,000~7,000/개 | 초록 0.96" SSD1306은 시판품 사실상 없음(흰·파랑·노랑파랑 2색만). **흰색** 선택, 노랑/파랑 2색 금지 |
| D2 | 초록 조명 젤 필터 시트 | 1 | 1장 | 1.50 | [보기](https://www.aliexpress.com/w/wholesale-color-gel-filter-sheet.html) | 화방/조명 ≈ ₩2,000 | 흰 OLED → 초록 HUD. 선택(빼면 흰색 HUD) |
| O1 | 양볼록 아크릴 렌즈 Ø25 f45 | 2 | 2개 | 1.60 | [보기](https://www.aliexpress.us/item/2251832697903012.html) | ≈ ₩3,000 | 10개 묶음도 저렴 → 예비용으로 좋음 |
| O2 | 투웨이 미러 아크릴 1 mm(하프미러용) | 2 | 1장(잘라서 2개) | 3.00 | [보기](http://www.aliexpress.com/w/wholesale-2-way-acrylic-mirror.html) | 아크릴 가게 ≈ ₩3,000~5,000 | 칼로 금 긋고 꺾어 25×25. 업그레이드: 유리 플레이트 빔스플리터(+$6~10). 큐브 빔스플리터($3)는 개당 ~40 g이라 비추천 |
| C1 | OV5647 Pi Zero 카메라 15 cm FPC | 1 | 1개 | 5.50 | [보기](https://www.aliexpress.us/item/3256804287635780.html) | ≈ ₩9,000~12,000 | 화각 72° 기본(120°/160° 광각도 가능, 같은 가격대) |
| A1 | INMP441 I2S MEMS 마이크 모듈 | 1 | 1개 | 1.80 | [보기](https://www.aliexpress.com/w/wholesale-inmp441.html) | ≈ ₩4,000 | 2개 묶음이면 예비용 |
| A2 | MAX98357A I2S 앰프 모듈 | 1 | 1개 | 1.10 | [보기](https://he.aliexpress.com/w/wholesale-max98357a-amp.html) | ≈ ₩4,000~6,000 |  |
| A3 | 마이크로 스피커 8Ω 1W 1511 | 1 | 2~5개 묶음 | 1.50 | [보기](https://www.aliexpress.com/w/wholesale-8ohm-1w-speaker-1511.html) | ≈ ₩1,500 |  |
| P1 | LiPo 603450 1200 mAh 3.7 V (보호회로, JST PH2.0) | 1 | 1개 | 4.50 | [보기](https://www.aliexpress.com/w/wholesale-603450-1200mah.html) | 디바이스마트 KC품 ≈ ₩7,000~9,000 | 알리 배터리는 항공특송 제한으로 일부 판매자만 한국 배송. 막히면 국내 KC품 구매(예산 +$2 내외). 1200mAh 103040(10×30×40)도 대안이나 두꺼움 |
| P2 | IP5306 충전+5V 승압 모듈 USB-C (LED 4개) | 1 | 1개 | 1.20 | [보기](https://www.aliexpress.com/w/wholesale-ip5306-type-c.html) | ≈ ₩2,500 | 2개 사두면 실수 대비 |
| P3 | SS-12D00G3 미니 슬라이드 스위치 | 1 | 10개 | 0.80 | [보기](https://www.aliexpress.com/w/wholesale-ss12d00g3.html) | ≈ ₩1,000 |  |
| P4 | 전해 캐패시터 220 µF 6.3~10 V (소형) | 1 | 10개 | 0.80 | [보기](https://www.aliexpress.com/w/wholesale-220uf-6-3v-capacitor.html) | ≈ ₩500 | Pi 5V 입력 버퍼(USB-C 꽂을 때 재부팅 방지) |
| P5 | JST PH2.0 2핀 암커넥터 + 리드선 | 1 | 10쌍 | 1.00 | [보기](https://www.aliexpress.com/w/wholesale-jst-ph2-0-2pin-cable.html) | ≈ ₩1,000 | 배터리에 인두 직접 대지 않기 위함 |
| B1 | 택트 스위치 6×6×5 mm | 4 | 20개 | 0.80 | [보기](https://www.aliexpress.com/w/wholesale-tactile-switch-6x6x5.html) | ≈ ₩1,000 | A/B/C + IP5306 전원 버튼 |
| G1 | MAX17048 연료게이지 모듈 | 1 | 1개 | 1.60 | [보기](https://www.aliexpress.com/w/wholesale-max17048.html) | ≈ ₩4,000 | 선택 — 빼면 배터리 % 표시 없음 |
| W1 | 실리콘 전선 30 AWG 6색 세트 | 1 | 1세트 | 3.50 | [보기](https://www.aliexpress.com/w/wholesale-30awg-silicone-wire.html) | ≈ ₩6,000 | 신호선(색 규칙은 wiring.md) |
| W2 | 실리콘 전선 28 AWG 빨강/검정 | 1 | 1세트 | 1.50 | [보기](https://www.aliexpress.com/w/wholesale-28awg-silicone-wire.html) | ≈ ₩2,000 | 5 V/GND 전원선 |
| W3 | PTFE 랩핑선 30 AWG(선택) | 1 | 1롤 | 1.50 | [보기](https://www.aliexpress.com/w/wholesale-30awg-wire-wrap.html) | ≈ ₩3,000 | 브리지 채널이 Ø3이면 필요. Ø4 채널이면 생략 가능 — 합계엔 포함 |
| W4 | 열수축 튜브 세트 + 캡톤 테이프 | 1 | 1세트 | 2.50 | [보기](https://www.aliexpress.com/w/wholesale-heat-shrink-tube-kit.html) | ≈ ₩3,000 |  |
| H1 | M2/M2.5 볼트·너트·인서트 세트 | 1 | 1세트 | 2.50 | [보기](https://www.aliexpress.com/w/wholesale-m2-m2-5-screw-kit.html) | ≈ ₩4,000 |  |
| H2 | PETG 필라멘트 ≈ 60 g 분 | 1 | 1kg의 6% | 1.00 | — | — | 1 kg ≈ $14 기준 환산(이미 보유) |
| SHIP | 배송비 여유분 | | | 8.00 | | | 판매자 무료배송/Choice 묶음이면 줄어듦 |
| **합계** | | | | **75.60** | | | |

## 초록색 SSD1306 구매 가능 여부

- 0.96" 128×64 SSD1306 모듈은 **흰색 / 파란색 / 노랑+파랑(위 16줄 노랑) 2색**만 일반 판매됩니다. 알리 "ssd1306 oled green" 검색 결과에도 초록 0.96"은 없습니다([검색](https://www.aliexpress.com/w/wholesale-ssd1306-oled-green.html)).
- 결정: **흰색 OLED + 초록 젤 필터**(D2). 필터를 OLED 유리 위에 붙이면 초록 HUD가 되고, 밝기 손실은 약 40~60%라 실내·흐린 날 기준 충분합니다(밝은 야외는 흰색이 더 잘 보임 → 필터는 떼어낼 수 있게 붙이기).
- **노랑+파랑 2색 모듈은 사지 마세요**(화면 위쪽이 다른 색).
- 7핀 모듈은 출고 시 SPI 4선 모드가 기본입니다(뒷면 저항 R3/R4 위치 확인, I2C로 바뀌어 있으면 R3 위치로 옮김).

## 구매 팁

1. 같은 판매자 묶음/Choice 상품으로 모으면 무료배송 기준(약 $10 이상) 충족이 쉬움.
2. 리튬 배터리는 한국 배송 가능한 판매자만 노출됨. 결제 단계에서 배송 불가가 뜨면 디바이스마트 KC인증 1200 mAh로 대체.
3. Pi Zero 2 W는 "Zero 2 **W**" (헤더 없는 것). "WH"는 핀헤더 때문에 템플이 두꺼워집니다.
4. 이미 있는 것(microSD, 열수축, 전선)은 빼면 됩니다.
5. 공구(인두, 납, 플럭스, 캘리퍼스, 멀티미터)는 예산 밖. **멀티미터는 필수**입니다.

## 출처
- Pi Zero 2 W 2026 가격 $15 유지: https://magazinmehatronika.com/en/the-2026-raspberry-pi-pricing-and-buying-guide/
- MAX98357A 알리 가격($1.09대): https://he.aliexpress.com/w/wholesale-max98357a-amp.html
- SSD1306 0.96" 알리 가격($1.99대), 초록 없음: https://www.aliexpress.com/w/wholesale-ssd1306-oled-green.html
- Waveshare 0.96" OLED 활성영역 21.74 mm: https://www.waveshare.com/0.96inch-oled-module-c.htm
- IP5306 모듈 특성(45 mA 32초 자동차단, KEY 핀): https://done.land/components/power/powersupplies/battery/chargers/charge-discharge/ip5306/x-150/
- MAX98357A SD 핀 임계값: https://learn.adafruit.com/adafruit-max98357-i2s-class-d-mono-amp/pinouts
- 빔스플리터 큐브 가격대: https://www.aliexpress.com/w/wholesale-beamsplitter-cube.html
