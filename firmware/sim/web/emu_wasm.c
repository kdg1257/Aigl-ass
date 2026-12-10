/*
 * AiGlass 브라우저 에뮬레이터 — WASM 접착 코드 (WS4)
 *
 * 실제 펌웨어의 상태머신(main/app/app_sm.c), 화면(main/ui/screens.c), 렌더러(hud_gfx),
 * Claude 요청·SSE 처리(aiglass_ai)를 그대로 쓴다. 기기의 app_ctrl.c(FreeRTOS 태스크) 자리는
 * 브라우저 이벤트 루프(emu.js)가 맡고, 마이크·카메라·HTTP는 JS가 한다.
 *
 * 빌드: ./build.sh  (clang --target=wasm32-wasi + wasi-libc)
 */
#include "app_sm.h"
#include "screens.h"
#include "hud_gfx.h"
#include "aiglass_ai.h"
#include "ai_claude_req.h"
#include "ai_port.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define IMPORT(name) __attribute__((import_module("env"), import_name(#name)))
#define EXPORT(name) __attribute__((export_name(#name)))

/* ── JS가 제공하는 함수 ───────────────────────────── */
IMPORT(js_log)        void js_log(int level, const char *msg);
IMPORT(js_mic_start)  void js_mic_start(uint32_t job);
IMPORT(js_mic_stop)   void js_mic_stop(void);
IMPORT(js_capture)    void js_capture(uint32_t job, int max_side);
IMPORT(js_ask)        void js_ask(uint32_t job, int use_audio, int use_photo, const char *question);
IMPORT(js_cancel)     void js_cancel(void);
IMPORT(js_sound)      void js_sound(const char *name);
IMPORT(js_speak)      void js_speak(const char *text);
IMPORT(js_screen)     void js_screen(int on);
IMPORT(js_brightness) void js_brightness(int v);
IMPORT(js_volume)     void js_volume(int v);
IMPORT(js_cfg_saved)  void js_cfg_saved(const char *key, const char *value);
IMPORT(js_eye)        void js_eye(int eye, int dx, int dy, int rot);
IMPORT(js_disp_mode)  void js_disp_mode(int mode);
IMPORT(js_setup)      void js_setup(int on);
IMPORT(js_ota)        void js_ota(void);
IMPORT(js_power_off)  void js_power_off(void);
IMPORT(js_transcribe) void js_transcribe(uint32_t job);
IMPORT(js_app_input)  void js_app_input(int in, int pad);
IMPORT(js_app_launch) void js_app_launch(int i);

/* ── 설정 캐시 (JS가 localStorage에서 채움) ─────────── */
#define CFG_MAX 64
static struct { char k[24]; char *v; } s_cfg[CFG_MAX];
static int s_ncfg;

static int cfg_find(const char *k) { for (int i = 0; i < s_ncfg; i++) if (!strcmp(s_cfg[i].k, k)) return i; return -1; }
static void cfg_put(const char *k, const char *v)
{
    int i = cfg_find(k);
    if (i < 0) { if (s_ncfg >= CFG_MAX) return; i = s_ncfg++; snprintf(s_cfg[i].k, sizeof s_cfg[i].k, "%s", k); s_cfg[i].v = NULL; }
    free(s_cfg[i].v);
    s_cfg[i].v = strdup(v ? v : "");
}
static const char *cfg_str(const char *k, const char *def) { int i = cfg_find(k); return i < 0 ? def : s_cfg[i].v; }
static int32_t cfg_int(const char *k, int32_t def) { int i = cfg_find(k); return i < 0 || !s_cfg[i].v[0] ? def : (int32_t)atol(s_cfg[i].v); }

