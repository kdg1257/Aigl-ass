/* Host unit tests for WS3 pure-C modules: gesture, head-up, display transform,
 * config table, captive DNS, semver, tones.   make -C host_tests/platform */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gesture.h"
#include "headup.h"
#include "disp_transform.h"
#include "cfg_table.h"
#include "dns_reply.h"
#include "semver.h"
#include "tone_gen.h"
#include "batt_est.h"

static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

/* ------------------------------------------------ gesture */
typedef struct { int e, pad, v; } ev_t;
static ev_t evs[32]; static int nev;
static void rec(gesture_evt_t e, int pad, int v, void *c) { if (nev < 32) evs[nev++] = (ev_t){e, pad, v}; }

/* run pad mask from t0 to t1 at 20 ms steps */
static uint32_t T;
static void hold(gesture_t *g, uint32_t pads, uint32_t btn, uint32_t ms) {
    for (uint32_t end = T + ms; T < end; T += 20) gesture_update(g, T, pads, btn);
}

static void test_gesture(void)
{
    gesture_t g;
    /* tap */
    nev = 0; T = 1000; gesture_init(&g, 3, false, rec, NULL);
    hold(&g, 1, 0, 100); hold(&g, 0, 0, 400);
    CHECK(nev == 1 && evs[0].e == GEST_TAP && evs[0].pad == 0);
    /* double tap */
    nev = 0; gesture_init(&g, 3, false, rec, NULL);
    hold(&g, 2, 0, 80); hold(&g, 0, 0, 120); hold(&g, 2, 0, 80); hold(&g, 0, 0, 400);
    CHECK(nev == 1 && evs[0].e == GEST_DOUBLE && evs[0].pad == 1);
    /* long press */
    nev = 0; gesture_init(&g, 3, false, rec, NULL);
    hold(&g, 1, 0, 1000); hold(&g, 0, 0, 400);
    CHECK(nev == 2 && evs[0].e == GEST_LONG_START && evs[1].e == GEST_LONG_END && evs[1].v >= 900);
    /* swipe forward 0 -> 1 -> 2 */
    nev = 0; gesture_init(&g, 3, false, rec, NULL);
    hold(&g, 1, 0, 80); hold(&g, 3, 0, 40); hold(&g, 2, 0, 80); hold(&g, 6, 0, 40); hold(&g, 4, 0, 60); hold(&g, 0, 0, 400);
    CHECK(nev == 1 && evs[0].e == GEST_SWIPE_FWD);
    /* swipe back 2 -> 0 */
    nev = 0; gesture_init(&g, 3, false, rec, NULL);
    hold(&g, 4, 0, 80); hold(&g, 2, 0, 80); hold(&g, 1, 0, 80); hold(&g, 0, 0, 400);
    CHECK(nev == 1 && evs[0].e == GEST_SWIPE_BACK);
    /* slow slide (> 700 ms) is not a swipe and not a long press */
    nev = 0; gesture_init(&g, 3, false, rec, NULL);
    hold(&g, 1, 0, 100); hold(&g, 2, 0, 700); hold(&g, 4, 0, 300); hold(&g, 0, 0, 400);
    CHECK(nev == 0);
    /* devkit mapping */
    nev = 0; gesture_init(&g, 1, true, rec, NULL);
    hold(&g, 0, 1, 500); hold(&g, 0, 0, 40);             /* button A */
    hold(&g, 0, 2, 60); hold(&g, 0, 0, 40);              /* button B */
    hold(&g, 1, 0, 100); hold(&g, 0, 0, 40);             /* T1 tap */
    hold(&g, 1, 0, 2100); hold(&g, 0, 0, 40);            /* T1 hold 2 s */
    CHECK(nev == 5);
    CHECK(evs[0].e == GEST_LONG_START && evs[1].e == GEST_LONG_END && evs[1].v >= 480);
    CHECK(evs[2].e == GEST_DOUBLE && evs[3].e == GEST_TAP && evs[4].e == GEST_SWIPE_FWD);
}

