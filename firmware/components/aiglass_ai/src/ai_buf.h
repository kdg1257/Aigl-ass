/* 늘어나는 문자열 버퍼 + JSON 문자열 이스케이프 */
#pragma once
#include <stddef.h>
#include <stdbool.h>

typedef struct {
    char  *p;
    size_t len, cap;
    bool   oom;   /* 할당 실패하면 true, 이후 append 무시 */
} ab_t;

void  ab_init(ab_t *b);
void  ab_free(ab_t *b);
bool  ab_reserve(ab_t *b, size_t extra);
void  ab_put(ab_t *b, const void *s, size_t n);
void  ab_puts(ab_t *b, const char *s);
void  ab_printf(ab_t *b, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
void  ab_json_str(ab_t *b, const char *s);          /* "..." 따옴표 포함, 이스케이프 */
void  ab_base64(ab_t *b, const void *data, size_t n);
char *ab_steal(ab_t *b);                             /* 버퍼 소유권 이전 (NUL 종료) */
