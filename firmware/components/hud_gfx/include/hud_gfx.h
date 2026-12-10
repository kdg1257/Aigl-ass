/* 128x64 1bpp HUD 그래픽 — SSD1306 page 형식 프레임버퍼에 직접 그림 (bsp_display_flush 그대로 전달) */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "hud_font.h"

#define HUD_W 128
#define HUD_H 64
#define HUD_FB_SIZE (HUD_W * HUD_H / 8)

typedef struct { uint8_t px[HUD_FB_SIZE]; } hud_fb_t;

void hud_clear(hud_fb_t *fb);
void hud_pixel(hud_fb_t *fb, int x, int y, bool on);
bool hud_get(const hud_fb_t *fb, int x, int y);
void hud_hline(hud_fb_t *fb, int x0, int x1, int y);
void hud_vline(hud_fb_t *fb, int x, int y0, int y1);
void hud_line(hud_fb_t *fb, int x0, int y0, int x1, int y1);
void hud_rect(hud_fb_t *fb, int x, int y, int w, int h);       /* 테두리 */
void hud_fill(hud_fb_t *fb, int x, int y, int w, int h, bool on);
void hud_round_rect(hud_fb_t *fb, int x, int y, int w, int h, int r, bool fill);
void hud_circle(hud_fb_t *fb, int cx, int cy, int r, bool fill);
void hud_invert(hud_fb_t *fb, int x, int y, int w, int h);
int  hud_count_on(const hud_fb_t *fb);

/* UTF-8 → 코드포인트. *s 를 진행. 끝이면 0 */
uint32_t hud_utf8_next(const char **s);
const hud_glyph_t *hud_glyph(const hud_font_t *f, uint32_t cp);
int  hud_text_width(const hud_font_t *f, const char *s);
int  hud_text_width_n(const hud_font_t *f, const char *s, size_t bytes);
/* (x,y)=글자 상자 왼쪽 위. 반환 = 끝 x */
int  hud_text(hud_fb_t *fb, const hud_font_t *f, int x, int y, const char *s);
void hud_text_center(hud_fb_t *fb, const hud_font_t *f, int y, const char *s);
void hud_text_right(hud_fb_t *fb, const hud_font_t *f, int xr, int y, const char *s);

/* 줄바꿈: 폭 width 픽셀 기준. 각 줄의 시작 오프셋/길이를 lines에. 반환 줄 수 */
typedef struct { uint16_t off, len; } hud_line_t;
int hud_wrap(const hud_font_t *f, const char *text, int width, hud_line_t *lines, int max_lines);
