#include "app_ctrl.h"
#include "app_keys.h"
#include "app_port.h"
#include "aiglass_ai.h"
#include "aiglass_bsp.h"
#include "aiglass_sys.h"
#include "../ui/screens.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define REC_MAX_SAMPLES (16000 * 15)          /* 15초 = 480 KB (PSRAM) */
#define MIC_CHUNK       800                   /* 50 ms */

typedef struct { app_ev_t ev; char *text; } msg_t;
typedef enum { JOB_REC, JOB_CAPTURE, JOB_ASK, JOB_CANCEL, JOB_RESET, JOB_STT } job_kind_t;
typedef struct { job_kind_t kind; uint32_t job; bool use_audio, use_photo; uint16_t max_side; char *question; } job_t;
typedef struct { bool is_tts; char name[12]; char *text; } snd_t;

static app_queue_t *s_ui_q, *s_job_q, *s_snd_q;
static app_sm_t s_sm;
static hud_fb_t s_fb, s_last_fb;
static bool s_fb_valid;
static volatile bool s_mic_stop;
static volatile uint32_t s_cancel_job;      /* 이 job 이하 취소 */
static int16_t *s_pcm;
static size_t s_pcm_len;
static uint8_t *s_jpeg;
static size_t s_jpeg_len;

/* ── 이벤트 우편함 ───────────────────────────────── */
static void post_pad(app_in_t in, int32_t value, int32_t pad, uint32_t job, const char *text)
{
    msg_t m = { .ev = { .in = in, .value = value, .pad = pad, .job = job } };
    if (text) { m.text = strdup(text); m.ev.text = m.text; }
    if (!app_queue_put(s_ui_q, &m, in == IN_AI_TEXT || in >= IN_REC_DONE ? 1000 : 50)) free(m.text);
}

void app_ctrl_post(app_in_t in, int32_t value, uint32_t job, const char *text) { post_pad(in, value, 0, job, text); }

void app_ctrl_on_sys_event(int32_t id, const aiglass_evt_data_t *d)
{
    static const int8_t map[AIGLASS_EVT_MAX] = {
        [AIGLASS_EVT_TOUCH_TAP] = IN_TAP, [AIGLASS_EVT_TOUCH_DOUBLE] = IN_DOUBLE,
        [AIGLASS_EVT_TOUCH_LONG_START] = IN_LONG_START, [AIGLASS_EVT_TOUCH_LONG_END] = IN_LONG_END,
        [AIGLASS_EVT_TOUCH_SWIPE_FWD] = IN_SWIPE_FWD, [AIGLASS_EVT_TOUCH_SWIPE_BACK] = IN_SWIPE_BACK,
        [AIGLASS_EVT_HEAD_UP] = IN_HEAD_UP, [AIGLASS_EVT_HEAD_DOWN] = IN_HEAD_DOWN,
        [AIGLASS_EVT_WORN] = IN_WORN, [AIGLASS_EVT_REMOVED] = IN_REMOVED,
        [AIGLASS_EVT_BATT_LOW] = IN_BATT_LOW, [AIGLASS_EVT_BATT_CRITICAL] = IN_BATT_CRIT,
        [AIGLASS_EVT_CHARGING] = IN_CHARGING, [AIGLASS_EVT_WIFI_UP] = IN_WIFI_UP,
        [AIGLASS_EVT_WIFI_DOWN] = IN_WIFI_DOWN, [AIGLASS_EVT_CFG_CHANGED] = IN_CFG_CHANGED,
        [AIGLASS_EVT_OTA_AVAILABLE] = IN_OTA_AVAIL, [AIGLASS_EVT_POWER_OFF_REQUEST] = IN_POWER_OFF_REQ,
        [AIGLASS_EVT_SETUP_STARTED] = IN_SETUP_STARTED, [AIGLASS_EVT_SETUP_STOPPED] = IN_SETUP_STOPPED,
        [AIGLASS_EVT_TIME_SYNCED] = IN_TIME_SYNCED, [AIGLASS_EVT_OTA_PROGRESS] = IN_OTA_PROGRESS,
    };
    if (id < 0 || id >= AIGLASS_EVT_MAX) return;
    if (id != AIGLASS_EVT_TOUCH_TAP && map[id] == 0) return;   /* 매핑 없음 */
    post_pad((app_in_t)map[id], d ? d->value : 0, d ? d->pad : 0, 0, NULL);
}

