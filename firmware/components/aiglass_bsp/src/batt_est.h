/* Battery % estimate for boards without a fuel gauge (pure C, host-testable).
 *
 * aiglass_v1 with MAX17048 not fitted (DNP): the BQ25186 has no ADC, and no ESP32
 * ADC pin is free, so the state of charge is counted from a load model
 * (what is switched on) and corrected by the only hard facts the charger gives:
 *   - charge DONE                     -> 100 %
 *   - BUVLO (battery < 3.0 V) seen    -> 0 %, and the capacity scale is learned
 * The shown value is filtered: it only falls while discharging, only rises while
 * charging, moves at most 1 % per step, and never jumps. */
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef enum { BE_CHG_NONE = 0, BE_CHG_CC = 1, BE_CHG_CV = 2, BE_CHG_DONE = 3 } be_chg_t;

#define BE_FLOOR_PCT   6      /* estimate never goes below this on its own: a guess must not
                                 trigger the 5 % auto power-off; BUVLO protects the cell */
#define BE_CC_MAX_PCT  80     /* end of the constant-current phase */
#define BE_CV_MAX_PCT  99     /* only DONE gives 100 */

typedef struct {
    float soc;            /* model state, 0..100 */
    int shown;            /* filtered output, 0..100 */
    float cap_mah;        /* nominal capacity */
    float scale;          /* learned capacity factor 0.6..1.2 */
    float chg_ma;         /* charge current setting */
    be_chg_t last_chg;
    bool init;
} batt_est_t;

/* start from a saved value (shown %, scale) or saved_pct < 0 = unknown (starts at 50 %) */
void batt_est_init(batt_est_t *e, float cap_mah, float chg_ma, int saved_pct, float saved_scale);
/* dt_ms since the last call, load_ma = modelled battery current while not charging,
 * vin = USB present, buvlo = charger reports battery under BUVLO. Returns shown %. */
int batt_est_update(batt_est_t *e, uint32_t dt_ms, float load_ma, be_chg_t chg, bool vin, bool buvlo);
/* the device died from an empty battery (BUVLO flag at boot) while the estimate said `was_pct` */
void batt_est_learn_empty(batt_est_t *e, int was_pct);
