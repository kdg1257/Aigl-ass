/* Dual SSD1306 128x64 over one SPI bus (shared SCLK/MOSI/DC/RST, CS_L / CS_R). */
#include <string.h>
#include "bsp_board.h"
#include "aiglass_bsp.h"
#include "disp_transform.h"
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

static const char *TAG = "bsp_disp";

#define DISP_HOST SPI2_HOST
#define BRIGHT_MAX 200

typedef struct {
    spi_device_handle_t dev;
    dt_cfg_t cfg;
    bool awake;
} eye_t;

static eye_t s_eye[2];
static SemaphoreHandle_t s_lock;
static uint8_t *s_tx;          /* DMA-capable transformed frame */
static uint8_t s_last[BSP_DISP_FB_SIZE];
static bool s_have_last;
static bool s_on = true;
static uint8_t s_bright = 128;
static bsp_disp_mode_t s_mode = BSP_DISP_BINOCULAR;

/* DC level travels in transaction->user */
static void IRAM_ATTR pre_cb(spi_transaction_t *t)
{
    gpio_set_level(BSP_OLED_DC, (int)(intptr_t)t->user);
}

static esp_err_t send(eye_t *e, bool data, const uint8_t *buf, size_t len)
{
    spi_transaction_t t = {
        .length = len * 8,
        .tx_buffer = buf,
        .user = (void *)(intptr_t)(data ? 1 : 0),
    };
    return spi_device_polling_transmit(e->dev, &t);
}

static esp_err_t cmd(eye_t *e, const uint8_t *c, size_t n) { return send(e, false, c, n); }

static esp_err_t panel_init(eye_t *e)
{
    /* SSD1306 bare panel, internal charge pump, page addressing via 0x21/0x22 window.
     * Segment remap / COM scan are fixed (A1 / C8 = normal orientation for these
     * panels); mirror/rotate are done in software so both eyes share one path. */
    static const uint8_t init[] = {
        0xAE,             /* display off */
        0xD5, 0x80,       /* clock div */
        0xA8, 0x3F,       /* multiplex 64 */
        0xD3, 0x00,       /* offset */
        0x40,             /* start line 0 */
        0x8D, 0x14,       /* charge pump on */
        0x20, 0x00,       /* horizontal addressing */
        0xA1,             /* segment remap */
        0xC8,             /* COM scan dec */
        0xDA, 0x12,       /* COM pins */
        0x81, 0x80,       /* contrast */
        0xD9, 0xF1,       /* pre-charge */
        0xDB, 0x40,       /* VCOMH */
        0xA4,             /* resume from RAM */
        0xA6,             /* normal (not inverted) */
        0x2E,             /* no scroll */
    };
    esp_err_t err = cmd(e, init, sizeof(init));
    if (err == ESP_OK) {
        uint8_t c[] = {0x81, s_bright};
        err = cmd(e, c, sizeof(c));
    }
    return err;
}

static esp_err_t eye_sleep(eye_t *e, bool sleep)
{
    uint8_t c = sleep ? 0xAE : 0xAF;
    esp_err_t err = cmd(e, &c, 1);
    if (err == ESP_OK) e->awake = !sleep;
    return err;
}

static bool eye_enabled(int i)
{
    if (s_mode == BSP_DISP_LEFT_ONLY) return i == BSP_EYE_LEFT;
    if (s_mode == BSP_DISP_RIGHT_ONLY) return i == BSP_EYE_RIGHT;
    return true;
}

static esp_err_t push(int i, const uint8_t *fb)
{
    eye_t *e = &s_eye[i];
    static const uint8_t win[] = {0x21, 0, 127, 0x22, 0, 7};
    dt_transform(fb, s_tx, &e->cfg);
    esp_err_t err = cmd(e, win, sizeof(win));
    if (err == ESP_OK) err = send(e, true, s_tx, BSP_DISP_FB_SIZE);
    return err;
}

/* apply on/off + mode to the panels (lock held) */
static void apply_power(void)
{
    for (int i = 0; i < 2; i++) {
        bool want = s_on && eye_enabled(i);
        if (want != s_eye[i].awake) eye_sleep(&s_eye[i], !want);
    }
}

