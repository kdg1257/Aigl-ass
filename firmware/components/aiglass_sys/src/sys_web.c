/* Setup / settings web server: SoftAP captive portal + http://aiglass.local (PIN). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include "aiglass_bsp.h"
#include "aiglass_sys.h"
#include "sys_internal.h"
#include "cJSON.h"
#include "cfg_table.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_random.h"
#include "esp_wifi.h"
#include "lwip/sockets.h"

static const char *TAG = "web";

extern const char index_html_start[] asm("_binary_index_html_start");
extern const char index_html_end[] asm("_binary_index_html_end");

static httpd_handle_t s_srv;
static bool s_setup_mode;
static char s_pin[7];
static bool s_sdk_users;   /* once the SDK has the handle, keep the server */

const char *sys_web_pin(void)
{
    if (!s_pin[0]) snprintf(s_pin, sizeof(s_pin), "%06lu", (unsigned long)(esp_random() % 1000000));
    return s_pin;
}

/* client on the SoftAP (192.168.4.0/24) = physically next to the glasses -> no PIN */
static bool from_softap(httpd_req_t *req)
{
    int fd = httpd_req_to_sockfd(req);
    struct sockaddr_in6 a;
    socklen_t l = sizeof(a);
    if (getpeername(fd, (struct sockaddr *)&a, &l) != 0) return false;
    uint32_t ip4 = 0;
    if (a.sin6_family == AF_INET) ip4 = ((struct sockaddr_in *)&a)->sin_addr.s_addr;
    else if (a.sin6_family == AF_INET6) ip4 = a.sin6_addr.un.u32_addr[3];   /* v4-mapped */
#if CONFIG_AIGLASS_BOARD_EMULATOR
    (void)ip4;
    return true;   /* QEMU: only the PC reaches the guest (port forward bound to 127.0.0.1) = "next to the glasses" */
#else
    return (ntohl(ip4) & 0xFFFFFF00u) == 0xC0A80400u;
#endif
}

static bool authorized(httpd_req_t *req)
{
    if (s_setup_mode && from_softap(req)) return true;
    char pin[8] = {0};
    if (httpd_req_get_hdr_value_str(req, "X-PIN", pin, sizeof(pin)) == ESP_OK && !strcmp(pin, sys_web_pin())) {
        return true;
    }
    httpd_resp_set_status(req, "401 Unauthorized");
    httpd_resp_sendstr(req, "PIN required");
    return false;
}

static esp_err_t send_json(httpd_req_t *req, cJSON *j)
{
    char *s = cJSON_PrintUnformatted(j);
    cJSON_Delete(j);
    if (!s) return httpd_resp_send_500(req);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    esp_err_t e = httpd_resp_sendstr(req, s);
    free(s);
    return e;
}

static esp_err_t h_index(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, index_html_start, index_html_end - index_html_start - 1);
}

/* any unknown URL (captive portal probes) -> redirect to the page */
static esp_err_t h_redirect(httpd_req_t *req, httpd_err_code_t err)
{
    httpd_resp_set_status(req, "302 Found");
    httpd_resp_set_hdr(req, "Location", "http://192.168.4.1/");
    return httpd_resp_send(req, NULL, 0);
}

static esp_err_t h_info(httpd_req_t *req)
{
    if (!authorized(req)) return ESP_OK;
    cJSON *j = cJSON_CreateObject();
    cJSON_AddStringToObject(j, "fw", sys_fw_version());
    cJSON_AddStringToObject(j, "board", bsp_board_name());
    cJSON_AddStringToObject(j, "id", sys_device_id());
    cJSON_AddBoolToObject(j, "wifi_up", sys_wifi_is_up());
    cJSON_AddNumberToObject(j, "rssi", sys_wifi_rssi());
    char ip[16] = "";
    esp_netif_ip_info_t ii;
#if CONFIG_AIGLASS_BOARD_EMULATOR
    esp_netif_t *sta = esp_netif_get_handle_from_ifkey("ETH_DEF");
#else
    esp_netif_t *sta = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
#endif
    if (sta && esp_netif_get_ip_info(sta, &ii) == ESP_OK) snprintf(ip, sizeof(ip), IPSTR, IP2STR(&ii.ip));
    cJSON_AddStringToObject(j, "ip", ip);
    cJSON_AddNumberToObject(j, "battery", bsp_battery_percent());
    cJSON_AddBoolToObject(j, "setup", s_setup_mode);
    return send_json(req, j);
}