const app_sm_t *app_ctrl_sm(void) { return &s_sm; }
const uint8_t *app_ctrl_framebuffer(void) { return s_fb.px; }

/* ── 작업 태스크 (마이크·카메라·네트워크) ─────────── */
static bool cancelled(uint32_t job) { return job <= s_cancel_job; }

static void drop_photo(void) { free(s_jpeg); s_jpeg = NULL; s_jpeg_len = 0; }

static void do_record(uint32_t job)
{
    if (!s_pcm) s_pcm = malloc(REC_MAX_SAMPLES * sizeof(int16_t));   /* sdkconfig: SPIRAM_USE_MALLOC → PSRAM */
    s_pcm_len = 0;
    if (!s_pcm) { app_ctrl_post(IN_FAIL, 0, job, "메모리 부족"); return; }
    uint32_t t0 = app_now_ms(), last_lv = 0;
    if (bsp_mic_start() != ESP_OK) { app_ctrl_post(IN_FAIL, 0, job, "마이크 오류"); return; }
    while (!s_mic_stop && !cancelled(job) && s_pcm_len + MIC_CHUNK <= REC_MAX_SAMPLES) {
        size_t n = bsp_mic_read(s_pcm + s_pcm_len, MIC_CHUNK, pdMS_TO_TICKS(200));
        if (n == 0) continue;
        uint32_t now = app_now_ms();
        if (now - last_lv >= 100) {   /* 레벨 10 Hz */
            double acc = 0;
            for (size_t i = 0; i < n; i++) acc += (double)s_pcm[s_pcm_len + i] * s_pcm[s_pcm_len + i];
            int lv = (int)(sqrt(acc / (double)n) / 60.0);   /* 대략 0..100 */
            app_ctrl_post(IN_MIC_LEVEL, lv > 100 ? 100 : lv, 0, NULL);
            last_lv = now;
        }
        s_pcm_len += n;
    }
    bsp_mic_stop();
    if (!cancelled(job)) app_ctrl_post(IN_REC_DONE, (int32_t)(app_now_ms() - t0), job, NULL);
}

static void do_capture(uint32_t job, uint16_t max_side)
{
    drop_photo();
    uint8_t *j = NULL; size_t l = 0;
    esp_err_t r = bsp_camera_capture_jpeg(max_side, 80, &j, &l);
    if (cancelled(job)) { free(j); return; }
    if (r != ESP_OK || !j) { app_ctrl_post(IN_PHOTO_FAIL, 0, job, "카메라 오류"); return; }
    s_jpeg = j; s_jpeg_len = l;
    app_ctrl_post(IN_PHOTO_DONE, (int32_t)l, job, NULL);
}

typedef struct { uint32_t job; } stream_ctx_t;
static void on_ai_text(const char *chunk, void *ctx)
{
    stream_ctx_t *c = ctx;
    if (!cancelled(c->job)) app_ctrl_post(IN_AI_TEXT, 0, c->job, chunk);
}

