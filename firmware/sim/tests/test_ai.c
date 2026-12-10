/* aiglass_ai 호스트 테스트: SSE 파서, JSON 파서/빌더, Claude 스트림·오류·거절, STT multipart, base64/WAV */
#include "tinytest.h"
#include "aiglass_ai.h"
#include "ai_buf.h"
#include "ai_json.h"
#include "ai_sse.h"
#include "ai_wav.h"
#include "ai_claude_req.h"
#include "fake_port.h"
#include <stdlib.h>

/* ---------- SSE ---------- */
typedef struct { int n; char ev[8][48]; char data[8][256]; } sse_rec_t;
static int rec_cb(const char *e, const char *d, size_t l, void *p)
{
    sse_rec_t *r = p;
    if (r->n < 8) { snprintf(r->ev[r->n], 48, "%s", e); snprintf(r->data[r->n], 256, "%.*s", (int)l, d); r->n++; }
    return 0;
}

static void sse_basic(void)
{
    const char *s = ": comment\r\nevent: a\r\ndata: one\r\n\r\nevent: b\ndata: x\ndata: y\n\ndata:nospace\n\n";
    for (size_t step = 1; step <= strlen(s); step++) {   /* 모든 조각 크기 */
        sse_rec_t r = {0}; sse_t p; sse_init(&p, rec_cb, &r, 0);
        for (size_t o = 0; o < strlen(s); o += step) sse_feed(&p, s + o, o + step > strlen(s) ? strlen(s) - o : step);
        sse_finish(&p);
        CHECK(r.n == 3);
        CHECK_STR(r.ev[0], "a"); CHECK_STR(r.data[0], "one");
        CHECK_STR(r.ev[1], "b"); CHECK_STR(r.data[1], "x\ny");
        CHECK_STR(r.ev[2], "message"); CHECK_STR(r.data[2], "nospace");
        sse_free(&p);
    }
}

static void sse_unterminated_and_overflow(void)
{
    sse_rec_t r = {0}; sse_t p; sse_init(&p, rec_cb, &r, 16);
    sse_feed(&p, "data: this line is far too long for the limit\n\ndata: ok\n", 56);
    sse_finish(&p);   /* 빈 줄 없이 끝난 마지막 이벤트 */
    CHECK(r.n == 1); CHECK_STR(r.data[0], "ok");
    sse_free(&p);
}

/* ---------- JSON ---------- */
static void json_parse_find(void)
{
    const char *js = "{\"type\":\"content_block_delta\",\"index\":0,\"delta\":{\"type\":\"text_delta\",\"text\":\"\\uc548\\ub155 \\\"hi\\\"\\n\\ud83d\\ude00\"},"
                     "\"arr\":[1,{\"k\":\"v\"},[2,3],\"s\"],\"t\":true}";
    aj_tok_t t[64];
    int n = aj_parse(js, strlen(js), t, 64);
    CHECK(n > 0);
    char out[64];
    int i = aj_find(js, t, n, 0, "delta.text");
    CHECK(i >= 0);
    aj_str(js, &t[i], out, sizeof out);
    CHECK_STR(out, "안녕 \"hi\"\n😀");
    CHECK(aj_find(js, t, n, 0, "arr.1.k") >= 0);
    i = aj_find(js, t, n, 0, "arr.3"); aj_str(js, &t[i], out, sizeof out); CHECK_STR(out, "s");
    CHECK(aj_find(js, t, n, 0, "arr.9") < 0);
    CHECK(aj_find(js, t, n, 0, "nope") < 0);
    CHECK(aj_get_str(js, strlen(js), "t", out, sizeof out)); CHECK_STR(out, "true");
    CHECK(aj_get_str(js, strlen(js), "index", out, sizeof out)); CHECK_STR(out, "0");
    CHECK(aj_parse("{\"a\":", 5, t, 64) < 0);
    CHECK(aj_parse("{\"a\":[1,2}", 10, t, 64) < 0);
    /* 잘림: UTF-8 중간에서 끊지 않음 */
    const char *k = "\"가나다\"";
    aj_tok_t s1[2]; aj_parse(k, strlen(k), s1, 2);
    char small[6]; aj_str(k, &s1[0], small, sizeof small);
    CHECK_STR(small, "가");
}

