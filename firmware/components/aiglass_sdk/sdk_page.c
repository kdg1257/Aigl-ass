/* AiGlass Hub 페이지 모델 + 렌더러. 규칙은 sdk/PROTOCOL.md §5, 같은 알고리즘의 Python 판은
 * sdk/python/aiglass/sim/page.py — 둘을 바꿀 때는 반드시 함께 바꾸고 parity 테스트를 돌린다. */
#include "sdk_page.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sdk_icons.h"

static const char *const TYPE_NAMES[] = { "text", "list", "image", "progress", "icon" };
static const char *const FONT_NAMES[] = { "normal", "large" };
static const char *const ALIGN_NAMES[] = { "left", "center", "right" };
static const char *const VALIGN_NAMES[] = { "top", "middle", "bottom" };

/* ── 작은 도우미 ─────────────────────────────────────────── */
int sdk_fdiv(int a, int b)
{
    int q = a / b;
    if ((a % b != 0) && ((a < 0) != (b < 0))) q--;
    return q;
}

static int imax(int a, int b) { return a > b ? a : b; }
static int imin(int a, int b) { return a < b ? a : b; }
static int iclamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

static size_t utf8_len(const char *s)
{
    size_t n = 0;
    while (*s) { if (((unsigned char)*s & 0xC0) != 0x80) n++; s++; }
    return n;
}

