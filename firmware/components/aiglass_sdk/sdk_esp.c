/* aiglass_sdk ESP-IDF 연결부: WS3 HTTP 서버의 /sdk WebSocket, 작업 태스크(카메라·AI·효과음), 마이크·IMU 태스크,
 * NVS 토큰(cfg sdk.tok.N), 뮤텍스. 프로토콜 규칙은 전부 sdk_core.c. */
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "esp_err.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "esp_http_server.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "lwip/sockets.h"
#include "mbedtls/sha256.h"
#include "aiglass_ai.h"
#include "aiglass_bsp.h"
#include "aiglass_sdk.h"
#include "aiglass_sys.h"
#include "sdk_core.h"

static const char *TAG = "aiglass_sdk";

static httpd_handle_t     s_hd;
static SemaphoreHandle_t  s_mu;
static esp_timer_handle_t s_tick;
static QueueHandle_t      s_jobs;
static TaskHandle_t       s_mic_task, s_imu_task, s_worker;
static volatile int       s_mic_frame_ms, s_imu_hz;
static volatile bool      s_mic_run, s_imu_run;
static sdk_app_cb_t       s_cb;
static void              *s_cb_ctx;
static char               s_name[24];

#define LOCK()   xSemaphoreTakeRecursive(s_mu, portMAX_DELAY)
#define UNLOCK() xSemaphoreGiveRecursive(s_mu)

/* ── 전송: 어느 태스크에서든 httpd 태스크로 넘겨서 보냄(순서 유지) ── */
typedef struct { int fd; httpd_ws_type_t type; size_t len; uint8_t data[]; } out_t;

static void send_work(void *arg)
{
    out_t *o = arg;
    httpd_ws_frame_t f = { .final = true, .type = o->type, .payload = o->data, .len = o->len };
    if (httpd_ws_send_frame_async(s_hd, o->fd, &f) != ESP_OK) ESP_LOGD(TAG, "send to fd %d failed", o->fd);
    free(o);
}

static void queue_send(int fd, httpd_ws_type_t type, const void *p, size_t n)
{
    out_t *o = heap_caps_malloc(sizeof *o + n + 1, MALLOC_CAP_DEFAULT);
    if (!o) return;
    o->fd = fd; o->type = type; o->len = n;
    memcpy(o->data, p, n);
    o->data[n] = 0;
    if (httpd_queue_work(s_hd, send_work, o) != ESP_OK) free(o);
}

static void p_send_text(int fd, const char *s) { queue_send(fd, HTTPD_WS_TYPE_TEXT, s, strlen(s)); }
static void p_send_bin(int fd, const uint8_t *b, size_t n) { queue_send(fd, HTTPD_WS_TYPE_BINARY, b, n); }
static void p_close(int fd) { httpd_sess_trigger_close(s_hd, fd); }
static int64_t p_now(void) { return esp_timer_get_time() / 1000; }
static void p_random(uint8_t *b, size_t n) { esp_fill_random(b, n); }
static void p_sha(const uint8_t *in, size_t n, uint8_t out[32]) { mbedtls_sha256(in, n, out, 0); }

static bool p_tok_get(int slot, char *buf, size_t cap)
{
    char key[16];
    snprintf(key, sizeof key, "sdk.tok.%d", slot);
    const char *v = cfg_get_str(key, "");
    snprintf(buf, cap, "%s", v ? v : "");
    return true;
}

static void p_tok_set(int slot, const char *val)
{
    char key[16];
    snprintf(key, sizeof key, "sdk.tok.%d", slot);
    if (val && *val) cfg_set_str(key, val); else cfg_erase(key);
}

static void p_app_event(int e) { if (s_cb) s_cb((sdk_app_evt_t)e, s_cb_ctx); }

