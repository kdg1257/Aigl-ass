#include "ai_claude_req.h"
#include "ai_json.h"
#include <stdlib.h>
#include <string.h>

static const char *SYS_KO =
    "당신은 사용자가 쓰고 있는 AI 안경의 비서입니다. 답은 128x64 픽셀 단색 HUD(한 화면 약 10자 x 5줄)에 표시됩니다.\n"
    "규칙: 한국어로 2~3문장, 80자 안팎으로 짧게. 핵심부터. 마크다운·목록 기호·표·이모지·URL 금지, 평범한 문장만.\n"
    "사진이 함께 오면 사용자가 지금 안경 카메라로 보고 있는 장면입니다. 보이는 것을 근거로 답하세요.\n"
    "질문은 음성 인식 결과라 잘못 들린 단어가 있을 수 있으니 문맥상 가장 그럴듯한 뜻으로 이해하세요.\n"
    "확실하지 않으면 짧게 그렇다고 말하세요. 사용자가 이동 중일 수 있으니 안전 관련 내용은 먼저 알려 주세요.";

const char *ai_default_system_prompt(void) { return SYS_KO; }

static char *dupstr(const char *s) { size_t n = strlen(s) + 1; char *p = malloc(n); if (p) memcpy(p, s, n); return p; }

void ai_history_clear(ai_history_t *h)
{
    for (int i = 0; i < h->count; i++) { free(h->turns[i].user); free(h->turns[i].assistant); }
    memset(h, 0, sizeof *h);
}

void ai_history_push(ai_history_t *h, const char *user, const char *assistant)
{
    if (h->count == AI_HISTORY_TURNS) {
        free(h->turns[0].user); free(h->turns[0].assistant);
        memmove(&h->turns[0], &h->turns[1], sizeof(ai_turn_t) * (AI_HISTORY_TURNS - 1));
        h->count--;
    }
    h->turns[h->count].user = dupstr(user);
    h->turns[h->count].assistant = dupstr(assistant);
    if (h->turns[h->count].user && h->turns[h->count].assistant) h->count++;
    else { free(h->turns[h->count].user); free(h->turns[h->count].assistant); }
}

void ai_build_request(ab_t *b, const ai_req_opts_t *o, const ai_history_t *h,
                      const char *question, const uint8_t *jpeg, size_t jpeg_len)
{
    ab_puts(b, "{\"model\":");
    ab_json_str(b, o->model);
    ab_printf(b, ",\"max_tokens\":%d,\"stream\":true", AI_MAX_TOKENS);
    /* Opus 5.5: thinking은 끌 수 없음 → adaptive + effort로 조절 */
    ab_puts(b, ",\"thinking\":{\"type\":\"adaptive\"},\"output_config\":{\"effort\":");
    ab_json_str(b, o->effort);
    ab_puts(b, "}");
    if (o->fallbacks) ab_puts(b, ",\"fallbacks\":\"default\"");
    ab_puts(b, ",\"system\":");
    if (o->lang && strcmp(o->lang, "ko") != 0) {
        ab_t s; ab_init(&s);
        ab_puts(&s, o->system);
        ab_printf(&s, "\nAnswer in the language with code '%s'.", o->lang);
        ab_json_str(b, s.p ? s.p : o->system);
        ab_free(&s);
    } else {
        ab_json_str(b, o->system);
    }
    ab_puts(b, ",\"messages\":[");
    /* 기록은 텍스트만 (사진·thinking 블록은 재전송하지 않음 → 앞쪽 턴 삭제가 안전) */
    for (int i = 0; i < h->count; i++) {
        ab_puts(b, "{\"role\":\"user\",\"content\":");
        ab_json_str(b, h->turns[i].user);
        ab_puts(b, "},{\"role\":\"assistant\",\"content\":");
        ab_json_str(b, h->turns[i].assistant);
        ab_puts(b, "},");
    }
    ab_puts(b, "{\"role\":\"user\",\"content\":[");
    if (jpeg && jpeg_len) {
        ab_puts(b, "{\"type\":\"image\",\"source\":{\"type\":\"base64\",\"media_type\":\"image/jpeg\",\"data\":\"");
        ab_base64(b, jpeg, jpeg_len);
        ab_puts(b, "\"}},");
    }
    ab_puts(b, "{\"type\":\"text\",\"text\":");
    ab_json_str(b, question);
    ab_puts(b, "}]}]}");
}

int ai_stream_event(const char *event, const char *data, size_t len, void *p)
{
    ai_stream_t *s = p;
    if (s->cancel && *s->cancel) return 1;
    if (!strcmp(event, "ping")) return 0;
    enum { MAXT = 96 };
    aj_tok_t t[MAXT];
    int n = aj_parse(data, len, t, MAXT);
    if (n <= 0) return 0;   /* 모르는/잘린 이벤트는 무시 */

    if (!strcmp(event, "content_block_delta")) {
        int ty = aj_find(data, t, n, 0, "delta.type");
        if (ty >= 0 && aj_eq(data, &t[ty], "text_delta")) {
            int tx = aj_find(data, t, n, 0, "delta.text");
            if (tx >= 0 && t[tx].type == AJ_STR) {
                size_t raw = (size_t)(t[tx].end - t[tx].start);
                char stackbuf[256];
                char *buf = raw < sizeof stackbuf ? stackbuf : malloc(raw + 1);
                if (!buf) return 0;
                size_t l = aj_str(data, &t[tx], buf, raw + 1);
                if (l) {
                    ab_put(&s->answer, buf, l);
                    if (s->on_text) s->on_text(buf, s->ctx);
                }
                if (buf != stackbuf) free(buf);
            }
        }
        /* thinking_delta / signature_delta 등은 HUD에 표시하지 않음 */
    } else if (!strcmp(event, "content_block_start")) {
        int ty = aj_find(data, t, n, 0, "content_block.type");
        if (ty >= 0 && aj_eq(data, &t[ty], "fallback")) s->fallbacks_seen++;
    } else if (!strcmp(event, "message_delta")) {
        int sr = aj_find(data, t, n, 0, "delta.stop_reason");
        if (sr >= 0 && t[sr].type == AJ_STR) aj_str(data, &t[sr], s->stop_reason, sizeof s->stop_reason);
    } else if (!strcmp(event, "message_start")) {
        s->got_message_start = true;
    } else if (!strcmp(event, "error")) {
        int et = aj_find(data, t, n, 0, "error.type");
        int em = aj_find(data, t, n, 0, "error.message");
        if (et >= 0) aj_str(data, &t[et], s->err_type, sizeof s->err_type);
        if (em >= 0) aj_str(data, &t[em], s->err_msg, sizeof s->err_msg);
        return 2;
    }
    return 0;
}

const char *ai_http_error_message(int status, const char *err_type)
{
    if (status == 0) return "네트워크 연결 안 됨";
    if (status == 401) return "API 키 오류";
    if (status == 403) return "API 권한 없음";
    if (status == 429) return "요청 한도 초과";
    if (status == 413) return "사진이 너무 큼";
    if (status == 529 || (err_type && !strcmp(err_type, "overloaded_error"))) return "서버 혼잡, 잠시 후";
    if (status >= 500) return "서버 오류";
    if (status == 400) return "요청 오류";
    if (err_type && err_type[0]) return "AI 오류";
    return "AI 오류";
}
