/* Claude 요청 JSON 빌더 / SSE 이벤트 처리 — 네트워크와 분리해서 호스트 테스트 가능 */
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include "ai_buf.h"
#include "aiglass_ai.h"
#include "ai_port.h"

#define AI_HISTORY_TURNS 3
#define AI_MAX_TOKENS    1024

typedef struct { char *user; char *assistant; } ai_turn_t;

typedef struct {
    ai_turn_t turns[AI_HISTORY_TURNS];
    int count;                       /* 오래된 것부터 */
} ai_history_t;

typedef struct {
    const char *model, *effort, *system, *lang;
    bool fallbacks;
} ai_req_opts_t;

/* messages 배열 + 옵션 → 요청 본문 */
void ai_build_request(ab_t *out, const ai_req_opts_t *o, const ai_history_t *h,
                      const char *question, const uint8_t *jpeg, size_t jpeg_len);
const char *ai_default_system_prompt(void);
void ai_history_push(ai_history_t *h, const char *user, const char *assistant);
void ai_history_clear(ai_history_t *h);

/* 스트림 상태 */
typedef struct {
    ab_t answer;
    ai_text_cb on_text;
    void *ctx;
    char stop_reason[32];
    char err_type[48];
    char err_msg[160];
    bool got_message_start;
    int  fallbacks_seen;
    volatile bool *cancel;
} ai_stream_t;

/* SSE 이벤트 하나 처리. 반환 0 = 계속, 1 = 중단(cancel) */
int ai_stream_event(const char *event, const char *data, size_t len, void *stream);
/* HTTP 오류 본문 → 사용자 메시지 */
const char *ai_http_error_message(int status, const char *err_type);

/* 요청 세션 — ai_claude_ask가 쓰고, HTTP를 직접 하는 곳(브라우저 에뮬레이터)도 같은 로직을 쓰도록 공개 */
typedef struct ai_claude_sess_s ai_claude_sess_t;
ai_claude_sess_t *ai_claude_begin(const char *question, const uint8_t *jpeg, size_t jpeg_len,
                                  ai_text_cb on_text, void *ctx, esp_err_t *err);
const char *ai_claude_url(void);
const char *ai_claude_body(const ai_claude_sess_t *c, size_t *len);
const ai_header_t *ai_claude_headers(const ai_claude_sess_t *c, int *n);
int ai_claude_feed(ai_claude_sess_t *c, const char *data, size_t n);   /* 1 = 중단 */
esp_err_t ai_claude_finish(ai_claude_sess_t *c, esp_err_t net_err, int status, char **full_answer);  /* 세션 해제 */
