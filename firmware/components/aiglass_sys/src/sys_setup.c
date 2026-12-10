/* Setup mode: SoftAP AiGlass-XXXX (WPA2, random password) + captive DNS + web page. */
#include <stdio.h>
#include <string.h>
#include "aiglass_sys.h"
#include "sys_internal.h"
#include "dns_reply.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/sockets.h"

static const char *TAG = "setup";
static sys_setup_info_t s_info;
static bool s_active;
static TaskHandle_t s_dns_task;
static int s_dns_sock = -1;

static void dns_task(void *arg)
{
    uint8_t q[512], r[600];
    uint32_t ip = htonl(0xC0A80401);   /* 192.168.4.1 */
    while (s_dns_sock >= 0) {
        struct sockaddr_in from;
        socklen_t fl = sizeof(from);
        int n = recvfrom(s_dns_sock, q, sizeof(q), 0, (struct sockaddr *)&from, &fl);
        if (n <= 0) continue;
        size_t rl = dns_build_reply(q, n, ip, r, sizeof(r));
        if (rl) sendto(s_dns_sock, r, rl, 0, (struct sockaddr *)&from, fl);
    }
    s_dns_task = NULL;
    vTaskDelete(NULL);
}

esp_err_t sys_dns_start(void)
{
    if (s_dns_sock >= 0) return ESP_OK;
    s_dns_sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s_dns_sock < 0) return ESP_FAIL;
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons(53), .sin_addr.s_addr = htonl(INADDR_ANY)};
    if (bind(s_dns_sock, (struct sockaddr *)&a, sizeof(a)) != 0) {
        close(s_dns_sock);
        s_dns_sock = -1;
        return ESP_FAIL;
    }
    struct timeval tv = {.tv_sec = 1};
    setsockopt(s_dns_sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    xTaskCreate(dns_task, "dns", 3072, NULL, 4, &s_dns_task);
    return ESP_OK;
}

void sys_dns_stop(void)
{
    int s = s_dns_sock;
    s_dns_sock = -1;
    if (s >= 0) close(s);
}

esp_err_t sys_setup_start(void)
{
    if (s_active) return ESP_OK;
    sys_wifi_ap_netif();
    snprintf(s_info.ssid, sizeof(s_info.ssid), "AiGlass-%s", sys_device_id());
    /* 8 digits: easy to type on a phone, shown on the HUD */
    snprintf(s_info.password, sizeof(s_info.password), "%08lu", (unsigned long)(esp_random() % 100000000));
    strlcpy(s_info.url, "http://192.168.4.1", sizeof(s_info.url));
    strlcpy(s_info.pin, sys_web_pin(), sizeof(s_info.pin));

    wifi_config_t ap = {0};
    strlcpy((char *)ap.ap.ssid, s_info.ssid, sizeof(ap.ap.ssid));
    ap.ap.ssid_len = strlen(s_info.ssid);
    strlcpy((char *)ap.ap.password, s_info.password, sizeof(ap.ap.password));
    ap.ap.authmode = WIFI_AUTH_WPA2_PSK;
    ap.ap.max_connection = 2;
    ap.ap.channel = 6;
    ap.ap.pmf_cfg.required = false;

    esp_wifi_set_ps(WIFI_PS_NONE);
    esp_err_t err = esp_wifi_set_mode(WIFI_MODE_APSTA);
    if (err == ESP_OK) err = esp_wifi_set_config(WIFI_IF_AP, &ap);
    if (err == ESP_OK) {
        esp_err_t e = esp_wifi_start();
        if (e != ESP_OK && e != ESP_ERR_WIFI_CONN) err = e;
    }
    if (err != ESP_OK) { ESP_LOGE(TAG, "softap: %s", esp_err_to_name(err)); return err; }
    s_active = true;
    sys_dns_start();
    sys_web_server_start(true);
    ESP_LOGI(TAG, "setup mode: %s / %s", s_info.ssid, s_info.password);
    aiglass_evt_post(AIGLASS_EVT_SETUP_STARTED, 0, 0);
    return ESP_OK;
}

esp_err_t sys_setup_stop(void)
{
    if (!s_active) return ESP_OK;
    s_active = false;
    sys_dns_stop();
    sys_web_server_stop();
    esp_wifi_set_mode(WIFI_MODE_STA);
    esp_wifi_set_ps(WIFI_PS_MIN_MODEM);
    aiglass_evt_post(AIGLASS_EVT_SETUP_STOPPED, 0, 0);
    return ESP_OK;
}

bool sys_setup_active(void) { return s_active; }

esp_err_t sys_setup_info(sys_setup_info_t *out)
{
    if (!out) return ESP_ERR_INVALID_ARG;
    if (!s_active) return ESP_ERR_INVALID_STATE;
    *out = s_info;
    return ESP_OK;
}
