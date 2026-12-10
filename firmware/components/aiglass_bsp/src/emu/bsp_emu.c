/*
 * Emulator backend of the AiGlass BSP (board "emulator", Espressif QEMU).
 *
 * Implements the complete aiglass_bsp.h API with virtual peripherals that
 * behave like the aiglass_v1 hardware (timing included), and exposes them on a
 * small "hardware panel" web server (port BSP_EMU_PANEL_PORT, forwarded to the
 * PC by tools/emulate.sh). The panel is the outside world: it shows both OLED
 * panels, and feeds touch, head movement, battery/USB, temperature, microphone
 * audio and camera pictures into the firmware. Everything above the BSP
 * (aiglass_sys, the app, the AI client, TLS, NVS, littlefs, OTA) is the real,
 * unmodified firmware code.
 *
 * Panel protocol (all on port 8081):
 *   GET  /               panel page
 *   GET  /hw/frame       16-byte header + 2 x 1024 bytes (left, right panel RAM)
 *   GET  /hw/state       JSON of the virtual sensors
 *   POST /hw/input       JSON {touch:mask} | {gesture:"tap|double|long|swipe_fwd|swipe_back",pad,hold_ms}
 *                        | {pitch,worn} | {batt,usb,temp,drain}
 *   POST /hw/mic         raw S16LE mono 16 kHz (only kept while the firmware has the mic on)
 *   POST /hw/camera      one JPEG (answer to a capture request, or a still to use from now on)
 *   GET  /hw/spk         pending speaker audio, S16LE mono 16 kHz
 *   POST /hw/power       {"action":"press"|"reset"}
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "bsp_board.h"
#include "aiglass_bsp.h"
#include "disp_transform.h"
#include "cJSON.h"
#include "esp_app_desc.h"
#include "esp_heap_caps.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_rom_sys.h"
#include "esp_attr.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

static const char *TAG = "bsp_emu";

#define BRIGHT_MAX 200
#define VOL_MAX    80
#define MIC_RING   (BSP_MIC_RATE * 4)        /* 4 s */
#define SPK_RATE   16000
#define SPK_RING   (SPK_RATE * 4)            /* 4 s */
#define CAM_MAX    (512 * 1024)

extern const uint8_t testcard_jpg_start[] asm("_binary_testcard_jpg_start");
extern const uint8_t testcard_jpg_end[] asm("_binary_testcard_jpg_end");
extern const char emu_panel_html_start[] asm("_binary_emu_panel_html_start");
extern const char emu_panel_html_end[] asm("_binary_emu_panel_html_end");

static SemaphoreHandle_t s_lock;
static bool s_inited;

static const bsp_caps_t s_caps = {
    .has_imu = BSP_HAS_IMU,
    .has_fuel_gauge = BSP_HAS_FUEL_GAUGE,
    .has_charger_ic = BSP_HAS_CHARGER_IC,
    .has_buttons = false,
    .touch_pads = BSP_TOUCH_PADS,
};
const char *bsp_board_name(void) { return BSP_BOARD_NAME; }
const bsp_caps_t *bsp_caps(void) { return &s_caps; }

#define LOCK()   xSemaphoreTake(s_lock, portMAX_DELAY)
#define UNLOCK() xSemaphoreGive(s_lock)

/* ================================================================ display */
static uint8_t s_src[BSP_DISP_FB_SIZE];            /* last frame from the app */
static uint8_t s_ram[2][BSP_DISP_FB_SIZE];         /* what each panel shows (after transform) */
static dt_cfg_t s_eye_cfg[2] = {{.mirror = true}, {.mirror = false}};
static bsp_disp_mode_t s_mode;
static uint8_t s_bright = 128;
static bool s_disp_on = true;
static uint32_t s_frame_seq;

static bool eye_enabled(int i)
{
    return s_mode == BSP_DISP_BINOCULAR || (s_mode == BSP_DISP_LEFT_ONLY && i == 0) ||
           (s_mode == BSP_DISP_RIGHT_ONLY && i == 1);
}

static void redraw_locked(void)
{
    for (int i = 0; i < 2; i++) if (eye_enabled(i)) dt_transform(s_src, s_ram[i], &s_eye_cfg[i]);
    s_frame_seq++;
}

esp_err_t bsp_display_init(void) { return ESP_OK; }

