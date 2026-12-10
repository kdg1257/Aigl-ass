#include <stdlib.h>
#include <string.h>
#include "aiglass_cfg.h"
#include "aiglass_events.h"
#include "cfg_table.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "nvs.h"
#include "nvs_flash.h"

static const char *TAG = "cfg";
#define NS "aiglass"

typedef struct cache_s {
    const char *key;
    char *val;
    struct cache_s *next;
} cache_t;

static nvs_handle_t s_nvs;
static SemaphoreHandle_t s_lock;
static cache_t *s_cache;
static int s_batch;
static bool s_batch_dirty;

static void changed(void)
{
    if (s_batch) { s_batch_dirty = true; return; }
    aiglass_evt_post(AIGLASS_EVT_CFG_CHANGED, 0, 0);
}

esp_err_t cfg_init(void)
{
    if (s_lock) return ESP_OK;
    s_lock = xSemaphoreCreateMutex();
    esp_err_t err = nvs_open(NS, NVS_READWRITE, &s_nvs);
    if (err != ESP_OK) ESP_LOGE(TAG, "nvs_open: %s", esp_err_to_name(err));
    return err;
}

static cache_t *cache_find(const char *key)
{
    for (cache_t *c = s_cache; c; c = c->next) if (!strcmp(c->key, key)) return c;
    return NULL;
}

const char *cfg_get_str(const char *key, const char *def)
{
    const cfg_def_t *d = cfg_table_find(key);
    const char *fallback = def ? def : (d && d->def_str ? d->def_str : "");
    if (!s_lock || !key) return fallback;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    cache_t *c = cache_find(key);
    if (!c) {
        size_t len = 0;
        char *val = NULL;
        if (nvs_get_str(s_nvs, key, NULL, &len) == ESP_OK && len > 0) {
            val = malloc(len);
            if (val && nvs_get_str(s_nvs, key, val, &len) != ESP_OK) { free(val); val = NULL; }
        }
        c = calloc(1, sizeof(*c));
        if (c) {
            c->key = d ? d->key : strdup(key);
            c->val = val;               /* NULL = not stored -> fallback */
            c->next = s_cache;
            s_cache = c;
        } else {
            free(val);
        }
    }
    const char *r = (c && c->val) ? c->val : fallback;
    xSemaphoreGive(s_lock);
    return r;
}

int32_t cfg_get_int(const char *key, int32_t def)
{
    const cfg_def_t *d = cfg_table_find(key);
    int32_t v = (d && d->type == CFG_T_INT && def == 0) ? d->def_int : def;
    if (s_lock && key) {
        int32_t stored;
        if (nvs_get_i32(s_nvs, key, &stored) == ESP_OK) v = stored;
    }
    return d ? cfg_table_clamp(d, v) : v;
}

esp_err_t cfg_set_str(const char *key, const char *value)
{
    if (!key || !value || strlen(key) > 15) return ESP_ERR_INVALID_ARG;
    const cfg_def_t *d = cfg_table_find(key);
    if (d && !cfg_table_valid_str(d, value)) return ESP_ERR_INVALID_ARG;
    if (!s_lock) return ESP_ERR_INVALID_STATE;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    esp_err_t err = nvs_set_str(s_nvs, key, value);
    if (err == ESP_OK) err = nvs_commit(s_nvs);
    if (err == ESP_OK) {
        cache_t *c = cache_find(key);
        char *dup = strdup(value);
        if (c) c->val = dup;            /* old string intentionally kept: pointers stay valid */
    }
    xSemaphoreGive(s_lock);
    if (err == ESP_OK) changed();
    return err;
}

esp_err_t cfg_set_int(const char *key, int32_t value)
{
    if (!key || strlen(key) > 15) return ESP_ERR_INVALID_ARG;
    const cfg_def_t *d = cfg_table_find(key);
    if (d && d->type != CFG_T_INT) return ESP_ERR_INVALID_ARG;
    if (d) value = cfg_table_clamp(d, value);
    if (!s_lock) return ESP_ERR_INVALID_STATE;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    esp_err_t err = nvs_set_i32(s_nvs, key, value);
    if (err == ESP_OK) err = nvs_commit(s_nvs);
    xSemaphoreGive(s_lock);
    if (err == ESP_OK) changed();
    return err;
}

esp_err_t cfg_erase(const char *key)
{
    if (!s_lock || !key) return ESP_ERR_INVALID_STATE;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    esp_err_t err = nvs_erase_key(s_nvs, key);
    if (err == ESP_ERR_NVS_NOT_FOUND) err = ESP_OK;
    if (err == ESP_OK) err = nvs_commit(s_nvs);
    cache_t *c = cache_find(key);
    if (c) c->val = NULL;
    xSemaphoreGive(s_lock);
    if (err == ESP_OK) changed();
    return err;
}

bool cfg_has(const char *key)
{
    if (!s_lock || !key) return false;
    nvs_type_t t;
    return nvs_find_key(s_nvs, key, &t) == ESP_OK;
}

esp_err_t cfg_factory_reset(void)
{
    if (!s_lock) return ESP_ERR_INVALID_STATE;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    esp_err_t err = nvs_erase_all(s_nvs);
    if (err == ESP_OK) err = nvs_commit(s_nvs);
    for (cache_t *c = s_cache; c; c = c->next) c->val = NULL;
    xSemaphoreGive(s_lock);
    if (err == ESP_OK) changed();
    return err;
}

bool cfg_is_secret(const char *key)
{
    const cfg_def_t *d = cfg_table_find(key);
    return d && d->secret;
}

void cfg_begin(void)
{
    s_batch++;
}

esp_err_t cfg_commit(void)
{
    if (s_batch > 0) s_batch--;
    if (s_batch == 0 && s_batch_dirty) {
        s_batch_dirty = false;
        aiglass_evt_post(AIGLASS_EVT_CFG_CHANGED, 0, 0);
    }
    return ESP_OK;
}
