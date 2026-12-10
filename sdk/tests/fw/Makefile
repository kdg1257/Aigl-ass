ROOT     ?= ../..
SDK_DIR  ?= $(ROOT)/../firmware/components/aiglass_sdk
HUD_DIR  ?= $(ROOT)/../firmware/components/hud_gfx
CJSON_DIR?= $(ROOT)/tests/third_party/cjson
HUD_SRC  := $(sort $(wildcard $(HUD_DIR)/src/*.c $(HUD_DIR)/*.c $(HUD_DIR)/fonts/*.c))
CFLAGS   ?= -O1 -g -Wall -Wextra -Wno-unused-parameter -std=c11 -fsanitize=address,undefined -DSDK_TESTING
test_core: test_core.c $(SDK_DIR)/sdk_core.c $(SDK_DIR)/sdk_page.c
	$(CC) $(CFLAGS) -I$(SDK_DIR)/include -I$(SDK_DIR) -I$(HUD_DIR) -I$(HUD_DIR)/include -I$(CJSON_DIR) -o $@ $^ $(HUD_SRC) $(CJSON_DIR)/cJSON.c
run: test_core
	./test_core
clean:
	rm -f test_core
