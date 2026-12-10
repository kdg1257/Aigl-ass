/* HUD 화면들 — 상태머신 상태를 128x64 1bpp 프레임으로 그림. 검정 배경 + 켜진 픽셀 최소 (안전 §8) */
#pragma once
#include <stdbool.h>
#include "hud_gfx.h"

typedef struct {
    bool time_valid;
    int year, mon, day, wday, hour, min, sec;   /* wday 0=일 */
    const char *fw_ver;
    const char *dev_id;
    int rssi;
} screens_env_t;

#define ANS_LINE_PITCH 12
#define ANS_LINES      5
#define ANS_WIDTH      123     /* 오른쪽 스크롤바 자리 */

void screens_render(hud_fb_t *fb, const void *sm /* app_sm_t* */, const screens_env_t *env);
int  screens_answer_pages(const char *text);
