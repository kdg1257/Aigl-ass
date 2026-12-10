/* ESP-IDF 포트: esp_http_client(TLS + 인증서 번들), aiglass_cfg, PSRAM, BSP 스피커 */
#include "ai_port.h"
#include "aiglass_cfg.h"
#include "aiglass_bsp.h"
#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

static const char *TAG = "aiglass_ai";

esp_err_t ai_http_post(const char *url, const ai_header_t *hdrs, int nhdrs,
                       const void *body, size_t body_len,
                       ai_http_data_cb cb, void *ctx, int *status, int timeout_ms)
{
    *status = 0;
    esp_http_client_config_t cfg = {
        .url = url,
        .method = HTTP_METHOD_POST,
        .timeout_ms = timeout_ms,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .buffer_size = 4096,
        .buffer_size_tx = 2048,
        .keep_alive_enable = true,
    };
    esp_http_client_handle_t c = esp_http_client_init(&cfg);
    if (!c) return ESP_ERR_NO_MEM;
    for (int i = 0; i < nhdrs; i++) esp_http_client_set_header(c, hdrs[i].name, hdrs[i].value);

    esp_err_t err = esp_http_client_open(c, (int)body_len);
    if (err != ESP_OK) { ESP_LOGE(TAG, "open: %s", esp_err_to_name(err)); goto out; }
    for (size_t off = 0; off < body_len;) {
        int w = esp_http_client_write(c, (const char *)body + off, (int)(body_len - off));
        if (w <= 0) { err = ESP_FAIL; ESP_LOGE(TAG, "write failed at %u", (unsigned)off); goto out; }
        off += (size_t)w;
    }
    if (esp_http_client_fetch_headers(c) < 0) { err = ESP_FAIL; goto out; }
    *status = esp_http_client_get_status_code(c);
    char *buf = malloc(2048);
    if (!buf) { err = ESP_ERR_NO_MEM; goto out; }
    for (;;) {
        int n = esp_http_client_read(c, buf, 2048);
        if (n < 0) { err = ESP_FAIL; break; }
        if (n == 0) {
            if (esp_http_client_is_complete_data_received(c)) break;
            if (errno == EAGAIN) continue;
            break;
        }
        if (cb(buf, (size_t)n, ctx)) break;   /* 취소 */
    }
    free(buf);
out:
    esp_http_client_close(c);
    esp_http_client_cleanup(c);
    return err;
}

const char *ai_cfg_str(const char *key, const char *def) { const char *v = cfg_get_str(key, def); return v ? v : (def ? def : ""); }
int32_t ai_cfg_int(const char *key, int32_t def) { return cfg_get_int(key, def); }

void *ai_malloc_large(size_t n)
{
    void *p = heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    return p ? p : malloc(n);
}

void ai_log(int level, const char *fmt, ...)
{
    char b[256];
    va_list ap; va_start(ap, fmt); vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
    switch (level) {
    case 0: ESP_LOGE(TAG, "%s", b); break;
    case 1: ESP_LOGW(TAG, "%s", b); break;
    case 2: ESP_LOGI(TAG, "%s", b); break;
    default: ESP_LOGD(TAG, "%s", b);
    }
}

esp_err_t ai_play_pcm(const int16_t *pcm, size_t samples, uint32_t rate) { return bsp_speaker_play_pcm(pcm, samples, rate); }