static void json_builder(void)
{
    ab_t b; ab_init(&b);
    ab_json_str(&b, "a\"b\\c\n\t\x01한");
    CHECK_STR(b.p, "\"a\\\"b\\\\c\\n\\t\\u0001한\"");
    ab_free(&b);
    ab_base64(&b, "Man", 3); ab_base64(&b, "Ma", 2); ab_base64(&b, "M", 1);
    CHECK_STR(b.p, "TWFuTWE=TQ==");
    uint8_t dec[16]; long n = ai_b64_decode(b.p, 4, dec, sizeof dec);
    CHECK(n == 3 && !memcmp(dec, "Man", 3));
    ab_free(&b);
}

static void request_shape(void)
{
    ai_history_t h = {0};
    ai_history_push(&h, "q1", "a1");
    ai_history_push(&h, "q2", "a2");
    ai_history_push(&h, "q3", "a3");
    ai_history_push(&h, "q4", "a4");          /* 3턴 유지 → q1 탈락 */
    CHECK(h.count == 3); CHECK_STR(h.turns[0].user, "q2");
    ai_req_opts_t o = { "claude-opus-5-5", "low", "SYS", "ko", true };
    ab_t b; ab_init(&b);
    const uint8_t jpg[] = { 0xff, 0xd8, 0xff };
    ai_build_request(&b, &o, &h, "이게 뭐야?", jpg, 3);
    aj_tok_t t[128];
    int n = aj_parse(b.p, b.len, t, 128);
    CHECK(n > 0);
    char v[64];
#define GET(path) (aj_get_str(b.p, b.len, path, v, sizeof v) ? v : "(none)")
    CHECK_STR(GET("model"), "claude-opus-5-5");
    CHECK_STR(GET("stream"), "true");
    CHECK_STR(GET("output_config.effort"), "low");
    CHECK_STR(GET("thinking.type"), "adaptive");
    CHECK_STR(GET("fallbacks"), "default");
    CHECK_STR(GET("system"), "SYS");
    CHECK_STR(GET("messages.0.role"), "user");
    CHECK_STR(GET("messages.0.content"), "q2");
    CHECK_STR(GET("messages.5.content"), "a4");
    CHECK_STR(GET("messages.6.content.0.type"), "image");
    CHECK_STR(GET("messages.6.content.0.source.media_type"), "image/jpeg");
    CHECK_STR(GET("messages.6.content.0.source.data"), "/9j/");
    CHECK_STR(GET("messages.6.content.1.text"), "이게 뭐야?");
    CHECK(!strstr(b.p, "temperature"));
    ab_free(&b);
    ai_history_clear(&h);
}

/* ---------- Claude end-to-end with fake HTTP ---------- */
static char streamed[512];
static void on_text(const char *c, void *ctx) { (void)ctx; strncat(streamed, c, sizeof streamed - strlen(streamed) - 1); }

#define SSE_OK \
    "event: message_start\ndata: {\"type\":\"message_start\",\"message\":{\"id\":\"m\",\"model\":\"claude-opus-5-5\",\"content\":[]}}\n\n" \
    "event: content_block_start\ndata: {\"type\":\"content_block_start\",\"index\":0,\"content_block\":{\"type\":\"thinking\",\"thinking\":\"\"}}\n\n" \
    "event: content_block_delta\ndata: {\"type\":\"content_block_delta\",\"index\":0,\"delta\":{\"type\":\"signature_delta\",\"signature\":\"abc\"}}\n\n" \
    "event: ping\ndata: {\"type\":\"ping\"}\n\n" \
    "event: content_block_start\ndata: {\"type\":\"content_block_start\",\"index\":1,\"content_block\":{\"type\":\"text\",\"text\":\"\"}}\n\n" \
    "event: content_block_delta\ndata: {\"type\":\"content_block_delta\",\"index\":1,\"delta\":{\"type\":\"text_delta\",\"text\":\"빨간 \"}}\n\n" \
    "event: content_block_delta\ndata: {\"type\":\"content_block_delta\",\"index\":1,\"delta\":{\"type\":\"text_delta\",\"text\":\"컵이에요.\"}}\n\n" \
    "event: content_block_stop\ndata: {\"type\":\"content_block_stop\",\"index\":1}\n\n" \
    "event: message_delta\ndata: {\"type\":\"message_delta\",\"delta\":{\"stop_reason\":\"end_turn\"},\"usage\":{\"output_tokens\":9}}\n\n" \
    "event: message_stop\ndata: {\"type\":\"message_stop\"}\n\n"