static void do_ask(const job_t *jb)
{
    uint32_t job = jb->job;
    if (sys_wifi_wait_up(6000) != ESP_OK) { app_ctrl_post(IN_FAIL, 0, job, "Wi-Fi 없음"); goto out; }
    char *q = NULL;
    if (jb->use_audio && s_pcm_len) {
        if (ai_stt_transcribe(s_pcm, s_pcm_len, &q) != ESP_OK) { app_ctrl_post(IN_FAIL, 0, job, ai_last_error()); goto out; }
        if (cancelled(job)) { free(q); goto out; }
        if (!q[0]) {
            free(q); q = NULL;
            if (!jb->use_photo) { app_ctrl_post(IN_FAIL, 0, job, "말소리를 못 들었어요"); goto out; }
        }
    }
    if (!q) q = strdup(jb->question ? jb->question : "이게 뭐야?");
    app_ctrl_post(IN_STT_DONE, 0, job, q);
    stream_ctx_t sc = { job };
    char *ans = NULL;
    esp_err_t r = ai_claude_ask(q, jb->use_photo ? s_jpeg : NULL, jb->use_photo ? s_jpeg_len : 0, on_ai_text, &sc, &ans);
    free(q);
    if (!cancelled(job)) {
        if (r == ESP_OK) app_ctrl_post(IN_AI_DONE, 0, job, ans);
        else app_ctrl_post(IN_FAIL, 0, job, ai_last_error());
    }
    free(ans);
out:
    if (jb->use_photo && !cfg_get_int(AK_CAM_KEEP, 0)) drop_photo();   /* 사진은 질문 후 삭제 */
    s_pcm_len = 0;
}

static void do_stt_only(uint32_t job)
{
    if (sys_wifi_wait_up(6000) != ESP_OK) { app_ctrl_post(IN_FAIL, 0, job, "Wi-Fi 없음"); s_pcm_len = 0; return; }
    char *q = NULL;
    if (ai_stt_transcribe(s_pcm, s_pcm_len, &q) != ESP_OK) app_ctrl_post(IN_FAIL, 0, job, ai_last_error());
    else if (!cancelled(job)) app_ctrl_post(IN_STT_DONE, 0, job, q);
    free(q);
    s_pcm_len = 0;
}

static void worker_task(void *arg)
{
    (void)arg;
    job_t jb;
    for (;;) {
        if (!app_queue_get(s_job_q, &jb, 0xFFFFFFFF)) continue;
        switch (jb.kind) {
        case JOB_REC:     if (!cancelled(jb.job)) do_record(jb.job); break;
        case JOB_CAPTURE: if (!cancelled(jb.job)) do_capture(jb.job, jb.max_side); break;
        case JOB_ASK:     if (!cancelled(jb.job)) do_ask(&jb); break;
        case JOB_CANCEL:  drop_photo(); s_pcm_len = 0; break;
        case JOB_RESET:   ai_claude_reset(); break;
        case JOB_STT:     if (!cancelled(jb.job)) do_stt_only(jb.job); break;
        }
        free(jb.question);
    }
}

static void sound_task(void *arg)
{
    (void)arg;
    snd_t s;
    for (;;) {
        if (!app_queue_get(s_snd_q, &s, 0xFFFFFFFF)) continue;
        if (s.is_tts) { ai_tts_speak(s.text); free(s.text); }
        else bsp_speaker_play_sound(s.name);
    }
}

/* ── WS5 aiglass_sdk 연동 (weak: SDK 컴포넌트가 없으면 NULL) ── */
/* 선언은 aiglass_sdk.h(WS5). 아래 weak 재선언 덕분에 SDK 없이 빌드하는 PC 시뮬레이터에서는 NULL */
#include "aiglass_sdk.h"
extern void sdk_set_app_cb(sdk_app_cb_t cb, void *ctx) __attribute__((weak));
extern void sdk_foreground(bool fg) __attribute__((weak));
extern bool sdk_input(const aiglass_evt_data_t *d, aiglass_evt_id_t id) __attribute__((weak));   /* true = 소비함 */
extern bool sdk_overlay(uint8_t *fb) __attribute__((weak));      /* 모든 화면 위에 덮어 그림 (true = 그림) */
extern bool sdk_keep_awake(void) __attribute__((weak));          /* ST_APP 자동 꺼짐 막기 */
extern void sdk_render(uint8_t *fb) __attribute__((weak));
extern int sdk_app_count(void) __attribute__((weak));
extern const char *sdk_app_name(int i) __attribute__((weak));
extern void sdk_launch(int i) __attribute__((weak));
extern const char *sdk_widget_text(int slot) __attribute__((weak));

