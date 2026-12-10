/*
 * AiGlass events (ARCHITECTURE.md v1.1 §7.2). Posted by aiglass_sys on the
 * default event loop (esp_event_loop_create_default(), created by aiglass_sys_init()).
 *
 *   esp_event_handler_register(AIGLASS_EVT, ESP_EVENT_ANY_ID, my_handler, NULL);
 *   static void my_handler(void *arg, esp_event_base_t base, int32_t id, void *data) {
 *       const aiglass_evt_data_t *d = data;   // always non-NULL for AIGLASS_EVT
 *   }
 *
 * devkit_xiao mapping (§7.2): button A down/up = TOUCH_LONG_START/END(0),
 * button B = TOUCH_DOUBLE(0), T1 tap = TOUCH_TAP(0), T1 hold 2 s = TOUCH_SWIPE_FWD.
 */
#pragma once

#include <stdint.h>
#include "esp_event.h"

#ifdef __cplusplus
extern "C" {
#endif

ESP_EVENT_DECLARE_BASE(AIGLASS_EVT);

typedef enum {
    AIGLASS_EVT_TOUCH_TAP = 0,      /* pad */
    AIGLASS_EVT_TOUCH_DOUBLE,       /* pad */
    AIGLASS_EVT_TOUCH_LONG_START,   /* pad — held >= 450 ms (devkit button A: immediately) */
    AIGLASS_EVT_TOUCH_LONG_END,     /* pad, value = held ms */
    AIGLASS_EVT_TOUCH_SWIPE_FWD,    /* pad 0 -> 2 (towards the ear) */
    AIGLASS_EVT_TOUCH_SWIPE_BACK,   /* pad 2 -> 0 */
    AIGLASS_EVT_HEAD_UP,            /* value = pitch in degrees */
    AIGLASS_EVT_HEAD_DOWN,
    AIGLASS_EVT_WORN,
    AIGLASS_EVT_REMOVED,
    AIGLASS_EVT_BATT_LOW,           /* value = percent (<= 15) */
    AIGLASS_EVT_BATT_CRITICAL,      /* value = percent (<= 5); sys powers off 10 s later */
    AIGLASS_EVT_CHARGING,           /* value = 1 charging / 0 not */
    AIGLASS_EVT_WIFI_UP,            /* value = RSSI dBm */
    AIGLASS_EVT_WIFI_DOWN,
    AIGLASS_EVT_CFG_CHANGED,        /* pad = unused; key name via sys_cfg_last_changed() (or reload all) */
    AIGLASS_EVT_OTA_AVAILABLE,      /* new version string via sys_ota_available_version() */
    AIGLASS_EVT_POWER_OFF_REQUEST,  /* auto-off timer / power button: app shows bye, then sys_power_off() */
    /* WS3 additions (appended, order above unchanged) */
    AIGLASS_EVT_SETUP_STARTED,      /* SoftAP up: show sys_setup_info() */
    AIGLASS_EVT_SETUP_STOPPED,
    AIGLASS_EVT_TIME_SYNCED,
    AIGLASS_EVT_OTA_PROGRESS,       /* value = 0..100, -1 = failed */
    AIGLASS_EVT_MAX
} aiglass_evt_id_t;

typedef struct {
    int32_t pad;     /* touch pad index, 0 if not applicable */
    int32_t value;   /* event specific, see above */
} aiglass_evt_data_t;

/* Helper used by aiglass_sys (and the simulator) to post an event. */
esp_err_t aiglass_evt_post(aiglass_evt_id_t id, int32_t pad, int32_t value);

#ifdef __cplusplus
}
#endif