static void claude_stream_ok(void)
{
    fake_cfg_clear(); fake_cfg_set("ai.key", "sk-ant-test");
    ai_claude_reset();
    for (size_t chunk = 1; chunk <= 64; chunk = chunk * 2 + 1) {
        g_fake = (fake_http_t){ .status = 200, .resp = SSE_OK, .chunk = chunk };
        streamed[0] = 0;
        char *ans = NULL;
        esp_err_t r = ai_claude_ask("이게 뭐야?", (const uint8_t *)"\xff\xd8", 2, on_text, NULL, &ans);
        CHECK(r == ESP_OK);
        CHECK_STR(ans, "빨간 컵이에요.");
        CHECK_STR(streamed, "빨간 컵이에요.");
        free(ans);
    }
    CHECK_STR(g_fake.url, "https://api.anthropic.com/v1/messages");
    CHECK(strstr(g_fake.hdr_dump, "x-api-key: sk-ant-test\n") != NULL);
    CHECK(strstr(g_fake.hdr_dump, "anthropic-version: 2026-10-21\n") != NULL);
    CHECK(strstr(g_fake.hdr_dump, "anthropic-beta: server-side-fallback-2026-07-01\n") != NULL);
    /* 다음 요청에 이전 턴이 텍스트로 들어감 (사진 표시 포함) */
    g_fake = (fake_http_t){ .status = 200, .resp = SSE_OK };
    char *ans = NULL;
    ai_claude_ask("그거 얼마야?", NULL, 0, NULL, NULL, &ans);
    free(ans);
    CHECK(strstr(g_fake.body, "\"[사진] 이게 뭐야?\"") != NULL);
    CHECK(strstr(g_fake.body, "\"type\":\"image\"") == NULL);
    ai_claude_reset();
}

static void claude_refusal_and_errors(void)
{
    fake_cfg_clear(); fake_cfg_set("ai.key", "k");
    ai_claude_reset();
    g_fake = (fake_http_t){ .status = 200, .resp =
        "event: content_block_delta\ndata: {\"type\":\"content_block_delta\",\"index\":0,\"delta\":{\"type\":\"text_delta\",\"text\":\"부분\"}}\n\n"
        "event: message_delta\ndata: {\"type\":\"message_delta\",\"delta\":{\"stop_reason\":\"refusal\"}}\n\n" };
    char *ans = NULL;
    streamed[0] = 0;
    CHECK(ai_claude_ask("x", NULL, 0, on_text, NULL, &ans) == ESP_OK);
    CHECK_STR(ans, "그 질문에는 답할 수 없어요.");
    CHECK(strstr(streamed, "\f") != NULL);
    free(ans);

    g_fake = (fake_http_t){ .status = 401, .resp = "{\"type\":\"error\",\"error\":{\"type\":\"authentication_error\",\"message\":\"invalid x-api-key\"}}" };
    CHECK(ai_claude_ask("x", NULL, 0, NULL, NULL, &ans) == ESP_FAIL);
    CHECK_STR(ai_last_error(), "API 키 오류");
    CHECK(ans == NULL);

    g_fake = (fake_http_t){ .status = 529, .resp = "{\"type\":\"error\",\"error\":{\"type\":\"overloaded_error\",\"message\":\"Overloaded\"}}" };
    CHECK(ai_claude_ask("x", NULL, 0, NULL, NULL, &ans) == ESP_FAIL);
    CHECK_STR(ai_last_error(), "서버 혼잡, 잠시 후");

    g_fake = (fake_http_t){ .status = 200, .resp = "event: error\ndata: {\"type\":\"error\",\"error\":{\"type\":\"overloaded_error\",\"message\":\"o\"}}\n\n" };
    CHECK(ai_claude_ask("x", NULL, 0, NULL, NULL, &ans) == ESP_FAIL);
    CHECK_STR(ai_last_error(), "서버 혼잡, 잠시 후");

    g_fake = (fake_http_t){ .status = 0 };
    CHECK(ai_claude_ask("x", NULL, 0, NULL, NULL, &ans) == ESP_FAIL);
    CHECK_STR(ai_last_error(), "네트워크 연결 안 됨");

    fake_cfg_clear();
    CHECK(ai_claude_ask("x", NULL, 0, NULL, NULL, &ans) == ESP_ERR_INVALID_STATE);
    CHECK_STR(ai_last_error(), "API 키 필요");
}

