#include "../app/app_port.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "esp_timer.h"

app_queue_t *app_queue_new(size_t item_size, int depth) { return (app_queue_t *)xQueueCreate(depth, item_size); }
static TickType_t to_ticks(uint32_t ms) { return ms == 0xFFFFFFFFu ? portMAX_DELAY : pdMS_TO_TICKS(ms); }
bool app_queue_put(app_queue_t *q, const void *item, uint32_t ms) { return xQueueSend((QueueHandle_t)q, item, to_ticks(ms)) == pdTRUE; }
bool app_queue_get(app_queue_t *q, void *item, uint32_t ms) { return xQueueReceive((QueueHandle_t)q, item, to_ticks(ms)) == pdTRUE; }

void app_task(const char *name, void (*fn)(void *), void *arg, uint32_t stack, int prio, bool psram_stack)
{
    (void)psram_stack;
    xTaskCreatePinnedToCore(fn, name, stack, arg, prio, NULL, tskNO_AFFINITY);
}

uint32_t app_now_ms(void) { return (uint32_t)(esp_timer_get_time() / 1000); }
void app_sleep_ms(uint32_t ms) { vTaskDelay(pdMS_TO_TICKS(ms)); }
time_t app_wall_time(void) { return time(NULL); }
