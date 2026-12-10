#include "batt_est.h"

static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

void batt_est_init(batt_est_t *e, float cap_mah, float chg_ma, int saved_pct, float saved_scale)
{
    e->cap_mah = cap_mah > 10 ? cap_mah : 10;
    e->chg_ma = chg_ma > 1 ? chg_ma : 1;
    e->scale = (saved_scale >= 0.6f && saved_scale <= 1.2f) ? saved_scale : 1.0f;
    e->soc = saved_pct >= 0 && saved_pct <= 100 ? (float)saved_pct : 50.0f;
    e->shown = (int)(e->soc + 0.5f);
    e->last_chg = BE_CHG_NONE;
    e->init = true;
}

void batt_est_learn_empty(batt_est_t *e, int was_pct)
{
    /* it said was_pct % but the cell was empty: the real usable capacity is smaller */
    if (was_pct > BE_FLOOR_PCT && was_pct <= 100) {
        float used = 100.0f - (float)was_pct;
        e->scale = clampf(e->scale * (used < 30 ? 0.7f : used / 100.0f), 0.6f, 1.2f);
    }
    e->soc = 0;
    e->shown = 0;
}

int batt_est_update(batt_est_t *e, uint32_t dt_ms, float load_ma, be_chg_t chg, bool vin, bool buvlo)
{
    float h = (float)dt_ms / 3600000.0f;
    float cap = e->cap_mah * e->scale;
    bool charging = vin && (chg == BE_CHG_CC || chg == BE_CHG_CV);

    if (vin && buvlo) {
        e->soc = 0;                                   /* hard fact: cell below BUVLO */
    } else if (vin && chg == BE_CHG_DONE) {
        if (e->last_chg == BE_CHG_CC && e->soc < 60) {
            /* charge finished far earlier than modelled -> capacity was over-estimated */
            e->scale = clampf(e->scale * 0.9f, 0.6f, 1.2f);
        }
        e->soc = 100;
    } else if (charging) {
        float rate = chg == BE_CHG_CC ? e->chg_ma : e->chg_ma * 0.35f;   /* CV: current tapers */
        float lim = chg == BE_CHG_CC ? BE_CC_MAX_PCT : BE_CV_MAX_PCT;
        if (chg == BE_CHG_CV && e->soc < BE_CC_MAX_PCT) e->soc = BE_CC_MAX_PCT;  /* CV means ~80 %+ */
        float s = e->soc + rate * h / cap * 100.0f;
        e->soc = s > lim ? (e->soc > lim ? e->soc : lim) : s;
    } else if (!vin) {
        float s = e->soc - (load_ma > 0 ? load_ma : 0) * h / cap * 100.0f;
        e->soc = s < BE_FLOOR_PCT ? (e->soc < BE_FLOOR_PCT ? e->soc : BE_FLOOR_PCT) : s;
    }
    e->soc = clampf(e->soc, 0, 100);
    e->last_chg = vin ? chg : BE_CHG_NONE;

    /* display filter: direction-locked, at most 1 % per update (callers poll >= 1 s apart) */
    int target = (int)(e->soc + 0.5f);
    if (vin && buvlo) e->shown = 0;
    else if (charging || (vin && chg == BE_CHG_DONE)) { if (target > e->shown) e->shown++; }
    else if (!vin) { if (target < e->shown) e->shown--; }
    return e->shown;
}