static bool valid_id(const char *s)
{
    size_t n = strlen(s);
    if (n < 1 || n > SDK_ID_LEN) return false;
    for (size_t i = 0; i < n; i++) {
        char c = s[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-')) return false;
    }
    return true;
}

static bool fail(sdk_err_t *err, const char *code, const char *fmt, const char *a)
{
    if (err) {
        err->code = code;
        snprintf(err->msg, sizeof err->msg, fmt, a ? a : "");
    }
    return false;
}

static int name_index(const char *const *names, int n, const char *s)
{
    for (int i = 0; i < n; i++) if (strcmp(names[i], s) == 0) return i;
    return -1;
}

static char *dupstr(const char *s)
{
    size_t n = strlen(s) + 1;
    char *d = malloc(n);
    if (d) memcpy(d, s, n);
    return d;
}

/* base64 (표준, 패딩 선택) → 바이트. 실패 -1 */
static int b64_val(int c)
{
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+' || c == '-') return 62;
    if (c == '/' || c == '_') return 63;
    return -1;
}

static int b64_decode(const char *s, uint8_t *out, int cap)
{
    int n = 0, bits = 0, acc = 0;
    for (; *s; s++) {
        if (*s == '=') break;
        if (*s == '\n' || *s == '\r' || *s == ' ') continue;
        int v = b64_val((unsigned char)*s);
        if (v < 0) return -1;
        acc = (acc << 6) | v; bits += 6;
        if (bits >= 8) {
            bits -= 8;
            if (n >= cap) return -2;
            out[n++] = (uint8_t)(acc >> bits);
            acc &= (1 << bits) - 1;
        }
    }
    return n;
}

/* ── 요소 메모리 ─────────────────────────────────────────── */
static void el_free(sdk_el_t *e)
{
    free(e->text);
    for (int i = 0; i < e->n_items; i++) free(e->items[i]);
    free(e->img);
    memset(e, 0, sizeof *e);
}

static bool el_copy(sdk_el_t *d, const sdk_el_t *s)
{
    *d = *s;
    d->text = NULL; d->img = NULL;
    for (int i = 0; i < SDK_MAX_ITEMS; i++) d->items[i] = NULL;
    if (s->text && !(d->text = dupstr(s->text))) return false;
    for (int i = 0; i < s->n_items; i++) if (!(d->items[i] = dupstr(s->items[i]))) return false;
    if (s->img) {
        if (!(d->img = malloc(s->img_len))) return false;
        memcpy(d->img, s->img, s->img_len);
    }
    return true;
}

static void el_defaults(sdk_el_t *e)
{
    memset(e, 0, sizeof *e);
    e->w = HUD_W; e->h = HUD_H;
}

void sdk_page_init(sdk_page_t *p) { memset(p, 0, sizeof *p); p->focus = -1; }

void sdk_page_free(sdk_page_t *p)
{
    for (int i = 0; i < p->n; i++) el_free(&p->el[i]);
    sdk_page_init(p);
}

void sdk_page_clear(sdk_page_t *p) { sdk_page_free(p); }

static bool page_clone(sdk_page_t *d, const sdk_page_t *s)
{
    sdk_page_init(d);
    *d = *s;
    for (int i = 0; i < s->n; i++) {
        if (!el_copy(&d->el[i], &s->el[i])) {
            d->n = i + 1;
            sdk_page_free(d);
            return false;
        }
    }
    return true;
}

static int find_el(const sdk_page_t *p, const char *id)
{
    for (int i = 0; i < p->n; i++) if (strcmp(p->el[i].id, id) == 0) return i;
    return -1;
}

/* ── 필드 읽기 ───────────────────────────────────────────── */
static bool get_int(const cJSON *o, const char *k, int lo, int hi, int *out, sdk_err_t *err)
{
    const cJSON *j = cJSON_GetObjectItemCaseSensitive(o, k);
    if (!j) return true;
    if (!cJSON_IsNumber(j) || j->valuedouble != (double)(int)j->valuedouble)
        return fail(err, "bad_request", "'%s' must be an integer", k);
    int v = (int)j->valuedouble;
    if (v < lo || v > hi) return fail(err, "bad_request", "'%s' out of range", k);
    *out = v;
    return true;
}

static bool get_bool(const cJSON *o, const char *k, bool *out, sdk_err_t *err)
{
    const cJSON *j = cJSON_GetObjectItemCaseSensitive(o, k);
    if (!j) return true;
    if (!cJSON_IsBool(j)) return fail(err, "bad_request", "'%s' must be a boolean", k);
    *out = cJSON_IsTrue(j);
    return true;
}

static bool get_enum(const cJSON *o, const char *k, const char *const *names, int n, uint8_t *out, sdk_err_t *err)
{
    const cJSON *j = cJSON_GetObjectItemCaseSensitive(o, k);
    if (!j) return true;
    int i = cJSON_IsString(j) ? name_index(names, n, j->valuestring) : -1;
    if (i < 0) return fail(err, "bad_request", "bad value for '%s'", k);
    *out = (uint8_t)i;
    return true;
}

static bool set_str(char **dst, const char *s)
{
    char *d = dupstr(s);
    if (!d) return false;
    free(*dst);
    *dst = d;
    return true;
}

/* 요소 하나에 JSON 필드 적용. create = render 의 새 요소 */
static bool el_apply(sdk_el_t *e, const cJSON *j, bool create, sdk_err_t *err)
{
    if (!cJSON_IsObject(j)) return fail(err, "bad_request", "element must be an object%s", NULL);
    const cJSON *jt = cJSON_GetObjectItemCaseSensitive(j, "type");
    if (create) {
        const cJSON *jid = cJSON_GetObjectItemCaseSensitive(j, "id");
        if (!cJSON_IsString(jid) || !valid_id(jid->valuestring)) return fail(err, "bad_request", "bad element id%s", NULL);
        int t = cJSON_IsString(jt) ? name_index(TYPE_NAMES, 5, jt->valuestring) : -1;
        if (t < 0) return fail(err, "bad_request", "bad element type for '%s'", jid->valuestring);
        el_defaults(e);
        strcpy(e->id, jid->valuestring);
        e->type = (uint8_t)t;
    } else if (jt) {
        if (!cJSON_IsString(jt) || strcmp(jt->valuestring, TYPE_NAMES[e->type]) != 0)
            return fail(err, "bad_request", "cannot change type of '%s'", e->id);
    }

    int v;
    v = e->x; if (!get_int(j, "x", -128, 255, &v, err)) return false; e->x = (int16_t)v;
    v = e->y; if (!get_int(j, "y", -128, 255, &v, err)) return false; e->y = (int16_t)v;
    v = e->w; if (!get_int(j, "w", 0, HUD_W, &v, err)) return false; e->w = (int16_t)v;
    v = e->h; if (!get_int(j, "h", 0, HUD_H, &v, err)) return false; e->h = (int16_t)v;
    v = e->border; if (!get_int(j, "border", 0, 1, &v, err)) return false; e->border = (uint8_t)v;
    v = e->round; if (!get_int(j, "round", 0, 6, &v, err)) return false; e->round = (uint8_t)v;
    v = e->pad; if (!get_int(j, "pad", 0, 8, &v, err)) return false; e->pad = (uint8_t)v;
    if (!get_bool(j, "opaque", &e->opaque, err)) return false;
    if (!get_bool(j, "invert", &e->invert, err)) return false;
    if (!get_bool(j, "hidden", &e->hidden, err)) return false;

    switch (e->type) {
    case SDK_EL_TEXT: {
        const cJSON *t = cJSON_GetObjectItemCaseSensitive(j, "text");
        if (t) {
            if (!cJSON_IsString(t)) return fail(err, "bad_request", "'text' must be a string%s", NULL);
            if (utf8_len(t->valuestring) > SDK_TEXT_MAX) return fail(err, "too_large", "text of '%s' too long", e->id);
            if (!set_str(&e->text, t->valuestring)) return fail(err, "internal", "out of memory%s", NULL);
            if (!create && !cJSON_GetObjectItemCaseSensitive(j, "scroll")) e->scroll = 0;
        }
        if (!get_enum(j, "font", FONT_NAMES, 2, &e->font, err)) return false;
        if (!get_enum(j, "align", ALIGN_NAMES, 3, &e->align, err)) return false;
        if (!get_enum(j, "valign", VALIGN_NAMES, 3, &e->valign, err)) return false;
        v = e->scroll; if (!get_int(j, "scroll", 0, 10000, &v, err)) return false; e->scroll = (int16_t)v;
        break;
    }
    case SDK_EL_LIST: {
        const cJSON *it = cJSON_GetObjectItemCaseSensitive(j, "items");
        if (it) {
            if (!cJSON_IsArray(it)) return fail(err, "bad_request", "'items' must be an array%s", NULL);
            int n = cJSON_GetArraySize(it);
            if (n > SDK_MAX_ITEMS) return fail(err, "too_large", "too many items in '%s'", e->id);
            const cJSON *c;
            cJSON_ArrayForEach(c, it) {
                if (!cJSON_IsString(c)) return fail(err, "bad_request", "items must be strings%s", NULL);
                if (utf8_len(c->valuestring) > SDK_ITEM_MAX) return fail(err, "too_large", "item too long in '%s'", e->id);
            }
            for (int i = 0; i < e->n_items; i++) { free(e->items[i]); e->items[i] = NULL; }
            e->n_items = 0;
            cJSON_ArrayForEach(c, it) {
                if (!(e->items[e->n_items] = dupstr(c->valuestring))) return fail(err, "internal", "out of memory%s", NULL);
                e->n_items++;
            }
        }
        v = e->selected; if (!get_int(j, "selected", 0, SDK_MAX_ITEMS - 1, &v, err)) return false; e->selected = (int16_t)v;
        break;
    }
    case SDK_EL_IMAGE: {
        const cJSON *d = cJSON_GetObjectItemCaseSensitive(j, "data");
        if (create && !d) return fail(err, "bad_request", "image '%s' needs data", e->id);
        if (d) {
            if (!cJSON_IsString(d)) return fail(err, "bad_request", "'data' must be base64%s", NULL);
            uint8_t *buf = malloc(SDK_IMG_MAX_BYTES);
            if (!buf) return fail(err, "internal", "out of memory%s", NULL);
            int n = b64_decode(d->valuestring, buf, SDK_IMG_MAX_BYTES);
            if (n == -2) { free(buf); return fail(err, "too_large", "image '%s' over 1024 bytes", e->id); }
            if (n < 0) { free(buf); return fail(err, "bad_request", "bad base64 in '%s'", e->id); }
            free(e->img);
            e->img = buf; e->img_len = (uint16_t)n;
        }
        int iw = e->iw, ih = e->ih;
        const cJSON *jw = cJSON_GetObjectItemCaseSensitive(j, "iw"), *jh = cJSON_GetObjectItemCaseSensitive(j, "ih");
        if (!get_int(j, "iw", 1, HUD_W, &iw, err)) return false;
        if (!get_int(j, "ih", 1, HUD_H, &ih, err)) return false;
        if (jw) { e->iw = (uint16_t)iw; e->iw_set = true; }
        if (jh) { e->ih = (uint16_t)ih; e->ih_set = true; }
        break;
    }
    case SDK_EL_PROGRESS:
        v = e->value; if (!get_int(j, "value", 0, 100, &v, err)) return false; e->value = (uint8_t)v;
        break;
    case SDK_EL_ICON: {
        const cJSON *n = cJSON_GetObjectItemCaseSensitive(j, "name");
        if (n) {
            if (!cJSON_IsString(n)) return fail(err, "bad_request", "'name' must be a string%s", NULL);
            e->icon = (uint8_t)sdk_icon_index(n->valuestring);
        }
        break;
    }
    }
    return true;
}

/* ── 내용 상자 / 레이아웃 ─────────────────────────────────── */
typedef struct { int x, y, w, h; } rect_t;

static rect_t content_box(const sdk_el_t *e)
{
    int b = e->border + e->pad;
    rect_t r = { e->x + b, e->y + b, imax(0, e->w - 2 * b), imax(0, e->h - 2 * b) };
    return r;
}

static void image_dims(const sdk_el_t *e, int *iw, int *ih)
{
    rect_t c = content_box(e);
    *iw = e->iw_set ? e->iw : imax(1, imin(c.w, HUD_W));
    *ih = e->ih_set ? e->ih : imax(1, imin(c.h, HUD_H));
}

static bool num_only(const char *s)
{
    for (; *s; s++) {
        char c = *s;
        if (!((c >= '0' && c <= '9') || c == ':' || c == '%' || c == '-' || c == '.' || c == '/' || c == ' ' || c == '\n')) return false;
    }
    return true;
}

static const hud_font_t *text_font(const sdk_el_t *e)
{
    if (e->font == SDK_FONT_LARGE && e->text && num_only(e->text)) return &font_num30;
    return &font_ko12;
}

static int font_pitch(const hud_font_t *f) { return f == &font_num30 ? f->height : SDK_TEXT_PITCH; }

static int visible_lines(int ch, const hud_font_t *f)
{
    if (ch < f->height) return 1;
    return (ch - f->height) / font_pitch(f) + 1;
}

typedef struct {
    const hud_font_t *f;
    hud_line_t lines[SDK_WRAP_MAX];
    int n, visible, tw, top;
    bool bar;
} text_layout_t;

static void layout_text(const sdk_el_t *e, text_layout_t *L)
{
    rect_t c = content_box(e);
    const char *t = e->text ? e->text : "";
    L->f = text_font(e);
    L->visible = visible_lines(c.h, L->f);
    L->tw = c.w;
    L->bar = false;
    L->n = hud_wrap(L->f, t, L->tw, L->lines, SDK_WRAP_MAX);
    if (L->n > L->visible && c.w > 6) {
        L->bar = true;
        L->tw = c.w - 3;
        L->n = hud_wrap(L->f, t, L->tw, L->lines, SDK_WRAP_MAX);
    }
    L->top = iclamp(e->scroll, 0, imax(0, L->n - L->visible));
}

static int list_rows(const sdk_el_t *e)
{
    rect_t c = content_box(e);
    return imax(1, c.h / SDK_LIST_PITCH);
}

static void list_fix(sdk_el_t *e)
{
    int n = e->n_items, rows = list_rows(e);
    if (n == 0) { e->selected = 0; e->list_top = 0; return; }
    e->selected = (int16_t)iclamp(e->selected, 0, n - 1);
    int top = e->list_top;
    if (e->selected < top) top = e->selected;
    if (e->selected >= top + rows) top = e->selected - rows + 1;
    e->list_top = (int16_t)iclamp(top, 0, imax(0, n - rows));
}

/* ── 페이지 메시지 ───────────────────────────────────────── */
static bool page_validate(sdk_page_t *p, sdk_err_t *err)
{
    int imgs = 0;
    size_t chars = 0;
    for (int i = 0; i < p->n; i++) {
        sdk_el_t *e = &p->el[i];
        if (e->type == SDK_EL_IMAGE) {
            if (++imgs > SDK_MAX_IMG) return fail(err, "too_large", "more than 4 images%s", NULL);
            int iw, ih;
            image_dims(e, &iw, &ih);
            int need = (iw + 7) / 8 * ih;
            if (need > SDK_IMG_MAX_BYTES) return fail(err, "too_large", "image '%s' over 1024 bytes", e->id);
            if (e->img_len < need) return fail(err, "bad_request", "image '%s' data shorter than iw*ih", e->id);
        }
        if (e->text) chars += utf8_len(e->text);
        for (int k = 0; k < e->n_items; k++) chars += utf8_len(e->items[k]);
        if (e->type == SDK_EL_LIST) list_fix(e);
    }
    if (chars > SDK_PAGE_TEXT_MAX) return fail(err, "too_large", "page text over 2000 chars%s", NULL);
    if (p->focus >= 0 && p->el[p->focus].type != SDK_EL_TEXT && p->el[p->focus].type != SDK_EL_LIST)
        return fail(err, "bad_request", "focus must be a text or list element%s", NULL);
    return true;
}

static bool apply_page_opts(sdk_page_t *p, const cJSON *msg, bool render, sdk_err_t *err)
{
    const cJSON *jf = cJSON_GetObjectItemCaseSensitive(msg, "focus");
    if (jf) {
        if (cJSON_IsNull(jf)) p->focus = -1;
        else if (cJSON_IsString(jf)) {
            int i = find_el(p, jf->valuestring);
            if (i < 0) return fail(err, "not_found", "focus '%s' not found", jf->valuestring);
            p->focus = i;
        } else return fail(err, "bad_request", "'focus' must be an id%s", NULL);
    } else if (render) p->focus = -1;

    bool raw = render ? false : p->raw;
    if (!get_bool(msg, "raw", &raw, err)) return false;
    p->raw = raw;

    const cJSON *jm = cJSON_GetObjectItemCaseSensitive(msg, "menu");
    if (jm) {
        if (!cJSON_IsArray(jm)) return fail(err, "bad_request", "'menu' must be an array%s", NULL);
        if (cJSON_GetArraySize(jm) > SDK_MAX_MENU) return fail(err, "too_large", "menu over 6 items%s", NULL);
        int n = 0;
        const cJSON *c;
        cJSON_ArrayForEach(c, jm) {
            const cJSON *id = cJSON_GetObjectItemCaseSensitive(c, "id"), *lb = cJSON_GetObjectItemCaseSensitive(c, "label");
            if (!cJSON_IsString(id) || !valid_id(id->valuestring) || !cJSON_IsString(lb))
                return fail(err, "bad_request", "bad menu item%s", NULL);
            if (utf8_len(lb->valuestring) > SDK_MENU_LABEL_MAX || strlen(lb->valuestring) >= sizeof p->menu[0].label)
                return fail(err, "too_large", "menu label '%s' too long", id->valuestring);
            strcpy(p->menu[n].id, id->valuestring);
            strcpy(p->menu[n].label, lb->valuestring);
            n++;
        }
        p->n_menu = n;
    } else if (render) p->n_menu = 0;
    return true;
}

bool sdk_page_render_msg(sdk_page_t *p, const cJSON *msg, sdk_err_t *err)
{
    const cJSON *els = cJSON_GetObjectItemCaseSensitive(msg, "elements");
    if (!cJSON_IsArray(els)) return fail(err, "bad_request", "'elements' must be an array%s", NULL);
    if (cJSON_GetArraySize(els) > SDK_MAX_EL) return fail(err, "too_large", "more than 12 elements%s", NULL);
    sdk_page_t np;
    sdk_page_init(&np);
    const cJSON *c;
    cJSON_ArrayForEach(c, els) {
        if (!el_apply(&np.el[np.n], c, true, err)) { el_free(&np.el[np.n]); sdk_page_free(&np); return false; }
        np.n++;
        if (find_el(&np, np.el[np.n - 1].id) != np.n - 1) {
            sdk_page_free(&np);
            return fail(err, "bad_request", "duplicate id%s", NULL);
        }
    }
    if (!apply_page_opts(&np, msg, true, err) || !page_validate(&np, err)) { sdk_page_free(&np); return false; }
    sdk_page_free(p);
    *p = np;
    return true;
}

bool sdk_page_update_msg(sdk_page_t *p, const cJSON *msg, sdk_err_t *err)
{
    const cJSON *set = cJSON_GetObjectItemCaseSensitive(msg, "set");
    if (set && !cJSON_IsArray(set)) return fail(err, "bad_request", "'set' must be an array%s", NULL);
    sdk_page_t np;
    if (!page_clone(&np, p)) return fail(err, "internal", "out of memory%s", NULL);
    const cJSON *c;
    cJSON_ArrayForEach(c, set) {
        const cJSON *jid = cJSON_GetObjectItemCaseSensitive(c, "id");
        if (!cJSON_IsString(jid)) { sdk_page_free(&np); return fail(err, "bad_request", "update needs an id%s", NULL); }
        int i = find_el(&np, jid->valuestring);
        if (i < 0) { sdk_page_free(&np); return fail(err, "not_found", "element '%s' not found", jid->valuestring); }
        if (!el_apply(&np.el[i], c, false, err)) { sdk_page_free(&np); return false; }
    }
    if (!apply_page_opts(&np, msg, false, err) || !page_validate(&np, err)) { sdk_page_free(&np); return false; }
    sdk_page_free(p);
    *p = np;
    return true;
}

/* ── 그리기 ──────────────────────────────────────────────── */
static void blit_clip(hud_fb_t *dst, const hud_fb_t *src, rect_t r)
{
    int x0 = imax(0, r.x), y0 = imax(0, r.y), x1 = imin(HUD_W, r.x + r.w), y1 = imin(HUD_H, r.y + r.h);
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++)
            if (hud_get(src, x, y)) hud_pixel(dst, x, y, true);
}