static void claude_fallback_block(void)
{
    fake_cfg_clear(); fake_cfg_set("ai.key", "k");
    ai_claude_reset();
    g_fake = (fake_http_t){ .status = 200, .resp =
        "event: content_block_start\ndata: {\"type\":\"content_block_start\",\"index\":0,\"content_block\":{\"type\":\"fallback\"}}\n\n"
        "event: content_block_delta\ndata: {\"type\":\"content_block_delta\",\"index\":1,\"delta\":{\"type\":\"text_delta\",\"text\":\"대체 모델 답\"}}\n\n"
        "event: message_delta\ndata: {\"type\":\"message_delta\",\"delta\":{\"stop_reason\":\"end_turn\"}}\n\n" };
    char *ans = NULL;
    CHECK(ai_claude_ask("x", NULL, 0, NULL, NULL, &ans) == ESP_OK);
    CHECK_STR(ans, "대체 모델 답");
    free(ans);
    ai_claude_reset();
}

/* ---------- STT / TTS ---------- */
static void stt_openai(void)
{
    fake_cfg_clear(); fake_cfg_set("stt.key", "sk-o");
    int16_t pcm[160] = {0}; pcm[0] = 0x1234;
    g_fake = (fake_http_t){ .status = 200, .resp = "{\"text\":\" 오늘 날씨 어때? \"}" };
    char *t = NULL;
    CHECK(ai_stt_transcribe(pcm, 160, &t) == ESP_OK);
    CHECK_STR(t, "오늘 날씨 어때?");
    free(t);
    CHECK_STR(g_fake.url, "https://api.openai.com/v1/audio/transcriptions");
    CHECK(strstr(g_fake.hdr_dump, "Authorization: Bearer sk-o") != NULL);
    CHECK(strstr(g_fake.body, "name=\"model\"\r\n\r\ngpt-4o-mini-transcribe\r\n") != NULL);
    CHECK(strstr(g_fake.body, "name=\"language\"\r\n\r\nko\r\n") != NULL);
    const char *riff = memmem(g_fake.body, g_fake.body_len, "RIFF", 4);
    CHECK(riff != NULL && !memcmp(riff + 8, "WAVEfmt ", 8));
    CHECK(riff && (unsigned char)riff[44] == 0x34 && (unsigned char)riff[45] == 0x12);

    g_fake = (fake_http_t){ .status = 401, .resp = "{}" };
    CHECK(ai_stt_transcribe(pcm, 160, &t) == ESP_FAIL);
    CHECK_STR(ai_last_error(), "STT 키 오류");
    fake_cfg_clear();
    CHECK(ai_stt_transcribe(pcm, 160, &t) == ESP_ERR_INVALID_STATE);
}

static void tts_modes(void)
{
    fake_cfg_clear();
    g_fake = (fake_http_t){0};
    CHECK(ai_tts_speak("안녕") == ESP_OK && g_fake.calls == 0);   /* 기본 none */
    fake_cfg_set("tts.provider", "openai"); fake_cfg_set("tts.key", "k");
    static const char pcm[480] = {0};
    g_fake = (fake_http_t){ .status = 200, .resp = pcm, .resp_len = sizeof pcm, .chunk = 100 };
    CHECK(ai_tts_speak("안녕") == ESP_OK);
    CHECK(g_fake.played_samples == 240 && g_fake.played_rate == 24000);
    CHECK(strstr(g_fake.body, "\"response_format\":\"pcm\"") != NULL);
}

static void wav_header(void)
{
    uint8_t h[44]; ai_wav_header(h, 16000, 100);
    CHECK(!memcmp(h, "RIFF", 4) && h[4] == 236 && h[24] == 0x80 && h[25] == 0x3e && h[40] == 200);
}

int main(void)
{
    RUN(sse_basic); RUN(sse_unterminated_and_overflow);
    RUN(json_parse_find); RUN(json_builder); RUN(request_shape);
    RUN(claude_stream_ok); RUN(claude_refusal_and_errors); RUN(claude_fallback_block);
    RUN(stt_openai); RUN(tts_modes); RUN(wav_header);
    return TT_END();
}
