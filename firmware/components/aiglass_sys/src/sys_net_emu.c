/*
 * Emulator board only: virtual Wi-Fi + setup mode on top of the QEMU OpenCores
 * Ethernet NIC (user-mode networking = the PC's internet connection).
 *
 * Replaces sys_wifi.c and sys_setup.c with the same API and the same events:
 *  - the "Wi-Fi" counts as connected only when at least one network is saved in
 *    the config (wifi.N.ssid) and it is not asleep, so the first-boot setup flow
 *    is the real one: setup mode -> save a network on the settings page -> WIFI_UP.
 *    Any SSID is accepted by the virtual access point.
 *  - sleep/wake behave like the real fast reconnect (WIFI_DOWN / WIFI_UP after
 *    ~300 ms); the Ethernet link itself stays up.
 *  - setup mode has no SoftAP: the settings page is opened from the PC
 *    (http://localhost:8080, forwarded by tools/emulate.sh), which counts as
 *    "next to the glasses" (no PIN), like a phone on the SoftAP.
 */
#include <stdio.h>
#include <string.h>
#include "aiglass_sys.h"
#include "sys_internal.h"
#include "esp_eth.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_random.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/timers.h"

static const char *TAG = "wifi(emu)";

#define BIT_UP     BIT0
#define BIT_LINK   BIT1     /* Ethernet has an IP */
#define BIT_WANTED BIT2

static EventGroupHandle_t s_eg;
static esp_netif_t *s_netif;
static TimerHandle_t s_assoc;
static int s_nnets;
static bool s_setup;
static sys_setup_info_t s_info;

static void load_nets(void)
{
    s_nnets = 0;
    for (int i = 0; i < CFG_WIFI_MAX; i++) {
        char k[16];
        snprintf(k, sizeof(k), CFG_WIFI_SSID_FMT, i);
        if (cfg_get_str(k, "")[0]) s_nnets++;
    }
}

bool sys_wifi_sta_configured(void) { return s_nnets > 0; }

static void go_down(void)
{
    if (xEventGroupGetBits(s_eg) & BIT_UP) {
        xEventGroupClearBits(s_eg, BIT_UP);
        aiglass_evt_post(AIGLASS_EVT_WIFI_DOWN, 0, 0);
    }
}

/* "association" finished: up if everything is in place */
static void assoc_cb(TimerHandle_t t)
{
    EventBits_t b = xEventGroupGetBits(s_eg);
    if ((b & BIT_LINK) && (b & BIT_WANTED) && s_nnets && !(b & BIT_UP)) {
        xEventGroupSetBits(s_eg, BIT_UP);
        ESP_LOGI(TAG, "up, rssi -45 (virtual AP)");
        aiglass_evt_post(AIGLASS_EVT_WIFI_UP, 0, -45);
    }
}

static void try_connect(void)
{
    /* ~300 ms like a fast reconnect to a cached BSSID */
    xTimerChangePeriod(s_assoc, pdMS_TO_TICKS(300), 0);
    xTimerStart(s_assoc, 0);
}

static void on_ip(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (base == IP_EVENT && id == IP_EVENT_ETH_GOT_IP) {
        ip_event_got_ip_t *e = data;
        ESP_LOGI(TAG, "virtual link " IPSTR, IP2STR(&e->ip_info.ip));
        xEventGroupSetBits(s_eg, BIT_LINK);
        try_connect();
    } else if (base == ETH_EVENT && id == ETHERNET_EVENT_DISCONNECTED) {
        xEventGroupClearBits(s_eg, BIT_LINK);
        go_down();
    }
}