/* ------------------------------------------------ head-up */
static void test_headup(void)
{
    headup_t h; headup_init(&h);
    headup_evt_t ev[2]; int up = 0, down = 0, removed = 0, worn = 0;
    uint32_t t = 0;
    float jitter = 0;
    for (int i = 0; i < 25 * 5; i++, t += 40) { jitter = (i & 1) ? 0.02f : -0.02f; headup_update(&h, t, 0.05f, 0, 1.0f + jitter, ev); }  /* neutral */
    for (int i = 0; i < 25 * 2; i++, t += 40) {               /* look up 30 deg */
        float a = 30 * 3.14159f / 180;
        jitter = (i & 1) ? 0.02f : -0.02f;
        int n = headup_update(&h, t, sinf(a), 0, cosf(a) + jitter, ev);
        for (int k = 0; k < n; k++) up += ev[k] == HU_HEAD_UP;
    }
    for (int i = 0; i < 25 * 2; i++, t += 40) {
        jitter = (i & 1) ? 0.02f : -0.02f;
        int n = headup_update(&h, t, 0.05f, 0, 1.0f + jitter, ev);
        for (int k = 0; k < n; k++) down += ev[k] == HU_HEAD_DOWN;
    }
    CHECK(up == 1 && down == 1);
    for (int i = 0; i < 25 * 70; i++, t += 40) {              /* perfectly still 70 s */
        int n = headup_update(&h, t, 0.0f, 0, 1.0f, ev);
        for (int k = 0; k < n; k++) removed += ev[k] == HU_REMOVED;
    }
    int n = headup_update(&h, t, 0.3f, 0.1f, 0.9f, ev);
    for (int k = 0; k < n; k++) worn += ev[k] == HU_WORN;
    CHECK(removed == 1 && worn == 1);
    CHECK(fabsf(headup_pitch_deg(1, 0, 0) - 90) < 0.1f);
}

/* ------------------------------------------------ display transform */
static void test_disp(void)
{
    uint8_t a[DT_FB_SIZE] = {0}, b[DT_FB_SIZE];
    dt_set(a, 0, 0); dt_set(a, 10, 20);
    dt_cfg_t c = {0};
    dt_transform(a, b, &c); CHECK(!memcmp(a, b, DT_FB_SIZE));
    c.mirror = true; dt_transform(a, b, &c);
    CHECK(dt_get(b, 127, 0) && dt_get(b, 117, 20) && !dt_get(b, 0, 0));
    c = (dt_cfg_t){.rot = 180}; dt_transform(a, b, &c);
    CHECK(dt_get(b, 127, 63) && dt_get(b, 117, 43));
    c = (dt_cfg_t){.dx = 3, .dy = -2}; dt_transform(a, b, &c);
    CHECK(dt_get(b, 13, 18) && !dt_get(b, 3, -2 + 2));       /* (0,0) shifted off-screen */
    c = (dt_cfg_t){.dx = 99}; dt_transform(a, b, &c);
    CHECK(dt_get(b, 18, 20));                               /* clamped to 8 */
    c = (dt_cfg_t){.mirror = true, .rot = 180}; dt_transform(a, b, &c);
    CHECK(dt_get(b, 0, 63) && dt_get(b, 10, 43));           /* mirror+rot = vertical flip */
}

/* ------------------------------------------------ config table */
static void test_cfg(void)
{
    for (int i = 0; cfg_table_at(i); i++) CHECK(strlen(cfg_table_at(i)->key) <= 15);   /* NVS limit */
    const cfg_def_t *d = cfg_table_find("disp.bright");
    CHECK(d && cfg_table_clamp(d, 255) == 200 && cfg_table_clamp(d, -5) == 0);
    CHECK(cfg_table_clamp(cfg_table_find("aud.vol"), 100) == 80);
    CHECK(cfg_table_clamp(cfg_table_find("disp.L.rot"), 170) == 180);
    CHECK(cfg_table_clamp(cfg_table_find("disp.R.rot"), 20) == 0);
    CHECK(cfg_table_clamp(cfg_table_find("disp.L.dx"), -20) == -8);
    CHECK(cfg_table_find("ai.key")->secret && !cfg_table_find("ai.model")->secret);
    CHECK(cfg_table_find("sdk.tok.3") && cfg_table_find("sdk.tok.3")->secret);
    CHECK(!strcmp(cfg_table_find("ai.model")->def_str, "claude-opus-5-5"));
    CHECK(!strcmp(cfg_table_find("tts.provider")->def_str, "none"));
    CHECK(cfg_table_valid_str(cfg_table_find("disp.mode"), "left"));
    CHECK(!cfg_table_valid_str(cfg_table_find("disp.mode"), "both"));
    CHECK(!cfg_table_valid_str(cfg_table_find("wifi.0.pass"), "short"));
    CHECK(cfg_table_valid_str(cfg_table_find("wifi.0.pass"), ""));
    CHECK(cfg_table_find("disp.L.mirror")->def_int == 1 && cfg_table_find("disp.R.mirror")->def_int == 0);
    CHECK(cfg_table_find("nope") == NULL);
}