/* aiglass_ai 포트 */
const char *ai_cfg_str(const char *key, const char *def) { return cfg_str(key, def); }
int32_t ai_cfg_int(const char *key, int32_t def) { return cfg_int(key, def); }
void *ai_malloc_large(size_t n) { return malloc(n); }
void ai_log(int level, const char *fmt, ...)
{
    char b[256];
    va_list ap; va_start(ap, fmt); vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
    js_log(level, b);
}
esp_err_t ai_play_pcm(const int16_t *pcm, size_t n, uint32_t rate) { (void)pcm; (void)n; (void)rate; return ESP_OK; }
esp_err_t ai_http_post(const char *url, const ai_header_t *h, int nh, const void *b, size_t bl,
                       ai_http_data_cb cb, void *ctx, int *status, int t)
{   /* 브라우저에서는 쓰지 않음 (fetch는 JS가 하고 세션 API로 먹임) */
    (void)url; (void)h; (void)nh; (void)b; (void)bl; (void)cb; (void)ctx; (void)t;
    *status = 0;
    return ESP_FAIL;
}

/* ── 상태 ─────────────────────────────────────────── */
static app_sm_t s_sm;
static hud_fb_t s_fb, s_app_fb, s_overlay_fb, s_overlay_mask;
static uint32_t s_now;
static int s_napps;
static char s_app_names[8][40];
static char *s_widget[2];
static int s_keep_awake, s_overlay_on;

/* ── ops (app_ctrl.c의 브라우저판) ───────────────────── */
static void op_mic_start(void *c, uint32_t job) { (void)c; js_mic_start(job); }
static void op_mic_stop(void *c) { (void)c; js_mic_stop(); }
static void op_capture(void *c, uint32_t job, uint16_t m) { (void)c; js_capture(job, m); }
static void op_ask(void *c, uint32_t job, bool a, bool p, const char *q) { (void)c; js_ask(job, a, p, q); }
static void op_cancel(void *c) { (void)c; ai_cancel(); js_cancel(); }
static void op_sound(void *c, const char *n) { (void)c; js_sound(n); }
static void op_speak(void *c, const char *t)
{
    (void)c;
    const char *p = cfg_str("tts.provider", "none");
    if (strcmp(p, "none")) js_speak(t);
}
static void op_screen(void *c, bool on) { (void)c; js_screen(on); }
static void op_brightness(void *c, int v) { (void)c; js_brightness(v); }
static void op_volume(void *c, int v) { (void)c; js_volume(v); }
static void op_save_int(void *c, const char *k, int32_t v) { (void)c; char b[16]; snprintf(b, sizeof b, "%d", (int)v); cfg_put(k, b); js_cfg_saved(k, b); }
static void op_save_str(void *c, const char *k, const char *v) { (void)c; cfg_put(k, v); js_cfg_saved(k, v); }
static int32_t op_load_int(void *c, const char *k, int32_t d) { (void)c; return cfg_int(k, d); }
static const char *op_load_str(void *c, const char *k, const char *d) { (void)c; return cfg_str(k, d); }
static void op_eye(void *c, int e, int dx, int dy, int rot) { (void)c; js_eye(e, dx, dy, rot); }
static void op_mode(void *c, int m) { (void)c; js_disp_mode(m); }
static void op_setup(void *c, bool on) { (void)c; js_setup(on); }
static void op_setup_info(void *c, char *ssid, char *pass, char *url, char *pin)
{
    (void)c;
    strcpy(ssid, "AiGlass-EMU1"); strcpy(pass, "k7m2-x9qa"); strcpy(url, "http://192.168.4.1"); strcpy(pin, "482913");
}
static void op_ota(void *c) { (void)c; js_ota(); }
static void op_power_off(void *c) { (void)c; js_power_off(); }
static void op_activity(void *c) { (void)c; }
static void op_reset_chat(void *c) { (void)c; ai_claude_reset(); }
static void op_transcribe(void *c, uint32_t job) { (void)c; js_transcribe(job); }
static void op_app_input(void *c, app_in_t in, int pad) { (void)c; js_app_input(in, pad); }
static int op_app_count(void *c) { (void)c; return s_napps; }
static const char *op_app_name(void *c, int i) { (void)c; return i >= 0 && i < s_napps ? s_app_names[i] : ""; }
static void op_app_launch(void *c, int i) { (void)c; js_app_launch(i); }
static const char *op_widget(void *c, int slot) { (void)c; return slot >= 0 && slot < 2 && s_widget[slot] && s_widget[slot][0] ? s_widget[slot] : NULL; }
static bool op_keep_awake(void *c) { (void)c; return s_keep_awake != 0; }

