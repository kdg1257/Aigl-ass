#include <string.h>
#include "disp_transform.h"

int8_t dt_clamp_offset(int v)
{
    return (int8_t)(v < -8 ? -8 : v > 8 ? 8 : v);
}

void dt_transform(const uint8_t *src, uint8_t *dst, const dt_cfg_t *cfg)
{
    const int dx = dt_clamp_offset(cfg->dx), dy = dt_clamp_offset(cfg->dy);
    const bool rot = cfg->rot == 180, mir = cfg->mirror;

    if (!rot && !mir && dx == 0 && dy == 0) {
        memcpy(dst, src, DT_FB_SIZE);
        return;
    }
    memset(dst, 0, DT_FB_SIZE);
    for (int y = 0; y < DT_H; y++) {
        for (int x = 0; x < DT_W; x++) {
            /* output pixel (x,y) shows source pixel (sx,sy) */
            int ox = x, oy = y;
            if (mir) ox = DT_W - 1 - ox;
            if (rot) { ox = DT_W - 1 - ox; oy = DT_H - 1 - oy; }
            int sx = ox - dx, sy = oy - dy;
            if (sx < 0 || sx >= DT_W || sy < 0 || sy >= DT_H) continue;
            if (dt_get(src, sx, sy)) dt_set(dst, x, y);
        }
    }
}
