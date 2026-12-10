/* aiglass_sdk 프로토콜 코어 — sdk/PROTOCOL.md v1 구현. 동작 기준은 Python 참조 시뮬레이터
 * (sdk/python/aiglass/sim/server.py)와 같고, 화면은 sdk_page.c(시뮬레이터와 픽셀 동일). */
#include "sdk_core.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sdk_page.h"

#define HELLO_TIMEOUT_MS  5000
#define PIN_TTL_MS        60000
#define PIN_LOCK_MS       60000
#define PIN_MAX_TRIES     5
#define LAUNCH_WAIT_MS    500
#define DISPLAY_PER_SEC   20
#define NOTIFY_GAP_MS     5000
#define CAPTURE_GAP_MS    2000
#define CHUNK             8192

static const char *const PERM_NAMES[] = { "display", "input", "mic", "camera", "imu", "notify", "dashboard", "sound", "ai" };
#define N_PERMS 9
static const char *const PERM_KO[] = { "", "", "마이크", "카메라", "움직임", "알림", "위젯", "효과음", "AI" };

typedef struct {
    bool     used, authed;
    int      conn;
    int64_t  opened;
    char     app_id[65], name[64], ver[24];
    uint32_t perms, want;
    char     pin[7];
    int64_t  pin_expire;
    int      pin_tries;
    sdk_page_t page;
    bool     fg, awake_always;
    char     widget[96];
    int64_t  widget_t;
    int64_t  disp_t[DISPLAY_PER_SEC];
    int      disp_i;
    int64_t  last_notify, last_capture;
    bool     ai_busy, capture_busy;
} sess_t;

static const sdk_port_t *P;
static sess_t S[SDK_MAX_CONN];
static int     s_pending_fg = -1;       /* 화면을 원하는 세션 */
static int     s_launch_rid = -1;       /* 대기 중인 app.launch 요청 id */
static int64_t s_launch_deadline;
static int64_t s_lock_until;
static char    s_toast_title[72], s_toast_body[256];
static int64_t s_toast_until;
static bool    s_overlay_was;
static bool    s_appmenu;
static int     s_appmenu_sel;
static int     s_mic_owner = -1, s_imu_owner = -1;
static uint16_t s_stream_seq;
static uint16_t s_mic_stream;
static uint32_t s_mic_seq;
static bool    s_swallow_long_end;
static uint32_t s_tok_counter;

/* ── 도우미 ──────────────────────────────────────────── */
static sess_t *by_conn(int conn)
{
    for (int i = 0; i < SDK_MAX_CONN; i++) if (S[i].used && S[i].conn == conn) return &S[i];
    return NULL;
}
static int idx(const sess_t *s) { return (int)(s - S); }
static sess_t *fg_sess(void) { for (int i = 0; i < SDK_MAX_CONN; i++) if (S[i].used && S[i].fg) return &S[i]; return NULL; }
static sess_t *pairing_sess(void) { for (int i = 0; i < SDK_MAX_CONN; i++) if (S[i].used && !S[i].authed && S[i].pin[0]) return &S[i]; return NULL; }

static size_t u8len(const char *s) { size_t n = 0; for (; *s; s++) if (((unsigned char)*s & 0xC0) != 0x80) n++; return n; }

static void send_json(sess_t *s, cJSON *o)
{
    char *t = cJSON_PrintUnformatted(o);
    if (t) { P->send_text(s->conn, t); free(t); }
    cJSON_Delete(o);
}

static cJSON *msg(const char *t)
{
    cJSON *o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "t", t);
    return o;
}

static void send_ok(sess_t *s, int rid, cJSON *o /* NULL = 빈 결과 */)
{
    if (!o) o = cJSON_CreateObject();
    cJSON *r = msg("ok");
    if (rid >= 0) cJSON_AddNumberToObject(r, "id", rid);
    cJSON *c = o->child;
    while (c) { cJSON *n = c->next; cJSON_AddItemToObject(r, c->string, cJSON_DetachItemViaPointer(o, c)); c = n; }
    cJSON_Delete(o);
    send_json(s, r);
}

static void send_err(sess_t *s, int rid, const char *code, const char *m)
{
    cJSON *r = msg("err");
    if (rid >= 0) cJSON_AddNumberToObject(r, "id", rid);
    cJSON_AddStringToObject(r, "code", code);
    cJSON_AddStringToObject(r, "msg", m ? m : "");
    send_json(s, r);
}

static void evt(int e) { if (P->app_event) P->app_event(e); }
static void frame_ready(void) { evt(1); }

static bool overlay_active(void);
static void overlay_check(void)
{
    bool now = overlay_active();
    if (now != s_overlay_was) { s_overlay_was = now; evt(4); }
    else if (now) evt(4);    /* 내용이 바뀜 → 다시 그림 */
}

static void lifecycle(sess_t *s, bool fg, const char *reason)
{
    cJSON *o = msg("lifecycle");
    cJSON_AddStringToObject(o, "state", fg ? "foreground" : "background");
    cJSON_AddStringToObject(o, "reason", reason);
    send_json(s, o);
}

static void stop_devices(sess_t *s, const char *reason, bool notify)
{
    if (s_mic_owner == idx(s)) {
        P->mic_stop();
        s_mic_owner = -1;
        if (notify) { cJSON *o = msg("mic.stopped"); cJSON_AddStringToObject(o, "reason", reason); send_json(s, o); }
        overlay_check();
    }
    if (s_imu_owner == idx(s)) { P->imu_stop(); s_imu_owner = -1; }
}

static void go_background(sess_t *s, const char *reason, bool tell_sm)
{
    if (!s->fg) return;
    s->fg = false;
    s_appmenu = false;
    stop_devices(s, "background", true);
    lifecycle(s, false, reason);
    if (tell_sm) evt(2);   /* EXITED */
}

static void go_foreground(sess_t *s, const char *reason)
{
    sess_t *cur = fg_sess();
    if (cur == s) return;
    if (cur) go_background(cur, "replaced", false);
    s->fg = true;
    s_appmenu = false;
    s_swallow_long_end = false;
    lifecycle(s, true, reason);
    if (s_launch_rid >= 0 && s_pending_fg == idx(s)) {
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "state", "foreground");
        send_ok(s, s_launch_rid, o);
        s_launch_rid = -1;
    }
    s_pending_fg = -1;
    frame_ready();
}

