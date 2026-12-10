/* Touch / button gesture recognizer (pure C, host-testable). Feed it every ~20 ms. */
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef enum {
    GEST_TAP = 0, GEST_DOUBLE, GEST_LONG_START, GEST_LONG_END, GEST_SWIPE_FWD, GEST_SWIPE_BACK,
} gesture_evt_t;   /* same order as AIGLASS_EVT_TOUCH_* */

typedef void (*gesture_emit_fn)(gesture_evt_t evt, int pad, int value, void *ctx);

#define GEST_LONG_MS      450
#define GEST_DOUBLE_MS    300
#define GEST_SWIPE_MS     700
#define GEST_DEVKIT_HOLD_MS 2000

typedef struct {
    int npads;
    bool devkit;               /* devkit mapping (§7.2) */
    gesture_emit_fn emit;
    void *ctx;
    /* state */
    uint32_t prev_mask, prev_btn;
    bool active;               /* a touch session is running */
    bool consumed;             /* swipe / long already emitted for this session */
    bool long_on;
    int first_pad, last_pad, long_pad;
    uint32_t t_start;
    bool tap_pending;
    int tap_pad;
    uint32_t tap_t;
    bool devkit_hold_fired;
} gesture_t;

void gesture_init(gesture_t *g, int npads, bool devkit, gesture_emit_fn emit, void *ctx);
/* pad_mask bit i = pad i touched; btn_mask bit0 = button A, bit1 = button B */
void gesture_update(gesture_t *g, uint32_t now_ms, uint32_t pad_mask, uint32_t btn_mask);