void sdk_draw_text_clipped(hud_fb_t *fb, const hud_font_t *f, int x, int y, const char *s, size_t n)
{
    char buf[SDK_TEXT_MAX * 4 + 1];
    if (n >= sizeof buf) n = sizeof buf - 1;
    memcpy(buf, s, n);
    buf[n] = 0;
    hud_text(fb, f, x, y, buf);
}

static void draw_scrollbar(hud_fb_t *s, rect_t c, int top, int visible, int n)
{
    int x = c.x + c.w - 2;
    for (int y = c.y; y < c.y + c.h; y += 2) hud_pixel(s, x + 1, y, true);
    int th = imax(3, c.h * visible / n);
    int ty = c.y + (c.h - th) * top / imax(1, n - visible);
    hud_fill(s, x, ty, 2, th, true);
}

static void draw_text(hud_fb_t *s, const sdk_el_t *e)
{
    rect_t c = content_box(e);
    if (c.w <= 0 || c.h <= 0) return;
    static text_layout_t L;   /* 큼(줄 배열) — UI 태스크 하나에서만 그림 */
    layout_text(e, &L);
    const char *t = e->text ? e->text : "";
    int pitch = font_pitch(L.f);
    int k = imin(L.visible, L.n - L.top);
    if (k <= 0) return;
    int height = (k - 1) * pitch + L.f->height;
    int y0 = c.y;
    if (L.n <= L.visible) {
        if (e->valign == SDK_VA_MIDDLE) y0 = c.y + sdk_fdiv(c.h - height, 2);
        else if (e->valign == SDK_VA_BOTTOM) y0 = c.y + c.h - height;
    }
    for (int i = 0; i < k; i++) {
        const hud_line_t *ln = &L.lines[L.top + i];
        int lw = hud_text_width_n(L.f, t + ln->off, ln->len);
        int x = c.x;
        if (e->align == SDK_AL_CENTER) x = c.x + imax(0, sdk_fdiv(L.tw - lw, 2));
        else if (e->align == SDK_AL_RIGHT) x = c.x + imax(0, L.tw - lw);
        sdk_draw_text_clipped(s, L.f, x, y0 + i * pitch, t + ln->off, ln->len);
    }
    if (L.bar) draw_scrollbar(s, c, L.top, L.visible, L.n);
}

