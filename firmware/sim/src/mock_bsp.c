/* Mock BSP — aiglass_bsp.h 를 PC에서 흉내 */
#include "aiglass_bsp.h"
#include "sim.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

uint8_t g_sim_fb[1024];
bool g_sim_disp_on = true;
int g_sim_brightness = 128, g_sim_mode = 0;
int g_sim_eye_dx[2], g_sim_eye_dy[2];
volatile int g_sim_flushes;
const char *g_sim_photo = "assets/test_photo.jpg";
static uint8_t s_vol = 50;
static double s_mic_t;

esp_err_t bsp_init(void) { return ESP_OK; }
const char *bsp_board_name(void) { return "sim"; }
const bsp_caps_t *bsp_caps(void) { static bsp_caps_t c = { true, true, true, false, 3 }; return &c; }

esp_err_t bsp_display_flush(const uint8_t *fb) { memcpy(g_sim_fb, fb, 1024); g_sim_flushes++; return ESP_OK; }
esp_err_t bsp_display_set_brightness(uint8_t l) { g_sim_brightness = l > 200 ? 200 : l; return ESP_OK; }
esp_err_t bsp_display_power(bool on) { g_sim_disp_on = on; if (!on) memset(g_sim_fb, 0, 1024); g_sim_flushes++; sim_log("[bsp] display %s", on ? "ON" : "OFF"); return ESP_OK; }
bool bsp_display_is_on(void) { return g_sim_disp_on; }
esp_err_t bsp_display_set_eye(bsp_eye_t e, const bsp_eye_cfg_t *c) { g_sim_eye_dx[e] = c->dx; g_sim_eye_dy[e] = c->dy; sim_log("[bsp] eye %d dx=%d dy=%d", e, c->dx, c->dy); return ESP_OK; }
esp_err_t bsp_display_set_mode(bsp_disp_mode_t m) { g_sim_mode = (int)m; sim_log("[bsp] mode %d", m); return ESP_OK; }

esp_err_t bsp_camera_capture_jpeg(uint16_t max_side, uint8_t q, uint8_t **out, size_t *len)
{
    (void)max_side; (void)q;
    sim_log("[bsp] LED ON — capture %u px", max_side);
    usleep(250 * 1000);
    FILE *f = fopen(g_sim_photo, "rb");
    if (!f) { sim_log("[bsp] photo %s 없음", g_sim_photo); return ESP_FAIL; }
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    *out = malloc((size_t)n);
    *len = fread(*out, 1, (size_t)n, f);
    fclose(f);
    sim_log("[bsp] LED OFF — %zu bytes", *len);
    return ESP_OK;
}

esp_err_t bsp_mic_start(void) { s_mic_t = 0; sim_log("[bsp] mic start"); return ESP_OK; }
size_t bsp_mic_read(int16_t *buf, size_t n, TickType_t to)
{
    (void)to;
    usleep((useconds_t)(n * 1000000 / 16000));      /* 실시간 */
    for (size_t i = 0; i < n; i++, s_mic_t += 1.0 / 16000) {
        double env = 0.5 + 0.5 * sin(s_mic_t * 7);   /* 말소리처럼 출렁임 */
        buf[i] = (int16_t)(6000 * env * sin(2 * M_PI * 220 * s_mic_t));
    }
    return n;
}
esp_err_t bsp_mic_stop(void) { sim_log("[bsp] mic stop"); return ESP_OK; }

esp_err_t bsp_speaker_play_pcm(const int16_t *pcm, size_t n, uint32_t rate) { (void)pcm; sim_log("[bsp] play pcm %zu @%u", n, rate); return ESP_OK; }
esp_err_t bsp_speaker_play_sound(const char *name) { sim_log("[bsp] ♪ %s", name); return ESP_OK; }
esp_err_t bsp_speaker_set_volume(uint8_t p) { s_vol = p > 80 ? 80 : p; return ESP_OK; }
uint8_t bsp_speaker_get_volume(void) { return s_vol; }

bool bsp_touch_pressed(uint8_t pad) { (void)pad; return false; }
bool bsp_button_pressed(bsp_button_t b) { (void)b; return false; }
esp_err_t bsp_imu_read(float *x, float *y, float *z) { *x = 0; *y = 0; *z = 1; return ESP_OK; }

bool bsp_battery_is_estimate(void) { return getenv("AIGLASS_SIM_BATT_EST") != NULL; }   /* 게이지 없는 보드 흉내 */
int bsp_battery_percent(void) { const char *e = getenv("AIGLASS_SIM_BATT"); return e ? atoi(e) : 76; }
int bsp_battery_mv(void) { return 3900; }
bool bsp_is_charging(void) { return getenv("AIGLASS_SIM_CHARGING") != NULL; }
bool bsp_usb_powered(void) { return false; }
float bsp_temperature_c(void) { const char *e = getenv("AIGLASS_SIM_TEMP"); return e ? (float)atof(e) : 41.5f; }
esp_err_t bsp_led_capture(bool on) { (void)on; return ESP_OK; }
void bsp_power_off(void) { sim_log("[bsp] power off (ship mode)"); }
