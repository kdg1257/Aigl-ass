#include "ai_sse.h"
#include <stdlib.h>
#include <string.h>

void sse_init(sse_t *s, sse_event_cb cb, void *ctx, size_t max_line)
{
    memset(s, 0, sizeof *s);
    s->cb = cb; s->ctx = ctx;
    s->max_line = max_line ? max_line : 64 * 1024;
}

void sse_free(sse_t *s) { free(s->line); free(s->data); memset(s, 0, sizeof *s); }

static bool grow(char **p, size_t *cap, size_t need)
{
    if (need <= *cap) return true;
    size_t c = *cap ? *cap : 256;
    while (c < need) c *= 2;
    char *np = realloc(*p, c);
    if (!np) return false;
    *p = np; *cap = c;
    return true;
}

static void dispatch(sse_t *s)
{
    if (s->data_len || s->event[0]) {
        if (s->data_len && s->data[s->data_len - 1] == '\n') s->data_len--;  /* 마지막 개행 제거 */
        if (s->data) s->data[s->data_len] = 0;
        if (!s->stop && (s->data_len || s->event[0]))
            s->stop = s->cb(s->event[0] ? s->event : "message", s->data ? s->data : "", s->data_len, s->ctx);
    }
    s->data_len = 0;
    s->event[0] = 0;
}

static void process_line(sse_t *s)
{
    char *l = s->line ? s->line : (char *)"";
    size_t n = s->line_len;
    if (s->overflow) { s->overflow = false; return; }   /* 너무 긴 줄은 버림 */
    if (n == 0) { dispatch(s); return; }
    if (l[0] == ':') return;   /* 주석 */
    char *colon = memchr(l, ':', n);
    size_t fl = colon ? (size_t)(colon - l) : n;
    const char *val = colon ? colon + 1 : "";
    size_t vl = colon ? n - fl - 1 : 0;
    if (vl && *val == ' ') val++, vl--;
    if (fl == 4 && !memcmp(l, "data", 4)) {
        if (!grow(&s->data, &s->data_cap, s->data_len + vl + 2)) return;
        memcpy(s->data + s->data_len, val, vl);
        s->data_len += vl;
        s->data[s->data_len++] = '\n';
    } else if (fl == 5 && !memcmp(l, "event", 5)) {
        size_t c = vl < sizeof s->event - 1 ? vl : sizeof s->event - 1;
        memcpy(s->event, val, c); s->event[c] = 0;
    }
    /* id, retry 무시 */
}

int sse_feed(sse_t *s, const char *buf, size_t len)
{
    for (size_t i = 0; i < len && !s->stop; i++) {
        char c = buf[i];
        if (s->skip_lf) { s->skip_lf = false; if (c == '\n') continue; }
        if (c == '\r' || c == '\n') {
            if (c == '\r') s->skip_lf = true;
            process_line(s);
            s->line_len = 0;
            continue;
        }
        if (s->line_len + 2 > s->max_line) { s->overflow = true; continue; }
        if (!grow(&s->line, &s->line_cap, s->line_len + 2)) { s->overflow = true; continue; }
        s->line[s->line_len++] = c;
        s->line[s->line_len] = 0;
    }
    return s->stop;
}

void sse_finish(sse_t *s)
{
    if (s->line_len) { process_line(s); s->line_len = 0; }
    dispatch(s);
}