static bool s_worn = true;
static void p_device_info(cJSON *o)
{
    cJSON_AddStringToObject(o, "model", bsp_board_name());
    cJSON_AddStringToObject(o, "fw", sys_fw_version());
    cJSON_AddStringToObject(o, "name", s_name);
    cJSON_AddNumberToObject(o, "batt", bsp_battery_percent());
    cJSON_AddBoolToObject(o, "charging", bsp_is_charging());
    cJSON_AddBoolToObject(o, "worn", s_worn);
    cJSON_AddNumberToObject(o, "temp_c", (int)(bsp_temperature_c() * 10) / 10.0);
    cJSON_AddNumberToObject(o, "rssi", sys_wifi_rssi());
    cJSON_AddNumberToObject(o, "time", sys_time_valid() ? (double)time(NULL) : 0);
    cJSON_AddStringToObject(o, "lang", cfg_get_str(CFG_AI_LANG, "ko"));
    cJSON_AddStringToObject(o, "tz", cfg_get_str("sys.tz", "KST-9"));
}

/* ── 마이크 / IMU 태스크 ─────────────────────────────── */
static void mic_task(void *arg)
{
    int16_t *buf = NULL;
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        size_t n = (size_t)(16 * s_mic_frame_ms);
        buf = realloc(buf, n * sizeof *buf);
        if (!buf || bsp_mic_start() != ESP_OK) { s_mic_run = false; continue; }
        while (s_mic_run) {
            size_t got = 0;
            while (got < n && s_mic_run) got += bsp_mic_read(buf + got, n - got, pdMS_TO_TICKS(200));
            if (!s_mic_run) break;
            LOCK(); sdk_core_audio(buf, n); UNLOCK();
        }
        bsp_mic_stop();
    }
}

static bool p_mic_start(int frame_ms) { s_mic_frame_ms = frame_ms; s_mic_run = true; xTaskNotifyGive(s_mic_task); return true; }
static void p_mic_stop(void) { s_mic_run = false; }

static void imu_task(void *arg)
{
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        while (s_imu_run) {
            float ax, ay, az;
            int64_t ts;
            if (sys_imu_latest(&ax, &ay, &az, &ts) == ESP_OK) { LOCK(); sdk_core_imu(ax, ay, az); UNLOCK(); }
            vTaskDelay(pdMS_TO_TICKS(1000 / (s_imu_hz > 0 ? s_imu_hz : 10)));
        }
    }
}

static bool p_imu_start(int hz)
{
    float a, b, c; int64_t ts;
    if (sys_imu_latest(&a, &b, &c, &ts) == ESP_ERR_NOT_SUPPORTED) return false;
    s_imu_hz = hz; s_imu_run = true; xTaskNotifyGive(s_imu_task);
    return true;
}
static void p_imu_stop(void) { s_imu_run = false; }

/* ── 작업 태스크: 카메라 / AI / 효과음 (블로킹 작업) ─────── */
typedef enum { JOB_CAMERA, JOB_AI, JOB_SOUND } job_kind_t;
typedef struct { job_kind_t kind; int fd, rid, max_side, quality; bool photo; char *text; } job_t;

static bool jpeg_size(const uint8_t *j, size_t n, int *w, int *h)
{
    for (size_t i = 2; i + 9 < n;) {
        if (j[i] != 0xFF) return false;
        uint8_t m = j[i + 1];
        size_t len = (size_t)j[i + 2] << 8 | j[i + 3];
        if (m >= 0xC0 && m <= 0xC3) { *h = j[i + 5] << 8 | j[i + 6]; *w = j[i + 7] << 8 | j[i + 8]; return true; }
        i += 2 + len;
    }
    return false;
}

static esp_err_t take_photo(int max_side, int quality, uint8_t **out, size_t *len)
{
    bsp_led_capture(true);                 /* 촬영 LED·셔터음 — SDK 로 끌 수 없음 */
    bsp_speaker_play_sound("shutter");
    esp_err_t e = bsp_camera_capture_jpeg((uint16_t)max_side, (uint8_t)quality, out, len);
    vTaskDelay(pdMS_TO_TICKS(300));
    bsp_led_capture(false);
    return e;
}

