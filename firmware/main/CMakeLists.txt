# AiGlass 앱 (WS4): 상태머신 · HUD 화면 · 컨트롤러
idf_component_register(
    SRCS main.c app/app_sm.c app/app_ctrl.c ui/screens.c port/app_port_esp.c
    INCLUDE_DIRS . app ui
    PRIV_REQUIRES hud_gfx aiglass_ai aiglass_sdk aiglass_sys aiglass_bsp esp_timer esp_event)