static esp_err_t h_get_config(httpd_req_t *req)
{
    if (!authorized(req)) return ESP_OK;
    cJSON *j = cJSON_CreateObject();
    cJSON *vals = cJSON_AddObjectToObject(j, "values");
    cJSON *sec = cJSON_AddObjectToObject(j, "secrets");
    for (int i = 0; cfg_table_at(i); i++) {
        const cfg_def_t *d = cfg_table_at(i);
        if (d->secret) cJSON_AddBoolToObject(sec, d->key, cfg_has(d->key));   /* never the value */
        else if (d->type == CFG_T_INT) cJSON_AddNumberToObject(vals, d->key, cfg_get_int(d->key, 0));
        else cJSON_AddStringToObject(vals, d->key, cfg_get_str(d->key, NULL));
    }
    return send_json(req, j);
}

static char *read_body(httpd_req_t *req, size_t max)
{
    if (req->content_len == 0 || req->content_len > max) return NULL;
    char *b = malloc(req->content_len + 1);
    if (!b) return NULL;
    size_t got = 0;
    while (got < req->content_len) {
        int r = httpd_req_recv(req, b + got, req->content_len - got);
        if (r <= 0) { free(b); return NULL; }
        got += r;
    }
    b[got] = 0;
    return b;
}

static esp_err_t h_post_config(httpd_req_t *req)
{
    if (!authorized(req)) return ESP_OK;
    char *body = read_body(req, 8192);
    cJSON *j = body ? cJSON_Parse(body) : NULL;
    free(body);
    if (!cJSON_IsObject(j)) { cJSON_Delete(j); httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "bad json"); return ESP_OK; }
    char bad[160] = "";
    cfg_begin();
    for (cJSON *it = j->child; it; it = it->next) {
        const cfg_def_t *d = cfg_table_find(it->string);
        if (!d) continue;                                  /* ignore unknown keys */
        esp_err_t e = ESP_OK;
        if (cJSON_IsNull(it)) e = cfg_erase(d->key);
        else if (d->type == CFG_T_INT && cJSON_IsNumber(it)) e = cfg_set_int(d->key, (int32_t)it->valuedouble);
        else if (d->type == CFG_T_STR && cJSON_IsString(it)) {
            const char *v = it->valuestring;
            if (d->secret && !v[0]) continue;              /* empty secret = unchanged */
            if (cfg_get_str(d->key, NULL)[0] || v[0]) {
                if (strcmp(cfg_get_str(d->key, NULL), v)) e = cfg_set_str(d->key, v);
            }
        } else e = ESP_ERR_INVALID_ARG;
        if (e != ESP_OK && strlen(bad) < sizeof(bad) - 20) {
            strlcat(bad, d->key, sizeof(bad));
            strlcat(bad, " ", sizeof(bad));
        }
    }
    cfg_set_int(CFG_SETUP_DONE, 1);
    cfg_commit();
    cJSON_Delete(j);
    if (bad[0]) {
        char msg[200];
        snprintf(msg, sizeof(msg), "잘못된 값: %s", bad);
        httpd_resp_set_status(req, "400 Bad Request");
        return httpd_resp_sendstr(req, msg);
    }
    return httpd_resp_sendstr(req, "ok");
}

static esp_err_t h_scan(httpd_req_t *req)
{
    if (!authorized(req)) return ESP_OK;
    wifi_scan_config_t sc = {.show_hidden = false};
    cJSON *arr = cJSON_CreateArray();
#if CONFIG_AIGLASS_BOARD_EMULATOR
    static const char *const emu_aps[] = {"AiGlass-EMU-NET", "Home-WiFi (virtual)"};
    for (int i = 0; i < 2; i++) {
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "ssid", emu_aps[i]);
        cJSON_AddNumberToObject(o, "rssi", -45 - 20 * i);
        cJSON_AddBoolToObject(o, "open", i == 0);
        cJSON_AddItemToArray(arr, o);
    }
    const bool real_scan = false;
#else
    const bool real_scan = true;