/* 폭에 맞게 자르고 … 붙이기 → out */
static void ellipsize(const hud_font_t *f, const char *s, int width, char *out, size_t cap)
{
    if (hud_text_width(f, s) <= width) { snprintf(out, cap, "%s", s); return; }
    static const char ELL[] = "\xE2\x80\xA6";
    int ew = hud_text_width(f, ELL);
    const char *p = s, *last = s;
    int w = 0;
    while (*p) {
        const char *q = p;
        uint32_t cp = hud_utf8_next(&q);
        const hud_glyph_t *g = hud_glyph(f, cp);
        int a = g ? g->adv : f->height / 2;
        if (w + a + ew > width) break;
        w += a;
        p = q;
        last = p;
    }
    size_t n = (size_t)(last - s);
    if (n + sizeof ELL > cap) n = cap - sizeof ELL;
    memcpy(out, s, n);
    memcpy(out + n, ELL, sizeof ELL);
}

static void draw_list(hud_fb_t *s, const sdk_el_t *e)
{
    rect_t c = content_box(e);
    if (c.w <= 0 || c.h <= 0 || e->n_items == 0) return;
    int rows = list_rows(e), n = e->n_items;
    bool bar = n > rows && c.w > 6;
    int tw = c.w - (bar ? 3 : 0);
    char buf[SDK_ITEM_MAX * 4 + 4];
    for (int r = 0; r < rows && e->list_top + r < n; r++) {
        int idx = e->list_top + r;
        int y = c.y + r * SDK_LIST_PITCH;
        ellipsize(&font_ko12, e->items[idx], tw - 2, buf, sizeof buf);
        hud_text(s, &font_ko12, c.x + 1, y - 1, buf);
        if (idx == e->selected) hud_invert(s, c.x, y, tw, SDK_LIST_PITCH);
    }
    if (bar) draw_scrollbar(s, c, e->list_top, rows, n);
}

