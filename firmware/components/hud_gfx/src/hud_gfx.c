#include "hud_gfx.h"
#include <stdlib.h>
#include <string.h>

void hud_clear(hud_fb_t *fb) { memset(fb->px, 0, sizeof fb->px); }

void hud_pixel(hud_fb_t *fb, int x, int y, bool on)
{
    if ((unsigned)x >= HUD_W || (unsigned)y >= HUD_H) return;
    uint8_t m = (uint8_t)(1u << (y & 7));
    if (on) fb->px[(y >> 3) * HUD_W + x] |= m;
    else fb->px[(y >> 3) * HUD_W + x] &= (uint8_t)~m;
}

bool hud_get(const hud_fb_t *fb, int x, int y)
{
    if ((unsigned)x >= HUD_W || (unsigned)y >= HUD_H) return false;
    return fb->px[(y >> 3) * HUD_W + x] & (1u << (y & 7));
}

void hud_hline(hud_fb_t *fb, int x0, int x1, int y) { if (x0 > x1) { int t = x0; x0 = x1; x1 = t; } for (int x = x0; x <= x1; x++) hud_pixel(fb, x, y, true); }
void hud_vline(hud_fb_t *fb, int x, int y0, int y1) { if (y0 > y1) { int t = y0; y0 = y1; y1 = t; } for (int y = y0; y <= y1; y++) hud_pixel(fb, x, y, true); }

void hud_line(hud_fb_t *fb, int x0, int y0, int x1, int y1)
{
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1, dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1, e = dx + dy;
    for (;;) {
        hud_pixel(fb, x0, y0, true);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * e;
        if (e2 >= dy) { e += dy; x0 += sx; }
        if (e2 <= dx) { e += dx; y0 += sy; }
    }
}

void hud_rect(hud_fb_t *fb, int x, int y, int w, int h)
{
    if (w <= 0 || h <= 0) return;
    hud_hline(fb, x, x + w - 1, y); hud_hline(fb, x, x + w - 1, y + h - 1);
    hud_vline(fb, x, y, y + h - 1); hud_vline(fb, x + w - 1, y, y + h - 1);
}

void hud_fill(hud_fb_t *fb, int x, int y, int w, int h, bool on)
{
    for (int j = y; j < y + h; j++) for (int i = x; i < x + w; i++) hud_pixel(fb, i, j, on);
}

void hud_invert(hud_fb_t *fb, int x, int y, int w, int h)
{
    for (int j = y; j < y + h; j++) for (int i = x; i < x + w; i++) hud_pixel(fb, i, j, !hud_get(fb, i, j));
}

void hud_circle(hud_fb_t *fb, int cx, int cy, int r, bool fill)
{
    for (int y = -r; y <= r; y++)
        for (int x = -r; x <= r; x++) {
            int d = x * x + y * y;
            if (fill ? d <= r * r + r : (d <= r * r + r && d >= r * r - r)) hud_pixel(fb, cx + x, cy + y, true);
        }
}

void hud_round_rect(hud_fb_t *fb, int x, int y, int w, int h, int r, bool fill)
{
    if (fill) {
        hud_fill(fb, x + r, y, w - 2 * r, h, true);
        hud_fill(fb, x, y + r, w, h - 2 * r, true);
        hud_circle(fb, x + r, y + r, r, true); hud_circle(fb, x + w - 1 - r, y + r, r, true);
        hud_circle(fb, x + r, y + h - 1 - r, r, true); hud_circle(fb, x + w - 1 - r, y + h - 1 - r, r, true);
        return;
    }
    hud_hline(fb, x + r, x + w - 1 - r, y); hud_hline(fb, x + r, x + w - 1 - r, y + h - 1);
    hud_vline(fb, x, y + r, y + h - 1 - r); hud_vline(fb, x + w - 1, y + r, y + h - 1 - r);
    /* 모서리 1/4 원 */
    for (int i = 0; i <= r; i++)
        for (int j = 0; j <= r; j++) {
            int d = i * i + j * j;
            if (d <= r * r + r && d >= r * r - r) {
                hud_pixel(fb, x + r - i, y + r - j, true); hud_pixel(fb, x + w - 1 - r + i, y + r - j, true);
                hud_pixel(fb, x + r - i, y + h - 1 - r + j, true); hud_pixel(fb, x + w - 1 - r + i, y + h - 1 - r + j, true);
            }
        }
}

int hud_count_on(const hud_fb_t *fb)
{
    int n = 0;
    for (size_t i = 0; i < sizeof fb->px; i++) n += __builtin_popcount(fb->px[i]);
    return n;
}

