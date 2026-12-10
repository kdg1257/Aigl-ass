/* OTA: (1) online — cfg ota.url points at a JSON manifest
 *        {"version":"1.0.1","builds":{"aiglass_v1":"https://…/aiglass-aiglass_v1-app-1.0.1.bin", …}}
 *      (2) upload through the setup web page (sys_ota_write_*).
 * Rollback is enabled: a new image must call sys_app_ready() or it is reverted on next reset. */
#include <stdlib.h>
#include <string.h>
#include "aiglass_bsp.h"
#include "aiglass_sys.h"
#include "sys_internal.h"
#include "cJSON.h"
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_https_ota.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "semver.h"

static const char *TAG = "ota";

static char s_avail_ver[32];
static char *s_avail_url;
static esp_ota_handle_t s_up;
static const esp_partition_t *s_up_part;
static bool s_busy;

esp_err_t sys_ota_init(void) { return ESP_OK; }

void sys_app_ready(void)
{
    const esp_partition_t *run = esp_ota_get_running_partition();
    esp_ota_img_states_t st;
    if (esp_ota_get_state_partition(run, &st) == ESP_OK && st == ESP_OTA_IMG_PENDING_VERIFY) {
        ESP_LOGI(TAG, "new firmware confirmed");
        esp_ota_mark_app_valid_cancel_rollback();
    }
}

/* ------------------------------------------------------------ upload path */
esp_err_t sys_ota_write_begin(size_t total)
{
    if (s_busy) return ESP_ERR_INVALID_STATE;
    s_up_part = esp_ota_get_next_update_partition(NULL);
    if (!s_up_part) return ESP_ERR_NOT_FOUND;
    if (total > s_up_part->size) return ESP_ERR_INVALID_SIZE;
    esp_err_t err = esp_ota_begin(s_up_part, total, &s_up);
    if (err == ESP_OK) s_busy = true;
    return err;
}

esp_err_t sys_ota_write(const void *data, size_t len)
{
    return s_busy ? esp_ota_write(s_up, data, len) : ESP_ERR_INVALID_STATE;
}

void sys_ota_write_abort(void)
{
    if (s_busy) esp_ota_abort(s_up);
    s_busy = false;
}

esp_err_t sys_ota_write_end(bool reboot)
{
    if (!s_busy) return ESP_ERR_INVALID_STATE;
    s_busy = false;
    esp_err_t err = esp_ota_end(s_up);         /* validates image + checksum */
    if (err == ESP_OK) err = esp_ota_set_boot_partition(s_up_part);
    if (err == ESP_OK && reboot) sys_restart();
    return err;
}

/* ------------------------------------------------------------ online path */
static char *http_get_small(const char *url, size_t max)
{
    esp_http_client_config_t c = {.url = url, .crt_bundle_attach = esp_crt_bundle_attach, .timeout_ms = 8000};
    esp_http_client_handle_t h = esp_http_client_init(&c);
    if (!h) return NULL;
    char *buf = NULL;
    if (esp_http_client_open(h, 0) == ESP_OK) {
        esp_http_client_fetch_headers(h);
        if (esp_http_client_get_status_code(h) == 200) {
            buf = calloc(1, max + 1);
            int got = 0, r;
            while (buf && got < (int)max && (r = esp_http_client_read(h, buf + got, max - got)) > 0) got += r;
        }
    }
    esp_http_client_cleanup(h);
    return buf;
}

static void check_task(void *arg)
{
    const char *url = cfg_get_str(CFG_OTA_URL, "");
    if (url[0] && sys_wifi_wait_up(10000) == ESP_OK) {
        char *body = http_get_small(url, 4096);
        cJSON *j = body ? cJSON_Parse(body) : NULL;
        free(body);
        cJSON *ver = cJSON_GetObjectItem(j, "version");
        cJSON *bin = cJSON_GetObjectItem(cJSON_GetObjectItem(j, "builds"), bsp_board_name());
        if (cJSON_IsString(ver) && cJSON_IsString(bin) && semver_cmp(ver->valuestring, sys_fw_version()) > 0) {
            strlcpy(s_avail_ver, ver->valuestring, sizeof(s_avail_ver));
            free(s_avail_url);
            s_avail_url = strdup(bin->valuestring);
            ESP_LOGI(TAG, "update %s available", s_avail_ver);
            aiglass_evt_post(AIGLASS_EVT_OTA_AVAILABLE, 0, 0);
        }
        cJSON_Delete(j);
    }
    vTaskDelete(NULL);
}

esp_err_t sys_ota_check(void)
{
    if (!cfg_get_str(CFG_OTA_URL, "")[0]) return ESP_ERR_NOT_FOUND;
    return xTaskCreate(check_task, "ota_chk", 6144, NULL, 3, NULL) == pdPASS ? ESP_OK : ESP_ERR_NO_MEM;
}

const char *sys_ota_available_version(void) { return s_avail_ver[0] ? s_avail_ver : NULL; }

static void update_task(void *arg)
{
    esp_http_client_config_t hc = {
        .url = s_avail_url,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .timeout_ms = 15000,
        .keep_alive_enable = true,
    };
    esp_https_ota_config_t oc = {.http_config = &hc};
    esp_https_ota_handle_t h = NULL;
    esp_err_t err = esp_https_ota_begin(&oc, &h);
    int last = -1;
    while (err == ESP_OK) {
        err = esp_https_ota_perform(h);
        if (err != ESP_ERR_HTTPS_OTA_IN_PROGRESS) break;
        int total = esp_https_ota_get_image_size(h), done = esp_https_ota_get_image_len_read(h);
        int pct = total > 0 ? done * 100 / total : 0;
        if (pct / 5 != last / 5) { last = pct; aiglass_evt_post(AIGLASS_EVT_OTA_PROGRESS, 0, pct); }
        err = ESP_OK;
    }
    if (err == ESP_OK && esp_https_ota_is_complete_data_received(h)) {
        err = esp_https_ota_finish(h);
        if (err == ESP_OK) {
            aiglass_evt_post(AIGLASS_EVT_OTA_PROGRESS, 0, 100);
            vTaskDelay(pdMS_TO_TICKS(500));
            sys_restart();
        }
    } else if (h) {
        esp_https_ota_abort(h);
    }
    ESP_LOGE(TAG, "update failed: %s", esp_err_to_name(err));
    aiglass_evt_post(AIGLASS_EVT_OTA_PROGRESS, 0, -1);
    s_busy = false;
    vTaskDelete(NULL);
}

esp_err_t sys_ota_start(void)
{
    if (!s_avail_url) return ESP_ERR_NOT_FOUND;
    if (s_busy) return ESP_ERR_INVALID_STATE;
    s_busy = true;
    if (xTaskCreate(update_task, "ota", 8192, NULL, 4, NULL) != pdPASS) { s_busy = false; return ESP_ERR_NO_MEM; }
    return ESP_OK;
}