/* ── 토큰 (NVS sdk.tok.N = "앱ID|권한hex|사용순번|해시32hex") ── */
static void tok_hash(const char *tok, char out[33])
{
    uint8_t h[32];
    P->sha256((const uint8_t *)tok, strlen(tok), h);
    for (int i = 0; i < 16; i++) sprintf(out + 2 * i, "%02x", h[i]);
}

typedef struct { char app[65]; uint32_t perms, used; char hash[33]; } tok_rec_t;

static bool tok_read(int slot, tok_rec_t *r)
{
    char buf[160];
    if (!P->tok_get(slot, buf, sizeof buf) || !buf[0]) return false;
    char *a = strtok(buf, "|"), *b = strtok(NULL, "|"), *c = strtok(NULL, "|"), *d = strtok(NULL, "|");
    if (!a || !b || !c || !d || strlen(a) > 64 || strlen(d) != 32) return false;
    strcpy(r->app, a);
    r->perms = (uint32_t)strtoul(b, NULL, 16);
    r->used = (uint32_t)strtoul(c, NULL, 10);
    strcpy(r->hash, d);
    return true;
}

static void tok_write(int slot, const tok_rec_t *r)
{
    char buf[160];
    snprintf(buf, sizeof buf, "%s|%x|%u|%s", r->app, (unsigned)r->perms, (unsigned)r->used, r->hash);
    P->tok_set(slot, buf);
}

static bool ct_eq(const char *a, const char *b)
{
    size_t n = strlen(a);
    if (n != strlen(b)) return false;
    unsigned d = 0;
    for (size_t i = 0; i < n; i++) d |= (unsigned char)(a[i] ^ b[i]);
    return d == 0;
}

static bool tok_check(const char *app, const char *tok, uint32_t *perms)
{
    if (!tok || !*tok) return false;
    char h[33];
    tok_hash(tok, h);
    for (int i = 0; i < SDK_TOKENS; i++) {
        tok_rec_t r;
        if (tok_read(i, &r) && strcmp(r.app, app) == 0 && ct_eq(r.hash, h)) {
            r.used = ++s_tok_counter;
            tok_write(i, &r);
            *perms = r.perms;
            return true;
        }
    }
    return false;
}

static void tok_issue(const char *app, uint32_t perms, char out[32])
{
    uint8_t rnd[16];
    P->random(rnd, sizeof rnd);
    static const char B64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
    int o = 0;
    for (int i = 0; i < 16; i += 3) {   /* base64url, 패딩 없음 → 22자 */
        uint32_t v = (uint32_t)rnd[i] << 16 | (i + 1 < 16 ? (uint32_t)rnd[i + 1] << 8 : 0) | (i + 2 < 16 ? rnd[i + 2] : 0);
        int nch = i + 2 < 16 ? 4 : (i + 1 < 16 ? 3 : 2);
        for (int k = 0; k < nch; k++) out[o++] = B64[(v >> (18 - 6 * k)) & 63];
    }
    out[o] = 0;
    tok_rec_t r = { 0 };
    snprintf(r.app, sizeof r.app, "%s", app);
    r.perms = perms;
    r.used = ++s_tok_counter;
    tok_hash(out, r.hash);
    int slot = -1, lru = -1;
    uint32_t lru_used = UINT32_MAX;
    for (int i = 0; i < SDK_TOKENS; i++) {
        tok_rec_t e;
        if (!tok_read(i, &e)) { if (slot < 0) slot = i; continue; }
        if (strcmp(e.app, app) == 0) { slot = i; break; }
        if (e.used < lru_used) { lru_used = e.used; lru = i; }
    }
    if (slot < 0) slot = lru < 0 ? 0 : lru;
    tok_write(slot, &r);
}

/* ── 인증 ────────────────────────────────────────────── */
static cJSON *perm_array(uint32_t bits)
{
    cJSON *a = cJSON_CreateArray();
    for (int i = 0; i < N_PERMS; i++) if (bits & (1u << i)) cJSON_AddItemToArray(a, cJSON_CreateString(PERM_NAMES[i]));
    return a;
}

static void send_welcome(sess_t *s, int rid, const char *token)
{
    s->authed = true;
    s->pin[0] = 0;
    cJSON *o = msg("welcome");
    if (rid >= 0) cJSON_AddNumberToObject(o, "id", rid);
    cJSON_AddNumberToObject(o, "proto", SDK_PROTO);
    if (token) cJSON_AddStringToObject(o, "token", token);
    cJSON_AddItemToObject(o, "granted", perm_array(s->perms));
    cJSON *d = cJSON_AddObjectToObject(o, "device");
    cJSON_AddStringToObject(d, "model", P->model);
    cJSON_AddStringToObject(d, "fw", P->fw);
    cJSON_AddStringToObject(d, "name", P->name);
    cJSON *disp = cJSON_AddObjectToObject(d, "display");
    cJSON_AddNumberToObject(disp, "w", HUD_W);
    cJSON_AddNumberToObject(disp, "h", HUD_H);
    cJSON_AddNumberToObject(disp, "eyes", 2);
    cJSON *caps = cJSON_AddArrayToObject(d, "caps");
    if (P->caps & SDK_P_MIC) cJSON_AddItemToArray(caps, cJSON_CreateString("mic"));
    if (P->caps & SDK_P_CAMERA) cJSON_AddItemToArray(caps, cJSON_CreateString("camera"));
    if (P->caps & SDK_P_IMU) cJSON_AddItemToArray(caps, cJSON_CreateString("imu"));
    if (P->caps & SDK_P_SOUND) cJSON_AddItemToArray(caps, cJSON_CreateString("speaker"));
    if (P->caps & SDK_P_AI) cJSON_AddItemToArray(caps, cJSON_CreateString("ai"));
    cJSON *info = cJSON_CreateObject();
    P->device_info(info);
    cJSON *lang = cJSON_GetObjectItem(info, "lang"), *tz = cJSON_GetObjectItem(info, "tz");
    cJSON_AddStringToObject(d, "lang", cJSON_IsString(lang) ? lang->valuestring : "ko");
    cJSON_AddStringToObject(d, "tz", cJSON_IsString(tz) ? tz->valuestring : "KST-9");
    cJSON_Delete(info);
    cJSON_AddStringToObject(o, "state", s->fg ? "foreground" : "background");
    send_json(s, o);
    overlay_check();
}

