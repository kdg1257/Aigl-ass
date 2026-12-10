/* 플랫폼 포트 — ESP-IDF(port/ai_port_esp.c) 또는 호스트(sim, 테스트)가 구현 */
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

typedef struct { const char *name; const char *value; } ai_header_t;

/* 응답 본문 조각 콜백. 0 이외를 돌려주면 전송 중단 */
typedef int (*ai_http_data_cb)(const char *data, size_t len, void *ctx);

/* HTTPS POST. 응답 본문을 조각으로 cb에 흘려보냄. *status = HTTP 상태코드(연결 실패 시 0) */
esp_err_t ai_http_post(const char *url, const ai_header_t *hdrs, int nhdrs,
                       const void *body, size_t body_len,
                       ai_http_data_cb cb, void *ctx, int *status, int timeout_ms);

const char *ai_cfg_str(const char *key, const char *def);   /* 반환 문자열은 다음 호출 전까지 유효하지 않아도 됨 → 즉시 복사 */
int32_t     ai_cfg_int(const char *key, int32_t def);
void       *ai_malloc_large(size_t n);                       /* ESP: PSRAM 우선 */
void        ai_log(int level, const char *fmt, ...);         /* 0=E 1=W 2=I 3=D */
/* TTS 재생 (BSP) */
esp_err_t   ai_play_pcm(const int16_t *pcm, size_t samples, uint32_t rate);

#define AI_LOGE(...) ai_log(0, __VA_ARGS__)
#define AI_LOGW(...) ai_log(1, __VA_ARGS__)
#define AI_LOGI(...) ai_log(2, __VA_ARGS__)
