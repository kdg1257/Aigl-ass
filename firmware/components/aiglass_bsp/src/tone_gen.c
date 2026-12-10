#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "tone_gen.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

typedef struct { float hz; uint16_t ms; } note_t;

static const note_t START[] = {{880, 60}, {0, 20}, {1320, 80}};
static const note_t OK[] = {{1320, 70}, {0, 15}, {1760, 90}};
static const note_t ERR[] = {{440, 120}, {0, 40}, {330, 180}};
static const note_t BOOT[] = {{660, 70}, {990, 70}, {1320, 120}};

static size_t render(const note_t *n, size_t cnt, uint32_t rate, int16_t *out)
{
    size_t pos = 0;
    for (size_t k = 0; k < cnt; k++) {
        size_t len = (size_t)rate * n[k].ms / 1000;
        size_t fade = rate / 200; /* 5 ms attack/release: no clicks */
        for (size_t i = 0; i < len; i++) {
            float env = 1.0f;
            if (i < fade) env = (float)i / fade;
            else if (len - i < fade) env = (float)(len - i) / fade;
            float v = n[k].hz > 0 ? sinf(2.0f * (float)M_PI * n[k].hz * (float)i / rate) : 0.0f;
            if (out) out[pos] = (int16_t)(v * env * 12000.0f);
            pos++;
        }
    }
    return pos;
}

static int16_t *render_alloc(const note_t *n, size_t cnt, uint32_t rate, size_t *out_n)
{
    size_t total = render(n, cnt, rate, NULL);
    int16_t *pcm = malloc(total * sizeof(int16_t));
    if (!pcm) return NULL;
    render(n, cnt, rate, pcm);
    *out_n = total;
    return pcm;
}

/* shutter: 60 ms of decaying pseudo-noise, two clicks */
static int16_t *shutter(uint32_t rate, size_t *out_n)
{
    size_t len = rate * 140 / 1000;
    int16_t *pcm = calloc(len, sizeof(int16_t));
    if (!pcm) return NULL;
    uint32_t lfsr = 0xACE1u;
    for (size_t i = 0; i < len; i++) {
        size_t t = i < len / 2 ? i : i - len / 2;
        float env = expf(-(float)t / (rate * 0.012f));
        lfsr = lfsr * 1103515245u + 12345u;
        float noise = (float)((int32_t)(lfsr >> 16) - 32768) / 32768.0f;
        pcm[i] = (int16_t)(noise * env * (i < len / 2 ? 14000.0f : 9000.0f));
    }
    *out_n = len;
    return pcm;
}

int16_t *tone_gen_named(const char *name, uint32_t rate, size_t *out_samples)
{
    if (!name || !out_samples || rate == 0) return NULL;
    *out_samples = 0;
#define N(a) (a), sizeof(a) / sizeof((a)[0])
    if (!strcmp(name, "start")) return render_alloc(N(START), rate, out_samples);
    if (!strcmp(name, "ok")) return render_alloc(N(OK), rate, out_samples);
    if (!strcmp(name, "error")) return render_alloc(N(ERR), rate, out_samples);
    if (!strcmp(name, "boot")) return render_alloc(N(BOOT), rate, out_samples);
    if (!strcmp(name, "shutter")) return shutter(rate, out_samples);
#undef N
    return NULL;
}