static void on_sdk_evt(sdk_app_evt_t e, void *ctx)
{
    (void)ctx;
    app_in_t in = e == SDK_APP_EVT_WANTS_FOREGROUND ? IN_APP_START : e == SDK_APP_EVT_FRAME_READY ? IN_APP_DIRTY
                : e == SDK_APP_EVT_OVERLAY ? IN_OVERLAY : IN_APP_END;
    app_ctrl_post(in, -1, 0, NULL);   /* OVERLAY의 value는 UI 태스크가 sdk_overlay로 확인해서 채움 */
}

static const aiglass_evt_id_t IN_TO_EVT[] = {
    [IN_TAP] = AIGLASS_EVT_TOUCH_TAP, [IN_DOUBLE] = AIGLASS_EVT_TOUCH_DOUBLE,
    [IN_LONG_START] = AIGLASS_EVT_TOUCH_LONG_START, [IN_LONG_END] = AIGLASS_EVT_TOUCH_LONG_END,
    [IN_SWIPE_FWD] = AIGLASS_EVT_TOUCH_SWIPE_FWD, [IN_SWIPE_BACK] = AIGLASS_EVT_TOUCH_SWIPE_BACK,
    [IN_HEAD_UP] = AIGLASS_EVT_HEAD_UP, [IN_HEAD_DOWN] = AIGLASS_EVT_HEAD_DOWN,
};
static void op_app_input(void *c, app_in_t in, int pad)
{
    (void)c;
    if (in == IN_APP_END) { if (sdk_foreground) sdk_foreground(false); return; }   /* 홈 제스처 */
    if (sdk_input && in <= IN_HEAD_DOWN) { aiglass_evt_data_t d = { pad, 0 }; sdk_input(&d, IN_TO_EVT[in]); }
}
static int op_app_count(void *c) { (void)c; return sdk_app_count ? sdk_app_count() : 0; }
static const char *op_app_name(void *c, int i) { (void)c; return sdk_app_name ? sdk_app_name(i) : ""; }
static void op_app_launch(void *c, int i) { (void)c; if (sdk_launch) sdk_launch(i); }
static const char *op_widget(void *c, int slot) { (void)c; return sdk_widget_text ? sdk_widget_text(slot) : NULL; }
static bool op_keep_awake(void *c) { (void)c; return sdk_keep_awake ? sdk_keep_awake() : false; }
static hud_fb_t s_probe_fb;
static bool overlay_visible(void) { if (!sdk_overlay) return false; hud_clear(&s_probe_fb); return sdk_overlay(s_probe_fb.px); }

static void put_job(job_t j) { if (!app_queue_put(s_job_q, &j, 100)) free(j.question); }

