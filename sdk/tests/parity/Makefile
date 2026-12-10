# 호스트에서 sdk_page.c 를 빌드 (ESP-IDF 불필요). HUD_DIR = WS4 hud_gfx 위치, CJSON_DIR = cJSON 소스
ROOT     ?= ../..
SDK_DIR  ?= $(ROOT)/../firmware/components/aiglass_sdk
HUD_DIR  ?= $(ROOT)/../firmware/components/hud_gfx
CJSON_DIR?= $(ROOT)/tests/third_party/cjson
HUD_SRC  := $(wildcard $(HUD_DIR)/*.c $(HUD_DIR)/src/*.c $(HUD_DIR)/fonts/*.c)
HUD_INC  := $(HUD_DIR) $(HUD_DIR)/include
CFLAGS   ?= -O2 -Wall -Wextra -Wno-unused-parameter -std=c11
dump: dump.c $(SDK_DIR)/sdk_page.c
	$(CC) $(CFLAGS) $(addprefix -I,$(SDK_DIR)/include $(SDK_DIR) $(HUD_INC) $(CJSON_DIR)) -o $@ dump.c $(SDK_DIR)/sdk_page.c $(sort $(HUD_SRC)) $(CJSON_DIR)/cJSON.c
clean:
	rm -f dump