#endif
    if (real_scan && esp_wifi_scan_start(&sc, true) == ESP_OK) {
        uint16_t n = 20;
        wifi_ap_record_t *r = calloc(n, sizeof(*r));
        if (r && esp_wifi_scan_get_ap_records(&n, r) == ESP_OK) {
            for (int i = 0; i < n; i++) {
                if (!r[i].ssid[0]) continue;
                bool dup = false;
                for (cJSON *e = arr->child; e; e = e->next) {
                    if (!strcmp(cJSON_GetObjectItem(e, "ssid")->valuestring, (char *)r[i].ssid)) { dup = true; break; }
                }
                if (dup) continue;
                cJSON *o = cJSON_CreateObject();
                cJSON_AddStringToObject(o, "ssid", (char *)r[i].ssid);
                cJSON_AddNumberToObject(o, "rssi", r[i].rssi);
                cJSON_AddBoolToObject(o, "open", r[i].authmode == WIFI_AUTH_OPEN);
                cJSON_AddItemToArray(arr, o);
            }
        }
        free(r);
    }
    return send_json(req, arr);
}

static esp_err_t h_reboot(httpd_req_t *req)
{
    if (!authorized(req)) return ESP_OK;
    httpd_resp_sendstr(req, "ok");
    sys_restart();
    return ESP_OK;
}

static esp_err_t h_ota(httpd_req_t *req)
{
    if (!authorized(req)) return ESP_OK;
    if (req->content_len < 1024) { httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "empty"); return ESP_OK; }
    esp_err_t err = sys_ota_write_begin(req->content_len);
    if (err != ESP_OK) { httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, esp_err_to_name(err)); return ESP_OK; }
    char *buf = malloc(4096);
    size_t left = req->content_len;
    while (buf && left > 0 && err == ESP_OK) {
        int r = httpd_req_recv(req, buf, left < 4096 ? left : 4096);
        if (r == HTTPD_SOCK_ERR_TIMEOUT) continue;
        if (r <= 0) { err = ESP_FAIL; break; }
        err = sys_ota_write(buf, r);
        left -= r;
    }
    free(buf);
    if (err != ESP_OK || left) {
        sys_ota_write_abort();
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "write failed");
        return ESP_OK;
    }
    err = sys_ota_write_end(false);
    if (err != ESP_OK) { httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "invalid image"); return ESP_OK; }
    httpd_resp_sendstr(req, "ok");
    sys_restart();
    return ESP_OK;
}

esp_err_t sys_web_server_start(bool setup_mode)
{
    s_setup_mode = setup_mode;
    if (s_srv) return ESP_OK;
    httpd_config_t c = HTTPD_DEFAULT_CONFIG();
    c.stack_size = 8192;
    c.max_uri_handlers = 8 + 16;   /* 7 own + 16 for the SDK */
    c.lru_purge_enable = true;
    c.recv_wait_timeout = 15;
    esp_err_t err = httpd_start(&s_srv, &c);
    if (err != ESP_OK) return err;
    const httpd_uri_t uris[] = {
        {.uri = "/", .method = HTTP_GET, .handler = h_index},
        {.uri = "/api/info", .method = HTTP_GET, .handler = h_info},
        {.uri = "/api/config", .method = HTTP_GET, .handler = h_get_config},
        {.uri = "/api/config", .method = HTTP_POST, .handler = h_post_config},
        {.uri = "/api/scan", .method = HTTP_GET, .handler = h_scan},
        {.uri = "/api/reboot", .method = HTTP_POST, .handler = h_reboot},
        {.uri = "/api/ota", .method = HTTP_POST, .handler = h_ota},
    };
    for (size_t i = 0; i < sizeof(uris) / sizeof(uris[0]); i++) httpd_register_uri_handler(s_srv, &uris[i]);
    httpd_register_err_handler(s_srv, HTTPD_404_NOT_FOUND, h_redirect);
    ESP_LOGI(TAG, "web server up (%s)", setup_mode ? "setup" : "PIN");
    return ESP_OK;
}

void sys_web_server_stop(void)
{
    if (s_sdk_users) { s_setup_mode = false; return; }   /* SDK still uses it: just leave setup mode */
    if (s_srv) httpd_stop(s_srv);
    s_srv = NULL;
}

esp_err_t sys_web_start(void)
{
    sys_web_pin();
    return sys_web_server_start(s_setup_mode);
}

httpd_handle_t sys_httpd(void)
{
    if (!s_srv) sys_web_start();
    s_sdk_users = s_srv != NULL;
    return s_srv;
}


esp_err_t sys_web_stop(void)
{
    if (s_setup_mode || s_sdk_users) return ESP_ERR_INVALID_STATE;
    sys_web_server_stop();
    return ESP_OK;
}
