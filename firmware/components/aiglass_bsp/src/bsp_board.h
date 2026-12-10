/* internal: board selection + shared helpers */
#pragma once
#include "sdkconfig.h"
#if defined(CONFIG_AIGLASS_BOARD_EMULATOR)
#include "../boards/emulator.h"
#elif defined(CONFIG_AIGLASS_BOARD_DEVKIT_XIAO)
#include "../boards/devkit_xiao.h"
#elif defined(CONFIG_AIGLASS_BOARD_AIGLASS_V1)
#include "../boards/aiglass_v1.h"
#else
#error "No AiGlass board selected (Kconfig AIGLASS_BOARD)"
#endif

#if !defined(CONFIG_AIGLASS_BOARD_EMULATOR)
#include "driver/i2c_master.h"
#include "esp_err.h"

#define BSP_I2C_PORT 0

i2c_master_bus_handle_t bsp_i2c_bus(void);
/* register helpers for 8-bit register devices (create handle lazily) */
esp_err_t bsp_i2c_add(uint8_t addr, i2c_master_dev_handle_t *out);
esp_err_t bsp_i2c_read_reg(i2c_master_dev_handle_t dev, uint8_t reg, uint8_t *buf, size_t len);
esp_err_t bsp_i2c_write_reg(i2c_master_dev_handle_t dev, uint8_t reg, uint8_t val);

/* what is switched on, for the battery estimate when no fuel gauge answers */
enum { BSP_LOAD_DISP = 1, BSP_LOAD_MIC = 2, BSP_LOAD_SPK = 4, BSP_LOAD_CAM = 8 };
void bsp_load_set(uint32_t bit, bool on);

#endif
#include "esp_err.h"

esp_err_t bsp_display_init(void);
esp_err_t bsp_audio_init(void);
esp_err_t bsp_input_init(void);
esp_err_t bsp_power_init(void);
