/* Head-up / worn detection from a 3-axis accelerometer (pure C, host-testable). */
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef enum { HU_NONE = 0, HU_HEAD_UP, HU_HEAD_DOWN, HU_WORN, HU_REMOVED } headup_evt_t;

#define HU_UP_DEG       20.0f   /* above baseline */
#define HU_DOWN_DEG     12.0f   /* hysteresis */
#define HU_HOLD_MS      250
#define HU_REMOVED_MS   60000
#define HU_STILL_G      0.015f

typedef struct {
    float baseline;      /* adaptive "looking straight" pitch */
    bool up, worn;
    uint32_t t_cross, t_still;
    float last_mag;
    bool init;
    float pitch;
} headup_t;

void headup_init(headup_t *h);
/* returns up to 2 events in out[], count via return value */
int headup_update(headup_t *h, uint32_t now_ms, float ax, float ay, float az, headup_evt_t out[2]);
float headup_pitch_deg(float ax, float ay, float az);
