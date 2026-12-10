/* Board, I2C bus, battery (MAX17048), charger (BQ25186), temperature, LED, power off. */
#include "bsp_board.h"
#include "aiglass_bsp.h"
#include "driver/gpio.h"
#include "driver/temperature_sensor.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_sleep.h"
#include "esp_timer.h"
#include "freertos/semphr.h"
#include "nvs.h"
#include "batt_est.h"
#include "freertos/task.h"

static const char *TAG = "bsp";

static i2c_master_bus_handle_t s_bus;
static temperature_sensor_handle_t s_temp;
static bool s_inited;

static const bsp_caps_t s_caps = {
    .has_imu = BSP_HAS_IMU,
    .has_fuel_gauge = BSP_HAS_FUEL_GAUGE,
    .has_charger_ic = BSP_HAS_CHARGER_IC,
    .has_buttons = BSP_BTN_A_GPIO >= 0,
    .touch_pads = BSP_TOUCH_PADS,
};

const char *bsp_board_name(void) { return BSP_BOARD_NAME; }
const bsp_caps_t *bsp_caps(void) { return &s_caps; }

/* ---------------------------------------------------------------- I2C */
i2c_master_bus_handle_t bsp_i2c_bus(void) { return s_bus; }

static esp_err_t i2c_init(void)
{
    i2c_master_bus_config_t c = {
        .i2c_port = BSP_I2C_PORT,
        .sda_io_num = BSP_I2C_SDA,
        .scl_io_num = BSP_I2C_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    return i2c_new_master_bus(&c, &s_bus);
}

esp_err_t bsp_i2c_add(uint8_t addr, i2c_master_dev_handle_t *out)
{
    if (!s_bus) return ESP_ERR_INVALID_STATE;
    i2c_device_config_t d = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = addr,
        .scl_speed_hz = BSP_I2C_HZ,
    };
    return i2c_master_bus_add_device(s_bus, &d, out);
}

esp_err_t bsp_i2c_read_reg(i2c_master_dev_handle_t dev, uint8_t reg, uint8_t *buf, size_t len)
{
    return i2c_master_transmit_receive(dev, &reg, 1, buf, len, 50);
}

esp_err_t bsp_i2c_write_reg(i2c_master_dev_handle_t dev, uint8_t reg, uint8_t val)
{
    uint8_t b[2] = {reg, val};
    return i2c_master_transmit(dev, b, 2, 50);
}

/* ---------------------------------------------------------------- battery */
#if BSP_HAS_FUEL_GAUGE
static i2c_master_dev_handle_t s_fuel;
#endif
#if BSP_HAS_CHARGER_IC
static i2c_master_dev_handle_t s_chg;
#define BQ_STAT0      0x00
#define BQ_STAT1      0x01
#define BQ_FLAG0      0x02
#define BQ_ICHG_CTRL  0x04
#define BQ_IC_CTRL    0x07
#define BQ_TMR_ILIM   0x08
#define BQ_SHIP_RST   0x09
static int chg_stat0(void);
#endif

/* --- estimate without a fuel gauge (MAX17048 not fitted / not answering) */
#if BSP_HAS_CHARGER_IC
static bool s_est;                       /* estimate mode */
static batt_est_t s_be;
static SemaphoreHandle_t s_be_lock;
static portMUX_TYPE s_load_mux = portMUX_INITIALIZER_UNLOCKED;
static uint32_t s_load = BSP_LOAD_DISP;  /* panels start on */
static int64_t s_load_t, s_be_t;
static double s_mas;                     /* mA*s used since the last estimate update */
static int s_be_saved = -1;

static float load_ma(uint32_t f)
{
    /* battery-side currents from the spec power budget (ARCHITECTURE.md §5) */
    float ma = 5;                                   /* standby: light sleep, IMU, Wi-Fi mostly asleep */
    if (f & BSP_LOAD_DISP) ma += 35;               /* panels + CPU awake + Wi-Fi modem sleep */
    if (f & BSP_LOAD_MIC) ma += 90;                /* recording + upload */
    if (f & BSP_LOAD_SPK) ma += 60;
    if (f & BSP_LOAD_CAM) ma += 200;
    return ma;
}

