/* Input + power policy task (§5, §7.2): gestures, head-up, battery, auto-off, Wi-Fi sleep, thermal. */
#include <string.h>
#include "aiglass_bsp.h"
#include "aiglass_sys.h"
#include "sys_internal.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "gesture.h"
#include "headup.h"

static const char *TAG = "power";

#define TICK_MS            20
#define WIFI_SLEEP_AFTER_MS (2 * 60 * 1000)
#define BATT_POLL_MS       30000
#define BATT_LOW_PCT       15
#define BATT_CRIT_PCT      5
#define CRIT_OFF_DELAY_MS  10000
#define AUTOOFF_GRACE_MS   15000
#define TEMP_HOT_C         70.0f
#define TEMP_CRIT_C        80.0f

static volatile int64_t s_last_activity_ms;
static volatile bool s_screen_on = true;
static int64_t s_screen_off_since;
static portMUX_TYPE s_imu_mux = portMUX_INITIALIZER_UNLOCKED;
static float s_imu[3];
static int64_t s_imu_ts;

esp_err_t sys_imu_latest(float *ax, float *ay, float *az, int64_t *ts_us)
{
    if (!bsp_caps()->has_imu) return ESP_ERR_NOT_SUPPORTED;
    if (!s_imu_ts) return ESP_ERR_INVALID_STATE;
    taskENTER_CRITICAL(&s_imu_mux);
    if (ax) *ax = s_imu[0];
    if (ay) *ay = s_imu[1];
    if (az) *az = s_imu[2];
    if (ts_us) *ts_us = s_imu_ts;
    taskEXIT_CRITICAL(&s_imu_mux);
    return ESP_OK;
}

static int64_t now_ms(void) { return esp_timer_get_time() / 1000; }

void sys_activity(void) { s_last_activity_ms = now_ms(); }

void sys_screen_state(bool on)
{
    if (on == s_screen_on) return;
    s_screen_on = on;
    if (on) {
        sys_wifi_wake();                         /* reconnect while the user reads */
    } else {
        s_screen_off_since = now_ms();
    }
}

static void gesture_emit(gesture_evt_t e, int pad, int value, void *ctx)
{
    sys_activity();
    aiglass_evt_post((aiglass_evt_id_t)(AIGLASS_EVT_TOUCH_TAP + e), pad, value);
}

void sys_power_off(void)
{
    ESP_LOGW(TAG, "power off");
    bsp_display_power(false);
    if (!sys_setup_active()) sys_wifi_sleep();
    esp_wifi_stop();
    bsp_power_off();
}