typedef struct { int fd, rid; } ai_ctx_t;
static void on_ai_text(const char *chunk, void *ctx)
{
    ai_ctx_t *c = ctx;
    LOCK(); sdk_core_ai_chunk(c->fd, c->rid, chunk); UNLOCK();
}

static void worker(void *arg)
{
    job_t j;
    for (;;) {
        if (xQueueReceive(s_jobs, &j, portMAX_DELAY) != pdTRUE) continue;
        if (j.kind == JOB_SOUND) {
            if (bsp_speaker_play_sound(j.text) != ESP_OK) bsp_speaker_play_sound("ok");
        } else if (j.kind == JOB_CAMERA) {
            uint8_t *jpg = NULL; size_t len = 0; int w = 0, h = 0;
            esp_err_t e = take_photo(j.max_side, j.quality, &jpg, &len);
            if (e == ESP_OK) jpeg_size(jpg, len, &w, &h);
            LOCK(); sdk_core_camera_done(j.fd, j.rid, jpg, len, w, h, e == ESP_OK ? NULL : "internal"); UNLOCK();
            free(jpg);
        } else if (j.kind == JOB_AI) {
            uint8_t *jpg = NULL; size_t len = 0;
            char *answer = NULL;
            ai_ctx_t ctx = { j.fd, j.rid };
            esp_err_t e = sys_wifi_wait_up(5000);
            if (e == ESP_OK && j.photo) e = take_photo(1024, 12, &jpg, &len);
            if (e == ESP_OK) e = ai_claude_ask(j.text, jpg, len, on_ai_text, &ctx, &answer);
            LOCK();
            if (e == ESP_OK) sdk_core_ai_done(j.fd, j.rid, answer, NULL);
            else sdk_core_ai_done(j.fd, j.rid, ai_last_error(), e == ESP_ERR_INVALID_STATE ? "unsupported" : "internal");
            UNLOCK();
            free(answer);
            free(jpg);
        }
        free(j.text);
    }
}

static bool push_job(job_t *j)
{
    if (xQueueSend(s_jobs, j, 0) != pdTRUE) { free(j->text); return false; }
    return true;
}
static bool p_camera(int fd, int rid, int ms, int q) { job_t j = { JOB_CAMERA, fd, rid, ms, q, false, NULL }; return push_job(&j); }
static bool p_ai(int fd, int rid, const char *q, bool photo) { job_t j = { JOB_AI, fd, rid, 0, 0, photo, strdup(q) }; return j.text && push_job(&j); }
static void p_sound(const char *n) { job_t j = { JOB_SOUND, 0, 0, 0, 0, false, strdup(n) }; if (j.text) push_job(&j); }

static sdk_port_t s_port = {
    .send_text = p_send_text, .send_bin = p_send_bin, .close = p_close, .now_ms = p_now, .random = p_random,
    .sha256 = p_sha, .tok_get = p_tok_get, .tok_set = p_tok_set, .app_event = p_app_event, .device_info = p_device_info,
    .mic_start = p_mic_start, .mic_stop = p_mic_stop, .camera_capture = p_camera, .imu_start = p_imu_start,
    .imu_stop = p_imu_stop, .ai_ask = p_ai, .sound = p_sound,
};

/* ── WebSocket 핸들러 ────────────────────────────────── */
static bool private_peer(int fd)
{
    struct sockaddr_storage a;
    socklen_t l = sizeof a;
    if (getpeername(fd, (struct sockaddr *)&a, &l) != 0) return false;
    uint32_t ip;
    if (a.ss_family == AF_INET) ip = ntohl(((struct sockaddr_in *)&a)->sin_addr.s_addr);
#if CONFIG_LWIP_IPV6
    else if (a.ss_family == AF_INET6) {
        const uint8_t *b = ((struct sockaddr_in6 *)&a)->sin6_addr.s6_addr;
        if (b[0] == 0xfe && (b[1] & 0xc0) == 0x80) return true;                 /* fe80::/10 */
        static const uint8_t v4map[12] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xff, 0xff };
        if (memcmp(b, v4map, 12) != 0) return false;
        ip = (uint32_t)b[12] << 24 | b[13] << 16 | b[14] << 8 | b[15];
    }