esp_err_t bsp_display_flush(const uint8_t *fb)
{
    if (!fb) return ESP_ERR_INVALID_ARG;
    if (!s_lock) return ESP_ERR_INVALID_STATE;
    LOCK();
    memcpy(s_src, fb, BSP_DISP_FB_SIZE);
    redraw_locked();
    UNLOCK();
    /* 2 panels x 1 KB at 8 MHz SPI ~= 2.3 ms on the real board */
    esp_rom_delay_us(2300);
    return ESP_OK;
}

esp_err_t bsp_display_set_brightness(uint8_t level)
{
    s_bright = level > BRIGHT_MAX ? BRIGHT_MAX : level;
    return ESP_OK;
}

esp_err_t bsp_display_power(bool on)
{
    s_disp_on = on;
    return ESP_OK;
}

bool bsp_display_is_on(void) { return s_disp_on; }

esp_err_t bsp_display_set_eye(bsp_eye_t eye, const bsp_eye_cfg_t *cfg)
{
    if (!cfg || eye > BSP_EYE_RIGHT) return ESP_ERR_INVALID_ARG;
    dt_cfg_t c = {.mirror = cfg->mirror, .rot = cfg->rot == 180 ? 180 : 0,
                  .dx = dt_clamp_offset(cfg->dx), .dy = dt_clamp_offset(cfg->dy)};
    if (!s_lock) { s_eye_cfg[eye] = c; return ESP_OK; }
    LOCK();
    s_eye_cfg[eye] = c;
    redraw_locked();
    UNLOCK();
    return ESP_OK;
}

esp_err_t bsp_display_set_mode(bsp_disp_mode_t mode)
{
    if (mode > BSP_DISP_RIGHT_ONLY) return ESP_ERR_INVALID_ARG;
    if (!s_lock) { s_mode = mode; return ESP_OK; }
    LOCK();
    s_mode = mode;
    for (int i = 0; i < 2; i++) if (!eye_enabled(i)) memset(s_ram[i], 0, BSP_DISP_FB_SIZE);
    redraw_locked();
    UNLOCK();
    return ESP_OK;
}

/* ============================================================ led + power */
static bool s_led, s_off, s_power_press;

esp_err_t bsp_led_capture(bool on) { s_led = on; return ESP_OK; }

/* ================================================================= sensors */
static float s_pitch_deg;          /* head pitch, + = looking up */
static bool s_worn = true;
static float s_batt = 82.0f;
static bool s_usb, s_drain = true;
static float s_temp = 41.0f;
/* the battery survives a reboot (RTC RAM is not cleared by a software reset) */
typedef struct { uint32_t magic; float batt; bool usb, drain; } emu_keep_t;
static RTC_NOINIT_ATTR emu_keep_t s_keep;
#define KEEP_MAGIC 0xA16A55E5u
static void keep_save(void) { s_keep = (emu_keep_t){KEEP_MAGIC, s_batt, s_usb, s_drain}; }
static int64_t s_batt_t;

static void battery_tick(void)
{
    int64_t now = esp_timer_get_time();
    if (!s_batt_t) { s_batt_t = now; return; }
    float dt = (float)(now - s_batt_t) / 1e6f;
    s_batt_t = now;
    if (s_usb) {
        s_batt += dt / 6.0f;                      /* ~1 %/6 s: fast but visible */
        if (s_batt > 100) s_batt = 100;
    } else if (s_drain) {
        s_batt -= dt / 216.0f;                    /* 100 % in 6 h (spec runtime) */
        if (s_batt < 0) s_batt = 0;
    }
    keep_save();
}

esp_err_t bsp_imu_read(float *x, float *y, float *z)
{
    if (!x || !y || !z) return ESP_ERR_INVALID_ARG;
    float p = s_pitch_deg * (float)M_PI / 180.0f;
    float n = 0;
    if (s_worn) n = ((float)(esp_random() % 2001) - 1000.0f) / 1000.0f * 0.03f;  /* head micro-motion */
    *x = sinf(p) + n;
    *y = n * 0.5f;
    *z = cosf(p) - n * 0.5f;
    return ESP_OK;
}

int bsp_battery_percent(void)
{
    LOCK();
    battery_tick();
    int v = (int)lroundf(s_batt);
    UNLOCK();
    return v;
}

int bsp_battery_mv(void)
{
    /* rough LiPo curve: 3.30 V empty, 3.70 V at 50 %, 4.18 V full */
    int p = bsp_battery_percent();
    return p < 50 ? 3300 + p * 8 : 3700 + (p - 50) * 96 / 10;
}

