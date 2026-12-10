#pragma once
#include <stdbool.h>
#include "esp_err.h"
#include "esp_netif.h"

esp_err_t sys_wifi_init(void);
void      sys_wifi_reload(void);         /* cfg changed */
esp_netif_t *sys_wifi_ap_netif(void);    /* created on demand */
bool      sys_wifi_sta_configured(void);
esp_err_t sys_power_init(void);
esp_err_t sys_ota_init(void);
esp_err_t sys_ota_write_begin(size_t total);
esp_err_t sys_ota_write(const void *data, size_t len);
esp_err_t sys_ota_write_end(bool reboot);
void      sys_ota_write_abort(void);
esp_err_t sys_web_server_start(bool setup_mode);
void      sys_web_server_stop(void);
esp_err_t sys_dns_start(void);
void      sys_dns_stop(void);
const char *sys_web_pin(void);
void      sys_apply_display_cfg(void);
