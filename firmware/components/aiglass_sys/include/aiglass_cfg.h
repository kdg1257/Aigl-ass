/*
 * AiGlass settings (ARCHITECTURE.md v1.1 §7.1). NVS namespace "aiglass".
 * Key names are the logical names from the spec (all <= 15 chars, so they are
 * also the NVS keys); see ../CONFIG_KEYS.md for the full table.
 *
 * - Every known key has a built-in default; `def` is used only for unknown keys
 *   or when you want a different fallback (pass NULL / 0 to use the built-in).
 * - Integers are clamped on write and read (disp.bright <= 200, aud.vol <= 80,
 *   disp.*.dx/dy -8..8 ...).
 * - Returned strings stay valid for the lifetime of the program (they are cached
 *   copies; a later cfg_set_str returns a new pointer, the old one is kept).
 * - Each successful set posts AIGLASS_EVT_CFG_CHANGED.
 * - Secrets (wifi.N.pass, ai.key, stt.key, tts.key) are never returned by the
 *   setup web page.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t   cfg_init(void);                                /* called by aiglass_sys_init() */
const char *cfg_get_str(const char *key, const char *def);
int32_t     cfg_get_int(const char *key, int32_t def);
esp_err_t   cfg_set_str(const char *key, const char *value);
esp_err_t   cfg_set_int(const char *key, int32_t value);
esp_err_t   cfg_erase(const char *key);                    /* back to default */
bool        cfg_has(const char *key);                      /* stored (not default) */
esp_err_t   cfg_factory_reset(void);                       /* erase namespace */
bool        cfg_is_secret(const char *key);
/* Batch: suppress CFG_CHANGED until cfg_commit() (one event for the batch). */
void        cfg_begin(void);
esp_err_t   cfg_commit(void);

/* Logical key names (use these instead of string literals). */
#define CFG_WIFI_SSID_FMT  "wifi.%d.ssid"   /* N = 0..4 */
#define CFG_WIFI_PASS_FMT  "wifi.%d.pass"
#define CFG_WIFI_MAX       5
#define CFG_AI_KEY         "ai.key"
#define CFG_AI_MODEL       "ai.model"
#define CFG_AI_EFFORT      "ai.effort"
#define CFG_AI_LANG        "ai.lang"
#define CFG_AI_SYS         "ai.sys"
#define CFG_STT_PROVIDER   "stt.provider"
#define CFG_STT_KEY        "stt.key"
#define CFG_TTS_PROVIDER   "tts.provider"
#define CFG_TTS_KEY        "tts.key"
#define CFG_DISP_MODE      "disp.mode"
#define CFG_DISP_BRIGHT    "disp.bright"
#define CFG_DISP_L_MIRROR  "disp.L.mirror"
#define CFG_DISP_L_ROT     "disp.L.rot"
#define CFG_DISP_L_DX      "disp.L.dx"
#define CFG_DISP_L_DY      "disp.L.dy"
#define CFG_DISP_R_MIRROR  "disp.R.mirror"
#define CFG_DISP_R_ROT     "disp.R.rot"
#define CFG_DISP_R_DX      "disp.R.dx"
#define CFG_DISP_R_DY      "disp.R.dy"
#define CFG_AUD_VOL        "aud.vol"
#define CFG_PWR_AUTOOFF    "pwr.autooff"
#define CFG_CAM_KEEP       "cam.keep"
/* WS3 additions */
#define CFG_SYS_TZ         "sys.tz"         /* POSIX TZ, default "KST-9" */
#define CFG_OTA_URL        "ota.url"        /* manifest URL, "" = no online check */
#define CFG_SETUP_DONE     "sys.setup"      /* 1 after first successful setup */

#ifdef __cplusplus
}
#endif
