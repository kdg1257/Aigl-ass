/* aiglass_ai 호스트 포트: libcurl HTTPS (실제 Claude/OpenAI 호출) 또는 --fake-ai 가짜 응답 */
#include "ai_port.h"
#include "aiglass_cfg.h"
#include "aiglass_bsp.h"
#include "sim.h"
#include <curl/curl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

bool g_sim_fake_ai;

const char *ai_cfg_str(const char *key, const char *def) { return cfg_get_str(key, def); }
int32_t ai_cfg_int(const char *key, int32_t def) { return cfg_get_int(key, def); }
void *ai_malloc_large(size_t n) { return malloc(n); }
void ai_log(int level, const char *fmt, ...)
{
    if (g_sim_quiet && level > 0) return;
    static const char *L = "EWID";
    va_list ap; va_start(ap, fmt);
    fprintf(stderr, "[ai %c] ", L[level & 3]); vfprintf(stderr, fmt, ap); fputc('\n', stderr);
    va_end(ap);
}
esp_err_t ai_play_pcm(const int16_t *pcm, size_t n, uint32_t rate) { return bsp_speaker_play_pcm(pcm, n, rate); }

/* ---- 가짜 응답 (API 키 없이 UI 데모/스크린샷) ---- */
static const char *fake_answer(const char *body)
{
    if (strstr(body, "에스프레소")) return "에스프레소는 곱게 간 원두에 뜨거운 물을 9기압 정도로 25초쯤 통과시켜 뽑은 진한 커피예요. "
        "위에 크레마라는 갈색 거품이 생기고, 라떼와 카푸치노의 바탕이 돼요. 한 잔에 카페인은 60mg 정도예요. "
        "쓴맛이 강하면 분쇄를 굵게, 시큼하면 곱게 조절해 보세요.";
    if (strstr(body, "\"type\":\"image\"")) return "빨간 머그컵이에요. 커피가 반쯤 남아 있고, 왼쪽에 메모지가 보여요.";
    if (strstr(body, "날씨")) return "지금 서울은 맑고 영하 2도예요. 오후에 바람이 강해지니 목도리를 챙기세요.";
    return "네, 듣고 있어요. 지금은 시뮬레이터의 가짜 답변이에요. API 키를 넣으면 Claude가 실제로 답해요.";
}

static esp_err_t fake_post(const char *url, const char *body, ai_http_data_cb cb, void *ctx, int *status)
{
    *status = 200;
    if (strstr(url, "transcriptions")) {
        usleep(400 * 1000);
        const char *q = getenv("AIGLASS_SIM_QUESTION");
        char js[300];
        snprintf(js, sizeof js, "{\"text\":\"%s\"}", q ? q : "오늘 날씨 어때?");
        cb(js, strlen(js), ctx);
        return ESP_OK;
    }
    if (strstr(url, "anthropic")) {
        usleep(900 * 1000);   /* 첫 글자까지 */
        const char *ans = fake_answer(body);
        char ev[512];
        int n = snprintf(ev, sizeof ev, "event: message_start\ndata: {\"type\":\"message_start\",\"message\":{\"model\":\"claude-opus-5-5\"}}\n\n");
        cb(ev, (size_t)n, ctx);
        const char *p = ans;
        while (*p) {
            const char *q = p; int k = 0;
            while (*q && k < 3) { q++; while ((*q & 0xC0) == 0x80) q++; k++; }   /* 3글자씩 */
            n = snprintf(ev, sizeof ev, "event: content_block_delta\ndata: {\"type\":\"content_block_delta\",\"index\":0,\"delta\":{\"type\":\"text_delta\",\"text\":\"%.*s\"}}\n\n", (int)(q - p), p);
            if (cb(ev, (size_t)n, ctx)) return ESP_OK;
            usleep(70 * 1000);
            p = q;
        }
        n = snprintf(ev, sizeof ev, "event: message_delta\ndata: {\"type\":\"message_delta\",\"delta\":{\"stop_reason\":\"end_turn\"}}\n\nevent: message_stop\ndata: {\"type\":\"message_stop\"}\n\n");
        cb(ev, (size_t)n, ctx);
        return ESP_OK;
    }
    *status = 404;
    return ESP_OK;
}

/* ---- libcurl ---- */
typedef struct { ai_http_data_cb cb; void *ctx; int aborted; } wctx_t;
static size_t on_write(char *p, size_t sz, size_t nm, void *u)
{
    wctx_t *w = u;
    if (w->cb(p, sz * nm, w->ctx)) { w->aborted = 1; return 0; }
    return sz * nm;
}

esp_err_t ai_http_post(const char *url, const ai_header_t *hdrs, int nhdrs, const void *body, size_t body_len,
                       ai_http_data_cb cb, void *ctx, int *status, int timeout_ms)
{
    *status = 0;
    if (g_sim_fake_ai) return fake_post(url, body, cb, ctx, status);
    CURL *c = curl_easy_init();
    if (!c) return ESP_FAIL;
    struct curl_slist *h = NULL;
    char line[512];
    for (int i = 0; i < nhdrs; i++) { snprintf(line, sizeof line, "%s: %s", hdrs[i].name, hdrs[i].value); h = curl_slist_append(h, line); }
    wctx_t w = { cb, ctx, 0 };
    curl_easy_setopt(c, CURLOPT_URL, url);
    curl_easy_setopt(c, CURLOPT_POST, 1L);
    curl_easy_setopt(c, CURLOPT_POSTFIELDS, body);
    curl_easy_setopt(c, CURLOPT_POSTFIELDSIZE_LARGE, (curl_off_t)body_len);
    curl_easy_setopt(c, CURLOPT_HTTPHEADER, h);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, on_write);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &w);
    curl_easy_setopt(c, CURLOPT_TIMEOUT_MS, (long)timeout_ms);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT_MS, 10000L);
    CURLcode r = curl_easy_perform(c);
    long code = 0;
    curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &code);
    *status = (int)code;
    curl_slist_free_all(h);
    curl_easy_cleanup(c);
    return (r == CURLE_OK || w.aborted) ? ESP_OK : ESP_FAIL;
}
