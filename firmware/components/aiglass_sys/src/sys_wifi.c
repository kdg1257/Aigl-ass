/* Wi-Fi station: up to 5 networks from cfg, fast reconnect (cached BSSID/channel), sleep/wake. */
#include <stdio.h>
#include <string.h>
#include "aiglass_sys.h"
#include "sys_internal.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/timers.h"
#include "nvs.h"

static const char *TAG = "wifi";

#define BIT_UP     BIT0
#define BIT_WANTED BIT1

typedef struct {
    char ssid[33];
    char pass[65];
} net_t;

typedef struct {
    uint8_t idx;        /* index into cfg list */
    uint8_t bssid[6];
    uint8_t channel;
    uint8_t valid;
} fast_cache_t;

static EventGroupHandle_t s_eg;
static esp_netif_t *s_sta, *s_ap;
static net_t s_nets[CFG_WIFI_MAX];
static int s_nnets;
static int s_cur = -1;
static int s_fail;
static bool s_started, s_sleeping;
static fast_cache_t s_cache;
static TimerHandle_t s_retry;

static void load_nets(void)
{
    s_nnets = 0;
    for (int i = 0; i < CFG_WIFI_MAX; i++) {
        char k[16];
        snprintf(k, sizeof(k), CFG_WIFI_SSID_FMT, i);
        const char *ssid = cfg_get_str(k, "");
        if (!ssid[0]) continue;
        snprintf(k, sizeof(k), CFG_WIFI_PASS_FMT, i);
        const char *pass = cfg_get_str(k, "");
        strlcpy(s_nets[s_nnets].ssid, ssid, sizeof(s_nets[0].ssid));
        strlcpy(s_nets[s_nnets].pass, pass, sizeof(s_nets[0].pass));
        s_nnets++;
    }
}

bool sys_wifi_sta_configured(void) { return s_nnets > 0; }

static void cache_load(void)
{
    nvs_handle_t h;
    size_t len = sizeof(s_cache);
    if (nvs_open("aiglass_rt", NVS_READONLY, &h) == ESP_OK) {
        if (nvs_get_blob(h, "wifi_fast", &s_cache, &len) != ESP_OK) memset(&s_cache, 0, sizeof(s_cache));
        nvs_close(h);
    }
}

static void cache_save(void)
{
    nvs_handle_t h;
    if (nvs_open("aiglass_rt", NVS_READWRITE, &h) == ESP_OK) {
        nvs_set_blob(h, "wifi_fast", &s_cache, sizeof(s_cache));
        nvs_commit(h);
        nvs_close(h);
    }
}

static void connect_to(int idx, bool fast)
{
    wifi_config_t wc = {0};
    strlcpy((char *)wc.sta.ssid, s_nets[idx].ssid, sizeof(wc.sta.ssid));
    strlcpy((char *)wc.sta.password, s_nets[idx].pass, sizeof(wc.sta.password));
    wc.sta.threshold.authmode = s_nets[idx].pass[0] ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
    wc.sta.pmf_cfg.capable = true;
    wc.sta.sae_pwe_h2e = WPA3_SAE_PWE_BOTH;
    wc.sta.listen_interval = 3;
    if (fast && s_cache.valid && s_cache.idx == idx) {
        memcpy(wc.sta.bssid, s_cache.bssid, 6);
        wc.sta.bssid_set = true;
        wc.sta.channel = s_cache.channel;
        wc.sta.scan_method = WIFI_FAST_SCAN;
    } else {
        wc.sta.scan_method = WIFI_ALL_CHANNEL_SCAN;
        wc.sta.sort_method = WIFI_CONNECT_AP_BY_SIGNAL;
    }
    s_cur = idx;
    esp_wifi_set_config(WIFI_IF_STA, &wc);
    ESP_LOGI(TAG, "connecting to '%s'%s", s_nets[idx].ssid, wc.sta.bssid_set ? " (fast)" : "");
    esp_wifi_connect();
}

/* scan and pick the best known network: priority first, then RSSI */
static void scan_and_connect(void)
{
    if (s_nnets == 1) { connect_to(0, false); return; }
    wifi_scan_config_t sc = {.show_hidden = true};
    if (esp_wifi_scan_start(&sc, true) != ESP_OK) { connect_to(0, false); return; }
    uint16_t n = 20;
    wifi_ap_record_t *recs = calloc(n, sizeof(*recs));
    if (!recs) { connect_to(0, false); return; }
    esp_wifi_scan_get_ap_records(&n, recs);
    int best = -1, best_score = -10000;
    for (int i = 0; i < s_nnets; i++) {
        for (int r = 0; r < n; r++) {
            if (strcmp((char *)recs[r].ssid, s_nets[i].ssid)) continue;
            int score = recs[r].rssi - i * 6;        /* prefer earlier entries a bit */
            if (score > best_score) { best_score = score; best = i; }
        }
    }
    free(recs);
    connect_to(best >= 0 ? best : 0, false);
}

static void retry_cb(TimerHandle_t t)
{
    if (!(xEventGroupGetBits(s_eg) & BIT_WANTED) || s_nnets == 0) return;
    if (s_fail >= 2) { s_cache.valid = 0; scan_and_connect(); }
    else connect_to(s_cur >= 0 ? s_cur : 0, true);
}

