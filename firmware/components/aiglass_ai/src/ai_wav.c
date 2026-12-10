#include "ai_wav.h"
#include <string.h>

static void le32(uint8_t *p, uint32_t v) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; }
static void le16(uint8_t *p, uint16_t v) { p[0] = v; p[1] = v >> 8; }

void ai_wav_header(uint8_t h[44], uint32_t rate, size_t samples)
{
    uint32_t data = (uint32_t)(samples * 2);
    memcpy(h, "RIFF", 4); le32(h + 4, 36 + data); memcpy(h + 8, "WAVEfmt ", 8);
    le32(h + 16, 16); le16(h + 20, 1); le16(h + 22, 1); le32(h + 24, rate);
    le32(h + 28, rate * 2); le16(h + 32, 2); le16(h + 34, 16);
    memcpy(h + 36, "data", 4); le32(h + 40, data);
}

static int b64v(char c)
{
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+' || c == '-') return 62;
    if (c == '/' || c == '_') return 63;
    return -1;
}

long ai_b64_decode(const char *in, size_t len, uint8_t *out, size_t outsz)
{
    uint32_t acc = 0; int bits = 0; size_t o = 0;
    for (size_t i = 0; i < len; i++) {
        char c = in[i];
        if (c == '=') break;
        int v = b64v(c);
        if (v < 0) { if (c == '\n' || c == '\r' || c == ' ') continue; return -1; }
        acc = acc << 6 | (uint32_t)v; bits += 6;
        if (bits >= 8) {
            bits -= 8;
            if (o >= outsz) return -1;
            out[o++] = (uint8_t)(acc >> bits);
        }
    }
    return (long)o;
}