static void draw_image(hud_fb_t *s, const sdk_el_t *e)
{
    rect_t c = content_box(e);
    if (!e->img) return;
    int iw, ih;
    image_dims(e, &iw, &ih);
    int rb = (iw + 7) / 8;
    for (int y = 0; y < ih; y++)
        for (int x = 0; x < iw; x++)
            if (e->img[y * rb + x / 8] & (0x80 >> (x & 7))) hud_pixel(s, c.x + x, c.y + y, true);
}

static void draw_progress(hud_fb_t *s, const sdk_el_t *e)
{
    rect_t c = content_box(e);
    if (c.w < 5 || c.h < 5) return;
    hud_rect(s, c.x, c.y, c.w, c.h);
    int fw = (c.w - 4) * e->value / 100;
    if (fw > 0) hud_fill(s, c.x + 2, c.y + 2, fw, c.h - 4, true);
}

static void draw_icon(hud_fb_t *s, const sdk_el_t *e)
{
    rect_t c = content_box(e);
    const uint16_t *rows = sdk_icon_rows(e->icon);
    int ox = c.x + sdk_fdiv(c.w - SDK_ICON_SIZE, 2), oy = c.y + sdk_fdiv(c.h - SDK_ICON_SIZE, 2);
    for (int y = 0; y < SDK_ICON_SIZE; y++)
        for (int x = 0; x < SDK_ICON_SIZE; x++)
            if (rows[y] & (0x800 >> x)) hud_pixel(s, ox + x, oy + y, true);
}