bool  bsp_is_charging(void) { return s_usb && bsp_battery_percent() < 100; }
bool  bsp_usb_powered(void) { return s_usb; }
bool  bsp_battery_is_estimate(void) { return false; }   /* the virtual board has a fuel gauge */
float bsp_temperature_c(void) { return s_temp; }

/* ================================================================== input */
static volatile uint8_t s_touch_raw;      /* mask from the panel (mouse/keys) */
static volatile uint8_t s_touch_script;   /* mask from a scripted gesture */
static TaskHandle_t s_gest_task;
typedef struct { char name[12]; int pad; int hold_ms; } gest_req_t;
static QueueHandle_t s_gest_q;

bool bsp_touch_pressed(uint8_t pad)
{
    if (pad >= BSP_TOUCH_PADS || s_off) return false;
    return ((s_touch_raw | s_touch_script) >> pad) & 1;
}

bool bsp_button_pressed(bsp_button_t btn) { (void)btn; return false; }

static void hold(uint8_t mask, int ms)
{
    s_touch_script = mask;
    vTaskDelay(pdMS_TO_TICKS(ms));
}

/* Plays a finger movement with real timing, so the real gesture recogniser
 * in aiglass_sys sees exactly what the touch pads would report. */
static void gesture_task(void *arg)
{
    gest_req_t r;
    for (;;) {
        if (xQueueReceive(s_gest_q, &r, portMAX_DELAY) != pdTRUE) continue;
        int pad = r.pad < 0 || r.pad >= BSP_TOUCH_PADS ? 0 : r.pad;
        uint8_t m = 1u << pad;
        if (!strcmp(r.name, "tap")) {
            hold(m, 90); hold(0, 10);
        } else if (!strcmp(r.name, "double")) {
            hold(m, 80); hold(0, 120); hold(m, 80); hold(0, 10);
        } else if (!strcmp(r.name, "long")) {
            hold(m, r.hold_ms > 0 ? r.hold_ms : 1500); hold(0, 10);
        } else if (!strcmp(r.name, "swipe_fwd")) {      /* front pad 0 -> back pad 2 */
            hold(1, 70); hold(3, 50); hold(2, 60); hold(6, 50); hold(4, 70); hold(0, 10);
        } else if (!strcmp(r.name, "swipe_back")) {
            hold(4, 70); hold(6, 50); hold(2, 60); hold(3, 50); hold(1, 70); hold(0, 10);
        }
        s_touch_script = 0;
    }
}

esp_err_t bsp_input_init(void)
{
    s_gest_q = xQueueCreate(4, sizeof(gest_req_t));
    xTaskCreate(gesture_task, "emu_gest", 2560, NULL, 6, &s_gest_task);
    return ESP_OK;
}

/* ================================================================== audio */
static int16_t *s_mic;                 /* ring */
static size_t s_mic_r, s_mic_w;        /* free-running indices */
static bool s_mic_on;
static SemaphoreHandle_t s_mic_sem;

static int16_t *s_spk;
static size_t s_spk_r, s_spk_w;
static uint32_t s_spk_seq;
static SemaphoreHandle_t s_spk_lock;
static uint8_t s_vol = 50;

esp_err_t bsp_audio_init(void)
{
    s_mic = heap_caps_calloc(MIC_RING, sizeof(int16_t), MALLOC_CAP_SPIRAM);
    s_spk = heap_caps_calloc(SPK_RING, sizeof(int16_t), MALLOC_CAP_SPIRAM);
    s_mic_sem = xSemaphoreCreateBinary();
    s_spk_lock = xSemaphoreCreateMutex();
    if (!s_mic || !s_spk || !s_mic_sem || !s_spk_lock) return ESP_ERR_NO_MEM;
    ESP_LOGI(TAG, "virtual mic %d Hz + speaker ready", BSP_MIC_RATE);
    return ESP_OK;
}

esp_err_t bsp_mic_start(void)
{
    if (!s_mic) return ESP_ERR_INVALID_STATE;
    LOCK();
    s_mic_r = s_mic_w = 0;
    s_mic_on = true;
    UNLOCK();
    return ESP_OK;
}

esp_err_t bsp_mic_stop(void)
{
    s_mic_on = false;
    return ESP_OK;
}

