/* Mock aiglass_sys — 설정(메모리 + sim.ini + 환경변수), Wi-Fi/시간/설정모드 흉내 */
#include "aiglass_sys.h"
#include "aiglass_bsp.h"
#include "app_ctrl.h"
#include "sim.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>

ESP_EVENT_DEFINE_BASE(AIGLASS_EVT);

typedef struct { char k[24]; char v[256]; } kv_t;
static kv_t s_kv[64];
static int s_nkv;
static pthread_mutex_t s_mu = PTHREAD_MUTEX_INITIALIZER;
static bool s_setup;
bool g_sim_quiet;

void sim_log(const char *fmt, ...)
{
    if (g_sim_quiet) return;
    va_list ap; va_start(ap, fmt); vfprintf(stderr, fmt, ap); va_end(ap); fputc('\n', stderr);
}

static const char *DEFAULTS[][2] = {
    { "ai.model", "claude-opus-5-5" }, { "ai.effort", "low" }, { "ai.lang", "ko" }, { "ai.sys", "" },
    { "stt.provider", "openai" }, { "tts.provider", "none" }, { "disp.mode", "binocular" },
    { "disp.bright", "128" }, { "disp.L.mirror", "1" }, { "disp.R.mirror", "1" }, { "disp.L.rot", "0" }, { "disp.R.rot", "0" },
    { "disp.L.dx", "0" }, { "disp.L.dy", "0" }, { "disp.R.dx", "0" }, { "disp.R.dy", "0" },
    { "aud.vol", "50" }, { "pwr.autooff", "30" }, { "cam.keep", "0" }, { "wifi.0.ssid", "SimWiFi" },
};

static kv_t *find(const char *k) { for (int i = 0; i < s_nkv; i++) if (!strcmp(s_kv[i].k, k)) return &s_kv[i]; return NULL; }

static void set_raw(const char *k, const char *v)
{
    kv_t *e = find(k);
    if (!e && s_nkv < 64) e = &s_kv[s_nkv++];
    if (!e) return;
    snprintf(e->k, sizeof e->k, "%s", k);
    snprintf(e->v, sizeof e->v, "%s", v);
}

esp_err_t cfg_init(void)
{
    for (size_t i = 0; i < sizeof DEFAULTS / sizeof DEFAULTS[0]; i++) if (!find(DEFAULTS[i][0])) set_raw(DEFAULTS[i][0], DEFAULTS[i][1]);
    if (getenv("ANTHROPIC_API_KEY") && !find("ai.key")) set_raw("ai.key", getenv("ANTHROPIC_API_KEY"));
    if (getenv("OPENAI_API_KEY") && !find("stt.key")) set_raw("stt.key", getenv("OPENAI_API_KEY"));
    return ESP_OK;
}

void sim_cfg_load_file(const char *path)
{
    FILE *f = fopen(path, "r");
    if (!f) return;
    char line[400];
    while (fgets(line, sizeof line, f)) {
        char *eq = strchr(line, '=');
        if (line[0] == '#' || !eq) continue;
        *eq = 0;
        char *v = eq + 1; v[strcspn(v, "\r\n")] = 0;
        char *k = line; while (*k == ' ') k++;
        char *ke = k + strlen(k); while (ke > k && ke[-1] == ' ') *--ke = 0;
        while (*v == ' ') v++;
        set_raw(k, v);
    }
    fclose(f);
}

static char s_strcache[64][256];
static int s_strn;
const char *cfg_get_str(const char *key, const char *def)
{
    pthread_mutex_lock(&s_mu);
    kv_t *e = find(key);
    const char *r = def ? def : "";
    if (e) { int i = s_strn++ % 64; snprintf(s_strcache[i], 256, "%s", e->v); r = s_strcache[i]; }
    pthread_mutex_unlock(&s_mu);
    return r;
}
int32_t cfg_get_int(const char *key, int32_t def) { kv_t *e = find(key); return e && e->v[0] ? atoi(e->v) : def; }
esp_err_t cfg_set_str(const char *key, const char *v)
{
    pthread_mutex_lock(&s_mu); set_raw(key, v); pthread_mutex_unlock(&s_mu);
    sim_log("[cfg] %s = %s", key, cfg_is_secret(key) ? "****" : v);
    return ESP_OK;
}
esp_err_t cfg_set_int(const char *key, int32_t v) { char b[16]; snprintf(b, sizeof b, "%d", (int)v); return cfg_set_str(key, b); }
esp_err_t cfg_erase(const char *key) { (void)key; return ESP_OK; }
bool cfg_has(const char *key) { return find(key) != NULL; }
esp_err_t cfg_factory_reset(void) { s_nkv = 0; return cfg_init(); }
bool cfg_is_secret(const char *k) { return strstr(k, ".key") || strstr(k, ".pass"); }
void cfg_begin(void) {}
esp_err_t cfg_commit(void) { return ESP_OK; }

esp_err_t aiglass_evt_post(aiglass_evt_id_t id, int32_t pad, int32_t value)
{
    aiglass_evt_data_t d = { pad, value };
    app_ctrl_on_sys_event(id, &d);
    return ESP_OK;
}

esp_err_t aiglass_sys_init(void) { return cfg_init(); }
void sys_app_ready(void) {}
const char *sys_fw_version(void) { return "1.0.0-sim"; }
const char *sys_device_id(void) { return "3F2A"; }
bool sys_wifi_is_up(void) { return getenv("AIGLASS_SIM_NOWIFI") == NULL; }
int sys_wifi_rssi(void) { return sys_wifi_is_up() ? -58 : 0; }
esp_err_t sys_wifi_wake(void) { return ESP_OK; }
esp_err_t sys_wifi_sleep(void) { return ESP_OK; }
esp_err_t sys_wifi_wait_up(uint32_t ms) { (void)ms; return sys_wifi_is_up() ? ESP_OK : ESP_ERR_TIMEOUT; }
esp_err_t sys_setup_start(void)
{
    s_setup = true;
    sim_log("[sys] setup start");
    aiglass_evt_post(AIGLASS_EVT_SETUP_STARTED, 0, 0);
    return ESP_OK;
}
esp_err_t sys_setup_stop(void) { s_setup = false; sim_log("[sys] setup stop"); return ESP_OK; }
bool sys_setup_active(void) { return s_setup; }
esp_err_t sys_setup_info(sys_setup_info_t *o)
{
    snprintf(o->ssid, sizeof o->ssid, "AiGlass-3F2A");
    snprintf(o->password, sizeof o->password, "k7m2-x9qa");
    snprintf(o->url, sizeof o->url, "http://192.168.4.1");
    snprintf(o->pin, sizeof o->pin, "482913");
    return ESP_OK;
}
esp_err_t sys_web_start(void) { return ESP_OK; }
esp_err_t sys_web_stop(void) { return ESP_OK; }
bool sys_time_valid(void) { return true; }
esp_err_t sys_ota_check(void) { return ESP_OK; }
const char *sys_ota_available_version(void) { return NULL; }
esp_err_t sys_ota_start(void) { sim_log("[sys] OTA start"); return ESP_OK; }
void sys_activity(void) {}
void sys_screen_state(bool on) { (void)on; }
void sys_power_off(void) { sim_log("[sys] power off"); bsp_power_off(); }
void sys_restart(void) { sim_log("[sys] restart"); }