static void on_wifi(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        if (s_nnets && (xEventGroupGetBits(s_eg) & BIT_WANTED)) {
            if (s_cache.valid && s_cache.idx < s_nnets) connect_to(s_cache.idx, true);
            else scan_and_connect();
        }
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        bool was_up = xEventGroupGetBits(s_eg) & BIT_UP;
        xEventGroupClearBits(s_eg, BIT_UP);
        if (was_up) aiglass_evt_post(AIGLASS_EVT_WIFI_DOWN, 0, 0);
        if (!(xEventGroupGetBits(s_eg) & BIT_WANTED)) return;
        s_fail++;
        static const uint16_t backoff_ms[] = {300, 1000, 2000, 5000, 10000, 30000};
        int i = s_fail - 1;
        if (i >= (int)(sizeof(backoff_ms) / sizeof(backoff_ms[0]))) i = sizeof(backoff_ms) / sizeof(backoff_ms[0]) - 1;
        xTimerChangePeriod(s_retry, pdMS_TO_TICKS(backoff_ms[i]), 0);
        xTimerStart(s_retry, 0);
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_CONNECTED) {
        wifi_event_sta_connected_t *c = data;
        if (s_cur >= 0) {
            s_cache.idx = (uint8_t)s_cur;
            memcpy(s_cache.bssid, c->bssid, 6);
            s_cache.channel = c->channel;
            s_cache.valid = 1;
        }
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        s_fail = 0;
        xEventGroupSetBits(s_eg, BIT_UP);
        cache_save();
        wifi_ap_record_t ap;
        int rssi = esp_wifi_sta_get_ap_info(&ap) == ESP_OK ? ap.rssi : 0;
        ESP_LOGI(TAG, "up, rssi %d", rssi);
        aiglass_evt_post(AIGLASS_EVT_WIFI_UP, 0, rssi);
    }
}

esp_err_t sys_wifi_init(void)
{
    s_eg = xEventGroupCreate();
    s_retry = xTimerCreate("wifi_retry", pdMS_TO_TICKS(1000), pdFALSE, NULL, retry_cb);
    s_sta = esp_netif_create_default_wifi_sta();
    esp_netif_set_hostname(s_sta, "aiglass");
    wifi_init_config_t ic = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&ic));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_wifi, NULL);
    esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_wifi, NULL);
    cache_load();
    load_nets();
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    if (s_nnets) {
        xEventGroupSetBits(s_eg, BIT_WANTED);
        ESP_ERROR_CHECK(esp_wifi_start());
        s_started = true;
        esp_wifi_set_ps(WIFI_PS_MIN_MODEM);
    } else {
        ESP_LOGW(TAG, "no Wi-Fi configured");
    }
    return ESP_OK;
}

void sys_wifi_reload(void)
{
    char before[CFG_WIFI_MAX * 100];
    char after[CFG_WIFI_MAX * 100];
    size_t o = 0;
    for (int i = 0; i < s_nnets; i++) o += snprintf(before + o, sizeof(before) - o, "%s\x1f%s\x1e", s_nets[i].ssid, s_nets[i].pass);
    before[o] = 0;
    load_nets();
    o = 0;
    for (int i = 0; i < s_nnets; i++) o += snprintf(after + o, sizeof(after) - o, "%s\x1f%s\x1e", s_nets[i].ssid, s_nets[i].pass);
    after[o] = 0;
    if (!strcmp(before, after)) return;
    ESP_LOGI(TAG, "network list changed");
    s_cache.valid = 0;
    s_fail = 0;
    if (s_nnets && !s_sleeping) {
        xEventGroupSetBits(s_eg, BIT_WANTED);
        if (!s_started) { esp_wifi_start(); s_started = true; }
        else { esp_wifi_disconnect(); scan_and_connect(); }
    }
}

esp_netif_t *sys_wifi_ap_netif(void)
{
    if (!s_ap) s_ap = esp_netif_create_default_wifi_ap();
    return s_ap;
}

bool sys_wifi_is_up(void) { return s_eg && (xEventGroupGetBits(s_eg) & BIT_UP); }

int sys_wifi_rssi(void)
{
    wifi_ap_record_t ap;
    return sys_wifi_is_up() && esp_wifi_sta_get_ap_info(&ap) == ESP_OK ? ap.rssi : 0;
}

esp_err_t sys_wifi_wake(void)
{
    if (!s_eg) return ESP_ERR_INVALID_STATE;
    if (!s_nnets) return ESP_ERR_NOT_FOUND;
    s_sleeping = false;
    xEventGroupSetBits(s_eg, BIT_WANTED);
    if (!s_started) {
        s_started = true;
        return esp_wifi_start();         /* STA_START -> fast connect */
    }
    if (!sys_wifi_is_up()) connect_to(s_cache.valid && s_cache.idx < s_nnets ? s_cache.idx : 0, true);
    return ESP_OK;
}

esp_err_t sys_wifi_sleep(void)
{
    if (!s_eg || sys_setup_active()) return ESP_ERR_INVALID_STATE;
    xEventGroupClearBits(s_eg, BIT_WANTED);
    xTimerStop(s_retry, 0);
    s_sleeping = true;
    if (s_started) {
        esp_wifi_disconnect();
        esp_wifi_stop();
        s_started = false;
    }
    ESP_LOGI(TAG, "sleep");
    return ESP_OK;
}

esp_err_t sys_wifi_wait_up(uint32_t timeout_ms)
{
    if (sys_wifi_is_up()) return ESP_OK;
    esp_err_t err = sys_wifi_wake();
    if (err != ESP_OK) return err;
    EventBits_t b = xEventGroupWaitBits(s_eg, BIT_UP, pdFALSE, pdFALSE, pdMS_TO_TICKS(timeout_ms));
    return (b & BIT_UP) ? ESP_OK : ESP_ERR_TIMEOUT;
}