static void power_task(void *arg)
{
    const bsp_caps_t *caps = bsp_caps();
    gesture_t g;
    gesture_init(&g, caps->touch_pads, caps->has_buttons, gesture_emit, NULL);
    headup_t hu;
    headup_init(&hu);

    int64_t t_batt = 0, t_crit = 0, t_autooff_req = 0;
    int last_pct = -2;
    bool sent_low = false, sent_crit = false, charging = bsp_is_charging(), hot = false;
    uint32_t tick = 0;
    sys_activity();

    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(TICK_MS));
        int64_t now = now_ms();
        tick++;

        /* --- touch / buttons (50 Hz) */
        uint32_t pads = 0, btn = 0;
        for (int i = 0; i < caps->touch_pads; i++) if (bsp_touch_pressed(i)) pads |= 1u << i;
        if (caps->has_buttons) {
            if (bsp_button_pressed(BSP_BTN_A)) btn |= 1;
            if (bsp_button_pressed(BSP_BTN_B)) btn |= 2;
        }
        gesture_update(&g, (uint32_t)now, pads, btn);

        /* --- IMU (25 Hz) */
        if (caps->has_imu && (tick & 1) == 0) {
            float x, y, z;
            if (bsp_imu_read(&x, &y, &z) == ESP_OK) {
                taskENTER_CRITICAL(&s_imu_mux);
                s_imu[0] = x; s_imu[1] = y; s_imu[2] = z;
                s_imu_ts = esp_timer_get_time();
                taskEXIT_CRITICAL(&s_imu_mux);
                headup_evt_t ev[2];
                int n = headup_update(&hu, (uint32_t)now, x, y, z, ev);
                for (int i = 0; i < n; i++) {
                    switch (ev[i]) {
                    case HU_HEAD_UP: sys_activity(); aiglass_evt_post(AIGLASS_EVT_HEAD_UP, 0, (int32_t)hu.pitch); break;
                    case HU_HEAD_DOWN: aiglass_evt_post(AIGLASS_EVT_HEAD_DOWN, 0, (int32_t)hu.pitch); break;
                    case HU_WORN: sys_activity(); aiglass_evt_post(AIGLASS_EVT_WORN, 0, 0); break;
                    case HU_REMOVED: aiglass_evt_post(AIGLASS_EVT_REMOVED, 0, 0); break;
                    default: break;
                    }
                }
            }
        }

        /* --- battery + charging + temperature (every 30 s, first run at boot) */
        if (t_batt == 0 || now - t_batt >= BATT_POLL_MS) {
            t_batt = now;
            bool ch = bsp_is_charging();
            if (ch != charging) { charging = ch; aiglass_evt_post(AIGLASS_EVT_CHARGING, 0, ch); }
            int pct = bsp_battery_percent();
            if (pct >= 0 && pct != last_pct) {
                last_pct = pct;
                if (charging || pct > BATT_LOW_PCT + 3) sent_low = sent_crit = false;
                if (!charging && pct <= BATT_CRIT_PCT && !sent_crit) {
                    sent_crit = true;
                    t_crit = now;
                    aiglass_evt_post(AIGLASS_EVT_BATT_CRITICAL, 0, pct);
                } else if (!charging && pct <= BATT_LOW_PCT && !sent_low) {
                    sent_low = true;
                    aiglass_evt_post(AIGLASS_EVT_BATT_LOW, 0, pct);
                }
            }
            float t = bsp_temperature_c();
            if (!hot && t >= TEMP_HOT_C) {
                hot = true;
                ESP_LOGW(TAG, "chip %.0f C: lowering Wi-Fi TX power", t);
                esp_wifi_set_max_tx_power(44);          /* 11 dBm */
            } else if (hot && t < TEMP_HOT_C - 5) {
                hot = false;
                esp_wifi_set_max_tx_power(80);
            }
            if (t >= TEMP_CRIT_C) {
                ESP_LOGE(TAG, "chip %.0f C: shutting down", t);
                aiglass_evt_post(AIGLASS_EVT_POWER_OFF_REQUEST, 0, 2);   /* value 2 = overheat */
                t_autooff_req = now;
            }
        }
        if (t_crit && now - t_crit >= CRIT_OFF_DELAY_MS && !bsp_is_charging()) sys_power_off();

        /* --- Wi-Fi sleep while the screen is dark */
        if (!s_screen_on && !sys_setup_active() && s_screen_off_since &&
            now - s_screen_off_since >= WIFI_SLEEP_AFTER_MS) {
            s_screen_off_since = 0;
            sys_wifi_sleep();
        }

        /* --- auto-off after pwr.autooff minutes without activity */
        int32_t mins = cfg_get_int(CFG_PWR_AUTOOFF, 0);
        if (mins > 0 && !sys_setup_active() && !bsp_usb_powered()) {
            if (!t_autooff_req && now - s_last_activity_ms >= (int64_t)mins * 60000) {
                t_autooff_req = now;
                aiglass_evt_post(AIGLASS_EVT_POWER_OFF_REQUEST, 0, 1);   /* value 1 = idle */
            }
        }
        if (t_autooff_req) {
            if (now - s_last_activity_ms < now - t_autooff_req) t_autooff_req = 0;   /* user came back */
            else if (now - t_autooff_req >= AUTOOFF_GRACE_MS) sys_power_off();      /* app didn't */
        }
    }
}

esp_err_t sys_power_init(void)
{
    return xTaskCreatePinnedToCore(power_task, "aiglass_pwr", 4096, NULL, 6, NULL, 0) == pdPASS
               ? ESP_OK : ESP_ERR_NO_MEM;
}
