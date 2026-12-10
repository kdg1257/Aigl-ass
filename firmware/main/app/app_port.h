/* 앱 OS 포트 — FreeRTOS(port/app_port_esp.c) 또는 pthread(sim) */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct app_queue app_queue_t;
app_queue_t *app_queue_new(size_t item_size, int depth);
bool     app_queue_put(app_queue_t *q, const void *item, uint32_t timeout_ms);
bool     app_queue_get(app_queue_t *q, void *item, uint32_t timeout_ms);
void     app_task(const char *name, void (*fn)(void *), void *arg, uint32_t stack, int prio, bool psram_stack);
uint32_t app_now_ms(void);
void     app_sleep_ms(uint32_t ms);
#include <time.h>
time_t   app_wall_time(void);   /* 기기: time(NULL), 시뮬레이터: 고정 시각 가능 */