static bool valid_app_id(const char *s)
{
    size_t n = strlen(s);
    if (n < 3 || n > 64) return false;
    bool dot = false, seg_start = true;
    for (size_t i = 0; i < n; i++) {
        char c = s[i];
        bool alnum = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
        if (c == '.') { if (seg_start) return false; dot = true; seg_start = true; continue; }
        if (!alnum && !(dot && (c == '_' || c == '-'))) return false;
        seg_start = false;
    }
    return dot && !seg_start;
}

static void m_hello(sess_t *s, int rid, const cJSON *m)
{
    if (s->authed) { send_err(s, rid, "bad_request", "already authenticated"); return; }
    const cJSON *app = cJSON_GetObjectItem(m, "app");
    const cJSON *id = cJSON_GetObjectItem(app, "id"), *name = cJSON_GetObjectItem(app, "name"), *ver = cJSON_GetObjectItem(app, "ver");
    if (!cJSON_IsString(id) || !valid_app_id(id->valuestring)) { send_err(s, rid, "bad_request", "app.id must be lowercase reverse-DNS"); P->close(s->conn); return; }
    if (!cJSON_IsString(name) || !name->valuestring[0] || u8len(name->valuestring) > 12 || strlen(name->valuestring) >= sizeof s->name) {
        send_err(s, rid, "bad_request", "app.name must be 1..12 chars"); P->close(s->conn); return;
    }
    uint32_t want = SDK_P_DISPLAY | SDK_P_INPUT;
    const cJSON *perms = cJSON_GetObjectItem(m, "perms"), *p;
    if (perms && !cJSON_IsArray(perms)) { send_err(s, rid, "bad_request", "perms must be an array"); return; }
    cJSON_ArrayForEach(p, perms) {
        int k = -1;
        for (int i = 0; i < N_PERMS; i++) if (cJSON_IsString(p) && strcmp(p->valuestring, PERM_NAMES[i]) == 0) k = i;
        if (k < 0) { send_err(s, rid, "bad_request", "unknown permission"); return; }
        uint32_t bit = 1u << k;
        if (bit & (SDK_P_MIC | SDK_P_CAMERA | SDK_P_IMU | SDK_P_SOUND | SDK_P_AI)) { if (P->caps & bit) want |= bit; }
        else want |= bit;
    }
    for (int i = 0; i < SDK_MAX_CONN; i++)   /* 같은 앱 ID 이전 연결 닫기 */
        if (&S[i] != s && S[i].used && strcmp(S[i].app_id, id->valuestring) == 0) P->close(S[i].conn);
    strcpy(s->app_id, id->valuestring);
    strcpy(s->name, name->valuestring);
    snprintf(s->ver, sizeof s->ver, "%s", cJSON_IsString(ver) ? ver->valuestring : "");
    s->want = want;
    const cJSON *tok = cJSON_GetObjectItem(m, "token");
    uint32_t have;
    if (cJSON_IsString(tok) && tok_check(s->app_id, tok->valuestring, &have) && (want & ~have) == 0) {
        s->perms = want;
        send_welcome(s, rid, NULL);
        return;
    }
    int64_t now = P->now_ms();
    if (now < s_lock_until) {
        cJSON *r = msg("err");
        cJSON_AddNumberToObject(r, "id", rid);
        cJSON_AddStringToObject(r, "code", "locked");
        cJSON_AddNumberToObject(r, "retry_s", (double)((s_lock_until - now) / 1000 + 1));
        send_json(s, r);
        return;
    }
    sess_t *other = pairing_sess();
    if (other && other != s) { send_err(s, rid, "busy", "another app is pairing"); return; }
    uint8_t r[4];
    P->random(r, 4);
    snprintf(s->pin, sizeof s->pin, "%06u", (unsigned)(((uint32_t)r[0] << 24 | r[1] << 16 | r[2] << 8 | r[3]) % 1000000u));
    s->pin_expire = now + PIN_TTL_MS;
    s->pin_tries = 0;
    cJSON *o = msg("pair.pin");
    cJSON_AddNumberToObject(o, "digits", 6);
    cJSON_AddNumberToObject(o, "ttl_s", PIN_TTL_MS / 1000);
    send_json(s, o);
    overlay_check();
}

static void reject_pairing(sess_t *s, const char *why)
{
    s->pin[0] = 0;
    send_err(s, -1, "unauthorized", why);
    P->close(s->conn);
    overlay_check();
}

static void m_pair(sess_t *s, int rid, const cJSON *m)
{
    if (s->authed || !s->pin[0]) { send_err(s, rid, "bad_request", "no pairing in progress"); return; }
    int64_t now = P->now_ms();
    const cJSON *pin = cJSON_GetObjectItem(m, "pin");
    if (!cJSON_IsString(pin) || !ct_eq(pin->valuestring, s->pin)) {
        int left = PIN_MAX_TRIES - ++s->pin_tries;
        cJSON *r = msg("err");
        cJSON_AddNumberToObject(r, "id", rid);
        if (left <= 0) {
            s_lock_until = now + PIN_LOCK_MS;
            s->pin[0] = 0;
            cJSON_AddStringToObject(r, "code", "locked");
            cJSON_AddNumberToObject(r, "retry_s", PIN_LOCK_MS / 1000);
            send_json(s, r);
            overlay_check();
            return;
        }
        cJSON_AddStringToObject(r, "code", "bad_pin");
        cJSON_AddStringToObject(r, "msg", "wrong PIN");
        cJSON_AddNumberToObject(r, "attempts_left", left);
        send_json(s, r);
        return;
    }
    s->perms = s->want;
    char tok[32];
    tok_issue(s->app_id, s->perms, tok);
    send_welcome(s, rid, tok);
}

/* ── 화면 ────────────────────────────────────────────── */
static bool display_rate(sess_t *s)
{
    int64_t now = P->now_ms();
    int64_t oldest = s->disp_t[s->disp_i];
    if (oldest && now - oldest < 1000) return false;
    s->disp_t[s->disp_i] = now ? now : 1;
    s->disp_i = (s->disp_i + 1) % DISPLAY_PER_SEC;
    return true;
}