/* ── ops 구현 ────────────────────────────────────── */
static void op_mic_start(void *c, uint32_t job) { (void)c; s_mic_stop = false; put_job((job_t){ .kind = JOB_REC, .job = job }); }
static void op_mic_stop(void *c) { (void)c; s_mic_stop = true; }
static void op_capture(void *c, uint32_t job, uint16_t ms) { (void)c; put_job((job_t){ .kind = JOB_CAPTURE, .job = job, .max_side = ms }); }
static void op_ask(void *c, uint32_t job, bool a, bool p, const char *q)
{
    (void)c;
    put_job((job_t){ .kind = JOB_ASK, .job = job, .use_audio = a, .use_photo = p, .question = q ? strdup(q) : NULL });
}
static void op_cancel(void *c)
{
    (void)c;
    /* 상태머신은 cancel 직전에 항상 새 job을 발급 → 그보다 오래된 작업 전부 취소 */
    s_cancel_job = s_sm.job - 1;
    s_mic_stop = true;
    ai_cancel();
    put_job((job_t){ .kind = JOB_CANCEL });
}
static void op_sound(void *c, const char *name)
{
    (void)c;
    snd_t s = { 0 };
    snprintf(s.name, sizeof s.name, "%s", name);
    app_queue_put(s_snd_q, &s, 0);
}
static void op_speak(void *c, const char *text)
{
    (void)c;
    const char *prov = cfg_get_str(CFG_TTS_PROVIDER, "none");
    if (!prov || !prov[0] || !strcmp(prov, "none")) return;
    snd_t s = { .is_tts = true, .text = strdup(text) };
    if (!app_queue_put(s_snd_q, &s, 0)) free(s.text);
}
static void op_screen(void *c, bool on) { (void)c; bsp_display_power(on); sys_screen_state(on); if (on) s_fb_valid = false; }
static void op_brightness(void *c, int v) { (void)c; bsp_display_set_brightness((uint8_t)v); }
static void op_volume(void *c, int v) { (void)c; bsp_speaker_set_volume((uint8_t)v); }
static void op_save_int(void *c, const char *k, int32_t v) { (void)c; cfg_set_int(k, v); }
static void op_save_str(void *c, const char *k, const char *v) { (void)c; cfg_set_str(k, v); }
static int32_t op_load_int(void *c, const char *k, int32_t d) { (void)c; return cfg_get_int(k, d); }
static const char *op_load_str(void *c, const char *k, const char *d) { (void)c; return cfg_get_str(k, d); }
static void op_eye(void *c, int eye, int dx, int dy, int rot)
{
    (void)c;
    bsp_eye_cfg_t e = {
        .mirror = cfg_get_int(eye ? CFG_DISP_R_MIRROR : CFG_DISP_L_MIRROR, eye ? 0 : 1) != 0,   /* 명세 v1.7: L=1, R=0 */
        .rot = (uint16_t)(rot == 180 ? 180 : 0),
        .dx = (int8_t)dx, .dy = (int8_t)dy,
    };
    bsp_display_set_eye(eye ? BSP_EYE_RIGHT : BSP_EYE_LEFT, &e);
}
static void op_mode(void *c, int m) { (void)c; bsp_display_set_mode(m == 1 ? BSP_DISP_LEFT_ONLY : m == 2 ? BSP_DISP_RIGHT_ONLY : BSP_DISP_BINOCULAR); }
static void op_setup(void *c, bool on) { (void)c; if (on) sys_setup_start(); else sys_setup_stop(); }
static void op_setup_info(void *c, char *ssid, char *pass, char *url, char *pin)
{
    (void)c;
    sys_setup_info_t i;
    if (sys_setup_info(&i) != ESP_OK) return;
    snprintf(ssid, 33, "%s", i.ssid); snprintf(pass, 33, "%s", i.password);
    snprintf(url, 33, "%s", i.url); snprintf(pin, 33, "%s", i.pin);
}
static void op_ota(void *c) { (void)c; sys_ota_start(); }
static void op_power_off(void *c) { (void)c; sys_power_off(); }
static void op_activity(void *c) { (void)c; sys_activity(); }
static void op_reset_chat(void *c) { (void)c; put_job((job_t){ .kind = JOB_RESET }); }
static void op_transcribe(void *c, uint32_t job) { (void)c; put_job((job_t){ .kind = JOB_STT, .job = job }); }

static const app_ops_t OPS = {
    .mic_start = op_mic_start, .mic_stop = op_mic_stop, .capture = op_capture, .ask = op_ask,
    .cancel = op_cancel, .sound = op_sound, .speak = op_speak, .screen = op_screen,
    .brightness = op_brightness, .volume = op_volume, .save_int = op_save_int, .save_str = op_save_str,
    .load_int = op_load_int, .load_str = op_load_str, .eye_preview = op_eye, .disp_mode = op_mode,
    .setup = op_setup, .setup_info = op_setup_info, .ota_start = op_ota, .power_off = op_power_off,
    .activity = op_activity, .reset_chat = op_reset_chat, .transcribe = op_transcribe,
    .app_input = op_app_input, .app_count = op_app_count, .app_name = op_app_name, .app_launch = op_app_launch,
    .widget = op_widget, .app_keep_awake = op_keep_awake,
};

/* ── UI 루프 ─────────────────────────────────────── */
static void fill_env(screens_env_t *e)
{
    memset(e, 0, sizeof *e);
    e->time_valid = sys_time_valid();
    if (e->time_valid) {
        time_t t = app_wall_time();
        struct tm tm;
        localtime_r(&t, &tm);
        e->year = tm.tm_year + 1900; e->mon = tm.tm_mon + 1; e->day = tm.tm_mday;
        e->wday = tm.tm_wday; e->hour = tm.tm_hour; e->min = tm.tm_min; e->sec = tm.tm_sec;
    }
    e->fw_ver = sys_fw_version();
    e->dev_id = sys_device_id();
    e->rssi = sys_wifi_rssi();
}

