/*
 * AiGlass BSP — board support for the AiGlass glasses (ARCHITECTURE.md v1.1 §7.3).
 *
 * One API, two boards (Kconfig AIGLASS_BOARD_*):
 *   aiglass_v1   custom PCB: ESP32-S3R8, 2x SSD1306, OV5640, PDM mic, MAX98357A,
 *                3 touch pads, LIS2DH12, MAX17048, BQ25180
 *   devkit_xiao  Seeed XIAO ESP32S3 Sense + 2x SSD1306 SPI modules + MAX98357A,
 *                buttons A/B + 1 touch pad (no IMU / fuel gauge / charger IC)
 *
 * The BSP only drives hardware. Gestures, head-up detection, battery events and
 * power policy live in aiglass_sys, which polls the input functions below and
 * posts AIGLASS_EVT events (aiglass_events.h).
 *
 * Thread safety: every function may be called from any task unless noted.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"
#include "freertos/FreeRTOS.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ------------------------------------------------------------------ board */

esp_err_t   bsp_init(void);          /* idempotent; display, audio, input, sensors */
const char *bsp_board_name(void);    /* "aiglass_v1" | "devkit_xiao" */

typedef struct {
    bool has_imu;          /* LIS2DH12 */
    bool has_fuel_gauge;   /* MAX17048 */
    bool has_charger_ic;   /* BQ25180 (charging status, ship mode) */
    bool has_buttons;      /* devkit buttons A/B */
    uint8_t touch_pads;    /* 3 on aiglass_v1, 1 on devkit */
} bsp_caps_t;
const bsp_caps_t *bsp_caps(void);

/* ---------------------------------------------------------------- display */
/*
 * One 128x64 1bpp frame is shown on both eyes. Per-eye mirror/rotate/dx/dy and
 * the eye mode (binocular/left/right) are applied inside the BSP. aiglass_sys
 * loads them from the config (disp.*) at boot and on CFG_CHANGED; the app does
 * not need to call the setters except for live previews (alignment screen).
 *
 * Frame format = SSD1306 page format: 8 pages x 128 columns, byte = 8 vertical
 * pixels, bit0 = top. Pixel (x,y) is bit (y&7) of fb[(y>>3)*128 + x]. 1 = lit.
 */
#define BSP_DISP_W 128
#define BSP_DISP_H 64
#define BSP_DISP_FB_SIZE (BSP_DISP_W * BSP_DISP_H / 8)

esp_err_t bsp_display_flush(const uint8_t *fb_1bpp);
esp_err_t bsp_display_set_brightness(uint8_t level);   /* 0..255, clamped to 200 */
esp_err_t bsp_display_power(bool on);                  /* panel sleep / wake (~10 uA off) */
bool      bsp_display_is_on(void);

typedef enum { BSP_EYE_LEFT = 0, BSP_EYE_RIGHT = 1 } bsp_eye_t;
typedef struct {
    bool mirror;       /* horizontal flip (half-mirror reflection) */
    uint16_t rot;      /* 0 or 180 */
    int8_t dx, dy;     /* alignment shift in pixels, -8..8 */
} bsp_eye_cfg_t;
esp_err_t bsp_display_set_eye(bsp_eye_t eye, const bsp_eye_cfg_t *cfg);
typedef enum { BSP_DISP_BINOCULAR = 0, BSP_DISP_LEFT_ONLY, BSP_DISP_RIGHT_ONLY } bsp_disp_mode_t;
esp_err_t bsp_display_set_mode(bsp_disp_mode_t mode);   /* unused eye's panel is put to sleep */

/* ----------------------------------------------------------------- camera */
/*
 * Captures one JPEG. The capture LED is forced on for the whole capture
 * (privacy: it cannot be skipped). *out is a PSRAM buffer the caller frees
 * with free(). max_side picks the nearest sensor frame size not larger than it
 * (1024 -> 1024x768). quality 1..100 (higher = better).
 * The sensor is powered only during the call (first call ~300 ms slower).
 */
esp_err_t bsp_camera_capture_jpeg(uint16_t max_side, uint8_t quality, uint8_t **out, size_t *len);

/* ------------------------------------------------------------------ audio */
/* Microphone: 16 kHz, mono, signed 16-bit. */
#define BSP_MIC_RATE 16000
esp_err_t bsp_mic_start(void);
size_t    bsp_mic_read(int16_t *buf, size_t samples, TickType_t timeout);   /* returns samples read */
esp_err_t bsp_mic_stop(void);

/* Speaker: blocking playback of mono S16 PCM at any rate 8000..48000. */
esp_err_t bsp_speaker_play_pcm(const int16_t *pcm, size_t samples, uint32_t rate);
/* "start", "ok", "error", "shutter", "boot": /storage/sounds/<name>.wav if present,
 * otherwise a built-in tone. */
esp_err_t bsp_speaker_play_sound(const char *name);
esp_err_t bsp_speaker_set_volume(uint8_t pct);           /* 0..100, clamped to 80 */
uint8_t   bsp_speaker_get_volume(void);

/* ------------------------------------------------------------------ input */
/* Raw input, polled by aiglass_sys at ~50 Hz. Pad 0 = front. */
bool bsp_touch_pressed(uint8_t pad);
typedef enum { BSP_BTN_A = 0, BSP_BTN_B = 1 } bsp_button_t;  /* devkit only */
bool bsp_button_pressed(bsp_button_t btn);                    /* false if no buttons */

/* Acceleration in g (board frame: +x forward, +y left, +z up when worn upright). */
esp_err_t bsp_imu_read(float *x, float *y, float *z);         /* ESP_ERR_NOT_SUPPORTED on devkit */

/* ------------------------------------------------------------------ power */
int       bsp_battery_percent(void);     /* 0..100, -1 = unknown (devkit) */
int       bsp_battery_mv(void);          /* -1 = unknown */
/* true on aiglass_v1 without a working MAX17048: the % is modelled from what is
 * switched on and corrected at "charge done" / battery-empty, filtered so it never
 * jumps (falls only while discharging, rises only while charging, >= 6 % until the
 * charger reports empty). The UI may show it as "~80%". */
bool      bsp_battery_is_estimate(void);
bool      bsp_is_charging(void);
bool      bsp_usb_powered(void);
float     bsp_temperature_c(void);       /* chip temperature */
esp_err_t bsp_led_capture(bool on);      /* capture LED */
void      bsp_power_off(void);           /* v1: charger ship mode; devkit: deep sleep (wake = button A). Does not return. */

#ifdef __cplusplus
}
#endif
