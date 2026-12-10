#include "aiglass_ai.h"
#include "ai_claude_req.h"
#include "ai_keys.h"
#include "ai_port.h"
#include "ai_sse.h"
#include "ai_json.h"
#include <stdlib.h>
#include <string.h>

#define CLAUDE_URL       "https://api.anthropic.com/v1/messages"
#define CLAUDE_VERSION   "2026-10-21"
#define FALLBACK_BETA    "server-side-fallback-2026-07-01"

static ai_history_t s_hist;
static volatile bool s_cancel;
static char s_err[64];

const char *ai_last_error(void) { return s_err; }
void ai_cancel(void) { s_cancel = true; }
void ai_claude_reset(void) { ai_history_clear(&s_hist); }

void ai_set_error(const char *m)   /* stt/tts도 사용 */
{
    strncpy(s_err, m ? m : "", sizeof s_err - 1);
    s_err[sizeof s_err - 1] = 0;
}

struct ai_claude_sess_s {
    sse_t sse; ai_stream_t st; ab_t errbody; ab_t body;
    char key[160];
    ai_header_t hdrs[5];
    char *hist_q;
};

int ai_claude_feed(ai_claude_sess_t *c, const char *d, size_t n)
{
    if (s_cancel) return 1;
    if (c->errbody.len < 2048) ab_put(&c->errbody, d, n);  /* 비-200 응답 본문 보관 */
    int r = sse_feed(&c->sse, d, n);
    return r == 1 ? 1 : 0;    /* error 이벤트(2)는 본문 끝까지 읽음 */
}

static int on_body(const char *d, size_t n, void *p) { return ai_claude_feed(p, d, n); }

static void sess_free(ai_claude_sess_t *c)
{
    if (!c) return;
    memset(c->key, 0, sizeof c->key);
    ab_free(&c->body);
    ab_free(&c->st.answer);
    ab_free(&c->errbody);
    sse_free(&c->sse);
    free(c->hist_q);
    free(c);
}

ai_claude_sess_t *ai_claude_begin(const char *question, const uint8_t *jpeg, size_t jpeg_len,
                                  ai_text_cb on_text, void *ctx, esp_err_t *err)
{
    *err = ESP_OK;
    s_cancel = false;
    ai_set_error("");
    if (!question) question = "";
    ai_claude_sess_t *c = calloc(1, sizeof *c);
    if (!c) { ai_set_error("메모리 부족"); *err = ESP_ERR_NO_MEM; return NULL; }
    strncpy(c->key, ai_cfg_str(AIK_API_KEY, ""), sizeof c->key - 1);
    if (!c->key[0]) { ai_set_error("API 키 필요"); *err = ESP_ERR_INVALID_STATE; sess_free(c); return NULL; }

    char model[48], effort[12], lang[8];
    strncpy(model, ai_cfg_str(AIK_MODEL, AI_DEFAULT_MODEL), sizeof model - 1); model[sizeof model - 1] = 0;
    strncpy(effort, ai_cfg_str(AIK_EFFORT, AI_DEFAULT_EFFORT), sizeof effort - 1); effort[sizeof effort - 1] = 0;
    strncpy(lang, ai_cfg_str(AIK_LANG, "ko"), sizeof lang - 1); lang[sizeof lang - 1] = 0;
    if (!model[0]) strcpy(model, AI_DEFAULT_MODEL);
    if (!effort[0]) strcpy(effort, AI_DEFAULT_EFFORT);
    const char *sys_cfg = ai_cfg_str(AIK_SYS, "");
    char *sys = (sys_cfg && sys_cfg[0]) ? strdup(sys_cfg) : NULL;

    ai_req_opts_t o = { .model = model, .effort = effort, .system = sys ? sys : ai_default_system_prompt(),
                        .lang = lang, .fallbacks = true };
    ab_init(&c->body);
    ai_build_request(&c->body, &o, &s_hist, question, jpeg, jpeg_len);
    free(sys);
    c->hist_q = malloc(strlen(question) + 12);
    if (c->body.oom || !c->hist_q) { ai_set_error("메모리 부족"); *err = ESP_ERR_NO_MEM; sess_free(c); return NULL; }
    strcpy(c->hist_q, jpeg ? "[사진] " : "");
    strcat(c->hist_q, question);

    c->hdrs[0] = (ai_header_t){ "x-api-key", c->key };
    c->hdrs[1] = (ai_header_t){ "anthropic-version", CLAUDE_VERSION };
    c->hdrs[2] = (ai_header_t){ "anthropic-beta", FALLBACK_BETA };
    c->hdrs[3] = (ai_header_t){ "content-type", "application/json" };
    c->hdrs[4] = (ai_header_t){ "accept", "text/event-stream" };
    sse_init(&c->sse, ai_stream_event, &c->st, 32 * 1024);
    c->st.on_text = on_text; c->st.ctx = ctx; c->st.cancel = &s_cancel;
    return c;
}