static void add_layout(cJSON *o, const sdk_page_t *pg, const cJSON *set /* NULL = 전부 */)
{
    cJSON *lay = NULL;
    for (int i = 0; i < pg->n; i++) {
        const sdk_el_t *e = &pg->el[i];
        if (e->type != SDK_EL_TEXT) continue;
        if (set) {
            bool hit = false;
            const cJSON *c;
            cJSON_ArrayForEach(c, set) { const cJSON *id = cJSON_GetObjectItem(c, "id"); if (cJSON_IsString(id) && !strcmp(id->valuestring, e->id)) hit = true; }
            if (!hit) continue;
        }
        int lines, visible, top;
        sdk_page_text_info(pg, i, &lines, &visible, &top);
        if (!lay) lay = cJSON_AddObjectToObject(o, "layout");
        cJSON *li = cJSON_AddObjectToObject(lay, e->id);
        cJSON_AddNumberToObject(li, "lines", lines);
        cJSON_AddNumberToObject(li, "visible", visible);
        cJSON_AddNumberToObject(li, "top", top);
    }
}

static void m_display(sess_t *s, int rid, const cJSON *m, const char *t)
{
    if (!display_rate(s)) {
        cJSON *r = msg("err");
        cJSON_AddNumberToObject(r, "id", rid);
        cJSON_AddStringToObject(r, "code", "rate_limited");
        cJSON_AddNumberToObject(r, "retry_ms", 50);
        send_json(s, r);
        return;
    }
    sdk_err_t err = { 0 };
    bool ok = true;
    const cJSON *set = NULL;
    if (!strcmp(t, "display.render")) ok = sdk_page_render_msg(&s->page, m, &err);
    else if (!strcmp(t, "display.update")) { ok = sdk_page_update_msg(&s->page, m, &err); set = cJSON_GetObjectItem(m, "set"); }
    else sdk_page_clear(&s->page);
    if (!ok) { send_err(s, rid, err.code, err.msg); return; }
    cJSON *o = cJSON_CreateObject();
    cJSON_AddBoolToObject(o, "shown", s->fg);
    if (strcmp(t, "display.clear") != 0) {
        if (!strcmp(t, "display.render")) add_layout(o, &s->page, NULL);
        else if (set) add_layout(o, &s->page, set);
    }
    send_ok(s, rid, o);
    if (s->fg) frame_ready();
}

/* ── 메시지 분배 ─────────────────────────────────────── */
static bool need(sess_t *s, int rid, uint32_t perm, bool fg)
{
    if (!(s->perms & perm)) {
        int k = 0;
        while (k < N_PERMS && !(perm & (1u << k))) k++;
        cJSON *r = msg("err");
        cJSON_AddNumberToObject(r, "id", rid);
        cJSON_AddStringToObject(r, "code", "not_permitted");
        cJSON_AddStringToObject(r, "perm", k < N_PERMS ? PERM_NAMES[k] : "?");
        send_json(s, r);
        return false;
    }
    if (fg && !s->fg) { send_err(s, rid, "not_foreground", "app is not in the foreground"); return false; }
    return true;
}

static bool get_int(const cJSON *m, const char *k, int def, int lo, int hi, int *out)
{
    const cJSON *j = cJSON_GetObjectItem(m, k);
    if (!j) { *out = def; return true; }
    if (!cJSON_IsNumber(j) || j->valuedouble != (double)(int)j->valuedouble) return false;
    *out = (int)j->valuedouble;
    return *out >= lo && *out <= hi;
}

