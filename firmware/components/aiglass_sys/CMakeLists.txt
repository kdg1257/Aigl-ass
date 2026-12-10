if(CONFIG_AIGLASS_BOARD_EMULATOR)
    # QEMU: virtual Wi-Fi + setup mode on the OpenCores Ethernet NIC (EMULATOR.md)
    set(net_srcs "src/sys_net_emu.c")
else()
    set(net_srcs "src/sys_wifi.c" "src/sys_setup.c" "src/dns_reply.c")
endif()

idf_component_register(
    SRCS
        ${net_srcs}
        "src/sys_main.c"
        "src/sys_events.c"
        "src/sys_cfg.c"
        "src/cfg_table.c"
        "src/sys_web.c"
        "src/sys_ota.c"
        "src/semver.c"
        "src/sys_power.c"
        "src/gesture.c"
        "src/headup.c"
    INCLUDE_DIRS "include"
    PRIV_INCLUDE_DIRS "src"
    EMBED_TXTFILES "web/index.html"
    REQUIRES esp_event esp_http_server
    PRIV_REQUIRES aiglass_bsp nvs_flash esp_netif esp_wifi esp_eth esp_timer esp_pm esp_app_format
                  esp_http_client esp_https_ota app_update mbedtls json lwip mdns littlefs
)
