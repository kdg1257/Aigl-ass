#pragma once
#include <stdint.h>

typedef struct {
    uint32_t cp;       /* 유니코드 */
    uint32_t off;      /* bits 안 오프셋 */
    uint8_t  w;        /* 비트맵 폭 */
    uint8_t  adv;      /* 커서 이동량 */
} hud_glyph_t;

typedef struct {
    uint8_t height, ascent;
    uint32_t count;            /* cp 오름차순 */
    const hud_glyph_t *glyphs;
    const uint8_t *bits;
} hud_font_t;

extern const hud_font_t font_ko12;   /* 본문 (NanumGothic 12px) */
extern const hud_font_t font_num30;  /* 큰 시계 숫자 */
