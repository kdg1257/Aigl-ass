/* 앱 컨트롤러: 상태머신 ↔ BSP / aiglass_sys / aiglass_ai. 기기와 시뮬레이터 공용 */
#pragma once
#include <stdint.h>
#include "app_sm.h"
#include "aiglass_events.h"

void app_ctrl_start(void);                                        /* 태스크 생성 후 즉시 리턴 */
void app_ctrl_post(app_in_t in, int32_t value, uint32_t job, const char *text);
/* aiglass_sys 이벤트 → 앱 입력 (AIGLASS_EVT 핸들러에서 호출) */
void app_ctrl_on_sys_event(int32_t id, const aiglass_evt_data_t *d);
/* 시뮬레이터/테스트용 */
const app_sm_t *app_ctrl_sm(void);
const uint8_t *app_ctrl_framebuffer(void);
