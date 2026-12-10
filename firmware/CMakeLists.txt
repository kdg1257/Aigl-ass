# AiGlass firmware (ESP-IDF v5.5.6). Owner: WS3.
#   idf.py -B build/aiglass_v1  -DAIGLASS_BOARD=aiglass_v1  build
#   idf.py -B build/devkit_xiao -DAIGLASS_BOARD=devkit_xiao build
#   idf.py -B build/emulator    -DAIGLASS_BOARD=emulator    build   (QEMU, tools/emulate.sh)
# or simply: tools/build.sh   (Docker, both boards, merged images for the web flasher)
cmake_minimum_required(VERSION 3.16)

if(NOT DEFINED AIGLASS_BOARD)
    if(DEFINED ENV{AIGLASS_BOARD})
        set(AIGLASS_BOARD $ENV{AIGLASS_BOARD})
    else()
        set(AIGLASS_BOARD aiglass_v1)
    endif()
endif()
if(NOT EXISTS "${CMAKE_CURRENT_LIST_DIR}/sdkconfig.defaults.${AIGLASS_BOARD}")
    message(FATAL_ERROR "Unknown AIGLASS_BOARD '${AIGLASS_BOARD}' (aiglass_v1 | devkit_xiao | emulator)")
endif()

set(SDKCONFIG_DEFAULTS "sdkconfig.defaults;sdkconfig.defaults.${AIGLASS_BOARD}")
set(SDKCONFIG "${CMAKE_BINARY_DIR}/sdkconfig")       # one sdkconfig per build dir / board
set(EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/third_party")
file(STRINGS "${CMAKE_CURRENT_LIST_DIR}/version.txt" PROJECT_VER LIMIT_COUNT 1)

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(aiglass)
