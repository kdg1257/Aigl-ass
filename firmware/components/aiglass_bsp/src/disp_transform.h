/* Pure-C frame transform (host-testable, no ESP-IDF deps). */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define DT_W 128
#define DT_H 64
#define DT_FB_SIZE (DT_W * DT_H / 8)

typedef struct {
    bool mirror;      /* flip horizontally */
    uint16_t rot;     /* 0 or 180 */
    int8_t dx, dy;    /* shift, pixels shifted out are dropped, new ones are dark */
} dt_cfg_t;

static inline int dt_get(const uint8_t *fb, int x, int y)
{
    return (fb[(y >> 3) * DT_W + x] >> (y & 7)) & 1;
}
static inline void dt_set(uint8_t *fb, int x, int y)
{
    fb[(y >> 3) * DT_W + x] |= (uint8_t)(1u << (y & 7));
}

/* dst[x][y] = src[f(x,y)]: shift, then rotate, then mirror (output-space). */
void dt_transform(const uint8_t *src, uint8_t *dst, const dt_cfg_t *cfg);
int8_t dt_clamp_offset(int v);   /* -8..8 */