#endif
    else return false;
    return (ip >> 24) == 10 || (ip >> 20) == 0xAC1 || (ip >> 16) == 0xC0A8 || (ip >> 16) == 0xA9FE || (ip >> 24) == 127;
}

static void sess_free(void *ctx)
{
    int fd = (int)(intptr_t)ctx;
    LOCK(); sdk_core_closed(fd); UNLOCK();
}

static esp_err_t ws_handler(httpd_req_t *req)
{
    int fd = httpd_req_to_sockfd(req);
    if (req->method == HTTP_GET) {               /* 핸드셰이크 완료 = 새 연결 */
        if (!private_peer(fd)) { ESP_LOGW(TAG, "reject non-private peer"); return ESP_FAIL; }
        LOCK(); bool ok = sdk_core_open(fd); UNLOCK();
        if (!ok) { ESP_LOGW(TAG, "too many SDK connections"); return ESP_FAIL; }
        req->sess_ctx = (void *)(intptr_t)fd;
        req->free_ctx = sess_free;
        sys_activity();
        return ESP_OK;
    }
    httpd_ws_frame_t f = { 0 };
    esp_err_t e = httpd_ws_recv_frame(req, &f, 0);
    if (e != ESP_OK) return e;
    if (f.len > 8192) return ESP_FAIL;          /* JSON ≤ 8 KiB */
    uint8_t *buf = malloc(f.len + 1);
    if (!buf) return ESP_ERR_NO_MEM;
    f.payload = buf;
    e = httpd_ws_recv_frame(req, &f, f.len);
    if (e == ESP_OK && f.type == HTTPD_WS_TYPE_TEXT) {
        buf[f.len] = 0;
        LOCK(); sdk_core_text(fd, (const char *)buf, f.len); UNLOCK();
    }
    free(buf);
    return e;
}

static void tick_cb(void *arg) { LOCK(); sdk_core_tick(); UNLOCK(); }

static void on_sys_evt(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    const aiglass_evt_data_t *d = data;
    LOCK();
    switch (id) {
    case AIGLASS_EVT_WORN: s_worn = true; sdk_core_device_status(bsp_battery_percent(), bsp_is_charging(), true); break;
    case AIGLASS_EVT_REMOVED: s_worn = false; sdk_core_device_status(bsp_battery_percent(), bsp_is_charging(), false); break;
    case AIGLASS_EVT_CHARGING: sdk_core_device_status(bsp_battery_percent(), d && d->value, s_worn); break;
    case AIGLASS_EVT_BATT_LOW: sdk_core_device_status(d ? d->value : bsp_battery_percent(), bsp_is_charging(), s_worn); break;
    case AIGLASS_EVT_BATT_CRITICAL:
    case AIGLASS_EVT_POWER_OFF_REQUEST:
    case AIGLASS_EVT_SETUP_STARTED: sdk_core_system_takeover(); break;
    default: break;
    }
    UNLOCK();
}

