#include <string.h>
#include "gesture.h"

void gesture_init(gesture_t *g, int npads, bool devkit, gesture_emit_fn emit, void *ctx)
{
    memset(g, 0, sizeof(*g));
    g->npads = npads;
    g->devkit = devkit;
    g->emit = emit;
    g->ctx = ctx;
}

static void emit(gesture_t *g, gesture_evt_t e, int pad, int v)
{
    if (g->emit) g->emit(e, pad, v, g->ctx);
}

static int lowest_pad(uint32_t m)
{
    for (int i = 0; i < 32; i++) if (m & (1u << i)) return i;
    return -1;
}

static int highest_pad(uint32_t m)
{
    for (int i = 31; i >= 0; i--) if (m & (1u << i)) return i;
    return -1;
}

static void devkit_update(gesture_t *g, uint32_t now, uint32_t pads, uint32_t btn)
{
    /* button A: talk */
    if ((btn & 1) && !(g->prev_btn & 1)) { g->t_start = now; emit(g, GEST_LONG_START, 0, 0); }
    if (!(btn & 1) && (g->prev_btn & 1)) emit(g, GEST_LONG_END, 0, (int)(now - g->t_start));
    /* button B: photo = DOUBLE(0) */
    if ((btn & 2) && !(g->prev_btn & 2)) emit(g, GEST_DOUBLE, 0, 0);
    /* T1: tap = TAP(0), hold 2 s = SWIPE_FWD (menu) */
    bool t = pads & 1, pt = g->prev_mask & 1;
    if (t && !pt) { g->tap_t = now; g->devkit_hold_fired = false; }
    if (t && !g->devkit_hold_fired && now - g->tap_t >= GEST_DEVKIT_HOLD_MS) {
        g->devkit_hold_fired = true;
        emit(g, GEST_SWIPE_FWD, 0, 0);
    }
    if (!t && pt && !g->devkit_hold_fired) emit(g, GEST_TAP, 0, 0);
    g->prev_btn = btn;
    g->prev_mask = pads;
}

void gesture_update(gesture_t *g, uint32_t now, uint32_t pads, uint32_t btn)
{
    if (g->npads < 32) pads &= (1u << g->npads) - 1;
    if (g->devkit) { devkit_update(g, now, pads, btn); return; }

    /* pending single tap times out -> TAP */
    if (g->tap_pending && !g->active && now - g->tap_t > GEST_DOUBLE_MS) {
        g->tap_pending = false;
        emit(g, GEST_TAP, g->tap_pad, 0);
    }

    if (pads && !g->active) {                      /* session start */
        g->active = true;
        g->consumed = false;
        g->long_on = false;
        g->t_start = now;
        g->first_pad = g->last_pad = lowest_pad(pads);
    }

    if (g->active && pads) {
        /* track movement across pads */
        int p = (g->first_pad == 0) ? highest_pad(pads) : lowest_pad(pads);
        if (p >= 0) g->last_pad = p;
        int span = g->last_pad - g->first_pad;
        if (!g->consumed && g->npads >= 3 && now - g->t_start <= GEST_SWIPE_MS &&
            (span >= g->npads - 1 || span <= -(g->npads - 1))) {
            g->consumed = true;
            g->tap_pending = false;
            emit(g, span > 0 ? GEST_SWIPE_FWD : GEST_SWIPE_BACK, g->first_pad, 0);
        }
        /* long press: held, did not move */
        if (!g->consumed && !g->long_on && g->last_pad == g->first_pad &&
            now - g->t_start >= GEST_LONG_MS) {
            g->long_on = true;
            g->consumed = true;
            g->long_pad = g->first_pad;
            g->tap_pending = false;
            emit(g, GEST_LONG_START, g->long_pad, 0);
        }
    }

    if (!pads && g->active) {                      /* session end */
        g->active = false;
        if (g->long_on) {
            emit(g, GEST_LONG_END, g->long_pad, (int)(now - g->t_start));
        } else if (!g->consumed && g->last_pad == g->first_pad) {   /* slow slide = nothing */
            if (g->tap_pending && g->tap_pad == g->first_pad && now - g->tap_t <= GEST_DOUBLE_MS + GEST_LONG_MS) {
                g->tap_pending = false;
                emit(g, GEST_DOUBLE, g->first_pad, 0);
            } else {
                if (g->tap_pending) emit(g, GEST_TAP, g->tap_pad, 0);   /* different pad */
                g->tap_pending = true;
                g->tap_pad = g->first_pad;
                g->tap_t = now;
            }
        }
    }
    g->prev_mask = pads;
    g->prev_btn = btn;
}
