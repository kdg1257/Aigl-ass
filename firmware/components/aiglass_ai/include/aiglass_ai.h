/*
 * aiglass_ai — Claude / STT / TTS 클라이언트 (명세 v1.0 §7.4)
 *
 * Claude: POST https://api.anthropic.com/v1/messages, SSE 스트리밍, 비전(JPEG base64),
 *         서버측 fallback(anthropic-beta: server-side-fallback-2026-07-01, "fallbacks":"default"),
 *         stop_reason "refusal" 처리, 최근 3턴(텍스트만) 기억.
 * 모든 함수는 블로킹 — 앱의 작업 태스크에서 호출할 것 (UI 태스크 X).
 */
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*ai_text_cb)(const char *chunk, void *ctx);

/* 스트리밍 답변. on_text는 텍스트 조각마다(작업 태스크에서) 호출. *full_answer는 malloc — 호출자가 free.
 * jpeg==NULL 이면 텍스트 질문. 반환: ESP_OK / ESP_ERR_INVALID_STATE(키 없음) / ESP_FAIL 등 → ai_last_error() */
esp_err_t ai_claude_ask(const char *question, const uint8_t *jpeg, size_t jpeg_len,
                        ai_text_cb on_text, void *ctx, char **full_answer);
void      ai_claude_reset(void);

/* 16 kHz mono S16 → WAV → STT 업로드. *text는 malloc — 호출자가 free. */
esp_err_t ai_stt_transcribe(const int16_t *pcm, size_t samples, char **text);

/* tts.provider = none 이면 즉시 ESP_OK. */
esp_err_t ai_tts_speak(const char *text);

/* ── 확장 (명세 외, 앱 편의) ── */
/* 마지막 오류를 HUD 한 줄용 한국어로 (예: "API 키 오류", "네트워크 연결 안 됨"). 스레드 로컬 아님: 작업 태스크 1개 가정 */
const char *ai_last_error(void);
/* 진행 중 요청 중단 요청(다음 수신 조각에서 끊김). 다른 태스크에서 호출 가능 */
void      ai_cancel(void);

#ifdef __cplusplus
}
#endif