static void load_integrate_locked(int64_t now)
{
    if (s_load_t) s_mas += load_ma(s_load) * (double)(now - s_load_t) / 1e6;
    s_load_t = now;
}

void bsp_load_set(uint32_t bit, bool on)
{
    portENTER_CRITICAL(&s_load_mux);
    load_integrate_locked(esp_timer_get_time());
    s_load = on ? (s_load | bit) : (s_load & ~bit);
    portEXIT_CRITICAL(&s_load_mux);
}

static void be_save(void)
{
    nvs_handle_t h;
    if (nvs_open("aiglass_rt", NVS_READWRITE, &h) != ESP_OK) return;
    nvs_set_i8(h, "be_pct", (int8_t)s_be.shown);
    nvs_set_u16(h, "be_scale", (uint16_t)(s_be.scale * 1000));
    nvs_commit(h);
    nvs_close(h);
    s_be_saved = s_be.shown;
}

static void be_start(void)
{
    int8_t pct = -1;
    uint16_t scale = 1000;
    nvs_handle_t h;
    if (nvs_open("aiglass_rt", NVS_READONLY, &h) == ESP_OK) {
        nvs_get_i8(h, "be_pct", &pct);
        nvs_get_u16(h, "be_scale", &scale);
        nvs_close(h);
    }
    batt_est_init(&s_be, CONFIG_AIGLASS_BATT_MAH, CONFIG_AIGLASS_CHG_MA, pct, scale / 1000.0f);
    uint8_t f;
    if (bsp_i2c_read_reg(s_chg, BQ_FLAG0, &f, 1) == ESP_OK && (f & 0x02)) {   /* BUVLO_FAULT_FLAG */
        ESP_LOGW(TAG, "battery ran empty (estimate said %d %%): learning capacity", pct);
        batt_est_learn_empty(&s_be, pct);
    }
    s_be_lock = xSemaphoreCreateMutex();
    s_be_t = esp_timer_get_time();
    s_est = true;
    be_save();
    ESP_LOGW(TAG, "no fuel gauge: battery %% is estimated (start %d %%, capacity x%.2f)", s_be.shown, s_be.scale);
}

static int be_percent(void)
{
    if (!s_be_lock) return -1;
    xSemaphoreTake(s_be_lock, portMAX_DELAY);
    int64_t now = esp_timer_get_time();
    if (now - s_be_t >= 1000000) {                  /* at most one step per second */
        portENTER_CRITICAL(&s_load_mux);
        load_integrate_locked(now);
        double mas = s_mas;
        s_mas = 0;
        portEXIT_CRITICAL(&s_load_mux);
        uint32_t dt_ms = (uint32_t)((now - s_be_t) / 1000);
        s_be_t = now;
        int st0 = chg_stat0();
        uint8_t st1 = 0;
        bool ok1 = bsp_i2c_read_reg(s_chg, BQ_STAT1, &st1, 1) == ESP_OK;
        bool vin = st0 >= 0 && (st0 & 0x01);
        be_chg_t chg = st0 >= 0 ? (be_chg_t)((st0 >> 5) & 3) : BE_CHG_NONE;
        bool buvlo = ok1 && vin && (st1 & 0x40);    /* BUVLO_STAT is valid while VIN is present */
        batt_est_update(&s_be, dt_ms, (float)(mas * 1000.0 / dt_ms), chg, vin, buvlo);
        if (s_be.shown != s_be_saved) be_save();
    }
    int v = s_be.shown;
    xSemaphoreGive(s_be_lock);
    return v;
}
#else
void bsp_load_set(uint32_t bit, bool on) { (void)bit; (void)on; }
#endif

bool bsp_battery_is_estimate(void)
{
#if BSP_HAS_CHARGER_IC
    return s_est;
#else
    return false;
#endif
}