const char *ai_claude_url(void) { return CLAUDE_URL; }
const char *ai_claude_body(const ai_claude_sess_t *c, size_t *len) { *len = c->body.len; return c->body.p; }
const ai_header_t *ai_claude_headers(const ai_claude_sess_t *c, int *n) { *n = 5; return c->hdrs; }

esp_err_t ai_claude_finish(ai_claude_sess_t *c, esp_err_t net_err, int status, char **full_answer)
{
    if (full_answer) *full_answer = NULL;
    sse_finish(&c->sse);
    ai_text_cb on_text = c->st.on_text;
    void *ctx = c->st.ctx;

    esp_err_t ret = ESP_OK;
    if (s_cancel) {
        ai_set_error("취소됨");
        ret = ESP_ERR_TIMEOUT;
    } else if (net_err != ESP_OK && status == 0) {
        ai_set_error("네트워크 연결 안 됨");
        ret = ESP_FAIL;
    } else if (status != 200) {
        char et[48] = "";
        if (c->errbody.p) {
            aj_get_str(c->errbody.p, c->errbody.len, "error.type", et, sizeof et);
            char em[160] = "";
            aj_get_str(c->errbody.p, c->errbody.len, "error.message", em, sizeof em);
            AI_LOGE("Claude HTTP %d %s: %s", status, et, em);
        }
        ai_set_error(ai_http_error_message(status, et));
        ret = ESP_FAIL;
    } else if (c->st.err_type[0]) {     /* 스트림 중 error 이벤트 */
        AI_LOGE("Claude stream error %s: %s", c->st.err_type, c->st.err_msg);
        ai_set_error(ai_http_error_message(!strcmp(c->st.err_type, "overloaded_error") ? 529 : 500, c->st.err_type));
        ret = ESP_FAIL;
    }

    if (ret == ESP_OK) {
        bool refusal = !strcmp(c->st.stop_reason, "refusal");
        if (refusal) {
            /* 서버측 fallback까지 거절 → 부분 답은 버림 */
            AI_LOGW("Claude refusal (fallbacks seen %d)", c->st.fallbacks_seen);
            c->st.answer.len = 0;
            if (c->st.answer.p) c->st.answer.p[0] = 0;
            ab_puts(&c->st.answer, "그 질문에는 답할 수 없어요.");
            if (on_text) on_text("\f그 질문에는 답할 수 없어요.", ctx);  /* \f = 화면 지우고 다시 */
        }
        if (!c->st.answer.len) ab_puts(&c->st.answer, "(답 없음)");
        if (!c->st.answer.oom && !refusal) ai_history_push(&s_hist, c->hist_q, c->st.answer.p);
        if (full_answer) *full_answer = ab_steal(&c->st.answer);
    }
    sess_free(c);
    return ret;
}

esp_err_t ai_claude_ask(const char *question, const uint8_t *jpeg, size_t jpeg_len,
                        ai_text_cb on_text, void *ctx, char **full_answer)
{
    if (full_answer) *full_answer = NULL;
    esp_err_t err;
    ai_claude_sess_t *c = ai_claude_begin(question, jpeg, jpeg_len, on_text, ctx, &err);
    if (!c) return err;
    size_t blen; int nh;
    const char *body = ai_claude_body(c, &blen);
    const ai_header_t *hdrs = ai_claude_headers(c, &nh);
    int status = 0;
    err = ai_http_post(CLAUDE_URL, hdrs, nh, body, blen, on_body, c, &status, 60000);
    return ai_claude_finish(c, err, status, full_answer);
}
