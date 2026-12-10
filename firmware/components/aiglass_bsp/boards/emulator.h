/* emulator — virtual AiGlass v1 for Espressif QEMU (tools/emulate.sh).
 * Same capabilities as aiglass_v1 (3 touch pads, IMU, fuel gauge, charger) but
 * every peripheral is backed by src/emu/bsp_emu.c and driven from the
 * "hardware panel" web page on port 8081 (see EMULATOR.md). No pin numbers. */
#pragma once
#define BSP_BOARD_NAME          "emulator"

#define BSP_TOUCH_PADS          3
#define BSP_BTN_A_GPIO          (-1)
#define BSP_BTN_B_GPIO          (-1)

#define BSP_HAS_IMU             1
#define BSP_HAS_FUEL_GAUGE      1
#define BSP_HAS_CHARGER_IC      1

#define BSP_EMU_PANEL_PORT      8081