static void dispatch(sess_t *s, int rid, const char *t, const cJSON *m)
{
    int64_t now = P->now_ms();
    if (!strcmp(t, "hello")) { m_hello(s, rid, m); return; }
    if (!strcmp(t, "pair")) { m_pair(s, rid, m); return; }
    if (!s->authed) { send_err(s, rid, "unauthorized", "send hello first"); return; }

    if (!strncmp(t, "display.", 8) && (!strcmp(t, "display.render") || !strcmp(t, "display.update") || !strcmp(t, "display.clear"))) {
        m_display(s, rid, m, t);
    } else if (!strcmp(t, "app.launch")) {
        const cJSON *aw = cJSON_GetObjectItem(m, "awake");
        if (aw && (!cJSON_IsString(aw) || (strcmp(aw->valuestring, "auto") && strcmp(aw->valuestring, "always")))) {
            send_err(s, rid, "bad_request", "awake must be 'auto' or 'always'"); return;
        }
        s->awake_always = aw && !strcmp(aw->valuestring, "always");
        if (s->fg) { cJSON *o = cJSON_CreateObject(); cJSON_AddStringToObject(o, "state", "foreground"); send_ok(s, rid, o); return; }
        if (s_launch_rid >= 0 || pairing_sess()) { send_err(s, rid, "busy", "system is busy"); return; }
        s_pending_fg = idx(s);
        s_launch_rid = rid;
        s_launch_deadline = now + LAUNCH_WAIT_MS;
        evt(0);   /* WANTS_FOREGROUND — 상태머신이 받아들이면 sdk_foreground(true) */
    } else if (!strcmp(t, "app.exit")) {
        if (s->fg) go_background(s, "app", true);
        cJSON *o = cJSON_CreateObject(); cJSON_AddStringToObject(o, "state", "background"); send_ok(s, rid, o);
    } else if (!strcmp(t, "device.info")) {
        cJSON *o = cJSON_CreateObject();
        P->device_info(o);
        send_ok(s, rid, o);
    } else if (!strcmp(t, "ping")) {
        cJSON *o = cJSON_CreateObject();
        cJSON *info = cJSON_CreateObject();
        P->device_info(info);
        cJSON *tm = cJSON_GetObjectItem(info, "time");
        cJSON_AddNumberToObject(o, "time", cJSON_IsNumber(tm) ? tm->valuedouble : 0);
        cJSON_Delete(info);
        send_ok(s, rid, o);
    } else if (!strcmp(t, "notify")) {
        if (!need(s, rid, SDK_P_NOTIFY, false)) return;
        const cJSON *ti = cJSON_GetObjectItem(m, "title"), *bo = cJSON_GetObjectItem(m, "body");
        int ms;
        if (!cJSON_IsString(ti) || !ti->valuestring[0] || u8len(ti->valuestring) > 16 || (bo && (!cJSON_IsString(bo) || u8len(bo->valuestring) > 80))
            || !get_int(m, "ms", 4000, 1000, 8000, &ms)) { send_err(s, rid, "bad_request", "title 1..16, body <= 80, ms 1000..8000"); return; }
        if (s->last_notify && now - s->last_notify < NOTIFY_GAP_MS) {
            cJSON *r = msg("err"); cJSON_AddNumberToObject(r, "id", rid); cJSON_AddStringToObject(r, "code", "rate_limited");
            cJSON_AddNumberToObject(r, "retry_ms", (double)(NOTIFY_GAP_MS - (now - s->last_notify) + 1)); send_json(s, r); return;
        }
        s->last_notify = now;
        snprintf(s_toast_title, sizeof s_toast_title, "%s", ti->valuestring);
        snprintf(s_toast_body, sizeof s_toast_body, "%s", bo ? bo->valuestring : "");
        s_toast_until = now + ms;
        send_ok(s, rid, NULL);
        overlay_check();
    } else if (!strcmp(t, "dashboard.widget")) {
        if (!need(s, rid, SDK_P_DASHBOARD, false)) return;
        const cJSON *tx = cJSON_GetObjectItem(m, "text");
        if (!cJSON_IsString(tx) || u8len(tx->valuestring) > 20) { send_err(s, rid, "bad_request", "text <= 20 chars"); return; }
        snprintf(s->widget, sizeof s->widget, "%s", tx->valuestring);
        s->widget_t = now;
        send_ok(s, rid, NULL);
    } else if (!strcmp(t, "sound.play")) {
        if (!need(s, rid, SDK_P_SOUND, true)) return;
        const cJSON *n = cJSON_GetObjectItem(m, "name");
        if (!cJSON_IsString(n) || (strcmp(n->valuestring, "start") && strcmp(n->valuestring, "ok") && strcmp(n->valuestring, "error") && strcmp(n->valuestring, "tick"))) {
            send_err(s, rid, "bad_request", "name must be start|ok|error|tick"); return;
        }
        P->sound(n->valuestring);
        send_ok(s, rid, NULL);
    } else if (!strcmp(t, "mic.start")) {
        if (!need(s, rid, SDK_P_MIC, true)) return;
        int fm;
        if (!get_int(m, "frame_ms", 40, 20, 100, &fm) || (fm != 20 && fm != 40 && fm != 100)) { send_err(s, rid, "bad_request", "frame_ms must be 20, 40 or 100"); return; }
        if (s_mic_owner >= 0) { send_err(s, rid, "busy", "mic in use"); return; }
        s_mic_stream = ++s_stream_seq;
        s_mic_seq = 0;
        s_mic_owner = idx(s);
        cJSON *o = cJSON_CreateObject();
        cJSON_AddNumberToObject(o, "stream", s_mic_stream);
        cJSON_AddNumberToObject(o, "rate", 16000);
        send_ok(s, rid, o);
        if (!P->mic_start(fm)) { s_mic_owner = -1; cJSON *x = msg("mic.stopped"); cJSON_AddStringToObject(x, "reason", "error"); send_json(s, x); }
        overlay_check();
    } else if (!strcmp(t, "mic.stop")) {
        if (s_mic_owner == idx(s)) { P->mic_stop(); s_mic_owner = -1; overlay_check(); }
        send_ok(s, rid, NULL);
    } else if (!strcmp(t, "camera.capture")) {
        if (!need(s, rid, SDK_P_CAMERA, true)) return;
        int ms, q;
        if (!get_int(m, "max_side", 1024, 320, 1600, &ms) || !get_int(m, "quality", 12, 5, 40, &q)) { send_err(s, rid, "bad_request", "max_side 320..1600, quality 5..40"); return; }
        if (s->capture_busy) { send_err(s, rid, "busy", "capture in progress"); return; }
        if (s->last_capture && now - s->last_capture < CAPTURE_GAP_MS) {
            cJSON *r = msg("err"); cJSON_AddNumberToObject(r, "id", rid); cJSON_AddStringToObject(r, "code", "rate_limited");
            cJSON_AddNumberToObject(r, "retry_ms", (double)(CAPTURE_GAP_MS - (now - s->last_capture) + 1)); send_json(s, r); return;
        }
        s->last_capture = now;
        s->capture_busy = true;
        if (!P->camera_capture(s->conn, rid, ms, q)) { s->capture_busy = false; send_err(s, rid, "busy", "camera unavailable"); }
    } else if (!strcmp(t, "imu.start")) {
        if (!need(s, rid, SDK_P_IMU, true)) return;
        int hz;
        if (!get_int(m, "hz", 10, 1, 25, &hz)) { send_err(s, rid, "bad_request", "hz must be 1..25"); return; }
        if (s_imu_owner >= 0 && s_imu_owner != idx(s)) { send_err(s, rid, "busy", "imu in use"); return; }
        if (!P->imu_start(hz)) { send_err(s, rid, "unsupported", "no IMU on this board"); return; }
        s_imu_owner = idx(s);
        send_ok(s, rid, NULL);
    } else if (!strcmp(t, "imu.stop")) {
        if (s_imu_owner == idx(s)) { P->imu_stop(); s_imu_owner = -1; }
        send_ok(s, rid, NULL);
    } else if (!strcmp(t, "ai.ask")) {
        if (!need(s, rid, SDK_P_AI, false)) return;
        const cJSON *q = cJSON_GetObjectItem(m, "q"), *ph = cJSON_GetObjectItem(m, "photo");
        if (!cJSON_IsString(q) || !q->valuestring[0] || u8len(q->valuestring) > 500 || (ph && !cJSON_IsBool(ph))) { send_err(s, rid, "bad_request", "q must be 1..500 chars"); return; }
        if (s->ai_busy) { send_err(s, rid, "busy", "one ai.ask at a time"); return; }
        s->ai_busy = true;
        if (!P->ai_ask(s->conn, rid, q->valuestring, cJSON_IsTrue(ph))) { s->ai_busy = false; send_err(s, rid, "busy", "ai unavailable"); }
    } else {
        send_err(s, rid, "unknown_type", t);
    }
}

