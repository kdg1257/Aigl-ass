/* sys_init + glue: NVS, event loop, config -> hardware, storage, SNTP, mDNS. */
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "aiglass_bsp.h"
#include "aiglass_sys.h"
#include "sys_internal.h"
#include "esp_app_desc.h"
#include "esp_littlefs.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_pm.h"
#include "esp_system.h"
#include "sdkconfig.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "mdns.h"
#include "nvs_flash.h"

static const char *TAG = "sys";
static char s_id[5];
static bool s_time_ok, s_inited;

const char *sys_fw_version(void) { return esp_app_get_description()->version; }

const char *sys_device_id(void)
{
    if (!s_id[0]) {
        uint8_t mac[6] = {0};
        esp_read_mac(mac, ESP_MAC_WIFI_STA);
        snprintf(s_id, sizeof(s_id), "%02X%02X", mac[4], mac[5]);
    }
    return s_id;
}

bool sys_time_valid(void) { return s_time_ok; }

void sys_restart(void)
{
    ESP_LOGW(TAG, "restart");
    vTaskDelay(pdMS_TO_TICKS(300));
    esp_restart();
}

/* cfg disp.* / aud.vol -> BSP */
void sys_apply_display_cfg(void)
{
    const char *m = cfg_get_str(CFG_DISP_MODE, NULL);
    bsp_display_set_mode(!strcmp(m, "left") ? BSP_DISP_LEFT_ONLY : !strcmp(m, "right") ? BSP_DISP_RIGHT_ONLY : BSP_DISP_BINOCULAR);
    bsp_eye_cfg_t l = {
        .mirror = cfg_get_int(CFG_DISP_L_MIRROR, 0), .rot = (uint16_t)cfg_get_int(CFG_DISP_L_ROT, 0),
        .dx = (int8_t)cfg_get_int(CFG_DISP_L_DX, 0), .dy = (int8_t)cfg_get_int(CFG_DISP_L_DY, 0),
    };
    bsp_eye_cfg_t r = {
        .mirror = cfg_get_int(CFG_DISP_R_MIRROR, 0), .rot = (uint16_t)cfg_get_int(CFG_DISP_R_ROT, 0),
        .dx = (int8_t)cfg_get_int(CFG_DISP_R_DX, 0), .dy = (int8_t)cfg_get_int(CFG_DISP_R_DY, 0),
    };
    bsp_display_set_eye(BSP_EYE_LEFT, &l);
    bsp_display_set_eye(BSP_EYE_RIGHT, &r);
    bsp_display_set_brightness((uint8_t)cfg_get_int(CFG_DISP_BRIGHT, 0));
    bsp_speaker_set_volume((uint8_t)cfg_get_int(CFG_AUD_VOL, 0));
}

static void apply_tz(void)
{
    setenv("TZ", cfg_get_str(CFG_SYS_TZ, NULL), 1);
    tzset();
}

static void on_cfg(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    sys_apply_display_cfg();
    apply_tz();
    sys_wifi_reload();
}

static void on_time(struct timeval *tv)
{
    if (!s_time_ok) {
        s_time_ok = true;
        ESP_LOGI(TAG, "time synced");
        aiglass_evt_post(AIGLASS_EVT_TIME_SYNCED, 0, 0);
    }
}

static void on_ip(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    static bool once;
    if (!once) {
        once = true;
        esp_sntp_config_t c = ESP_NETIF_SNTP_DEFAULT_CONFIG_MULTIPLE(2, ESP_SNTP_SERVER_LIST("time.google.com", "pool.ntp.org"));
        c.sync_cb = on_time;
        esp_netif_sntp_init(&c);
        if (cfg_get_str(CFG_OTA_URL, "")[0]) sys_ota_check();
    }
}

static void storage_mount(void)
{
    esp_vfs_littlefs_conf_t c = {
        .base_path = "/storage",
        .partition_label = "storage",
        .format_if_mount_failed = true,
    };
    esp_err_t err = esp_vfs_littlefs_register(&c);
    if (err != ESP_OK) ESP_LOGW(TAG, "storage: %s", esp_err_to_name(err));
}

static void mdns_start(void)
{
    if (mdns_init() != ESP_OK) return;
    mdns_hostname_set("aiglass");
    char inst[24];
    snprintf(inst, sizeof(inst), "AiGlass %s", sys_device_id());
    mdns_instance_name_set(inst);
    mdns_service_add(NULL, "_http", "_tcp", 80, NULL, 0);
}

static void pm_setup(void)
{
#if CONFIG_PM_ENABLE
    esp_pm_config_t pm = {.max_freq_mhz = 240, .min_freq_mhz = 80, .light_sleep_enable = true};
    esp_err_t err = esp_pm_configure(&pm);
    if (err != ESP_OK) ESP_LOGW(TAG, "pm: %s", esp_err_to_name(err));
#endif
}

esp_err_t aiglass_sys_init(void)
{
    if (s_inited) return ESP_OK;
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_LOGW(TAG, "NVS reformat");
        nvs_flash_erase();
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);
    ESP_ERROR_CHECK(esp_netif_init());
    err = esp_event_loop_create_default();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) return err;
    ESP_ERROR_CHECK(cfg_init());

    ESP_ERROR_CHECK(bsp_init());                 /* display first: picture in < 1 s */
    sys_apply_display_cfg();
    apply_tz();
    storage_mount();

    esp_event_handler_register(AIGLASS_EVT, AIGLASS_EVT_CFG_CHANGED, on_cfg, NULL);
    esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_ip, NULL);
#if CONFIG_AIGLASS_BOARD_EMULATOR
    esp_event_handler_register(IP_EVENT, IP_EVENT_ETH_GOT_IP, on_ip, NULL);
#endif
    ESP_ERROR_CHECK(sys_wifi_init());
    mdns_start();
    sys_ota_init();
    ESP_ERROR_CHECK(sys_power_init());
    pm_setup();

    ESP_LOGI(TAG, "AiGlass OS %s on %s, id %s", sys_fw_version(), bsp_board_name(), sys_device_id());
    s_inited = true;
    if (!sys_wifi_sta_configured() || !cfg_get_int(CFG_SETUP_DONE, 0)) {
        ESP_LOGI(TAG, "not set up yet -> setup mode");
        sys_setup_start();
    }
    return ESP_OK;
}
