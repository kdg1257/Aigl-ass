/*
 * AiGlass system services (ARCHITECTURE.md v1.1 §7): config, events, Wi-Fi,
 * setup web (SoftAP captive portal + http://aiglass.local), SNTP, OTA, power policy.
 *
 * Typical app start (main/app_main):
 *     ESP_ERROR_CHECK(aiglass_sys_init()); // NVS, event loop, cfg, BSP, Wi-Fi, input, power
 *     ... register AIGLASS_EVT handlers, draw first screen ...
 *     sys_app_ready();                    // confirms an OTA image (no rollback)
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"
#include "aiglass_cfg.h"
#include "aiglass_events.h"

#ifdef __cplusplus
extern "C" {
#endif

/* (named aiglass_sys_init because lwIP already exports sys_init) */
esp_err_t   aiglass_sys_init(void);
void        sys_app_ready(void);
const char *sys_fw_version(void);         /* e.g. "1.0.0" */
const char *sys_device_id(void);          /* last 4 hex of MAC, e.g. "3F2A" */

/* ---- Wi-Fi (station). Networks come from cfg wifi.0..4 (0 = highest priority). */
bool      sys_wifi_is_up(void);
int       sys_wifi_rssi(void);            /* dBm, 0 if down */
esp_err_t sys_wifi_wake(void);            /* reconnect now (fast path: cached BSSID/channel) */
esp_err_t sys_wifi_sleep(void);           /* disconnect + radio off */
/* Block until connected or timeout; also wakes Wi-Fi. Use before an AI request. */
esp_err_t sys_wifi_wait_up(uint32_t timeout_ms);

/* ---- Setup mode: SoftAP "AiGlass-XXXX" (WPA2) + captive portal http://192.168.4.1 */
typedef struct {
    char ssid[33];
    char password[17];     /* random per session, show on HUD */
    char url[32];          /* "http://192.168.4.1" */
    char pin[7];           /* 6 digits, needed for http://aiglass.local from the home network */
} sys_setup_info_t;
esp_err_t sys_setup_start(void);
esp_err_t sys_setup_stop(void);
bool      sys_setup_active(void);
esp_err_t sys_setup_info(sys_setup_info_t *out);
/* Settings web on the normal Wi-Fi (http://aiglass.local, PIN protected). */
esp_err_t sys_web_start(void);
esp_err_t sys_web_stop(void);
/* Shared esp_http_server (port 80, WebSocket enabled) for the developer SDK (§7.6).
 * Starts the server in PIN mode if it is not running. Register your own URIs
 * under /sdk; the server has room for 16 extra handlers. NULL on failure. */
#include "esp_http_server.h"
httpd_handle_t sys_httpd(void);

/* ---- IMU: latest sample of the 25 Hz poll (g, board frame §7.3). devkit: ESP_ERR_NOT_SUPPORTED */
esp_err_t sys_imu_latest(float *ax, float *ay, float *az, int64_t *ts_us);

/* ---- Time */
bool sys_time_valid(void);                /* SNTP synced at least once */

/* ---- OTA: online (cfg ota.url manifest) or uploaded through the setup web page */
esp_err_t   sys_ota_check(void);          /* async; posts OTA_AVAILABLE */
const char *sys_ota_available_version(void);   /* NULL if none */
esp_err_t   sys_ota_start(void);          /* async; posts OTA_PROGRESS, reboots on success */

/* ---- Power policy (§5) */
void sys_activity(void);                  /* user did something: resets idle / auto-off timers */
/* App tells sys when the screen is blank so Wi-Fi can sleep after 2 min. */
void sys_screen_state(bool on);
void sys_power_off(void);                 /* display off, sound, ship mode / deep sleep */
void sys_restart(void);

#ifdef __cplusplus
}
#endif
