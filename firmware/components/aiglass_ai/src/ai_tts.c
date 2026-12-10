/* TTS — 기본 none(화면+효과음만, 명세 v1.0 §1.1). openai / google 은 설정으로 켬. */
#include "aiglass_ai.h"
#include "ai_buf.h"
#include "ai_json.h"
#include "ai_keys.h"
#include "ai_port.h"
#include "ai_wav.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

void ai_set_error(const char *m);

#define OPENAI_TTS_URL   "https://api.openai.com/v1/audio/speech"
#define OPENAI_TTS_MODEL "gpt-4o-mini-tts"
#define GOOGLE_TTS_URL   "https://texttospeech.googleapis.com/v1/text:synthesize"
#define TTS_MAX_BYTES    (1500 * 1024)   /* ≈ 30초 @24 kHz — PSRAM */

typedef struct { uint8_t *p; size_t len, cap; } raw_t;

static int collect_raw(const char *d, size_t n, void *ctx)
{
    raw_t *r = ctx;
    if (r->len + n > r->cap) n = r->cap - r->len;
    memcpy(r->p + r->len, d, n);
    r->len += n;
    return 0;
}

static esp_err_t speak_openai(const char *text, const char *key)
{
    ab_t body; ab_init(&body);
    const char *voice = ai_cfg_str(AIK_TTS_VOICE, "");
    ab_puts(&body, "{\"model\":\"" OPENAI_TTS_MODEL "\",\"voice\":");
    ab_json_str(&body, voice && voice[0] ? voice : "alloy");
    ab_puts(&body, ",\"response_format\":\"pcm\",\"input\":");   /* pcm = 24 kHz mono S16LE raw */
    ab_json_str(&body, text);
    ab_puts(&body, "}");
    char auth[220];
    snprintf(auth, sizeof auth, "Bearer %s", key);
    const ai_header_t hdrs[] = { { "Authorization", auth }, { "Content-Type", "application/json" } };
    raw_t r = { ai_malloc_large(TTS_MAX_BYTES), 0, TTS_MAX_BYTES };
    if (!r.p || body.oom) { free(r.p); ab_free(&body); return ESP_ERR_NO_MEM; }
    int status = 0;
    esp_err_t err = ai_http_post(OPENAI_TTS_URL, hdrs, 2, body.p, body.len, collect_raw, &r, &status, 30000);
    ab_free(&body);
    memset(auth, 0, sizeof auth);
    if (err == ESP_OK && status == 200) err = ai_play_pcm((const int16_t *)r.p, r.len / 2, 24000);
    else { AI_LOGE("TTS HTTP %d", status); ai_set_error("음성합성 오류"); err = ESP_FAIL; }
    free(r.p);
    return err;
}

static esp_err_t speak_google(const char *text, const char *key)
{
    ab_t body; ab_init(&body);
    const char *lang = ai_cfg_str(AIK_LANG, "ko");
    const char *voice = ai_cfg_str(AIK_TTS_VOICE, "");
    ab_puts(&body, "{\"input\":{\"text\":");
    ab_json_str(&body, text);
    ab_printf(&body, "},\"voice\":{\"languageCode\":\"%s\"", !strcmp(lang, "ko") ? "ko-KR" : !strcmp(lang, "en") ? "en-US" : lang);
    if (voice && voice[0]) { ab_puts(&body, ",\"name\":"); ab_json_str(&body, voice); }
    ab_puts(&body, "},\"audioConfig\":{\"audioEncoding\":\"LINEAR16\",\"sampleRateHertz\":16000}}");
    char url[300];
    snprintf(url, sizeof url, GOOGLE_TTS_URL "?key=%s", key);
    const ai_header_t hdrs[] = { { "Content-Type", "application/json" } };
    raw_t r = { ai_malloc_large(TTS_MAX_BYTES), 0, TTS_MAX_BYTES };
    if (!r.p || body.oom) { free(r.p); ab_free(&body); return ESP_ERR_NO_MEM; }
    int status = 0;
    esp_err_t err = ai_http_post(url, hdrs, 1, body.p, body.len, collect_raw, &r, &status, 30000);
    ab_free(&body);
    memset(url, 0, sizeof url);
    if (err != ESP_OK || status != 200) { AI_LOGE("TTS HTTP %d", status); ai_set_error("음성합성 오류"); free(r.p); return ESP_FAIL; }
    /* {"audioContent":"<base64 WAV>"} — 제자리 디코드 */
    const char *k = memmem(r.p, r.len, "\"audioContent\"", 14);
    const char *q = k ? memchr(k + 14, '"', r.len - (size_t)(k + 14 - (char *)r.p)) : NULL;
    const char *e = q ? memchr(q + 1, '"', r.len - (size_t)(q + 1 - (char *)r.p)) : NULL;
    if (!e) { free(r.p); ai_set_error("음성합성 응답 오류"); return ESP_FAIL; }
    long n = ai_b64_decode(q + 1, (size_t)(e - q - 1), r.p, r.cap);
    if (n > 44) err = ai_play_pcm((const int16_t *)(r.p + 44), (size_t)(n - 44) / 2, 16000);
    else err = ESP_FAIL;
    free(r.p);
    return err;
}

esp_err_t ai_tts_speak(const char *text)
{
    const char *prov = ai_cfg_str(AIK_TTS_PROV, "none");
    if (!prov[0] || !strcmp(prov, "none") || !text || !text[0]) return ESP_OK;
    char key[200];
    strncpy(key, ai_cfg_str(AIK_TTS_KEY, ""), sizeof key - 1); key[sizeof key - 1] = 0;
    if (!key[0]) { ai_set_error("TTS 키 필요"); return ESP_ERR_INVALID_STATE; }
    esp_err_t r;
    if (!strcmp(prov, "openai")) r = speak_openai(text, key);
    else if (!strcmp(prov, "google")) r = speak_google(text, key);
    else { ai_set_error("TTS 제공자 미지원"); r = ESP_ERR_NOT_SUPPORTED; }
    memset(key, 0, sizeof key);
    return r;
}
