#include <math.h>
#include <string.h>
#include "headup.h"

float headup_pitch_deg(float ax, float ay, float az)
{
    (void)ay;
    return atan2f(ax, az) * 57.29578f;   /* +x forward, +z up: looking up -> positive */
}

void headup_init(headup_t *h)
{
    memset(h, 0, sizeof(*h));
    h->worn = true;   /* assume worn at power-on */
}

int headup_update(headup_t *h, uint32_t now, float ax, float ay, float az, headup_evt_t out[2])
{
    int n = 0;
    float p = headup_pitch_deg(ax, ay, az);
    float mag = sqrtf(ax * ax + ay * ay + az * az);
    h->pitch = p;
    if (!h->init) {
        h->init = true;
        h->baseline = p > 20 ? 20 : p < -20 ? -20 : p;
        h->last_mag = mag;
        h->t_still = now;
        h->t_cross = now;
    }

    /* worn / removed: no motion at all for a minute = lying on a table */
    if (fabsf(mag - h->last_mag) > HU_STILL_G) {
        h->t_still = now;
        if (!h->worn) { h->worn = true; out[n++] = HU_WORN; }
    } else if (h->worn && now - h->t_still > HU_REMOVED_MS) {
        h->worn = false;
        out[n++] = HU_REMOVED;
    }
    h->last_mag = mag;
    if (!h->worn) return n;

    float rel = p - h->baseline;
    if (!h->up) {
        /* slowly follow the wearer's neutral angle (tau ~ 30 s at 25 Hz) */
        if (rel < HU_DOWN_DEG) {
            h->baseline += (p - h->baseline) * 0.0013f;
            if (h->baseline > 20) h->baseline = 20;
            if (h->baseline < -20) h->baseline = -20;
        }
        if (rel >= HU_UP_DEG) {
            if (now - h->t_cross >= HU_HOLD_MS && n < 2) { h->up = true; out[n++] = HU_HEAD_UP; }
        } else {
            h->t_cross = now;
        }
    } else {
        if (rel <= HU_DOWN_DEG) {
            if (now - h->t_cross >= HU_HOLD_MS && n < 2) { h->up = false; out[n++] = HU_HEAD_DOWN; }
        } else {
            h->t_cross = now;
        }
    }
    return n;
}
