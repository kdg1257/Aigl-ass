if(CONFIG_AIGLASS_BOARD_EMULATOR)
    # virtual peripherals for Espressif QEMU (EMULATOR.md)
    set(srcs "src/emu/bsp_emu.c" "src/disp_transform.c" "src/tone_gen.c" "src/bsp_sound.c")
    set(embed_txt "src/emu/emu_panel.html")
    set(embed_bin "src/emu/testcard.jpg")
else()
    set(srcs
        "src/bsp_power.c"
        "src/bsp_display.c"
        "src/disp_transform.c"
        "src/bsp_camera.c"
        "src/bsp_audio.c"
        "src/bsp_sound.c"
        "src/tone_gen.c"
        "src/batt_est.c"
        "src/bsp_input.c")
    set(embed_txt "")
    set(embed_bin "")
endif()

idf_component_register(
    SRCS ${srcs}
    INCLUDE_DIRS "include"
    PRIV_INCLUDE_DIRS "src"
    EMBED_TXTFILES ${embed_txt}
    EMBED_FILES ${embed_bin}
    REQUIRES esp_driver_i2c
    PRIV_REQUIRES esp_driver_gpio esp_driver_spi esp_driver_i2s esp_driver_touch_sens
                  esp_driver_tsens esp_hw_support esp32-camera
                  esp_http_server esp_timer esp_app_format json nvs_flash
)
