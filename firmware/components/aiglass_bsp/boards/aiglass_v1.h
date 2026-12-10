/* aiglass_v1 — custom PCB (ARCHITECTURE.md §4). The ONLY place with v1 pin numbers. */
#pragma once
#define BSP_BOARD_NAME          "aiglass_v1"

/* camera (DVP) — OV5640 (or OV2640) */
#define BSP_CAM_PWDN            46      /* LOW = on */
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

/* shared I2C bus = camera SCCB: LIS2DH12 0x18, MAX17048 0x36, BQ25186 0x6A, cam 0x3C/0x30 */
#define BSP_I2C_SDA             40
#define BSP_I2C_SCL             39
#define BSP_I2C_HZ              400000

/* PDM mic */
#define BSP_MIC_CLK             42
#define BSP_MIC_DATA            41

/* MAX98357A */
#define BSP_I2S_BCLK            4
#define BSP_I2S_LRCLK           5
#define BSP_I2S_DOUT            6

/* SSD1306 x2 on SPI2 */
#define BSP_SPI_SCLK            7
#define BSP_SPI_MOSI            9
#define BSP_OLED_DC             8
#define BSP_OLED_CS_L           43
#define BSP_OLED_CS_R           44
#define BSP_OLED_RST            21

/* touch pads T1..T3 = GPIO1..3, front -> back */
#define BSP_TOUCH_PADS          3
#define BSP_TOUCH_CH0           1
#define BSP_TOUCH_CH1           2
#define BSP_TOUCH_CH2           3

#define BSP_BTN_A_GPIO          (-1)
#define BSP_BTN_B_GPIO          (-1)

#define BSP_LED_CAPTURE         0       /* active LOW, strapping-safe */
#define BSP_LED_ACTIVE_LOW      1

#define BSP_HAS_IMU             1       /* LIS2DH12 */
#define BSP_HAS_FUEL_GAUGE      1       /* MAX17048 */
#define BSP_HAS_CHARGER_IC      1       /* BQ25186 */
#define BSP_IMU_ADDR            0x18
#define BSP_FUEL_ADDR           0x36
#define BSP_CHARGER_ADDR        0x6A