/* ── 공개 API ────────────────────────────────────────── */
esp_err_t sdk_start(void)
{
    if (s_hd) return ESP_OK;
    s_mu = xSemaphoreCreateRecursiveMutex();
    s_jobs = xQueueCreate(4, sizeof(job_t));
    if (!s_mu || !s_jobs) return ESP_ERR_NO_MEM;
    snprintf(s_name, sizeof s_name, "AiGlass-%s", sys_device_id());
    s_port.model = bsp_board_name();
    s_port.fw = sys_fw_version();
    s_port.name = s_name;
    s_port.caps = SDK_P_MIC | SDK_P_CAMERA | SDK_P_SOUND | SDK_P_AI | (bsp_caps()->has_imu ? SDK_P_IMU : 0);
    sdk_core_init(&s_port);
    xTaskCreate(mic_task, "sdk_mic", 4096, NULL, 6, &s_mic_task);
    xTaskCreate(imu_task, "sdk_imu", 3072, NULL, 3, &s_imu_task);
    xTaskCreate(worker, "sdk_work", 8192, NULL, 4, &s_worker);
    const esp_timer_create_args_t ta = { .callback = tick_cb, .name = "sdk_tick" };
    ESP_ERROR_CHECK(esp_timer_create(&ta, &s_tick));
    ESP_ERROR_CHECK(esp_timer_start_periodic(s_tick, 100 * 1000));
    esp_event_handler_register(AIGLASS_EVT, ESP_EVENT_ANY_ID, on_sys_evt, NULL);
    s_hd = sys_httpd();
    if (!s_hd) { ESP_LOGE(TAG, "no HTTP server"); return ESP_FAIL; }
    static const httpd_uri_t uri = { .uri = "/sdk", .method = HTTP_GET, .handler = ws_handler, .is_websocket = true };
    esp_err_t e = httpd_register_uri_handler(s_hd, &uri);
    ESP_LOGI(TAG, "AiGlass Hub SDK on ws://aiglass.local/sdk (%s)", esp_err_to_name(e));
    return e;
}

void sdk_stop(void)
{
    if (!s_hd) return;
    httpd_unregister_uri_handler(s_hd, "/sdk", HTTP_GET);
    esp_timer_stop(s_tick);
    s_hd = NULL;
}

void sdk_set_app_cb(sdk_app_cb_t cb, void *ctx) { s_cb = cb; s_cb_ctx = ctx; }

#define GUARD(ret) do { if (!s_mu) return ret; } while (0)

void sdk_foreground(bool fg) { GUARD(); LOCK(); sdk_core_foreground(fg); UNLOCK(); }

bool sdk_input(const aiglass_evt_data_t *d, aiglass_evt_id_t id)
{
    GUARD(false);
    const char *g = NULL;
    switch (id) {
    case AIGLASS_EVT_TOUCH_TAP: g = "tap"; break;
    case AIGLASS_EVT_TOUCH_DOUBLE: g = "double"; break;
    case AIGLASS_EVT_TOUCH_LONG_START: g = "long_start"; break;
    case AIGLASS_EVT_TOUCH_LONG_END: g = "long_end"; break;
    case AIGLASS_EVT_TOUCH_SWIPE_FWD: g = "swipe_fwd"; break;
    case AIGLASS_EVT_TOUCH_SWIPE_BACK: g = "swipe_back"; break;
    case AIGLASS_EVT_HEAD_UP: g = "head_up"; break;
    case AIGLASS_EVT_HEAD_DOWN: g = "head_down"; break;
    default: return false;
    }
    LOCK(); bool r = sdk_core_input(g, d ? (int)d->pad : 0); UNLOCK();
    return r;
}

void sdk_render(uint8_t *fb) { GUARD(); LOCK(); sdk_core_render((hud_fb_t *)fb); UNLOCK(); }
bool sdk_overlay(uint8_t *fb) { GUARD(false); LOCK(); bool r = sdk_core_overlay((hud_fb_t *)fb); UNLOCK(); return r; }
bool sdk_keep_awake(void) { GUARD(false); LOCK(); bool r = sdk_core_keep_awake(); UNLOCK(); return r; }
int sdk_app_count(void) { GUARD(0); LOCK(); int n = sdk_core_app_count(); UNLOCK(); return n; }
const char *sdk_app_name(int i) { GUARD(""); LOCK(); const char *s = sdk_core_app_name(i); UNLOCK(); return s; }
void sdk_launch(int i) { GUARD(); LOCK(); sdk_core_launch(i); UNLOCK(); }
const char *sdk_widget_text(int slot) { GUARD(NULL); LOCK(); const char *s = sdk_core_widget_text(slot); UNLOCK(); return s; }
