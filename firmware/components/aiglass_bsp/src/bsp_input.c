/* Raw input: capacitive touch pads, devkit buttons, LIS2DH12 accelerometer. */
#include <string.h>
#include "bsp_board.h"
#include "aiglass_bsp.h"
#include "driver/gpio.h"
#include "driver/touch_sens.h"
#include "esp_check.h"
#include "esp_log.h"

static const char *TAG = "bsp_input";

static touch_sensor_handle_t s_touch;
static touch_channel_handle_t s_chan[BSP_TOUCH_PADS];
static volatile uint32_t s_active_mask;
static const int s_chan_id[BSP_TOUCH_PADS] = {
    BSP_TOUCH_CH0,
#if BSP_TOUCH_PADS > 1
    BSP_TOUCH_CH1,
#endif
#if BSP_TOUCH_PADS > 2
    BSP_TOUCH_CH2,
#endif
};

static int pad_of_chan(int chan)
{
    for (int i = 0; i < BSP_TOUCH_PADS; i++) if (s_chan_id[i] == chan) return i;
    return -1;
}

static bool on_active(touch_sensor_handle_t h, const touch_active_event_data_t *e, void *ctx)
{
    int p = pad_of_chan((int)e->chan_id);
    if (p >= 0) s_active_mask |= 1u << p;
    return false;
}

static bool on_inactive(touch_sensor_handle_t h, const touch_inactive_event_data_t *e, void *ctx)
{
    int p = pad_of_chan((int)e->chan_id);
    if (p >= 0) s_active_mask &= ~(1u << p);
    return false;
}

static esp_err_t touch_init(void)
{
    touch_sensor_sample_config_t sample[TOUCH_SAMPLE_CFG_NUM] = {
        TOUCH_SENSOR_V2_DEFAULT_SAMPLE_CONFIG(500, TOUCH_VOLT_LIM_L_0V5, TOUCH_VOLT_LIM_H_2V2),
    };
    touch_sensor_config_t sens = TOUCH_SENSOR_DEFAULT_BASIC_CONFIG(1, sample);
    ESP_RETURN_ON_ERROR(touch_sensor_new_controller(&sens, &s_touch), TAG, "controller");

    touch_channel_config_t cc = {
        .active_thresh = {2000},            /* replaced after the first scans */
        .charge_speed = TOUCH_CHARGE_SPEED_7,
        .init_charge_volt = TOUCH_INIT_CHARGE_VOLT_DEFAULT,
    };
    for (int i = 0; i < BSP_TOUCH_PADS; i++) {
        ESP_RETURN_ON_ERROR(touch_sensor_new_channel(s_touch, s_chan_id[i], &cc, &s_chan[i]), TAG, "chan");
    }
    touch_sensor_filter_config_t filt = TOUCH_SENSOR_DEFAULT_FILTER_CONFIG();
    ESP_RETURN_ON_ERROR(touch_sensor_config_filter(s_touch, &filt), TAG, "filter");

    /* initial scans -> benchmark -> relative threshold */
    ESP_RETURN_ON_ERROR(touch_sensor_enable(s_touch), TAG, "enable");
    for (int i = 0; i < 3; i++) touch_sensor_trigger_oneshot_scanning(s_touch, 2000);
    touch_sensor_disable(s_touch);
    for (int i = 0; i < BSP_TOUCH_PADS; i++) {
        uint32_t bm[TOUCH_SAMPLE_CFG_NUM] = {0};
        touch_channel_read_data(s_chan[i], TOUCH_CHAN_DATA_TYPE_BENCHMARK, bm);
        uint32_t th = bm[0] * CONFIG_AIGLASS_TOUCH_THRESHOLD_PCT / 100;
        cc.active_thresh[0] = th ? th : 1;
        touch_sensor_reconfig_channel(s_chan[i], &cc);
        ESP_LOGI(TAG, "pad %d (T%d) benchmark %lu threshold %lu", i, s_chan_id[i],
                 (unsigned long)bm[0], (unsigned long)cc.active_thresh[0]);
    }
    touch_event_callbacks_t cbs = {.on_active = on_active, .on_inactive = on_inactive};
    ESP_RETURN_ON_ERROR(touch_sensor_register_callbacks(s_touch, &cbs, NULL), TAG, "cbs");
    ESP_RETURN_ON_ERROR(touch_sensor_enable(s_touch), TAG, "enable");
    return touch_sensor_start_continuous_scanning(s_touch);
}