uint32_t hud_utf8_next(const char **ps)
{
    const unsigned char *s = (const unsigned char *)*ps;
    if (!*s) return 0;
    uint32_t cp; int n;
    if (s[0] < 0x80) { cp = s[0]; n = 1; }
    else if ((s[0] & 0xE0) == 0xC0) { cp = s[0] & 0x1F; n = 2; }
    else if ((s[0] & 0xF0) == 0xE0) { cp = s[0] & 0x0F; n = 3; }
    else if ((s[0] & 0xF8) == 0xF0) { cp = s[0] & 0x07; n = 4; }
    else { *ps += 1; return 0xFFFD; }
    for (int i = 1; i < n; i++) {
        if ((s[i] & 0xC0) != 0x80) { *ps += i; return 0xFFFD; }
        cp = cp << 6 | (s[i] & 0x3F);
    }
    *ps += n;
    return cp;
}

const hud_glyph_t *hud_glyph(const hud_font_t *f, uint32_t cp)
{
    int lo = 0, hi = (int)f->count - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        if (f->glyphs[mid].cp == cp) return &f->glyphs[mid];
        if (f->glyphs[mid].cp < cp) lo = mid + 1; else hi = mid - 1;
    }
    return NULL;
}

static int adv_of(const hud_font_t *f, uint32_t cp)
{
    const hud_glyph_t *g = hud_glyph(f, cp);
    if (g) return g->adv;
    return cp == '\n' ? 0 : f->height / 2;   /* 없는 글자 = 빈 상자 폭 */
}

int hud_text_width_n(const hud_font_t *f, const char *s, size_t bytes)
{
    const char *end = s + bytes;
    int w = 0;
    while (s < end && *s) w += adv_of(f, hud_utf8_next(&s));
    return w;
}

int hud_text_width(const hud_font_t *f, const char *s) { return hud_text_width_n(f, s, strlen(s)); }

static void draw_glyph(hud_fb_t *fb, const hud_font_t *f, const hud_glyph_t *g, int x, int y)
{
    int rb = (g->w + 7) / 8;
    const uint8_t *p = f->bits + g->off;
    for (int r = 0; r < f->height; r++, p += rb)
        for (int c = 0; c < g->w; c++)
            if (p[c >> 3] & (0x80 >> (c & 7))) hud_pixel(fb, x + c, y + r, true);
}

int hud_text(hud_fb_t *fb, const hud_font_t *f, int x, int y, const char *s)
{
    uint32_t cp;
    while ((cp = hud_utf8_next(&s)) != 0) {
        if (cp == '\n') continue;
        const hud_glyph_t *g = hud_glyph(f, cp);
        if (g) { draw_glyph(fb, f, g, x, y); x += g->adv; }
        else { int w = f->height / 2; hud_rect(fb, x + 1, y + 2, w - 2, f->height - 4); x += w; }
    }
    return x;
}

void hud_text_center(hud_fb_t *fb, const hud_font_t *f, int y, const char *s)
{
    hud_text(fb, f, (HUD_W - hud_text_width(f, s)) / 2, y, s);
}

void hud_text_right(hud_fb_t *fb, const hud_font_t *f, int xr, int y, const char *s)
{
    hud_text(fb, f, xr - hud_text_width(f, s), y, s);
}

/* 단어 단위로 끊되, 한 단어가 너무 길거나(한글 문장) 줄이 많이 비면 글자 단위로 끊음 */
int hud_wrap(const hud_font_t *f, const char *text, int width, hud_line_t *lines, int max_lines)
{
    int n = 0;
    const char *s = text;
    while (*s && n < max_lines) {
        while (*s == ' ') s++;                    /* 줄 머리 공백 */
        if (!*s) break;
        if (*s == '\n') { lines[n].off = (uint16_t)(s - text); lines[n].len = 0; n++; s++; continue; }
        const char *start = s, *p = s, *last_space = NULL;
        int w = 0;
        while (*p && *p != '\n') {
            const char *q = p;
            uint32_t cp = hud_utf8_next(&q);
            int a = adv_of(f, cp);
            if (w + a > width) break;
            if (cp == ' ') last_space = p;
            w += a;
            p = q;
        }
        const char *end = p;
        if (*p && *p != '\n' && last_space && last_space > start) {
            /* 공백에서 끊을 때 버리는 폭이 너무 크면(> 1/3) 글자 단위 유지 */
            int tail = hud_text_width_n(f, last_space, (size_t)(p - last_space));
            if (tail < width / 3) end = last_space;
        }
        if (end == start) {                       /* 글자 하나도 안 들어감 → 강제로 1글자 */
            const char *q = start; hud_utf8_next(&q); end = q;
        }
        size_t len = (size_t)(end - start);
        while (len && start[len - 1] == ' ') len--;
        lines[n].off = (uint16_t)(start - text);
        lines[n].len = (uint16_t)len;
        n++;
        s = end;
        if (*s == '\n') s++;
    }
    return n;
}
