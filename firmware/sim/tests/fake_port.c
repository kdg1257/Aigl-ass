/* 테스트용 포트: 설정은 표, HTTP는 미리 넣은 응답을 임의 조각 크기로 흘려보냄 */
#include "ai_port.h"
#include "fake_port.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

fake_http_t g_fake;
static char *s_body;
static struct { const char *k, *v; } cfgtab[32];
static int ncfg;

void fake_cfg_set(const char *k, const char *v)
{
    for (int i = 0; i < ncfg; i++) if (!strcmp(cfgtab[i].k, k)) { cfgtab[i].v = v; return; }
    cfgtab[ncfg].k = k; cfgtab[ncfg++].v = v;
}
void fake_cfg_clear(void) { ncfg = 0; }

const char *ai_cfg_str(const char *key, const char *def)
{
    for (int i = 0; i < ncfg; i++) if (!strcmp(cfgtab[i].k, key)) return cfgtab[i].v;
    return def ? def : "";
}
int32_t ai_cfg_int(const char *key, int32_t def) { const char *v = ai_cfg_str(key, NULL); return v && *v ? atoi(v) : def; }
void *ai_malloc_large(size_t n) { return malloc(n); }
void ai_log(int level, const char *fmt, ...) { (void)level; (void)fmt; }
esp_err_t ai_play_pcm(const int16_t *pcm, size_t samples, uint32_t rate) { (void)pcm; g_fake.played_samples = samples; g_fake.played_rate = rate; return ESP_OK; }

esp_err_t ai_http_post(const char *url, const ai_header_t *hdrs, int nhdrs, const void *body, size_t body_len,
                       ai_http_data_cb cb, void *ctx, int *status, int timeout_ms)
{
    (void)timeout_ms;
    g_fake.calls++;
    snprintf(g_fake.url, sizeof g_fake.url, "%s", url);
    free(s_body);
    s_body = malloc(body_len + 1);
    memcpy(s_body, body, body_len); s_body[body_len] = 0;
    g_fake.body = s_body;
    g_fake.body_len = body_len;
    g_fake.hdr_dump[0] = 0;
    for (int i = 0; i < nhdrs; i++) {
        strncat(g_fake.hdr_dump, hdrs[i].name, sizeof g_fake.hdr_dump - strlen(g_fake.hdr_dump) - 1);
        strncat(g_fake.hdr_dump, ": ", sizeof g_fake.hdr_dump - strlen(g_fake.hdr_dump) - 1);
        strncat(g_fake.hdr_dump, hdrs[i].value, sizeof g_fake.hdr_dump - strlen(g_fake.hdr_dump) - 1);
        strncat(g_fake.hdr_dump, "\n", sizeof g_fake.hdr_dump - strlen(g_fake.hdr_dump) - 1);
    }
    *status = g_fake.status;
    if (g_fake.status == 0) return ESP_FAIL;
    size_t n = g_fake.resp_len ? g_fake.resp_len : strlen(g_fake.resp);
    size_t step = g_fake.chunk ? g_fake.chunk : 7;
    for (size_t off = 0; off < n; off += step) {
        size_t l = off + step > n ? n - off : step;
        if (cb(g_fake.resp + off, l, ctx)) break;
    }
    return ESP_OK;
}
