#!/usr/bin/env bash
# Run the real AiGlass firmware on an emulated ESP32-S3 (Espressif QEMU), no hardware needed.
#   bash tools/emulate.sh            # build board "emulator" (Docker) and run it
#   bash tools/emulate.sh --no-build # run the last build
#   bash tools/emulate.sh --reset    # erase the virtual flash first (factory state, setup mode again)
# Then open on the PC:
#   http://localhost:8081   hardware panel (both OLEDs, touch pads, head, battery, mic, camera, speaker)
#   http://localhost:8080   the glasses' own settings page (as on the real device)
# Serial console = this terminal (Ctrl-A X quits QEMU).
# The virtual flash (NVS settings, API keys, littlefs) is kept in build/emulator/qemu_flash.bin
# between runs, like a real device.
# Env: IDF_IMAGE (default espressif/idf:v5.5.6), NO_DOCKER=1 (use the IDF + qemu-xtensa in your shell),
#      PANEL_PORT (8081), WEB_PORT (8080).
set -euo pipefail
FW="$(cd "$(dirname "$0")/.." && pwd)"
IDF_IMAGE="${IDF_IMAGE:-espressif/idf:v5.5.6}"
PANEL_PORT="${PANEL_PORT:-8081}"
WEB_PORT="${WEB_PORT:-8080}"
BUILD=1 RESET=0
for a in "$@"; do
	case "$a" in
		--no-build) BUILD=0 ;;
		--reset) RESET=1 ;;
		*) echo "usage: $0 [--no-build] [--reset]" >&2; exit 2 ;;
	esac
done

# Docker publishes the ports on 127.0.0.1 only; without Docker QEMU binds 127.0.0.1 itself.
FWD_ADDR=""; [ "${NO_DOCKER:-0}" = 1 ] && FWD_ADDR=127.0.0.1

# The script that runs inside the IDF environment (Docker or local).
INNER=$(cat <<EOF
set -e
export IDF_COMPONENT_MANAGER=0
cd /project
if [ $BUILD = 1 ]; then idf.py -B build/emulator -DAIGLASS_BOARD=emulator build; fi
cd build/emulator
if [ $RESET = 1 ] || [ ! -f qemu_flash.bin ]; then
	python -m esptool --chip esp32s3 merge_bin --fill-flash-size 16MB -o qemu_flash.bin @flash_args >/dev/null
	rm -f qemu_efuse.bin
else
	# keep NVS/storage, update bootloader + partition table + app in place
	python - <<'PY'
import re
img = bytearray(open("qemu_flash.bin", "rb").read())
for line in open("flash_args").read().split("\n"):
    m = re.match(r"(0x[0-9a-fA-F]+)\s+(\S+)", line.strip())
    if m:
        data = open(m.group(2), "rb").read()
        off = int(m.group(1), 16)
        if m.group(2).endswith("ota_data_initial.bin"):
            continue          # keep the OTA slot the device is running from
        img[off:off + len(data)] = data
open("qemu_flash.bin", "wb").write(img)
PY
fi
[ -f qemu_efuse.bin ] || dd if=/dev/zero of=qemu_efuse.bin bs=1024 count=1 2>/dev/null
QEMU=\$(command -v qemu-system-xtensa || ls -d /opt/esp/tools/qemu-xtensa/*/qemu/bin/qemu-system-xtensa | head -n1)
echo
echo "  AiGlass emulator: hardware panel  http://localhost:$PANEL_PORT"
echo "                    settings page   http://localhost:$WEB_PORT"
echo "                    quit            Ctrl-A then X"
echo
exec "\$QEMU" -M esp32s3 -m 8M -nographic \\
	-drive file=qemu_flash.bin,if=mtd,format=raw \\
	-drive file=qemu_efuse.bin,if=none,format=raw,id=efuse \\
	-global driver=nvram.esp32s3.efuse,property=drive,value=efuse \\
	-global driver=esp32s3.gpio,property=strap_mode,value=0x08 \\
	-nic user,model=open_eth,hostfwd=tcp:$FWD_ADDR:$WEB_PORT-:80,hostfwd=tcp:$FWD_ADDR:$PANEL_PORT-:8081 \\
	-serial mon:stdio
EOF
)

if [ "${NO_DOCKER:-0}" = 1 ]; then
	(mkdir -p /tmp/aiglass-emu && ln -sfn "$FW" /tmp/aiglass-emu/fw && cd /tmp && bash -c "${INNER//\/project//tmp/aiglass-emu/fw}")
else
	TTY=(); [ -t 0 ] && TTY=(-it)
	docker run --rm "${TTY[@]}" -u "$(id -u):$(id -g)" -e HOME=/tmp \
		-p "127.0.0.1:$WEB_PORT:$WEB_PORT" -p "127.0.0.1:$PANEL_PORT:$PANEL_PORT" \
		-v "$FW":/project "$IDF_IMAGE" bash -c "$INNER"
fi
