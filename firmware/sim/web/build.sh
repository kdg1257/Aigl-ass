#!/bin/sh
# AiGlass 브라우저 에뮬레이터 WASM 빌드 (WS4)
# 필요: clang(wasm32 타깃) + wasm-ld + wasi-libc
#   Ubuntu/Debian: sudo apt install clang lld wasi-libc libclang-rt-18-dev-wasm32
#   macOS:         brew install llvm lld wasi-libc wasi-runtimes
#                  CC="$(brew --prefix llvm)/bin/clang" WASI_SYSROOT="$(brew --prefix wasi-libc)/share/wasi-sysroot" ./build.sh
set -e
cd "$(dirname "$0")"
FW=../..
AI=$FW/components/aiglass_ai/src
CC=${CC:-clang}
SYSROOT_FLAG=""
[ -n "$WASI_SYSROOT" ] && SYSROOT_FLAG="--sysroot=$WASI_SYSROOT"
$CC --target=wasm32-wasi $SYSROOT_FLAG -O2 -std=gnu11 -Wall -Wno-unused-parameter \
  -nostartfiles -Wl,--no-entry -Wl,--allow-undefined -Wl,--export=memory \
  -Wl,--initial-memory=33554432 -Wl,--max-memory=134217728 \
  -I$FW/main/app -I$FW/main/ui -I$FW/components/hud_gfx/include -I$FW/components/aiglass_ai/include -I$AI -I../compat \
  emu_wasm.c $FW/main/app/app_sm.c $FW/main/ui/screens.c \
  $FW/components/hud_gfx/src/hud_gfx.c $FW/components/hud_gfx/fonts/font_ko12.c $FW/components/hud_gfx/fonts/font_num30.c \
  $AI/ai_claude.c $AI/ai_claude_req.c $AI/ai_json.c $AI/ai_sse.c $AI/ai_buf.c \
  -o aiglass.wasm
echo "aiglass.wasm $(wc -c < aiglass.wasm) bytes"