size_t bsp_mic_read(int16_t *buf, size_t samples, TickType_t timeout)
{
    if (!s_mic_on || !buf || samples == 0) return 0;
    /* like the I2S DMA: wait until `samples` are there or the timeout passes,
     * then hand out what arrived. With no audio from the panel the mic delivers
     * silence at the real sample rate. */
    TickType_t t0 = xTaskGetTickCount();
    TickType_t need = pdMS_TO_TICKS(samples * 1000 / BSP_MIC_RATE) + 1;
    for (;;) {
        LOCK();
        size_t avail = s_mic_w - s_mic_r;
        UNLOCK();
        TickType_t el = xTaskGetTickCount() - t0;
        if (avail >= samples || el >= timeout || (avail == 0 && el >= need + pdMS_TO_TICKS(150))) break;
        xSemaphoreTake(s_mic_sem, pdMS_TO_TICKS(20));
        if (!s_mic_on) return 0;
    }
    LOCK();
    size_t avail = s_mic_w - s_mic_r;
    size_t n = avail < samples ? avail : samples;
    for (size_t i = 0; i < n; i++) buf[i] = s_mic[(s_mic_r + i) % MIC_RING];
    s_mic_r += n;
    UNLOCK();
    if (n == 0) {                       /* nobody is talking: silence + mic noise */
        size_t z = samples;
        TickType_t el = xTaskGetTickCount() - t0;
        if (el < need) vTaskDelay(need - el);
        for (size_t i = 0; i < z; i++) buf[i] = (int16_t)((int)(esp_random() % 61) - 30);
        return z;
    }
    return n;
}

static void mic_push(const int16_t *pcm, size_t n)
{
    LOCK();
    if (s_mic_on) {
        for (size_t i = 0; i < n; i++) s_mic[(s_mic_w + i) % MIC_RING] = pcm[i];
        s_mic_w += n;
        if (s_mic_w - s_mic_r > MIC_RING) s_mic_r = s_mic_w - MIC_RING;   /* overrun: drop oldest */
    }
    UNLOCK();
    xSemaphoreGive(s_mic_sem);
}

esp_err_t bsp_speaker_set_volume(uint8_t pct)
{
    s_vol = pct > VOL_MAX ? VOL_MAX : pct;
    return ESP_OK;
}

uint8_t bsp_speaker_get_volume(void) { return s_vol; }

esp_err_t bsp_speaker_play_pcm(const int16_t *pcm, size_t samples, uint32_t rate)
{
    if (!pcm || samples == 0) return ESP_ERR_INVALID_ARG;
    if (rate < 8000 || rate > 48000) return ESP_ERR_INVALID_ARG;
    if (!s_spk) return ESP_ERR_INVALID_STATE;
    xSemaphoreTake(s_spk_lock, portMAX_DELAY);
    const int32_t g = (int32_t)s_vol * s_vol * 32768 / 10000;     /* same curve as the real amp path */
    size_t out_n = (size_t)((uint64_t)samples * SPK_RATE / rate);
    int64_t t0 = esp_timer_get_time();
    for (size_t o = 0; o < out_n;) {
        LOCK();
        size_t chunk = out_n - o < 1024 ? out_n - o : 1024;
        for (size_t i = 0; i < chunk; i++) {
            size_t src = (size_t)((uint64_t)(o + i) * rate / SPK_RATE);
            s_spk[(s_spk_w + i) % SPK_RING] = (int16_t)((pcm[src] * g) >> 15);
        }
        s_spk_w += chunk;
        if (s_spk_w - s_spk_r > SPK_RING) s_spk_r = s_spk_w - SPK_RING;
        s_spk_seq++;
        UNLOCK();
        o += chunk;
        /* blocking like I2S: return when the audio has been "played" */
        int64_t due = t0 + (int64_t)o * 1000000 / SPK_RATE;
        int64_t wait = due - esp_timer_get_time() - 64000;        /* keep ~64 ms queued */
        if (wait > 0) vTaskDelay(pdMS_TO_TICKS(wait / 1000) + 1);
    }
    int64_t end = t0 + (int64_t)out_n * 1000000 / SPK_RATE - esp_timer_get_time();
    if (end > 0) vTaskDelay(pdMS_TO_TICKS(end / 1000) + 1);
    xSemaphoreGive(s_spk_lock);
    return ESP_OK;
}

