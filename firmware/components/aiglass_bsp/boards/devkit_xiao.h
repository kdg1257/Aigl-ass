/* devkit_xiao — Seeed XIAO ESP32S3 Sense + modules (ARCHITECTURE.md §2.3, §4).
 * Pins D0..D10 = GPIO 1,2,3,4,5,6,43,44,7,8,9. Do not insert a microSD card
 * (GPIO7/8/9/21 are shared with the Sense board's SD slot). */
#pragma once
#define BSP_BOARD_NAME          "devkit_xiao"

/* camera on the Sense board (OV2640 / OV3660 / OV5640 module) */
#define BSP_CAM_PWDN            (-1)
#define BSP_CAM_RESET           (-1)
#define BSP_CAM_XCLK            10
#define BSP_CAM_PCLK            13
#define BSP_CAM_VSYNC           38
#define BSP_CAM_HREF            47
#define BSP_CAM_D0              15
#define BSP_CAM_D1              17
#define BSP_CAM_D2              18
#define BSP_CAM_D3              16
#define BSP_CAM_D4              14
#define BSP_CAM_D5              12
#define BSP_CAM_D6              11
#define BSP_CAM_D7              48

/* I2C = camera SCCB only (no free pins for IMU / fuel gauge) */
#define BSP_I2C_SDA             40
#define BSP_I2C_SCL             39
#define BSP_I2C_HZ              100000

#define BSP_MIC_CLK             42
#define BSP_MIC_DATA            41

#define BSP_I2S_BCLK            4       /* D3 */
#define BSP_I2S_LRCLK           5       /* D4 */
#define BSP_I2S_DOUT            6       /* D5 */

#define BSP_SPI_SCLK            7       /* D8 */
#define BSP_SPI_MOSI            9       /* D10 */
#define BSP_OLED_DC             8       /* D9 */
#define BSP_OLED_CS_L           43      /* D6 */
#define BSP_OLED_CS_R           44      /* D7 */
#define BSP_OLED_RST            (-1)    /* RC reset on the modules */

#define BSP_TOUCH_PADS          1
#define BSP_TOUCH_CH0           1       /* D0 = T1 */

#define BSP_BTN_A_GPIO          2       /* D1, talk (to GND, internal pull-up) */
#define BSP_BTN_B_GPIO          3       /* D2, photo */

#define BSP_LED_CAPTURE         21      /* XIAO user LED, active LOW */
#define BSP_LED_ACTIVE_LOW      1

#define BSP_HAS_IMU             0
#define BSP_HAS_FUEL_GAUGE      0
#define BSP_HAS_CHARGER_IC      0
