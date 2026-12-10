#include "aiglass_events.h"

ESP_EVENT_DEFINE_BASE(AIGLASS_EVT);

esp_err_t aiglass_evt_post(aiglass_evt_id_t id, int32_t pad, int32_t value)
{
    aiglass_evt_data_t d = {.pad = pad, .value = value};
    return esp_event_post(AIGLASS_EVT, id, &d, sizeof(d), pdMS_TO_TICKS(50));
}
