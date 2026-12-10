/* 의존성 없는 PNG 쓰기 (deflate stored 블록). HUD 프레임 → 초록 발광 느낌 RGB */
#include "sim.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t crc_tab[256];
static void crc_init(void) { for (uint32_t n = 0; n < 256; n++) { uint32_t c = n; for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1; crc_tab[n] = c; } }
static uint32_t crc(uint32_t c, const uint8_t *b, size_t n) { c ^= 0xFFFFFFFFu; while (n--) c = crc_tab[(c ^ *b++) & 0xFF] ^ (c >> 8); return c ^ 0xFFFFFFFFu; }
static void be32(uint8_t *p, uint32_t v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }

static void chunk(FILE *f, const char *type, const uint8_t *data, size_t n)
{
    uint8_t h[8]; be32(h, (uint32_t)n); memcpy(h + 4, type, 4);
    fwrite(h, 1, 8, f); if (n) fwrite(data, 1, n, f);
    uint32_t c = crc(0, (const uint8_t *)type, 4); c = crc(c, data, n);
    uint8_t t[4]; be32(t, c); fwrite(t, 1, 4, f);
}

static int write_rgb(const char *path, const uint8_t *rgb, int w, int h)
{
    crc_init();
    size_t raw_len = (size_t)h * (1 + (size_t)w * 3);
    uint8_t *raw = malloc(raw_len);
    for (int y = 0; y < h; y++) { raw[(size_t)y * (1 + w * 3)] = 0; memcpy(raw + (size_t)y * (1 + w * 3) + 1, rgb + (size_t)y * w * 3, (size_t)w * 3); }
    size_t nblk = (raw_len + 65534) / 65535;
    size_t zl = 2 + raw_len + nblk * 5 + 4;
    uint8_t *z = malloc(zl), *o = z;
    *o++ = 0x78; *o++ = 0x01;
    uint32_t a = 1, b = 0;
    for (size_t off = 0; off < raw_len; off += 65535) {
        size_t n = raw_len - off > 65535 ? 65535 : raw_len - off;
        *o++ = off + n == raw_len; *o++ = n & 0xFF; *o++ = n >> 8; *o++ = ~n & 0xFF; *o++ = (~n >> 8) & 0xFF;
        memcpy(o, raw + off, n); o += n;
    }
    for (size_t i = 0; i < raw_len; i++) { a = (a + raw[i]) % 65521; b = (b + a) % 65521; }
    be32(o, b << 16 | a); o += 4;
    FILE *f = fopen(path, "wb");
    if (!f) { free(raw); free(z); return -1; }
    fwrite("\x89PNG\r\n\x1a\n", 1, 8, f);
    uint8_t ih[13]; be32(ih, (uint32_t)w); be32(ih + 4, (uint32_t)h); ih[8] = 8; ih[9] = 2; ih[10] = ih[11] = ih[12] = 0;
    chunk(f, "IHDR", ih, 13);
    chunk(f, "IDAT", z, (size_t)(o - z));
    chunk(f, "IEND", NULL, 0);
    fclose(f);
    free(raw); free(z);
    return 0;
}

static bool px(const uint8_t *fb, int x, int y) { return fb[(y >> 3) * 128 + x] & (1 << (y & 7)); }

/* scale 배 확대, 픽셀 사이 1px 어두운 격자(OLED 느낌), 주변 은은한 발광 */
int sim_png_write(const char *path, const uint8_t *fb, int s, bool sheet)
{
    (void)sheet;
    int pad = 6 * s / 4, W = 128 * s + 2 * pad, H = 64 * s + 2 * pad;
    uint8_t *rgb = calloc((size_t)W * H, 3);
    for (int i = 0; i < W * H; i++) { rgb[i * 3] = 6; rgb[i * 3 + 1] = 10; rgb[i * 3 + 2] = 8; }
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 128; x++) {
            bool on = px(fb, x, y);
            for (int j = 0; j < s; j++)
                for (int i = 0; i < s; i++) {
                    uint8_t *p = rgb + ((size_t)(pad + y * s + j) * W + pad + x * s + i) * 3;
                    bool grid = s >= 3 && (i == s - 1 || j == s - 1);
                    if (on) { p[0] = grid ? 20 : 60; p[1] = grid ? 150 : 255; p[2] = grid ? 60 : 120; }
                    else if (!grid) { p[0] = 10; p[1] = 18; p[2] = 13; }
                }
        }
    int r = write_rgb(path, rgb, W, H);
    free(rgb);
    return r;
}