static void render(void)
{
    screens_env_t env;
    fill_env(&env);
    if (s_sm.st == ST_APP && sdk_render) { hud_clear(&s_fb); sdk_render(s_fb.px); }
    else screens_render(&s_fb, &s_sm, &env);
    if (sdk_overlay) sdk_overlay(s_fb.px);   /* SDK 알림·페어링 PIN 등은 맨 위 */
    if (s_sm.st == ST_OFF || s_sm.app_dim) return;
    if (s_fb_valid && !memcmp(&s_fb, &s_last_fb, sizeof s_fb)) return;
    bsp_display_flush(s_fb.px);
    s_last_fb = s_fb;
    s_fb_valid = true;
}

static void ui_task(void *arg)
{
    (void)arg;
    msg_t m;
    uint32_t last_poll = 0;
    for (;;) {
        bool got = app_queue_get(s_ui_q, &m, 40);
        uint32_t now = app_now_ms();
        while (got) {
            if (m.ev.in == IN_OVERLAY) m.ev.value = overlay_visible();
            /* 오버레이(페어링 등)가 떠 있으면 두 번 탭은 SDK가 먼저 (ST_APP은 상태머신이 어차피 전달) */
            bool eaten = false;
            if (m.ev.in == IN_DOUBLE && s_sm.overlay && s_sm.st != ST_APP && sdk_input) {
                aiglass_evt_data_t d = { m.ev.pad, 0 };
                eaten = sdk_input(&d, AIGLASS_EVT_TOUCH_DOUBLE);
            }
            if (!eaten) app_sm_handle(&s_sm, &m.ev, now);
            free(m.text);
            got = app_queue_get(s_ui_q, &m, 0);
        }
        if (now - last_poll >= 10000 || last_poll == 0) {
            last_poll = now ? now : 1;
            app_ev_t b = { .in = IN_BATT, .value = bsp_battery_percent(), .pad = bsp_battery_is_estimate() ? 1 : 0 };
            app_sm_handle(&s_sm, &b, now);
            app_ev_t t = { .in = IN_TEMP, .value = (int32_t)bsp_temperature_c() };
            app_sm_handle(&s_sm, &t, now);
        }
        app_sm_tick(&s_sm, now);
        static bool was_app;
        bool is_app = s_sm.st == ST_APP;
        if (is_app != was_app) { was_app = is_app; if (sdk_foreground) sdk_foreground(is_app); }
        if (s_sm.dirty) { s_sm.dirty = false; render(); }
    }
}

void app_ctrl_start(void)
{
    s_ui_q = app_queue_new(sizeof(msg_t), 48);
    s_job_q = app_queue_new(sizeof(job_t), 8);
    s_snd_q = app_queue_new(sizeof(snd_t), 8);
    app_sm_init(&s_sm, &OPS, app_now_ms());
    s_sm.wifi = sys_wifi_is_up();
    s_sm.time_ok = sys_time_valid();
    s_sm.charging = bsp_is_charging();
    bsp_speaker_set_volume((uint8_t)cfg_get_int(CFG_AUD_VOL, 50));
    if (sdk_set_app_cb) sdk_set_app_cb(on_sdk_evt, NULL);
    /* sys가 app보다 먼저 설정 모드를 켰다면 SETUP_STARTED는 핸들러 등록 전에 지나갔음 → 직접 넣어 줌 (WS3 에뮬레이터에서 발견) */
    if (sys_setup_active()) app_ctrl_post(IN_SETUP_STARTED, 0, 0, NULL);
    render();
    app_task("ai_worker", worker_task, NULL, 12 * 1024, 5, false);   /* TLS 핸드셰이크용 큰 스택 (내부 RAM) */
    app_task("ai_sound", sound_task, NULL, 8 * 1024, 4, false);
    app_task("ui", ui_task, NULL, 6 * 1024, 6, false);
}