/* ================================================================= camera */
static uint8_t *s_cam;           /* last picture from the panel (webcam / upload) */
static size_t s_cam_len;
static uint32_t s_cam_req, s_cam_ans;
static bool s_cam_live;          /* panel answers capture requests */
static SemaphoreHandle_t s_cam_sem;

esp_err_t bsp_camera_capture_jpeg(uint16_t max_side, uint8_t quality, uint8_t **out, size_t *len)
{
    (void)max_side;
    (void)quality;
    if (!out || !len) return ESP_ERR_INVALID_ARG;
    *out = NULL;
    *len = 0;
    bsp_led_capture(true);                    /* privacy LED: always on while capturing */
    vTaskDelay(pdMS_TO_TICKS(300));           /* sensor power-up + AE settle, like the OV5640 */
    LOCK();
    uint32_t want = ++s_cam_req;
    bool live = s_cam_live;
    UNLOCK();
    if (live) {                               /* ask the panel for a fresh webcam frame */
        int64_t until = esp_timer_get_time() + 2000000;
        while (s_cam_ans < want && esp_timer_get_time() < until) xSemaphoreTake(s_cam_sem, pdMS_TO_TICKS(50));
    }
    LOCK();
    const uint8_t *src = s_cam ? s_cam : testcard_jpg_start;
    size_t n = s_cam ? s_cam_len : (size_t)(testcard_jpg_end - testcard_jpg_start);
    uint8_t *p = heap_caps_malloc(n, MALLOC_CAP_SPIRAM);
    if (p) memcpy(p, src, n);
    UNLOCK();
    bsp_led_capture(false);
    if (!p) return ESP_ERR_NO_MEM;
    *out = p;
    *len = n;
    ESP_LOGI(TAG, "capture %u bytes (%s)", (unsigned)n, s_cam ? "panel" : "test card");
    return ESP_OK;
}

/* ============================================================== power off */
void bsp_power_off(void)
{
    ESP_LOGW(TAG, "power off (ship mode) - press power or plug USB in the panel to boot");
    s_disp_on = false;
    s_led = false;
    s_off = true;
    s_power_press = false;
    bool usb0 = s_usb;
    /* BQ25186 leaves ship mode on a button press or when an adapter is plugged in */
    while (!s_power_press && !(s_usb && !usb0)) {
        if (!s_usb) usb0 = false;
        vTaskDelay(pdMS_TO_TICKS(50));
    }
    esp_restart();
}

/* ========================================================== panel server */
static esp_err_t h_index(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    return httpd_resp_send(req, emu_panel_html_start, emu_panel_html_end - emu_panel_html_start - 1);
}

static esp_err_t h_frame(httpd_req_t *req)
{
    static uint8_t out[16 + 2 * BSP_DISP_FB_SIZE];
    LOCK();
    uint32_t seq = s_frame_seq;
    memcpy(out, &seq, 4);
    out[4] = (s_disp_on && !s_off) | (eye_enabled(0) << 1) | (eye_enabled(1) << 2) | (s_led << 3) |
             (s_mic_on << 4) | (s_off << 5);
    out[5] = s_bright;
    uint16_t spk = (uint16_t)((s_spk_w - s_spk_r) / 256);
    memcpy(out + 6, &spk, 2);
    memcpy(out + 8, &s_cam_req, 4);
    memset(out + 12, 0, 4);
    memcpy(out + 16, s_ram[0], BSP_DISP_FB_SIZE);
    memcpy(out + 16 + BSP_DISP_FB_SIZE, s_ram[1], BSP_DISP_FB_SIZE);
    UNLOCK();
    httpd_resp_set_type(req, "application/octet-stream");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, (const char *)out, sizeof(out));
}