/* ------------------------------------------------ DNS */
static void test_dns(void)
{
    /* query for "a.com" type A */
    const uint8_t q[] = {0x12, 0x34, 0x01, 0x00, 0, 1, 0, 0, 0, 0, 0, 0,
                         1, 'a', 3, 'c', 'o', 'm', 0, 0, 1, 0, 1};
    uint8_t r[128];
    size_t n = dns_build_reply(q, sizeof(q), 0x0104A8C0 /* 192.168.4.1 LE->BE bytes */, r, sizeof(r));
    CHECK(n == sizeof(q) + 16);
    CHECK(r[0] == 0x12 && r[1] == 0x34 && (r[2] & 0x80) && r[7] == 1);
    CHECK(r[n - 4] == 0xC0 && r[n - 3] == 0xA8 && r[n - 2] == 4 && r[n - 1] == 1);
    uint8_t q6[sizeof(q)]; memcpy(q6, q, sizeof(q)); q6[sizeof(q) - 3] = 28;   /* AAAA */
    n = dns_build_reply(q6, sizeof(q6), 0, r, sizeof(r));
    CHECK(n == sizeof(q6) && r[7] == 0);
    CHECK(dns_build_reply(q, 5, 0, r, sizeof(r)) == 0);
}

static void test_misc(void)
{
    CHECK(semver_cmp("1.0.1", "1.0.0") > 0 && semver_cmp("v1.2", "1.2.0") == 0);
    CHECK(semver_cmp("1.10.0", "1.9.9") > 0 && semver_cmp("1.0.0-rc1", "1.0.0") == 0);
    CHECK(semver_cmp("0.9", "1.0") < 0);
    const char *names[] = {"start", "ok", "error", "shutter", "boot"};
    for (int i = 0; i < 5; i++) {
        size_t n = 0; int16_t *p = tone_gen_named(names[i], 16000, &n);
        CHECK(p && n > 1000 && n < 16000);
        int peak = 0; for (size_t k = 0; k < n; k++) if (abs(p[k]) > peak) peak = abs(p[k]);
        CHECK(peak > 3000 && peak < 20000);
        free(p);
    }
    size_t n; CHECK(tone_gen_named("nope", 16000, &n) == NULL);
}

/* ------------------------------------------------ battery estimate (no fuel gauge) */
static void test_batt_est(void)
{
    batt_est_t e;
    batt_est_init(&e, 500, 250, -1, 0);
    CHECK(e.shown == 50);
    /* discharge at 50 mA for 1 h on 500 mAh = -10 %: monotonic, 1 % steps */
    int prev = 50, jumps = 0, rises = 0;
    for (int i = 0; i < 1800; i++) {
        int s = batt_est_update(&e, 2000, 50, BE_CHG_NONE, false, false);
        if (prev - s > 1) jumps++;
        if (s > prev) rises++;
        prev = s;
    }
    CHECK(prev == 40 && jumps == 0 && rises == 0);
    /* long discharge stops at the floor, so a guess never forces the 5 % power-off */
    for (int i = 0; i < 20000; i++) prev = batt_est_update(&e, 2000, 50, BE_CHG_NONE, false, false);
    CHECK(prev == BE_FLOOR_PCT);
    /* USB in, CC: rises, never past 80 while CC */
    for (int i = 0; i < 4000; i++) prev = batt_est_update(&e, 2000, 50, BE_CHG_CC, true, false);
    CHECK(prev == BE_CC_MAX_PCT);
    /* CV then DONE: climbs 1 % per step to 100, no jump */
    prev = batt_est_update(&e, 2000, 50, BE_CHG_CV, true, false);
    CHECK(prev >= 80 && prev <= 81);
    int s1 = batt_est_update(&e, 2000, 50, BE_CHG_DONE, true, false);
    CHECK(s1 == prev + 1);
    for (int i = 0; i < 30; i++) prev = batt_est_update(&e, 2000, 50, BE_CHG_DONE, true, false);
    CHECK(prev == 100);
    /* USB present but nothing reported: holds value */
    CHECK(batt_est_update(&e, 2000, 50, BE_CHG_NONE, true, false) == 100);
    /* BUVLO with USB = hard 0 */
    CHECK(batt_est_update(&e, 2000, 50, BE_CHG_CC, true, true) == 0);
    /* learning: died while showing 40 % -> smaller capacity, faster drain next time */
    batt_est_init(&e, 500, 250, 100, 1.0f);
    batt_est_learn_empty(&e, 40);
    CHECK(e.scale > 0.59f && e.scale < 0.61f && e.shown == 0);
    batt_est_t f; batt_est_init(&f, 500, 250, 50, 1.3f);
    CHECK(f.scale == 1.0f);                       /* bad saved scale ignored */
}

int main(void)
{
    test_gesture(); test_headup(); test_disp(); test_cfg(); test_dns(); test_misc(); test_batt_est();
    printf("%d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
