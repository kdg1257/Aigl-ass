#include "ai_buf.h"
#include "ai_port.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void ab_init(ab_t *b) { memset(b, 0, sizeof(*b)); }

void ab_free(ab_t *b) { free(b->p); ab_init(b); }

bool ab_reserve(ab_t *b, size_t extra)
{
    if (b->oom) return false;
    size_t need = b->len + extra + 1;
    if (need <= b->cap) return true;
    size_t cap = b->cap ? b->cap : 256;
    while (cap < need) cap *= 2;
    char *np;
    if (cap >= 16 * 1024 && !b->p) {
        np = ai_malloc_large(cap);      /* 큰 버퍼(이미지)는 PSRAM */
    } else if (cap >= 16 * 1024) {
        np = ai_malloc_large(cap);
        if (np) memcpy(np, b->p, b->len + 1), free(b->p);
    } else {
        np = realloc(b->p, cap);
    }
    if (!np) { b->oom = true; return false; }
    b->p = np;
    b->cap = cap;
    return true;
}

void ab_put(ab_t *b, const void *s, size_t n)
{
    if (!ab_reserve(b, n)) return;
    memcpy(b->p + b->len, s, n);
    b->len += n;
    b->p[b->len] = 0;
}

void ab_puts(ab_t *b, const char *s) { ab_put(b, s, strlen(s)); }

void ab_printf(ab_t *b, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    char tmp[256];
    int n = vsnprintf(tmp, sizeof tmp, fmt, ap);
    va_end(ap);
    if (n < 0) return;
    if ((size_t)n < sizeof tmp) { ab_put(b, tmp, (size_t)n); return; }
    if (!ab_reserve(b, (size_t)n)) return;
    va_start(ap, fmt);
    vsnprintf(b->p + b->len, (size_t)n + 1, fmt, ap);
    va_end(ap);
    b->len += (size_t)n;
}

void ab_json_str(ab_t *b, const char *s)
{
    ab_put(b, "\"", 1);
    for (const unsigned char *c = (const unsigned char *)s; *c; c++) {
        switch (*c) {
        case '"':  ab_put(b, "\\\"", 2); break;
        case '\\': ab_put(b, "\\\\", 2); break;
        case '\n': ab_put(b, "\\n", 2); break;
        case '\r': ab_put(b, "\\r", 2); break;
        case '\t': ab_put(b, "\\t", 2); break;
        case '\b': ab_put(b, "\\b", 2); break;
        case '\f': ab_put(b, "\\f", 2); break;
        default:
            if (*c < 0x20) ab_printf(b, "\\u%04x", *c);
            else ab_put(b, c, 1);   /* UTF-8은 그대로 */
        }
    }
    ab_put(b, "\"", 1);
}

static const char B64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

void ab_base64(ab_t *b, const void *data, size_t n)
{
    const unsigned char *d = data;
    size_t out = 4 * ((n + 2) / 3);
    if (!ab_reserve(b, out)) return;
    char *o = b->p + b->len;
    size_t i = 0;
    for (; i + 2 < n; i += 3) {
        uint32_t v = (uint32_t)d[i] << 16 | (uint32_t)d[i + 1] << 8 | d[i + 2];
        *o++ = B64[v >> 18]; *o++ = B64[(v >> 12) & 63]; *o++ = B64[(v >> 6) & 63]; *o++ = B64[v & 63];
    }
    if (i < n) {
        uint32_t v = (uint32_t)d[i] << 16 | (i + 1 < n ? (uint32_t)d[i + 1] << 8 : 0);
        *o++ = B64[v >> 18]; *o++ = B64[(v >> 12) & 63];
        *o++ = i + 1 < n ? B64[(v >> 6) & 63] : '=';
        *o++ = '=';
    }
    b->len += out;
    b->p[b->len] = 0;
}

char *ab_steal(ab_t *b)
{
    if (!b->p) { char *e = malloc(1); if (e) *e = 0; return e; }
    char *p = b->p;
    ab_init(b);
    return p;
}