static esp_err_t h_state(httpd_req_t *req)
{
    char buf[400];
    LOCK();
    battery_tick();
    snprintf(buf, sizeof(buf),
             "{\"board\":\"%s\",\"fw\":\"%s\",\"pitch\":%.1f,\"worn\":%s,\"batt\":%.1f,\"usb\":%s,"
             "\"drain\":%s,\"temp\":%.1f,\"vol\":%u,\"mic_on\":%s,\"led\":%s,\"off\":%s,\"cam_live\":%s,"
             "\"mode\":%d,\"cfg\":[[%d,%d,%d,%d],[%d,%d,%d,%d]],\"uptime_s\":%lld}",
             BSP_BOARD_NAME, esp_app_get_description()->version, s_pitch_deg, s_worn ? "true" : "false", s_batt,
             s_usb ? "true" : "false", s_drain ? "true" : "false", s_temp, s_vol, s_mic_on ? "true" : "false",
             s_led ? "true" : "false", s_off ? "true" : "false", s_cam_live ? "true" : "false", (int)s_mode,
             s_eye_cfg[0].mirror, s_eye_cfg[0].rot, s_eye_cfg[0].dx, s_eye_cfg[0].dy, s_eye_cfg[1].mirror,
             s_eye_cfg[1].rot, s_eye_cfg[1].dx, s_eye_cfg[1].dy, esp_timer_get_time() / 1000000);
    UNLOCK();
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_sendstr(req, buf);
}

static int recv_all(httpd_req_t *req, uint8_t *buf, size_t max)
{
    size_t total = req->content_len, got = 0;
    if (total > max) return -1;
    while (got < total) {
        int r = httpd_req_recv(req, (char *)buf + got, total - got);
        if (r == HTTPD_SOCK_ERR_TIMEOUT) continue;
        if (r <= 0) return -1;
        got += r;
    }
    return (int)got;
}

static esp_err_t h_input(httpd_req_t *req)
{
    char buf[256];
    int n = recv_all(req, (uint8_t *)buf, sizeof(buf) - 1);
    if (n < 0) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "bad body");
    buf[n] = 0;
    cJSON *j = cJSON_Parse(buf);
    if (!j) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "bad json");
    cJSON *v;
    if ((v = cJSON_GetObjectItem(j, "touch")) && cJSON_IsNumber(v)) s_touch_raw = (uint8_t)v->valueint & 7;
    if ((v = cJSON_GetObjectItem(j, "gesture")) && cJSON_IsString(v)) {
        gest_req_t g = {.pad = 0};
        strlcpy(g.name, v->valuestring, sizeof(g.name));
        cJSON *p = cJSON_GetObjectItem(j, "pad"), *h = cJSON_GetObjectItem(j, "hold_ms");
        if (cJSON_IsNumber(p)) g.pad = p->valueint;
        if (cJSON_IsNumber(h)) g.hold_ms = h->valueint > 60000 ? 60000 : h->valueint;
        xQueueSend(s_gest_q, &g, 0);
    }
    LOCK();
    if ((v = cJSON_GetObjectItem(j, "pitch")) && cJSON_IsNumber(v)) s_pitch_deg = fmaxf(-80, fminf(80, (float)v->valuedouble));
    if ((v = cJSON_GetObjectItem(j, "worn")) && cJSON_IsBool(v)) s_worn = cJSON_IsTrue(v);
    if ((v = cJSON_GetObjectItem(j, "batt")) && cJSON_IsNumber(v)) { battery_tick(); s_batt = fmaxf(0, fminf(100, (float)v->valuedouble)); }
    if ((v = cJSON_GetObjectItem(j, "usb")) && cJSON_IsBool(v)) { battery_tick(); s_usb = cJSON_IsTrue(v); }
    if ((v = cJSON_GetObjectItem(j, "drain")) && cJSON_IsBool(v)) s_drain = cJSON_IsTrue(v);
    if ((v = cJSON_GetObjectItem(j, "temp")) && cJSON_IsNumber(v)) s_temp = fmaxf(-20, fminf(100, (float)v->valuedouble));
    if ((v = cJSON_GetObjectItem(j, "cam_live")) && cJSON_IsBool(v)) s_cam_live = cJSON_IsTrue(v);
    keep_save();
    UNLOCK();
    cJSON_Delete(j);
    return httpd_resp_sendstr(req, "{\"ok\":true}");
}

static esp_err_t h_mic(httpd_req_t *req)
{
    static int16_t chunk[1024];
    size_t left = req->content_len;
    while (left > 0) {
        size_t want = left < sizeof(chunk) ? left : sizeof(chunk);
        int r = httpd_req_recv(req, (char *)chunk, want);
        if (r == HTTPD_SOCK_ERR_TIMEOUT) continue;
        if (r <= 0) return ESP_FAIL;
        mic_push(chunk, (size_t)r / 2);
        left -= r;
    }
    return httpd_resp_sendstr(req, s_mic_on ? "{\"mic_on\":true}" : "{\"mic_on\":false}");
}

