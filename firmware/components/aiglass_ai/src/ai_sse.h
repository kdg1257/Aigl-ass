/* Server-Sent Events 증분 파서 — 임의 위치에서 잘린 네트워크 조각을 받아 이벤트 단위로 콜백 */
#pragma once
#include <stddef.h>
#include <stdbool.h>

typedef int (*sse_event_cb)(const char *event, const char *data, size_t data_len, void *ctx);

typedef struct {
    char  *line;  size_t line_len, line_cap;
    char  *data;  size_t data_len, data_cap;
    char   event[48];
    bool   skip_lf;      /* 직전이 CR → 다음 LF 무시 */
    bool   overflow;
    size_t max_line;
    sse_event_cb cb;
    void  *ctx;
    int    stop;         /* 콜백이 0 이외를 돌려주면 이후 무시 */
} sse_t;

void sse_init(sse_t *s, sse_event_cb cb, void *ctx, size_t max_line);
/* 반환: 0 계속, 그 외 = 콜백이 요청한 중단 값 */
int  sse_feed(sse_t *s, const char *buf, size_t len);
void sse_finish(sse_t *s);  /* 스트림 끝: 빈 줄 없이 끝난 마지막 이벤트 처리 */
void sse_free(sse_t *s);
