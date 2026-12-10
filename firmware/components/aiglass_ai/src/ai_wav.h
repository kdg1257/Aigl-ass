#pragma once
#include <stddef.h>
#include <stdint.h>
/* 44바이트 PCM WAV 헤더 (mono, S16LE) */
void ai_wav_header(uint8_t out[44], uint32_t rate, size_t samples);
/* base64 디코드 (Google TTS용). 반환 바이트 수, 오류 시 -1 */
long ai_b64_decode(const char *in, size_t len, uint8_t *out, size_t outsz);