static esp_err_t h_camera(httpd_req_t *req)
{
    if (req->content_len < 4 || req->content_len > CAM_MAX) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "size");
    uint8_t *p = heap_caps_malloc(req->content_len, MALLOC_CAP_SPIRAM);
    if (!p) return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "no mem");
    int n = recv_all(req, p, req->content_len);
    if (n < 4 || p[0] != 0xFF || p[1] != 0xD8) { free(p); return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "not a JPEG"); }
    LOCK();
    free(s_cam);
    s_cam = p;
    s_cam_len = n;
    s_cam_ans = s_cam_req;
    UNLOCK();
    xSemaphoreGive(s_cam_sem);
    return httpd_resp_sendstr(req, "{\"ok\":true}");
}

static esp_err_t h_spk(httpd_req_t *req)
{
    static int16_t out[SPK_RATE];          /* up to 1 s per poll */
    LOCK();
    size_t n = s_spk_w - s_spk_r;
    if (n > SPK_RATE) n = SPK_RATE;
    for (size_t i = 0; i < n; i++) out[i] = s_spk[(s_spk_r + i) % SPK_RING];
    s_spk_r += n;
    UNLOCK();
    httpd_resp_set_type(req, "application/octet-stream");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, (const char *)out, n * 2);
}

static esp_err_t h_power(httpd_req_t *req)
{
    char buf[64];
    int n = recv_all(req, (uint8_t *)buf, sizeof(buf) - 1);
    if (n < 0) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "bad body");
    buf[n] = 0;
    if (strstr(buf, "reset")) {
        httpd_resp_sendstr(req, "{\"ok\":true}");
        vTaskDelay(pdMS_TO_TICKS(100));
        esp_restart();
    }
    s_power_press = true;
    return httpd_resp_sendstr(req, "{\"ok\":true}");
}

static void panel_start(void)
{
    httpd_config_t c = HTTPD_DEFAULT_CONFIG();
    c.server_port = BSP_EMU_PANEL_PORT;
    c.ctrl_port = 32790;
    c.max_uri_handlers = 10;
    c.max_open_sockets = 5;
    c.lru_purge_enable = true;
    c.stack_size = 6144;
    c.recv_wait_timeout = 10;
    httpd_handle_t h;
    if (httpd_start(&h, &c) != ESP_OK) { ESP_LOGE(TAG, "panel server failed"); return; }
    const httpd_uri_t u[] = {
        {.uri = "/", .method = HTTP_GET, .handler = h_index},
        {.uri = "/hw/frame", .method = HTTP_GET, .handler = h_frame},
        {.uri = "/hw/state", .method = HTTP_GET, .handler = h_state},
        {.uri = "/hw/input", .method = HTTP_POST, .handler = h_input},
        {.uri = "/hw/mic", .method = HTTP_POST, .handler = h_mic},
        {.uri = "/hw/camera", .method = HTTP_POST, .handler = h_camera},
        {.uri = "/hw/spk", .method = HTTP_GET, .handler = h_spk},
        {.uri = "/hw/power", .method = HTTP_POST, .handler = h_power},
    };
    for (size_t i = 0; i < sizeof(u) / sizeof(u[0]); i++) httpd_register_uri_handler(h, &u[i]);
    ESP_LOGI(TAG, "hardware panel on port %d (PC: http://localhost:%d)", BSP_EMU_PANEL_PORT, BSP_EMU_PANEL_PORT);
}

esp_err_t bsp_power_init(void) { return ESP_OK; }

esp_err_t bsp_init(void)
{
    if (s_inited) return ESP_OK;
    if (s_keep.magic == KEEP_MAGIC) { s_batt = s_keep.batt; s_usb = s_keep.usb; s_drain = s_keep.drain; }
    s_lock = xSemaphoreCreateMutex();
    s_cam_sem = xSemaphoreCreateBinary();
    if (!s_lock || !s_cam_sem) return ESP_ERR_NO_MEM;
    bsp_display_init();
    esp_err_t err = bsp_audio_init();
    if (err != ESP_OK) ESP_LOGE(TAG, "audio: %s", esp_err_to_name(err));
    bsp_input_init();
    /* the panel needs the TCP/IP stack; aiglass_sys_init() starts it before bsp_init() */
    panel_start();
    s_inited = true;
    ESP_LOGI(TAG, "board %s ready (virtual peripherals)", BSP_BOARD_NAME);
    return ESP_OK;
}