void sdk_core_text(int conn, const char *json, size_t len)
{
    sess_t *s = by_conn(conn);
    if (!s) return;
    cJSON *m = cJSON_ParseWithLength(json, len);
    if (!cJSON_IsObject(m)) { send_err(s, -1, "bad_request", "not a JSON object"); cJSON_Delete(m); return; }
    const cJSON *jid = cJSON_GetObjectItem(m, "id"), *jt = cJSON_GetObjectItem(m, "t"), *jv = cJSON_GetObjectItem(m, "v");
    int rid = cJSON_IsNumber(jid) ? (int)jid->valuedouble : -1;
    if (jv && (!cJSON_IsNumber(jv) || jv->valueint != SDK_PROTO)) {
        cJSON *r = msg("err");
        if (rid >= 0) cJSON_AddNumberToObject(r, "id", rid);
        cJSON_AddStringToObject(r, "code", "version");
        cJSON *sup = cJSON_AddArrayToObject(r, "supported");
        cJSON_AddItemToArray(sup, cJSON_CreateNumber(SDK_PROTO));
        send_json(s, r);
    } else if (!cJSON_IsString(jt)) {
        send_err(s, rid, "bad_request", "missing 't'");
    } else {
        if (!s->authed && !s->app_id[0] && strcmp(jt->valuestring, "hello") != 0) {
            send_err(s, rid, "unauthorized", "send hello first");
            P->close(conn);
        } else {
            dispatch(s, rid, jt->valuestring, m);
        }
    }
    cJSON_Delete(m);
}

/* ── 연결 수명 ───────────────────────────────────────── */
void sdk_core_init(const sdk_port_t *port)
{
    P = port;
    memset(S, 0, sizeof S);
    for (int i = 0; i < SDK_MAX_CONN; i++) sdk_page_init(&S[i].page);
    s_pending_fg = s_launch_rid = s_mic_owner = s_imu_owner = -1;
    s_toast_until = s_lock_until = 0;
    s_overlay_was = s_appmenu = false;
    s_tok_counter = 0;
    for (int i = 0; i < SDK_TOKENS; i++) {   /* LRU 순번 이어가기 */
        tok_rec_t r;
        if (tok_read(i, &r) && r.used > s_tok_counter) s_tok_counter = r.used;
    }
}

void sdk_core_deinit(void)
{
    for (int i = 0; i < SDK_MAX_CONN; i++) sdk_page_free(&S[i].page);
}

bool sdk_core_open(int conn)
{
    for (int i = 0; i < SDK_MAX_CONN; i++) {
        if (!S[i].used) {
            sdk_page_free(&S[i].page);
            memset(&S[i], 0, sizeof S[i]);
            sdk_page_init(&S[i].page);
            S[i].used = true;
            S[i].conn = conn;
            S[i].opened = P->now_ms();
            return true;
        }
    }
    return false;
}

void sdk_core_closed(int conn)
{
    sess_t *s = by_conn(conn);
    if (!s) return;
    bool was_fg = s->fg, was_pairing = s->pin[0] && !s->authed;
    stop_devices(s, "closed", false);
    if (s_pending_fg == idx(s)) { s_pending_fg = -1; s_launch_rid = -1; }
    sdk_page_free(&s->page);
    memset(s, 0, sizeof *s);
    sdk_page_init(&s->page);
    if (was_fg) { s_appmenu = false; evt(3); }   /* DISCONNECTED */
    if (was_pairing) overlay_check();
}

void sdk_core_tick(void)
{
    int64_t now = P->now_ms();
    for (int i = 0; i < SDK_MAX_CONN; i++) {
        sess_t *s = &S[i];
        if (!s->used) continue;
        if (!s->app_id[0] && now - s->opened > HELLO_TIMEOUT_MS) P->close(s->conn);
        if (s->pin[0] && !s->authed && now > s->pin_expire) reject_pairing(s, "PIN expired");
    }
    if (s_launch_rid >= 0 && now > s_launch_deadline) {
        sess_t *s = s_pending_fg >= 0 ? &S[s_pending_fg] : NULL;
        if (s && s->used) send_err(s, s_launch_rid, "busy", "system is busy");
        s_launch_rid = -1;
        s_pending_fg = -1;
    }
    if (s_toast_until && now >= s_toast_until) { s_toast_until = 0; overlay_check(); }
}

/* ── 상태머신 쪽 ─────────────────────────────────────── */
void sdk_core_foreground(bool fg)
{
    if (fg) {
        sess_t *s = s_pending_fg >= 0 && S[s_pending_fg].used && S[s_pending_fg].authed ? &S[s_pending_fg] : NULL;
        if (s) go_foreground(s, "launch");
    } else {
        sess_t *cur = fg_sess();
        if (cur) go_background(cur, "home", false);
    }
}

void sdk_core_system_takeover(void)
{
    sess_t *cur = fg_sess();
    if (cur) go_background(cur, "system", false);
}

static int appmenu_count(const sess_t *s) { return s->page.n_menu + 2; }
static const char *appmenu_label(const sess_t *s, int i)
{
    if (i < s->page.n_menu) return s->page.menu[i].label;
    return i == s->page.n_menu ? "홈" : "앱 종료";
}

