# Host tests for aiglass_bsp / aiglass_sys pure-C modules:  make -C host_tests/platform
FW := ../..
SYS := $(FW)/components/aiglass_sys/src
BSP := $(FW)/components/aiglass_bsp/src
SRC := test_platform.c $(SYS)/gesture.c $(SYS)/headup.c $(SYS)/cfg_table.c $(SYS)/dns_reply.c \
       $(SYS)/semver.c $(BSP)/disp_transform.c $(BSP)/tone_gen.c $(BSP)/batt_est.c
CFLAGS ?= -std=c11 -O1 -g -Wall -Wextra -Werror -Wno-unused-parameter -fsanitize=address,undefined
run: test_platform
	./test_platform
test_platform: $(SRC)
	$(CC) $(CFLAGS) -I$(SYS) -I$(BSP) -o $@ $(SRC) -lm
clean:
	rm -f test_platform
.PHONY: run clean
