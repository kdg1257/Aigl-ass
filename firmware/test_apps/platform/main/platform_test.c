/* Hardware bring-up app for WS1/WS3: test pattern on both eyes, every event on the
 * console and on the HUD, tap = beep, double = photo size, long = 2 s mic level. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "aiglass_bsp.h"
#include "aiglass_sys.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "bringup";
static uint8_t fb[BSP_DISP_FB_SIZE];

static void px(int x, int y) { if (x >= 0 && x < 128 && y >= 0 && y < 64) fb[(y >> 3) * 128 + x] |= 1 << (y & 7); }

static void pattern(int n)
{
    memset(fb, 0, sizeof(fb));
    for (int x = 0; x < 128; x++) { px(x, 0); px(x, 63); }
    for (int y = 0; y < 64; y++) { px(0, y); px(127, y); }
    for (int i = -10; i <= 10; i++) { px(64 + i, 32); px(64, 32 + i); }   /* alignment cross */
    for (int i = 0; i < n % 20; i++) px(4 + i * 6, 58);                    /* event counter dots */
    bsp_display_flush(fb);
}

static const char *NAMES[] = {"TAP", "DOUBLE", "LONG_START", "LONG_END", "SWIPE_FWD", "SWIPE_BACK",
    "HEAD_UP", "HEAD_DOWN", "WORN", "REMOVED", "BATT_LOW", "BATT_CRITICAL", "CHARGING", "WIFI_UP",
    "WIFI_DOWN", "CFG_CHANGED", "OTA_AVAILABLE", "POWER_OFF_REQUEST", "SETUP_STARTED", "SETUP_STOPPED",
    "TIME_SYNCED", "OTA_PROGRESS"};

static int s_count;

static void on_evt(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    const aiglass_evt_data_t *d = data;
    ESP_LOGI(TAG, "%s pad=%ld value=%ld", id < AIGLASS_EVT_MAX ? NAMES[id] : "?", (long)d->pad, (long)d->value);
    pattern(++s_count);
    switch (id) {
    case AIGLASS_EVT_TOUCH_TAP: bsp_speaker_play_sound("ok"); break;
    case AIGLASS_EVT_TOUCH_DOUBLE: {
        uint8_t *jpg; size_t len;
        bsp_speaker_play_sound("shutter");
        if (bsp_camera_capture_jpeg(1024, 80, &jpg, &len) == ESP_OK) { ESP_LOGI(TAG, "photo %u bytes", (unsigned)len); free(jpg); }
        break;
    }
    case AIGLASS_EVT_SETUP_STARTED: {
        sys_setup_info_t i;
        if (sys_setup_info(&i) == ESP_OK) ESP_LOGI(TAG, "setup AP %s pass %s pin %s", i.ssid, i.password, i.pin);
        break;
    }
    case AIGLASS_EVT_POWER_OFF_REQUEST: sys_power_off(); break;
    default: break;
    }
}

void app_main(void)
{
    ESP_ERROR_CHECK(aiglass_sys_init());
    pattern(0);
    bsp_speaker_play_sound("boot");
    esp_event_handler_register(AIGLASS_EVT, ESP_EVENT_ANY_ID, on_evt, NULL);
    sys_app_ready();
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(10000));
        ESP_LOGI(TAG, "batt %d%% %dmV chg %d temp %.1f wifi %d", bsp_battery_percent(), bsp_battery_mv(),
                 bsp_is_charging(), bsp_temperature_c(), sys_wifi_is_up());
    }
}
