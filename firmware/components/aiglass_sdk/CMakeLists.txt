# aiglass_sdk — AiGlass Hub 펌웨어 서버 (WS5 소유)
#   ws://aiglass.local/sdk  : 외부 앱(폰/PC)이 붙는 WebSocket. 프로토콜은 sdk/PROTOCOL.md
#   sdk_page.c  페이지 모델·렌더러 (호스트 테스트와 시뮬레이터 Python 포트가 픽셀 동일)
#   sdk_core.c  플랫폼 독립 프로토콜 코어 (sdk_port_t로 하드웨어 접근)
#   sdk_esp.c   ESP-IDF 연결부 (httpd WS, 마이크/IMU/카메라/AI 태스크, NVS 토큰)
idf_component_register(
    SRCS "sdk_page.c" "sdk_core.c" "sdk_esp.c"
    INCLUDE_DIRS "include"
    PRIV_INCLUDE_DIRS "."
    REQUIRES hud_gfx json esp_event aiglass_sys
    PRIV_REQUIRES aiglass_bsp aiglass_ai esp_http_server esp_timer mbedtls freertos lwip esp_hw_support)
