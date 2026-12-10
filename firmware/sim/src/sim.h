#pragma once
#include <stdbool.h>
#include <stdint.h>
/* 시뮬레이터 공용 상태 */
extern uint8_t g_sim_fb[1024];       /* bsp_display_flush 로 받은 마지막 프레임 */
extern bool    g_sim_disp_on;
extern int     g_sim_brightness;
extern int     g_sim_mode;            /* 0 양안 1 왼 2 오 */
extern int     g_sim_eye_dx[2], g_sim_eye_dy[2];
extern volatile int g_sim_flushes;
extern bool    g_sim_fake_ai;
extern const char *g_sim_photo;
extern bool    g_sim_quiet;
void sim_cfg_load_file(const char *path);
void sim_log(const char *fmt, ...);
int  sim_png_write(const char *path, const uint8_t *fb, int scale, bool binocular_sheet);