static void draw_el(hud_fb_t *fb, const sdk_el_t *e)
{
    static hud_fb_t s;
    rect_t box = { e->x, e->y, e->w, e->h };
    if (e->opaque) {
        rect_t r = box;
        int x0 = imax(0, r.x), y0 = imax(0, r.y), x1 = imin(HUD_W, r.x + r.w), y1 = imin(HUD_H, r.y + r.h);
        if (x1 > x0 && y1 > y0) hud_fill(fb, x0, y0, x1 - x0, y1 - y0, false);
    }
    if (e->border) {
        hud_clear(&s);
        if (e->round) hud_round_rect(&s, e->x, e->y, e->w, e->h, imin(e->round, imin(e->w, e->h) / 2), false);
        else hud_rect(&s, e->x, e->y, e->w, e->h);
        blit_clip(fb, &s, box);
    }
    hud_clear(&s);
    switch (e->type) {
    case SDK_EL_TEXT: draw_text(&s, e); break;
    case SDK_EL_LIST: draw_list(&s, e); break;
    case SDK_EL_IMAGE: draw_image(&s, e); break;
    case SDK_EL_PROGRESS: draw_progress(&s, e); break;
    case SDK_EL_ICON: draw_icon(&s, e); break;
    }
    rect_t c = content_box(e);
    blit_clip(fb, &s, c);
    if (e->invert) {
        int x0 = imax(0, box.x), y0 = imax(0, box.y), x1 = imin(HUD_W, box.x + box.w), y1 = imin(HUD_H, box.y + box.h);
        if (x1 > x0 && y1 > y0) hud_invert(fb, x0, y0, x1 - x0, y1 - y0);
    }
}