bool sdk_core_input(const char *g, int pad)
{
    sess_t *ps = pairing_sess();
    if (ps) {
        if (!strcmp(g, "double")) { reject_pairing(ps, "rejected by user"); return true; }
        return false;
    }
    sess_t *s = fg_sess();
    if (!s) return false;
    if (!strcmp(g, "head_up") || !strcmp(g, "head_down")) {
        if (s->perms & SDK_P_INPUT) { cJSON *o = msg("head"); cJSON_AddStringToObject(o, "state", g + 5); send_json(s, o); }
        return true;
    }
    bool fwd = !strcmp(g, "swipe_fwd"), back = !strcmp(g, "swipe_back");
    if (s_appmenu) {
        int n = appmenu_count(s);
        if (fwd || back) { s_appmenu_sel += fwd ? 1 : -1; if (s_appmenu_sel < 0) s_appmenu_sel = 0; if (s_appmenu_sel >= n) s_appmenu_sel = n - 1; frame_ready(); }
        else if (!strcmp(g, "tap")) {
            s_appmenu = false;
            if (s_appmenu_sel < s->page.n_menu) {
                cJSON *o = msg("menu.select");
                cJSON_AddStringToObject(o, "id", s->page.menu[s_appmenu_sel].id);
                send_json(s, o);
                frame_ready();
            } else {
                go_background(s, s_appmenu_sel == s->page.n_menu ? "home" : "exit", true);
            }
        } else if (!strcmp(g, "double")) { s_appmenu = false; frame_ready(); }
        return true;
    }
    if (pad == 2 && !strcmp(g, "double")) { s_appmenu = true; s_appmenu_sel = 0; frame_ready(); return true; }
    if (pad == 2 && !strcmp(g, "long_start")) { s_swallow_long_end = true; go_background(s, "home", true); return true; }
    if (pad == 2 && !strcmp(g, "long_end") && s_swallow_long_end) { s_swallow_long_end = false; return true; }
    bool redraw = false;
    cJSON *ev = sdk_page_input(&s->page, g, pad, &redraw);
    if (redraw) frame_ready();
    if (ev && (s->perms & SDK_P_INPUT)) send_json(s, ev);
    else cJSON_Delete(ev);
    return true;
}

static void draw_appmenu(hud_fb_t *fb, const sess_t *s)
{
    /* 시뮬레이터 server.py _draw_appmenu 와 같은 모양: 둥근 상자 + list 요소 */
    int x = 8, y = 2, w = HUD_W - 16, h = HUD_H - 4;
    hud_fill(fb, x, y, w, h, false);
    hud_round_rect(fb, x, y, w, h, 3, false);
    sdk_page_t pg;
    sdk_page_init(&pg);
    cJSON *m = cJSON_CreateObject(), *els = cJSON_AddArrayToObject(m, "elements"), *el = cJSON_CreateObject();
    cJSON_AddStringToObject(el, "id", "l");
    cJSON_AddStringToObject(el, "type", "list");
    cJSON_AddNumberToObject(el, "x", x + 2); cJSON_AddNumberToObject(el, "y", y + 2);
    cJSON_AddNumberToObject(el, "w", w - 4); cJSON_AddNumberToObject(el, "h", h - 4);
    cJSON *items = cJSON_AddArrayToObject(el, "items");
    for (int i = 0; i < appmenu_count(s); i++) cJSON_AddItemToArray(items, cJSON_CreateString(appmenu_label(s, i)));
    cJSON_AddNumberToObject(el, "selected", s_appmenu_sel);
    cJSON_AddItemToArray(els, el);
    sdk_err_t err;
    if (sdk_page_render_msg(&pg, m, &err)) {
        hud_fb_t tmp;
        sdk_page_draw(&pg, &tmp);
        for (int yy = y + 2; yy < y + h - 2; yy++)
            for (int xx = x + 2; xx < x + w - 2; xx++) if (hud_get(&tmp, xx, yy)) hud_pixel(fb, xx, yy, true);
    }
    sdk_page_free(&pg);
    cJSON_Delete(m);
}

void sdk_core_render(hud_fb_t *fb)
{
    sess_t *s = fg_sess();
    if (!s) { hud_clear(fb); return; }
    sdk_page_draw(&s->page, fb);
    if (s_appmenu) draw_appmenu(fb, s);
}

static bool overlay_active(void)
{
    return pairing_sess() || s_toast_until || s_mic_owner >= 0;
}

static void ellipsize_into(char *out, size_t cap, const char *s, int width)
{
    /* sdk_page.c 의 ellipsize 와 같은 규칙(간단판) */
    if (hud_text_width(&font_ko12, s) <= width) { snprintf(out, cap, "%s", s); return; }
    int ew = hud_text_width(&font_ko12, "\xE2\x80\xA6"), w = 0;
    const char *p = s, *last = s;
    while (*p) {
        const char *q = p;
        uint32_t cp = hud_utf8_next(&q);
        const hud_glyph_t *g = hud_glyph(&font_ko12, cp);
        int a = g ? g->adv : font_ko12.height / 2;
        if (w + a + ew > width) break;
        w += a; p = q; last = p;
    }
    size_t n = (size_t)(last - s);
    if (n + 4 > cap) n = cap - 4;
    memcpy(out, s, n);
    memcpy(out + n, "\xE2\x80\xA6", 4);
}

bool sdk_core_overlay(hud_fb_t *fb)
{
    bool drew = false;
    sess_t *fg = fg_sess();
    if (s_mic_owner >= 0 && fg && S[s_mic_owner].fg) {   /* 앱 화면 오른쪽 위 마이크 표시 */
        hud_fill(fb, HUD_W - 13, 0, 13, 13, false);
        const uint16_t *rows = sdk_icon_rows(sdk_icon_index("mic"));
        for (int y = 0; y < 12; y++) for (int x = 0; x < 12; x++) if (rows[y] & (0x800 >> x)) hud_pixel(fb, HUD_W - 12 + x, y, true);
        drew = true;
    }
    if (s_toast_until) {   /* 아래쪽 토스트 */
        char buf[300];
        int y = s_toast_body[0] ? 33 : 45;
        hud_fill(fb, 0, y - 1, HUD_W, HUD_H - y + 1, false);
        hud_round_rect(fb, 0, y, HUD_W, HUD_H - y, 3, false);
        const uint16_t *rows = sdk_icon_rows(sdk_icon_index("bell"));
        for (int yy = 0; yy < 12; yy++) for (int x = 0; x < 12; x++) if (rows[yy] & (0x800 >> x)) hud_pixel(fb, 3 + x, y + 3 + yy, true);
        ellipsize_into(buf, sizeof buf, s_toast_title, HUD_W - 20);
        hud_text(fb, &font_ko12, 17, y + 2, buf);
        if (s_toast_body[0]) { ellipsize_into(buf, sizeof buf, s_toast_body, HUD_W - 8); hud_text(fb, &font_ko12, 4, y + 15, buf); }
        drew = true;
    }
    sess_t *ps = pairing_sess();
    if (ps) {   /* 페어링 PIN 전체 화면 */
        char buf[160], line[200];
        hud_clear(fb);
        snprintf(line, sizeof line, "'%s' 연결", ps->name);
        ellipsize_into(buf, sizeof buf, line, HUD_W);
        hud_text(fb, &font_ko12, 0, 0, buf);
        hud_text(fb, &font_num30, (HUD_W - hud_text_width(&font_num30, ps->pin)) / 2, 11, ps->pin);
        line[0] = 0;
        for (int i = 2; i < N_PERMS; i++) if (ps->want & (1u << i)) { strcat(line, line[0] ? "," : "권한 "); strcat(line, PERM_KO[i]); }
        ellipsize_into(buf, sizeof buf, line[0] ? line : "두 번 탭 = 거절", HUD_W);
        hud_text(fb, &font_ko12, 0, 51, buf);
        drew = true;
    }
    return drew;
}

