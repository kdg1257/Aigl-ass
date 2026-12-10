/* Camera: esp32-camera on the shared I2C bus (SCCB reuses BSP_I2C_PORT). */
#include <stdlib.h>
#include <string.h>
#include "bsp_board.h"
#include "aiglass_bsp.h"
#include "driver/gpio.h"
#include "esp_camera.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

static const char *TAG = "bsp_cam";
static SemaphoreHandle_t s_cam_lock;

typedef struct { uint16_t w; framesize_t fs; } fs_map_t;
static const fs_map_t FS[] = {
    {320, FRAMESIZE_QVGA}, {480, FRAMESIZE_HVGA}, {640, FRAMESIZE_VGA},
    {800, FRAMESIZE_SVGA}, {1024, FRAMESIZE_XGA}, {1280, FRAMESIZE_HD},
    {1600, FRAMESIZE_UXGA},
};

framesize_t bsp_cam_pick_framesize(uint16_t max_side)
{
    framesize_t fs = FS[0].fs;
    for (size_t i = 0; i < sizeof(FS) / sizeof(FS[0]); i++) {
        if (FS[i].w <= max_side) fs = FS[i].fs;
    }
    return fs;
}

/* 1..100 (higher better) -> esp32-camera 4..63 (lower better) */
int bsp_cam_map_quality(uint8_t q)
{
    if (q < 1) q = 1;
    if (q > 100) q = 100;
    int v = 63 - (q * 59) / 100;
    return v < 4 ? 4 : v;
}

static esp_err_t cam_on(framesize_t fs, int quality)
{
#if BSP_CAM_PWDN >= 0
    gpio_set_level(BSP_CAM_PWDN, 0);
    vTaskDelay(pdMS_TO_TICKS(5));
#endif
    camera_config_t c = {
        .pin_pwdn = BSP_CAM_PWDN,
        .pin_reset = BSP_CAM_RESET,
        .pin_xclk = BSP_CAM_XCLK,
        .pin_sccb_sda = -1,                 /* reuse the BSP I2C bus */
        .pin_sccb_scl = -1,
        .sccb_i2c_port = BSP_I2C_PORT,
        .pin_d7 = BSP_CAM_D7, .pin_d6 = BSP_CAM_D6, .pin_d5 = BSP_CAM_D5, .pin_d4 = BSP_CAM_D4,
        .pin_d3 = BSP_CAM_D3, .pin_d2 = BSP_CAM_D2, .pin_d1 = BSP_CAM_D1, .pin_d0 = BSP_CAM_D0,
        .pin_vsync = BSP_CAM_VSYNC,
        .pin_href = BSP_CAM_HREF,
        .pin_pclk = BSP_CAM_PCLK,
        .xclk_freq_hz = 20000000,
        .ledc_timer = LEDC_TIMER_0,
        .ledc_channel = LEDC_CHANNEL_0,
        .pixel_format = PIXFORMAT_JPEG,
        .frame_size = fs,
        .jpeg_quality = quality,
        .fb_count = 1,
        .fb_location = CAMERA_FB_IN_PSRAM,
        .grab_mode = CAMERA_GRAB_LATEST,
    };
    return esp_camera_init(&c);
}

static void cam_off(void)
{
    esp_camera_deinit();
#if BSP_CAM_PWDN >= 0
    gpio_set_level(BSP_CAM_PWDN, 1);
#endif
}

esp_err_t bsp_camera_capture_jpeg(uint16_t max_side, uint8_t quality, uint8_t **out, size_t *len)
{
    if (!out || !len) return ESP_ERR_INVALID_ARG;
    *out = NULL;
    *len = 0;
    if (!s_cam_lock) {
        s_cam_lock = xSemaphoreCreateMutex();
#if BSP_CAM_PWDN >= 0
        gpio_config_t io = {.pin_bit_mask = 1ULL << BSP_CAM_PWDN, .mode = GPIO_MODE_OUTPUT};
        gpio_config(&io);
#endif
    }
    xSemaphoreTake(s_cam_lock, portMAX_DELAY);

    bsp_led_capture(true);                  /* privacy LED: always on while capturing */
    esp_err_t err = cam_on(bsp_cam_pick_framesize(max_side), bsp_cam_map_quality(quality));
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "camera init: %s", esp_err_to_name(err));
        goto done;
    }
    sensor_t *s = esp_camera_sensor_get();
    if (s && s->id.PID == OV5640_PID) {
        s->set_vflip(s, 1);                 /* module orientation in the pod (WS2) */
    }
    /* let auto exposure settle: drop the first frames */
    for (int i = 0; i < 3; i++) {
        camera_fb_t *fb = esp_camera_fb_get();
        if (fb) esp_camera_fb_return(fb);
    }
    camera_fb_t *fb = esp_camera_fb_get();
    if (!fb || fb->format != PIXFORMAT_JPEG || fb->len == 0) {
        if (fb) esp_camera_fb_return(fb);
        err = ESP_FAIL;
        goto done_off;
    }
    uint8_t *buf = heap_caps_malloc(fb->len, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!buf) buf = malloc(fb->len);
    if (!buf) {
        esp_camera_fb_return(fb);
        err = ESP_ERR_NO_MEM;
        goto done_off;
    }
    memcpy(buf, fb->buf, fb->len);
    *out = buf;
    *len = fb->len;
    ESP_LOGI(TAG, "jpeg %ux%u %u bytes", fb->width, fb->height, (unsigned)fb->len);
    esp_camera_fb_return(fb);
done_off:
    cam_off();
done:
    bsp_led_capture(false);
    xSemaphoreGive(s_cam_lock);
    return err;
}
