# aiglass_ai — Claude / STT / TTS (WS4). ESP-IDF 컴포넌트이자 호스트(sim·테스트) 라이브러리.
set(AI_SRCS
    src/ai_buf.c src/ai_json.c src/ai_sse.c src/ai_wav.c
    src/ai_claude_req.c src/ai_claude.c src/ai_stt.c src/ai_tts.c)

if(ESP_PLATFORM)
    list(TRANSFORM AI_SRCS PREPEND "${CMAKE_CURRENT_LIST_DIR}/")
    idf_component_register(
        SRCS ${AI_SRCS} port/ai_port_esp.c
        INCLUDE_DIRS include
        PRIV_INCLUDE_DIRS src
        PRIV_REQUIRES esp_http_client esp-tls mbedtls aiglass_sys aiglass_bsp)
else()
    # 호스트: 포트(ai_http_post 등)는 sim/ 또는 테스트가 제공
    list(TRANSFORM AI_SRCS PREPEND "${CMAKE_CURRENT_LIST_DIR}/")
    add_library(aiglass_ai STATIC ${AI_SRCS})
    target_include_directories(aiglass_ai PUBLIC include PRIVATE src)
    target_include_directories(aiglass_ai PUBLIC ${AIGLASS_HOST_COMPAT_DIR})
endif()