bool bsp_touch_pressed(uint8_t pad)
{
    return pad < BSP_TOUCH_PADS && (s_active_mask & (1u << pad));
}

bool bsp_button_pressed(bsp_button_t btn)
{
#if BSP_BTN_A_GPIO >= 0
    int gpio = btn == BSP_BTN_A ? BSP_BTN_A_GPIO : BSP_BTN_B_GPIO;
    return gpio_get_level(gpio) == 0;
#else
    (void)btn;
    return false;
#endif
}

/* ---------------------------------------------------------------- LIS2DH12 */
#if BSP_HAS_IMU
static i2c_master_dev_handle_t s_imu;
#define LIS_WHO_AM_I 0x0F
#define LIS_CTRL1    0x20
#define LIS_CTRL4    0x23
#define LIS_OUT_X_L  0x28

static esp_err_t imu_init(void)
{
    ESP_RETURN_ON_ERROR(bsp_i2c_add(BSP_IMU_ADDR, &s_imu), TAG, "imu add");
    uint8_t id = 0;
    ESP_RETURN_ON_ERROR(bsp_i2c_read_reg(s_imu, LIS_WHO_AM_I, &id, 1), TAG, "imu id");
    if (id != 0x33) ESP_LOGW(TAG, "LIS2DH12 WHO_AM_I=0x%02x (expected 0x33)", id);
    /* 25 Hz, low-power off, XYZ on; +-2 g, high resolution, BDU */
    ESP_RETURN_ON_ERROR(bsp_i2c_write_reg(s_imu, LIS_CTRL1, 0x37), TAG, "ctrl1");
    return bsp_i2c_write_reg(s_imu, LIS_CTRL4, 0x88);
}
#endif

esp_err_t bsp_imu_read(float *x, float *y, float *z)
{
#if BSP_HAS_IMU
    if (!s_imu) return ESP_ERR_INVALID_STATE;
    uint8_t b[6];
    ESP_RETURN_ON_ERROR(bsp_i2c_read_reg(s_imu, LIS_OUT_X_L | 0x80, b, 6), TAG, "imu read");
    /* 12-bit left-justified, 1 mg/digit at +-2 g HR */
    float ax = (float)((int16_t)(b[1] << 8 | b[0]) >> 4) / 1000.0f;
    float ay = (float)((int16_t)(b[3] << 8 | b[2]) >> 4) / 1000.0f;
    float az = (float)((int16_t)(b[5] << 8 | b[4]) >> 4) / 1000.0f;
    if (x) *x = ax;
    if (y) *y = ay;
    if (z) *z = az;
    return ESP_OK;
#else
    (void)x; (void)y; (void)z;
    return ESP_ERR_NOT_SUPPORTED;
#endif
}

esp_err_t bsp_input_init(void)
{
#if BSP_BTN_A_GPIO >= 0
    gpio_config_t io = {
        .pin_bit_mask = (1ULL << BSP_BTN_A_GPIO) | (1ULL << BSP_BTN_B_GPIO),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
    };
    ESP_RETURN_ON_ERROR(gpio_config(&io), TAG, "buttons");
#endif
    esp_err_t err = touch_init();
    if (err != ESP_OK) ESP_LOGE(TAG, "touch init failed: %s", esp_err_to_name(err));
#if BSP_HAS_IMU
    esp_err_t e2 = imu_init();
    if (e2 != ESP_OK) ESP_LOGE(TAG, "IMU init failed: %s", esp_err_to_name(e2));
#endif
    return ESP_OK;   /* missing input hardware must not stop the HUD */
}