static const app_ops_t OPS = {
    .mic_start = op_mic_start, .mic_stop = op_mic_stop, .capture = op_capture, .ask = op_ask, .cancel = op_cancel,
    .sound = op_sound, .speak = op_speak, .screen = op_screen, .brightness = op_brightness, .volume = op_volume,
    .save_int = op_save_int, .save_str = op_save_str, .load_int = op_load_int, .load_str = op_load_str,
    .eye_preview = op_eye, .disp_mode = op_mode, .setup = op_setup, .setup_info = op_setup_info, .ota_start = op_ota,
    .power_off = op_power_off, .activity = op_activity, .reset_chat = op_reset_chat, .transcribe = op_transcribe,
    .app_input = op_app_input, .app_count = op_app_count, .app_name = op_app_name, .app_launch = op_app_launch,
    .widget = op_widget, .app_keep_awake = op_keep_awake,
};

/* ── 내보내는 함수 ─────────────────────────────────── */
EXPORT(emu_alloc) void *emu_alloc(size_t n) { return calloc(1, n ? n : 1); }
EXPORT(emu_free) void emu_free(void *p) { free(p); }
EXPORT(emu_cfg_set) void emu_cfg_set(const char *k, const char *v) { cfg_put(k, v); }

EXPORT(emu_init) void emu_init(uint32_t now)
{
    s_now = now;
    app_sm_init(&s_sm, &OPS, now);
}

EXPORT(emu_event) void emu_event(int in, int32_t value, int32_t pad, uint32_t job, const char *text, uint32_t now)
{
    s_now = now;
    app_ev_t e = { .in = (app_in_t)in, .value = value, .pad = pad, .job = job, .text = text };
    app_sm_handle(&s_sm, &e, now);
}

/* 반환: 다시 그려야 하면 1 */
EXPORT(emu_tick) int emu_tick(uint32_t now)
{
    s_now = now;
    app_sm_tick(&s_sm, now);
    int d = s_sm.dirty;
    s_sm.dirty = false;
    return d;
}

EXPORT(emu_render) const uint8_t *emu_render(int time_valid, int y, int mo, int d, int wd, int h, int mi, int sec, int rssi)
{
    screens_env_t env = { .time_valid = time_valid != 0, .year = y, .mon = mo, .day = d, .wday = wd, .hour = h, .min = mi,
                          .sec = sec, .fw_ver = "1.0.0-emu", .dev_id = "EMU1", .rssi = rssi };
    if (s_sm.st == ST_APP) s_fb = s_app_fb;
    else screens_render(&s_fb, &s_sm, &env);
    if (s_overlay_on) {   /* SDK 오버레이 합성 = (화면 & ~mask) | fb  (WS5 /glass 규칙) */
        for (int i = 0; i < (int)sizeof s_fb.px; i++) s_fb.px[i] = (uint8_t)((s_fb.px[i] & ~s_overlay_mask.px[i]) | s_overlay_fb.px[i]);
    }
    return s_fb.px;
}

EXPORT(emu_state) int emu_state(void) { return s_sm.st; }
EXPORT(emu_state_name) const char *emu_state_name(void) { return app_state_name(s_sm.st); }
EXPORT(emu_job) uint32_t emu_job(void) { return s_sm.job; }
EXPORT(emu_screen_on) int emu_screen_on(void) { return s_sm.st != ST_OFF && !s_sm.app_dim; }
EXPORT(emu_overlay_active) int emu_overlay_active(void) { return s_sm.overlay; }
EXPORT(emu_question) const char *emu_question(void) { return s_sm.question; }
EXPORT(emu_answer) const char *emu_answer(void) { return s_sm.answer; }