int bsp_battery_percent(void)
{
#if BSP_HAS_CHARGER_IC
    if (s_est) return be_percent();
#endif
#if BSP_HAS_FUEL_GAUGE
    uint8_t b[2];
    if (!s_fuel || bsp_i2c_read_reg(s_fuel, 0x04, b, 2) != ESP_OK) return -1;   /* SOC */
    int pct = b[0] + (b[1] >= 128 ? 1 : 0);
    return pct > 100 ? 100 : pct;
#else
    return -1;
#endif
}

int bsp_battery_mv(void)
{
#if BSP_HAS_FUEL_GAUGE
    uint8_t b[2];
    if (!s_fuel || bsp_i2c_read_reg(s_fuel, 0x02, b, 2) != ESP_OK) return -1;   /* VCELL, 78.125 uV/LSB */
    uint32_t raw = (uint32_t)b[0] << 8 | b[1];
    return (int)(raw * 78125 / 1000000);
#else
    return -1;
#endif
}

#if BSP_HAS_CHARGER_IC
static int chg_stat0(void)
{
    uint8_t v;
    if (!s_chg || bsp_i2c_read_reg(s_chg, BQ_STAT0, &v, 1) != ESP_OK) return -1;
    return v;
}
#endif

bool bsp_is_charging(void)
{
#if BSP_HAS_CHARGER_IC
    int v = chg_stat0();
    if (v < 0) return false;
    int st = (v >> 5) & 3;           /* 01 CC, 10 CV */
    return st == 1 || st == 2;
#else
    return false;
#endif
}

bool bsp_usb_powered(void)
{
#if BSP_HAS_CHARGER_IC
    int v = chg_stat0();
    return v >= 0 && (v & 0x01);     /* VIN_PGOOD_STAT */
#else
    return false;
#endif
}

#if BSP_HAS_CHARGER_IC
static esp_err_t charger_init(void)
{
    ESP_RETURN_ON_ERROR(bsp_i2c_add(BSP_CHARGER_ADDR, &s_chg), TAG, "bq add");
    uint8_t v;
    ESP_RETURN_ON_ERROR(bsp_i2c_read_reg(s_chg, BQ_TMR_ILIM, &v, 1), TAG, "bq read");
    v &= (uint8_t)~0xC0;             /* MR_LPRESS[7:6] = 00 -> 5 s long press */
    ESP_RETURN_ON_ERROR(bsp_i2c_write_reg(s_chg, BQ_TMR_ILIM, v), TAG, "bq lpress");
    /* PB_LPRESS_ACTION stays at its default 10 = ship mode, EN_PUSH = 1 */
    /* charge current: the reset value is only 10 mA. ICHG = code + 5 mA up to 35 mA,
     * then 40 mA + (code - 31) x 10 mA. CHG_DIS (bit 7) = 0. */
    int ma = CONFIG_AIGLASS_CHG_MA;
    uint8_t code = ma <= 35 ? (uint8_t)(ma - 5) : (uint8_t)(31 + (ma - 40) / 10);
    ESP_RETURN_ON_ERROR(bsp_i2c_write_reg(s_chg, BQ_ICHG_CTRL, code & 0x7F), TAG, "bq ichg");
    /* I2C watchdog: on expiry (160 s without I2C) the chip resets every register,
     * i.e. back to 10 mA charging and a 10 s button. Our settings are deliberate and
     * the 6 h safety timer stays on, so disable it (WATCHDOG_SEL = 11). */
    ESP_RETURN_ON_ERROR(bsp_i2c_read_reg(s_chg, BQ_IC_CTRL, &v, 1), TAG, "bq ic");
    ESP_RETURN_ON_ERROR(bsp_i2c_write_reg(s_chg, BQ_IC_CTRL, v | 0x03), TAG, "bq wdt");
    ESP_RETURN_ON_ERROR(bsp_i2c_read_reg(s_chg, BQ_SHIP_RST, &v, 1), TAG, "bq ship");
    v = (uint8_t)((v & ~0x18) | (0x2 << 3) | 0x01);
    return bsp_i2c_write_reg(s_chg, BQ_SHIP_RST, v & 0x1F);   /* never write REG_RST/EN_RST_SHIP here */
}
#endif

