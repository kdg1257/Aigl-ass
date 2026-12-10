# hud_gfx — 1bpp HUD 렌더러 + 한글 비트맵 폰트 (WS4)

LVGL 대신 쓰는 아주 작은 그래픽 라이브러리 (명세 v1.1에서 승인). SSD1306 페이지 형식 프레임버퍼를 그대로 다루므로 `bsp_display_flush()`에 바로 넘길 수 있다.

- 프레임버퍼: `hud_fb_t` = 1024바이트. 픽셀 (x, y) = `px[(y>>3)*128 + x]`의 비트 `y&7`.
- 도형: `hud_clear/pixel/get/hline/vline/line/rect/fill/round_rect/circle/invert/count_on`
- 글자: `hud_text/center/right`, `hud_text_width(_n)`, UTF-8 디코드 `hud_utf8_next`
- 줄바꿈: `hud_wrap(font, text, width, lines, max)` — 단어 단위, 너무 긴 단어는 글자 단위로 끊음. `\n` 지원.

## 폰트

| 이름 | 원본 | 크기 | 글자 수 | 용도 |
|---|---|---|---|---|
| `font_ko12` | 나눔고딕 12px | 줄 높이 13 (화면에서는 12px 간격 5줄) | 11,678 (현대 한글 11,172자 전체 + ASCII + 자주 쓰는 기호) | 모든 글 |
| `font_num30` | 나눔고딕 Bold 30px | 35 | 숫자, `: % - . 공백` | 대시보드 시계 |

나눔글꼴은 SIL OFL 1.1 라이선스라 펌웨어에 넣어 배포할 수 있다. 플래시 사용량은 약 300KB.

폰트 다시 만들기 (Pillow 필요):

```sh
python3 gen_font.py --ttf /usr/share/fonts/truetype/nanum/NanumGothic.ttf --size 12 --name font_ko12 --out fonts/font_ko12.c
```

## 빌드

ESP-IDF에서는 일반 컴포넌트, 호스트에서는 `hud_gfx` 정적 라이브러리 (시뮬레이터와 테스트가 사용).
