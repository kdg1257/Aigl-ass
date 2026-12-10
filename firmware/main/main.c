/* AiGlass 펌웨어 진입점 (WS4) — sys 초기화 → 이벤트 연결 → 앱 시작 → OTA 확정 */
#include "aiglass_sys.h"
#include "aiglass_events.h"
#include "esp_event.h"
#include "esp_log.h"
#include "app/app_ctrl.h"
#include "aiglass_sdk.h"

static const char *TAG = "aiglass_app";

static void on_evt(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg; (void)base;
    app_ctrl_on_sys_event(id, (const aiglass_evt_data_t *)data);
}

void app_main(void)
{
    ESP_ERROR_CHECK(aiglass_sys_init());
    app_ctrl_start();
    ESP_ERROR_CHECK(sdk_start());   /* WS5 AiGlass Hub: ws://aiglass.local/sdk */
    ESP_ERROR_CHECK(esp_event_handler_register(AIGLASS_EVT, ESP_EVENT_ANY_ID, on_evt, NULL));
    sys_app_ready();
    ESP_LOGI(TAG, "AiGlass %s 시작", sys_fw_version());
}