esp_err_t sys_wifi_init(void)
{
    s_eg = xEventGroupCreate();
    s_assoc = xTimerCreate("wifi_assoc", pdMS_TO_TICKS(300), pdFALSE, NULL, assoc_cb);
    esp_netif_config_t nc = ESP_NETIF_DEFAULT_ETH();
    s_netif = esp_netif_new(&nc);
    esp_netif_set_hostname(s_netif, "aiglass");

    eth_mac_config_t mac_cfg = ETH_MAC_DEFAULT_CONFIG();
    eth_phy_config_t phy_cfg = ETH_PHY_DEFAULT_CONFIG();
    phy_cfg.autonego_timeout_ms = 100;
    esp_eth_mac_t *mac = esp_eth_mac_new_openeth(&mac_cfg);
    esp_eth_phy_t *phy = esp_eth_phy_new_dp83848(&phy_cfg);
    esp_eth_config_t ec = ETH_DEFAULT_CONFIG(mac, phy);
    esp_eth_handle_t eth;
    esp_err_t err = esp_eth_driver_install(&ec, &eth);
    if (err != ESP_OK) { ESP_LOGE(TAG, "openeth: %s (run under tools/emulate.sh)", esp_err_to_name(err)); return err; }
    esp_netif_attach(s_netif, esp_eth_new_netif_glue(eth));
    esp_event_handler_register(IP_EVENT, IP_EVENT_ETH_GOT_IP, on_ip, NULL);
    esp_event_handler_register(ETH_EVENT, ETHERNET_EVENT_DISCONNECTED, on_ip, NULL);
    load_nets();
    if (s_nnets) xEventGroupSetBits(s_eg, BIT_WANTED);
    else ESP_LOGW(TAG, "no Wi-Fi configured");
    return esp_eth_start(eth);
}

void sys_wifi_reload(void)
{
    int before = s_nnets;
    load_nets();
    if (before == s_nnets) return;
    ESP_LOGI(TAG, "network list changed (%d)", s_nnets);
    if (!s_nnets) { go_down(); return; }
    xEventGroupSetBits(s_eg, BIT_WANTED);
    try_connect();
}

esp_netif_t *sys_wifi_ap_netif(void) { return NULL; }

bool sys_wifi_is_up(void) { return s_eg && (xEventGroupGetBits(s_eg) & BIT_UP); }

int sys_wifi_rssi(void) { return sys_wifi_is_up() ? -45 : 0; }

esp_err_t sys_wifi_wake(void)
{
    if (!s_eg) return ESP_ERR_INVALID_STATE;
    if (!s_nnets) return ESP_ERR_NOT_FOUND;
    xEventGroupSetBits(s_eg, BIT_WANTED);
    if (!sys_wifi_is_up()) try_connect();
    return ESP_OK;
}

esp_err_t sys_wifi_sleep(void)
{
    if (!s_eg || s_setup) return ESP_ERR_INVALID_STATE;
    xEventGroupClearBits(s_eg, BIT_WANTED);
    xTimerStop(s_assoc, 0);
    go_down();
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

/* ------------------------------------------------------------ setup mode */
esp_err_t sys_dns_start(void) { return ESP_OK; }
void sys_dns_stop(void) {}

esp_err_t sys_setup_start(void)
{
    if (s_setup) return ESP_OK;
    snprintf(s_info.ssid, sizeof(s_info.ssid), "AiGlass-%s", sys_device_id());
    snprintf(s_info.password, sizeof(s_info.password), "%08lu", (unsigned long)(esp_random() % 100000000));
    strlcpy(s_info.url, "http://localhost:8080", sizeof(s_info.url));
    strlcpy(s_info.pin, sys_web_pin(), sizeof(s_info.pin));
    s_setup = true;
    sys_web_server_start(true);
    ESP_LOGI(TAG, "setup mode: open %s on the PC (virtual SoftAP %s / %s)", s_info.url, s_info.ssid, s_info.password);
    aiglass_evt_post(AIGLASS_EVT_SETUP_STARTED, 0, 0);
    return ESP_OK;
}

esp_err_t sys_setup_stop(void)
{
    if (!s_setup) return ESP_OK;
    s_setup = false;
    sys_web_server_stop();
    aiglass_evt_post(AIGLASS_EVT_SETUP_STOPPED, 0, 0);
    return ESP_OK;
}

bool sys_setup_active(void) { return s_setup; }

esp_err_t sys_setup_info(sys_setup_info_t *out)
{
    if (!out) return ESP_ERR_INVALID_ARG;
    if (!s_setup) return ESP_ERR_INVALID_STATE;
    *out = s_info;
    return ESP_OK;
}