/* ---------------------------------------------------------------- misc */
float bsp_temperature_c(void)
{
    float t = 0;
    if (!s_temp || temperature_sensor_get_celsius(s_temp, &t) != ESP_OK) return -273.0f;
    return t;
}

esp_err_t bsp_led_capture(bool on)
{
    bsp_load_set(BSP_LOAD_CAM, on);          /* the LED is on exactly while the camera works */
    return gpio_set_level(BSP_LED_CAPTURE, BSP_LED_ACTIVE_LOW ? !on : on);
}

void bsp_power_off(void)
{
    ESP_LOGW(TAG, "power off");
    bsp_display_power(false);
    bsp_led_capture(false);
#if BSP_HAS_CHARGER_IC
    if (s_chg) {
        uint8_t v;
        if (bsp_i2c_read_reg(s_chg, BQ_SHIP_RST, &v, 1) == ESP_OK) {
            v = (uint8_t)((v & 0x1F) | (0x2 << 5));     /* EN_RST_SHIP = 10: ship mode */
            bsp_i2c_write_reg(s_chg, BQ_SHIP_RST, v);
        }
        /* With USB connected the charger enters ship mode only after unplug;
         * meanwhile sleep deeply and wake on USB removal is not possible, so just
         * wait here with everything off. */
        if (s_est) { xSemaphoreTake(s_be_lock, pdMS_TO_TICKS(200)); be_save(); }
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
    esp_deep_sleep_start();          /* fallback: ~10 uA, reset to wake */
#else
    /* devkit: deep sleep, wake on button A (GPIO2 is an RTC GPIO) */
    esp_sleep_enable_ext0_wakeup(BSP_BTN_A_GPIO, 0);
    while (gpio_get_level(BSP_BTN_A_GPIO) == 0) vTaskDelay(pdMS_TO_TICKS(20));  /* wait release */
    esp_deep_sleep_start();
#endif
}

esp_err_t bsp_init(void)
{
    if (s_inited) return ESP_OK;
    gpio_config_t led = {.pin_bit_mask = 1ULL << BSP_LED_CAPTURE, .mode = GPIO_MODE_OUTPUT};
    gpio_config(&led);
    bsp_led_capture(false);

    ESP_RETURN_ON_ERROR(i2c_init(), TAG, "i2c");
    ESP_RETURN_ON_ERROR(bsp_display_init(), TAG, "display");   /* first: < 1 s to first frame */
    temperature_sensor_config_t tc = TEMPERATURE_SENSOR_CONFIG_DEFAULT(-10, 80);
    if (temperature_sensor_install(&tc, &s_temp) == ESP_OK) temperature_sensor_enable(s_temp);
    bool have_gauge = false;
#if BSP_HAS_FUEL_GAUGE
    if (bsp_i2c_add(BSP_FUEL_ADDR, &s_fuel) == ESP_OK) {
        uint8_t ver[2];
        have_gauge = bsp_i2c_read_reg(s_fuel, 0x08, ver, 2) == ESP_OK;   /* VERSION */
    }
    if (!have_gauge) ESP_LOGW(TAG, "MAX17048 not answering (not fitted?)");
#endif
#if BSP_HAS_CHARGER_IC
    if (charger_init() != ESP_OK) ESP_LOGW(TAG, "BQ25186 not responding");
    else if (!have_gauge) be_start();
#endif
    (void)have_gauge;
    esp_err_t err = bsp_audio_init();
    if (err != ESP_OK) ESP_LOGE(TAG, "audio: %s", esp_err_to_name(err));
    bsp_input_init();
    s_inited = true;
    ESP_LOGI(TAG, "board %s ready", BSP_BOARD_NAME);
    return ESP_OK;
}

esp_err_t bsp_power_init(void) { return ESP_OK; }
