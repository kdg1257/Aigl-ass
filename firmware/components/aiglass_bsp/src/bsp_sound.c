/* UI sounds: /storage/sounds/<name>.wav if present, else a built-in tone.
 * Hardware-independent: shared by the real audio driver and the emulator. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "aiglass_bsp.h"
#include "tone_gen.h"

/* Minimal WAV loader: PCM 16-bit, mono or stereo (stereo is mixed down). */
static esp_err_t play_wav_file(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return ESP_ERR_NOT_FOUND;
    esp_err_t err = ESP_ERR_INVALID_RESPONSE;
    uint8_t hdr[12];
    uint16_t ch = 0, bits = 0;
    uint32_t rate = 0;
    int16_t *pcm = NULL;
    if (fread(hdr, 1, 12, f) != 12 || memcmp(hdr, "RIFF", 4) || memcmp(hdr + 8, "WAVE", 4)) goto out;
    for (;;) {
        uint8_t c[8];
        if (fread(c, 1, 8, f) != 8) goto out;
        uint32_t sz = c[4] | c[5] << 8 | c[6] << 16 | (uint32_t)c[7] << 24;
        if (!memcmp(c, "fmt ", 4)) {
            uint8_t fmt[16];
            if (sz < 16 || fread(fmt, 1, 16, f) != 16) goto out;
            ch = fmt[2] | fmt[3] << 8;
            rate = fmt[4] | fmt[5] << 8 | fmt[6] << 16 | (uint32_t)fmt[7] << 24;
            bits = fmt[14] | fmt[15] << 8;
            if (sz > 16) fseek(f, sz - 16, SEEK_CUR);
        } else if (!memcmp(c, "data", 4)) {
            if (bits != 16 || (ch != 1 && ch != 2) || sz > 512 * 1024) goto out;
            pcm = malloc(sz);
            if (!pcm) { err = ESP_ERR_NO_MEM; goto out; }
            if (fread(pcm, 1, sz, f) != sz) goto out;
            size_t n = sz / 2;
            if (ch == 2) {
                for (size_t i = 0; i < n / 2; i++) pcm[i] = (int16_t)((pcm[2 * i] + pcm[2 * i + 1]) / 2);
                n /= 2;
            }
            fclose(f);
            f = NULL;
            err = bsp_speaker_play_pcm(pcm, n, rate);
            goto out;
        } else {
            fseek(f, sz + (sz & 1), SEEK_CUR);
        }
    }
out:
    if (f) fclose(f);
    free(pcm);
    return err;
}

esp_err_t bsp_speaker_play_sound(const char *name)
{
    if (!name) return ESP_ERR_INVALID_ARG;
    char path[64];
    snprintf(path, sizeof(path), "/storage/sounds/%s.wav", name);
    if (play_wav_file(path) == ESP_OK) return ESP_OK;

    size_t n = 0;
    int16_t *pcm = tone_gen_named(name, 16000, &n);
    if (!pcm) return ESP_ERR_NOT_FOUND;
    esp_err_t err = bsp_speaker_play_pcm(pcm, n, 16000);
    free(pcm);
    return err;
}