esp_err_t bsp_display_init(void)
{
    if (s_lock) return ESP_OK;
    s_lock = xSemaphoreCreateMutex();
    s_tx = heap_caps_malloc(BSP_DISP_FB_SIZE, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    if (!s_lock || !s_tx) return ESP_ERR_NO_MEM;

    gpio_config_t io = {.pin_bit_mask = 1ULL << BSP_OLED_DC, .mode = GPIO_MODE_OUTPUT};
    ESP_ERROR_CHECK(gpio_config(&io));
#if BSP_OLED_RST >= 0
    /* shared reset: pulse once for both panels */
    io.pin_bit_mask = 1ULL << BSP_OLED_RST;
    ESP_ERROR_CHECK(gpio_config(&io));
    gpio_set_level(BSP_OLED_RST, 0);
    vTaskDelay(pdMS_TO_TICKS(2));
    gpio_set_level(BSP_OLED_RST, 1);
    vTaskDelay(pdMS_TO_TICKS(2));
#endif

    spi_bus_config_t bus = {
        .sclk_io_num = BSP_SPI_SCLK,
        .mosi_io_num = BSP_SPI_MOSI,
        .miso_io_num = -1,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = BSP_DISP_FB_SIZE + 16,
    };
    esp_err_t err = spi_bus_initialize(DISP_HOST, &bus, SPI_DMA_CH_AUTO);
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) return err;

    const int cs[2] = {BSP_OLED_CS_L, BSP_OLED_CS_R};
    for (int i = 0; i < 2; i++) {
        spi_device_interface_config_t dc = {
            .clock_speed_hz = CONFIG_AIGLASS_DISP_SPI_HZ,
            .mode = 0,
            .spics_io_num = cs[i],
            .queue_size = 2,
            .pre_cb = pre_cb,
        };
        ESP_ERROR_CHECK(spi_bus_add_device(DISP_HOST, &dc, &s_eye[i].dev));
        s_eye[i].cfg = (dt_cfg_t){.mirror = (i == BSP_EYE_LEFT), .rot = 0};   /* spec v1.7: L mirrored, R not */
        err = panel_init(&s_eye[i]);
        if (err != ESP_OK) ESP_LOGW(TAG, "panel %d init: %s", i, esp_err_to_name(err));
    }
    /* clear RAM before turning on (no garbage flash) */
    memset(s_last, 0, sizeof(s_last));
    for (int i = 0; i < 2; i++) push(i, s_last);
    xSemaphoreTake(s_lock, portMAX_DELAY);
    apply_power();
    xSemaphoreGive(s_lock);
    ESP_LOGI(TAG, "2x SSD1306 @ %d Hz", CONFIG_AIGLASS_DISP_SPI_HZ);
    return ESP_OK;
}

esp_err_t bsp_display_flush(const uint8_t *fb)
{
    if (!fb) return ESP_ERR_INVALID_ARG;
    if (!s_lock) return ESP_ERR_INVALID_STATE;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    memcpy(s_last, fb, BSP_DISP_FB_SIZE);
    s_have_last = true;
    esp_err_t err = ESP_OK;
    for (int i = 0; i < 2; i++) {
        if (!eye_enabled(i)) continue;
        esp_err_t e = push(i, fb);
        if (e != ESP_OK) err = e;
    }
    xSemaphoreGive(s_lock);
    return err;
}

esp_err_t bsp_display_set_brightness(uint8_t level)
{
    if (level > BRIGHT_MAX) level = BRIGHT_MAX;
    if (!s_lock) { s_bright = level; return ESP_OK; }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_bright = level;
    uint8_t c[] = {0x81, level};
    esp_err_t err = ESP_OK;
    for (int i = 0; i < 2; i++) {
        esp_err_t e = cmd(&s_eye[i], c, sizeof(c));
        if (e != ESP_OK) err = e;
    }
    xSemaphoreGive(s_lock);
    return err;
}

esp_err_t bsp_display_power(bool on)
{
    if (!s_lock) return ESP_ERR_INVALID_STATE;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_on = on;
    bsp_load_set(BSP_LOAD_DISP, on);
    apply_power();
    xSemaphoreGive(s_lock);
    return ESP_OK;
}

bool bsp_display_is_on(void) { return s_on; }

static esp_err_t redraw_locked_then_unlock(void)
{
    esp_err_t err = ESP_OK;
    if (s_have_last) {
        for (int i = 0; i < 2; i++) {
            if (eye_enabled(i)) {
                esp_err_t e = push(i, s_last);
                if (e != ESP_OK) err = e;
            }
        }
    }
    xSemaphoreGive(s_lock);
    return err;
}

esp_err_t bsp_display_set_eye(bsp_eye_t eye, const bsp_eye_cfg_t *cfg)
{
    if (!cfg || eye > BSP_EYE_RIGHT) return ESP_ERR_INVALID_ARG;
    dt_cfg_t c = {
        .mirror = cfg->mirror,
        .rot = cfg->rot == 180 ? 180 : 0,
        .dx = dt_clamp_offset(cfg->dx),
        .dy = dt_clamp_offset(cfg->dy),
    };
    if (!s_lock) { s_eye[eye].cfg = c; return ESP_OK; }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_eye[eye].cfg = c;
    return redraw_locked_then_unlock();
}

esp_err_t bsp_display_set_mode(bsp_disp_mode_t mode)
{
    if (mode > BSP_DISP_RIGHT_ONLY) return ESP_ERR_INVALID_ARG;
    if (!s_lock) { s_mode = mode; return ESP_OK; }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_mode = mode;
    apply_power();
    return redraw_locked_then_unlock();
}