void sdk_page_draw(const sdk_page_t *p, hud_fb_t *fb)
{
    hud_clear(fb);
    for (int i = 0; i < p->n; i++)
        if (!p->el[i].hidden) draw_el(fb, &p->el[i]);
}

/* ── 입력 ────────────────────────────────────────────────── */
static cJSON *ev_new(const char *t)
{
    cJSON *o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "t", t);
    return o;
}

static cJSON *ev_input(const char *g, int pad)
{
    cJSON *o = ev_new("input");
    cJSON_AddStringToObject(o, "g", g);
    if (pad >= 0) cJSON_AddNumberToObject(o, "pad", pad);
    return o;
}

cJSON *sdk_page_input(sdk_page_t *p, const char *g, int pad, bool *redraw)
{
    *redraw = false;
    bool fwd = strcmp(g, "swipe_fwd") == 0, back = strcmp(g, "swipe_back") == 0, tap = strcmp(g, "tap") == 0;
    if (fwd || back) pad = -1;
    if (!p->raw && p->focus >= 0 && p->focus < p->n) {
        sdk_el_t *e = &p->el[p->focus];
        if (e->type == SDK_EL_LIST && e->n_items > 0 && (fwd || back || tap)) {
            if (tap) {
                cJSON *o = ev_new("list.select");
                cJSON_AddStringToObject(o, "id", e->id);
                cJSON_AddNumberToObject(o, "index", e->selected);
                cJSON_AddStringToObject(o, "item", e->items[e->selected]);
                return o;
            }
            int ns = iclamp(e->selected + (fwd ? 1 : -1), 0, e->n_items - 1);
            if (ns == e->selected) return NULL;   /* 끝에서 멈춤 */
            e->selected = (int16_t)ns;
            list_fix(e);
            *redraw = true;
            cJSON *o = ev_new("list.move");
            cJSON_AddStringToObject(o, "id", e->id);
            cJSON_AddNumberToObject(o, "index", ns);
            return o;
        }
        if (e->type == SDK_EL_TEXT && (fwd || back)) {
            static text_layout_t L;
            layout_text(e, &L);
            if (L.n > L.visible) {
                int maxtop = L.n - L.visible, step = imax(1, L.visible - 1);
                int nt = iclamp(L.top + (fwd ? step : -step), 0, maxtop);
                if (nt != L.top) { e->scroll = (int16_t)nt; *redraw = true; }
                cJSON *o = ev_new("text.scroll");
                cJSON_AddStringToObject(o, "id", e->id);
                cJSON_AddNumberToObject(o, "top", nt);
                cJSON_AddNumberToObject(o, "lines", L.n);
                cJSON_AddNumberToObject(o, "visible", L.visible);
                if (nt == 0) cJSON_AddStringToObject(o, "edge", "top");
                else if (nt == maxtop) cJSON_AddStringToObject(o, "edge", "bottom");
                else cJSON_AddNullToObject(o, "edge");
                return o;
            }
        }
    }
    return ev_input(g, pad);
}

void sdk_page_text_info(const sdk_page_t *p, int i, int *lines, int *visible, int *top)
{
    static text_layout_t L;
    layout_text(&p->el[i], &L);
    *lines = L.n; *visible = L.visible; *top = L.top;
}

/* ── 아이콘 ──────────────────────────────────────────────── */
int sdk_icon_index(const char *name)
{
    for (int i = 0; i < SDK_ICON_COUNT; i++) if (strcmp(SDK_ICON_NAMES[i], name) == 0) return i;
    return SDK_ICON_DOT;
}

const uint16_t *sdk_icon_rows(int idx)
{
    if (idx < 0 || idx >= SDK_ICON_COUNT) idx = SDK_ICON_DOT;
    return SDK_ICON_BITS[idx];
}
