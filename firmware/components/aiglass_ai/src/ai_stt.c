/* STT — 기본 openai (/v1/audio/transcriptions, multipart). 모델은 stt.model 또는 기본값. */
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

#define OPENAI_STT_URL   "https://api.openai.com/v1/audio/transcriptions"
#define OPENAI_STT_MODEL "gpt-4o-mini-transcribe"
#define BOUNDARY         "----aiglassFormBoundary7MA4YWxk"

static int collect(const char *d, size_t n, void *p) { ab_t *b = p; if (b->len < 16384) ab_put(b, d, n); return 0; }

static void part(ab_t *b, const char *name, const char *val)
{
    ab_printf(b, "--" BOUNDARY "\r\nContent-Disposition: form-data; name=\"%s\"\r\n\r\n%s\r\n", name, val);
}

/* 호스트 테스트용으로 노출 */
void ai_stt_build_multipart(ab_t *b, const int16_t *pcm, size_t samples, const char *model, const char *lang)
{
    part(b, "model", model);
    part(b, "language", lang);
    part(b, "response_format", "json");
    ab_puts(b, "--" BOUNDARY "\r\nContent-Disposition: form-data; name=\"file\"; filename=\"speech.wav\"\r\n"
               "Content-Type: audio/wav\r\n\r\n");
    uint8_t h[44];
    ai_wav_header(h, 16000, samples);
    ab_put(b, h, 44);
    ab_put(b, pcm, samples * 2);   /* ESP32-S3·x86 모두 리틀엔디안 */
    ab_puts(b, "\r\n--" BOUNDARY "--\r\n");
}

esp_err_t ai_stt_transcribe(const int16_t *pcm, size_t samples, char **text)
{
    *text = NULL;
    ai_set_error("");
    const char *prov = ai_cfg_str(AIK_STT_PROV, "openai");
    if (prov[0] && strcmp(prov, "openai") != 0) { ai_set_error("STT 제공자 미지원"); return ESP_ERR_NOT_SUPPORTED; }
    char key[200];
    strncpy(key, ai_cfg_str(AIK_STT_KEY, ""), sizeof key - 1); key[sizeof key - 1] = 0;
    if (!key[0]) { ai_set_error("STT 키 필요"); return ESP_ERR_INVALID_STATE; }
    char model[48];
    strncpy(model, ai_cfg_str(AIK_STT_MODEL, OPENAI_STT_MODEL), sizeof model - 1); model[sizeof model - 1] = 0;
    if (!model[0]) strcpy(model, OPENAI_STT_MODEL);
    char lang[8];
    strncpy(lang, ai_cfg_str(AIK_LANG, "ko"), sizeof lang - 1); lang[sizeof lang - 1] = 0;

    ab_t body; ab_init(&body);
    ai_stt_build_multipart(&body, pcm, samples, model, lang);
    if (body.oom) { ab_free(&body); ai_set_error("메모리 부족"); return ESP_ERR_NO_MEM; }
    char auth[220];
    snprintf(auth, sizeof auth, "Bearer %s", key);
    const ai_header_t hdrs[] = {
        { "Authorization", auth },
        { "Content-Type", "multipart/form-data; boundary=" BOUNDARY },
    };
    ab_t resp; ab_init(&resp);
    int status = 0;
    esp_err_t err = ai_http_post(OPENAI_STT_URL, hdrs, 2, body.p, body.len, collect, &resp, &status, 30000);
    ab_free(&body);
    memset(key, 0, sizeof key); memset(auth, 0, sizeof auth);
    esp_err_t ret = ESP_OK;
    if (status == 0 || err != ESP_OK) { ai_set_error("네트워크 연결 안 됨"); ret = ESP_FAIL; }
    else if (status != 200) {
        AI_LOGE("STT HTTP %d: %.200s", status, resp.p ? resp.p : "");
        ai_set_error(status == 401 ? "STT 키 오류" : status == 429 ? "STT 한도 초과" : "음성인식 오류");
        ret = ESP_FAIL;
    } else {
        char *out = malloc(1024);
        if (!out) ret = ESP_ERR_NO_MEM;
        else if (!aj_get_str(resp.p ? resp.p : "", resp.len, "text", out, 1024)) { free(out); ai_set_error("음성인식 응답 오류"); ret = ESP_FAIL; }
        else {
            /* 앞뒤 공백 제거 */
            char *s = out; while (*s == ' ' || *s == '\n') s++;
            size_t l = strlen(s); while (l && (s[l - 1] == ' ' || s[l - 1] == '\n')) s[--l] = 0;
            memmove(out, s, l + 1);
            *text = out;
        }
    }
    ab_free(&resp);
    return ret;
}