/* SDK 연동 (emu.js ↔ WS5 개발 서버) */
EXPORT(emu_set_apps) void emu_set_apps(int n) { s_napps = n < 0 ? 0 : n > 8 ? 8 : n; }
EXPORT(emu_set_app_name) void emu_set_app_name(int i, const char *name) { if (i >= 0 && i < 8) snprintf(s_app_names[i], sizeof s_app_names[i], "%s", name); }
EXPORT(emu_set_widget) void emu_set_widget(int slot, const char *t) { if (slot < 0 || slot > 1) return; free(s_widget[slot]); s_widget[slot] = t ? strdup(t) : NULL; s_sm.dirty = true; }
EXPORT(emu_set_keep_awake) void emu_set_keep_awake(int on) { s_keep_awake = on; }
EXPORT(emu_app_fb) uint8_t *emu_app_fb(void) { return s_app_fb.px; }
EXPORT(emu_overlay_fb) uint8_t *emu_overlay_fb(void) { return s_overlay_fb.px; }
EXPORT(emu_overlay_mask) uint8_t *emu_overlay_mask(void) { return s_overlay_mask.px; }
EXPORT(emu_set_overlay) void emu_set_overlay(int on, uint32_t now)
{
    s_overlay_on = on;
    emu_event(IN_OVERLAY, on, 0, 0, NULL, now);
}

/* ── Claude: 요청 본문은 C가 만들고, fetch는 JS, 스트림 해석은 다시 C ── */
static ai_claude_sess_t *s_sess;
static uint32_t s_sess_job;
static int s_hdr_n;
static const ai_header_t *s_hdrs;

static void on_text(const char *chunk, void *ctx)
{
    (void)ctx;
    emu_event(IN_AI_TEXT, 0, 0, s_sess_job, chunk, s_now);
}

/* 반환 1 = 요청 준비됨 (emu_claude_body/hdr로 읽어서 fetch), 0 = 실패 (이미 IN_FAIL 보냄) */
EXPORT(emu_claude_begin) int emu_claude_begin(uint32_t job, const char *question, const uint8_t *jpeg, size_t jpeg_len)
{
    if (s_sess) { ai_cancel(); ai_claude_finish(s_sess, ESP_FAIL, 0, NULL); s_sess = NULL; }
    esp_err_t err;
    s_sess_job = job;
    s_sess = ai_claude_begin(question, jpeg_len ? jpeg : NULL, jpeg_len, on_text, NULL, &err);
    if (!s_sess) { emu_event(IN_FAIL, 0, 0, job, ai_last_error(), s_now); return 0; }
    s_hdrs = ai_claude_headers(s_sess, &s_hdr_n);
    return 1;
}
EXPORT(emu_claude_url) const char *emu_claude_url(void) { return ai_claude_url(); }
EXPORT(emu_claude_body) const char *emu_claude_body(void) { size_t n; return s_sess ? ai_claude_body(s_sess, &n) : ""; }
EXPORT(emu_claude_body_len) size_t emu_claude_body_len(void) { size_t n = 0; if (s_sess) ai_claude_body(s_sess, &n); return n; }
EXPORT(emu_claude_hdr_count) int emu_claude_hdr_count(void) { return s_sess ? s_hdr_n : 0; }
EXPORT(emu_claude_hdr_name) const char *emu_claude_hdr_name(int i) { return s_sess && i < s_hdr_n ? s_hdrs[i].name : ""; }
EXPORT(emu_claude_hdr_value) const char *emu_claude_hdr_value(int i) { return s_sess && i < s_hdr_n ? s_hdrs[i].value : ""; }
EXPORT(emu_claude_feed) int emu_claude_feed(const char *d, size_t n) { return s_sess ? ai_claude_feed(s_sess, d, n) : 1; }

/* net_ok=0 이면 연결 실패, status = HTTP 상태 */
EXPORT(emu_claude_finish) void emu_claude_finish(int net_ok, int status)
{
    if (!s_sess) return;
    char *full = NULL;
    ai_claude_sess_t *c = s_sess;
    s_sess = NULL;
    esp_err_t r = ai_claude_finish(c, net_ok ? ESP_OK : ESP_FAIL, status, &full);
    if (r == ESP_OK) emu_event(IN_AI_DONE, 0, 0, s_sess_job, full, s_now);
    else if (r != ESP_ERR_TIMEOUT) emu_event(IN_FAIL, 0, 0, s_sess_job, ai_last_error(), s_now);
    free(full);
}
EXPORT(emu_last_error) const char *emu_last_error(void) { return ai_last_error(); }