bool sdk_core_keep_awake(void) { sess_t *s = fg_sess(); return s && s->awake_always; }

static sess_t *nth_app(int i)
{
    for (int k = 0; k < SDK_MAX_CONN; k++) if (S[k].used && S[k].authed && i-- == 0) return &S[k];
    return NULL;
}
int sdk_core_app_count(void) { int n = 0; for (int k = 0; k < SDK_MAX_CONN; k++) n += S[k].used && S[k].authed; return n; }
const char *sdk_core_app_name(int i) { sess_t *s = nth_app(i); return s ? s->name : ""; }
void sdk_core_launch(int i)
{
    sess_t *s = nth_app(i);
    if (!s) return;
    s_pending_fg = idx(s);
    evt(0);
}

const char *sdk_core_widget_text(int slot)
{
    const sess_t *a = NULL, *b = NULL;
    for (int k = 0; k < SDK_MAX_CONN; k++) {
        const sess_t *s = &S[k];
        if (!s->used || !s->authed || !s->widget[0]) continue;
        if (!a || s->widget_t > a->widget_t) { b = a; a = s; }
        else if (!b || s->widget_t > b->widget_t) b = s;
    }
    const sess_t *r = slot == 0 ? a : slot == 1 ? b : NULL;
    return r ? r->widget : NULL;
}

/* ── 장치 결과 ───────────────────────────────────────── */
void sdk_core_audio(const int16_t *pcm, size_t samples)
{
    if (s_mic_owner < 0) return;
    sess_t *s = &S[s_mic_owner];
    size_t n = 8 + samples * 2;
    uint8_t *b = malloc(n);
    if (!b) return;
    b[0] = 0x01;
    b[1] = s_mic_seq == 0 ? 0x01 : 0;
    b[2] = (uint8_t)s_mic_stream; b[3] = (uint8_t)(s_mic_stream >> 8);
    for (int i = 0; i < 4; i++) b[4 + i] = (uint8_t)(s_mic_seq >> (8 * i));
    for (size_t i = 0; i < samples; i++) { b[8 + 2 * i] = (uint8_t)pcm[i]; b[9 + 2 * i] = (uint8_t)((uint16_t)pcm[i] >> 8); }
    s_mic_seq += (uint32_t)samples;
    P->send_bin(s->conn, b, n);
    free(b);
}

void sdk_core_camera_done(int conn, int rid, const uint8_t *jpeg, size_t len, int w, int h, const char *err_code)
{
    sess_t *s = by_conn(conn);
    if (!s) return;
    s->capture_busy = false;
    if (err_code) { send_err(s, rid, err_code, "capture failed"); return; }
    uint16_t stream = ++s_stream_seq;
    cJSON *o = cJSON_CreateObject();
    cJSON_AddNumberToObject(o, "stream", stream);
    cJSON_AddNumberToObject(o, "bytes", (double)len);
    cJSON_AddNumberToObject(o, "w", w);
    cJSON_AddNumberToObject(o, "h", h);
    send_ok(s, rid, o);
    uint8_t *b = malloc(8 + CHUNK);
    if (!b) return;
    for (size_t off = 0; off < len; off += CHUNK) {
        size_t n = len - off < CHUNK ? len - off : CHUNK;
        b[0] = 0x02;
        b[1] = (off == 0 ? 0x01 : 0) | (off + n >= len ? 0x02 : 0);
        b[2] = (uint8_t)stream; b[3] = (uint8_t)(stream >> 8);
        for (int i = 0; i < 4; i++) b[4 + i] = (uint8_t)(off >> (8 * i));
        memcpy(b + 8, jpeg + off, n);
        P->send_bin(s->conn, b, 8 + n);
    }
    free(b);
}

void sdk_core_imu(float ax, float ay, float az)
{
    if (s_imu_owner < 0) return;
    cJSON *o = msg("imu");
    cJSON_AddNumberToObject(o, "ax", (double)((int)(ax * 1000)) / 1000);
    cJSON_AddNumberToObject(o, "ay", (double)((int)(ay * 1000)) / 1000);
    cJSON_AddNumberToObject(o, "az", (double)((int)(az * 1000)) / 1000);
    send_json(&S[s_imu_owner], o);
}

void sdk_core_ai_chunk(int conn, int rid, const char *text)
{
    sess_t *s = by_conn(conn);
    if (!s) return;
    cJSON *o = msg("ai.chunk");
    cJSON_AddNumberToObject(o, "req", rid);
    cJSON_AddStringToObject(o, "text", text);
    send_json(s, o);
}

void sdk_core_ai_done(int conn, int rid, const char *answer, const char *err_code)
{
    sess_t *s = by_conn(conn);
    if (!s) return;
    s->ai_busy = false;
    if (err_code) { send_err(s, rid, err_code, answer ? answer : "ai failed"); return; }
    cJSON *o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "answer", answer ? answer : "");
    send_ok(s, rid, o);
}

void sdk_core_device_status(int batt, bool charging, bool worn)
{
    for (int i = 0; i < SDK_MAX_CONN; i++) {
        if (!S[i].used || !S[i].authed) continue;
        cJSON *o = msg("device.status");
        cJSON_AddNumberToObject(o, "batt", batt);
        cJSON_AddBoolToObject(o, "charging", charging);
        cJSON_AddBoolToObject(o, "worn", worn);
        send_json(&S[i], o);
    }
}

#ifdef SDK_TESTING
void sdk_test_peek_pin(char out[7]) { sess_t *s = pairing_sess(); strcpy(out, s ? s->pin : ""); }
#endif
