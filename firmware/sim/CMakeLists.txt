# AiGlass PC 시뮬레이터 + 호스트 테스트 (WS4)
#   cmake -S firmware/sim -B build-sim && cmake --build build-sim && (cd firmware/sim && ../../build-sim/aiglass_sim --shots shots)
#   ctest --test-dir build-sim
cmake_minimum_required(VERSION 3.16)
project(aiglass_sim C)
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_EXTENSIONS ON)
add_compile_options(-Wall -Wextra -Wno-unused-parameter)

set(FW ${CMAKE_CURRENT_LIST_DIR}/..)
set(AIGLASS_HOST_COMPAT_DIR ${CMAKE_CURRENT_LIST_DIR}/compat)
add_subdirectory(${FW}/components/aiglass_ai ${CMAKE_BINARY_DIR}/aiglass_ai)
add_subdirectory(${FW}/components/hud_gfx ${CMAKE_BINARY_DIR}/hud_gfx)

set(WS3_INC ${FW}/components/aiglass_bsp/include ${FW}/components/aiglass_sys/include ${FW}/components/aiglass_sdk/include)  # sdk는 헤더만 (함수는 weak → NULL)
set(APP_SRCS ${FW}/main/app/app_sm.c ${FW}/main/ui/screens.c)

# 상태머신 + 화면 (순수 로직)
add_library(aiglass_app_core STATIC ${APP_SRCS})
target_include_directories(aiglass_app_core PUBLIC ${FW}/main ${FW}/main/app ${FW}/main/ui compat)
target_link_libraries(aiglass_app_core PUBLIC hud_gfx)

find_package(PkgConfig)
pkg_check_modules(CURL libcurl)
pkg_check_modules(SDL2 sdl2)

add_executable(aiglass_sim src/sim_main.c src/mock_bsp.c src/mock_sys.c src/app_port_sim.c src/ai_port_host.c src/png.c
               ${FW}/main/app/app_ctrl.c)
target_include_directories(aiglass_sim PRIVATE src ${WS3_INC} compat ${FW}/components/aiglass_ai/src ${CURL_INCLUDE_DIRS})
target_link_libraries(aiglass_sim PRIVATE aiglass_app_core aiglass_ai ${CURL_LIBRARIES} pthread m)
if(SDL2_FOUND)
    target_compile_definitions(aiglass_sim PRIVATE AIGLASS_SIM_SDL)
    target_include_directories(aiglass_sim PRIVATE ${SDL2_INCLUDE_DIRS})
    target_link_libraries(aiglass_sim PRIVATE ${SDL2_LIBRARIES})
endif()

enable_testing()
add_executable(test_ai tests/test_ai.c tests/fake_port.c)
target_include_directories(test_ai PRIVATE tests ${FW}/components/aiglass_ai/src)
target_link_libraries(test_ai PRIVATE aiglass_ai)
add_test(NAME ai COMMAND test_ai)

add_executable(test_app tests/test_app.c)
target_include_directories(test_app PRIVATE tests)
target_link_libraries(test_app PRIVATE aiglass_app_core)
add_test(NAME app COMMAND test_app)
