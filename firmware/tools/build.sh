#!/usr/bin/env bash
# Reproducible AiGlass firmware build in Docker (espressif/idf:v5.5.6).
#   tools/build.sh                 # both boards
#   tools/build.sh devkit_xiao     # one board
#   NO_DOCKER=1 tools/build.sh     # use the ESP-IDF already in your shell (. export.sh)
# Output (dist/):
#   aiglass-<board>-<ver>.bin          full image, flash at 0x0 (web flasher / esptool)
#   aiglass-<board>-app-<ver>.bin      app only, for OTA / setup-page upload
#   web-flasher/manifest-<board>.json  ESP Web Tools manifests
set -euo pipefail
FW="$(cd "$(dirname "$0")/.." && pwd)"
IDF_IMAGE="${IDF_IMAGE:-espressif/idf:v5.5.6}"
BOARDS=("${@:-aiglass_v1 devkit_xiao}")
read -r -a BOARDS <<< "${BOARDS[*]}"
VER="$(head -n1 "$FW/version.txt")"

run() {   # run a shell snippet inside the IDF environment
	if [ "${NO_DOCKER:-0}" = 1 ]; then
		(cd "$FW" && bash -c "$1")
	else
		docker run --rm -u "$(id -u):$(id -g)" -e HOME=/tmp -e IDF_COMPONENT_MANAGER=0 \
			-v "$FW":/project -w /project "$IDF_IMAGE" bash -c "$1"
	fi
}

mkdir -p "$FW/dist"
for b in "${BOARDS[@]}"; do
	[ -f "$FW/sdkconfig.defaults.$b" ] || { echo "unknown board $b" >&2; exit 2; }
	echo "=== $b ($VER)"
	run "export IDF_COMPONENT_MANAGER=0; idf.py -B build/$b -DAIGLASS_BOARD=$b build && \
	     cd build/$b && python -m esptool --chip esp32s3 merge_bin -o ../../dist/aiglass-$b-$VER.bin @flash_args"
	cp "$FW/build/$b/aiglass.bin" "$FW/dist/aiglass-$b-app-$VER.bin"
	cat > "$FW/web-flasher/manifest-$b.json" <<JSON
{
  "name": "AiGlass OS ($b)",
  "version": "$VER",
  "new_install_prompt_erase": true,
  "builds": [
    { "chipFamily": "ESP32-S3", "parts": [ { "path": "../dist/aiglass-$b-$VER.bin", "offset": 0 } ] }
  ]
}
JSON
done
( cd "$FW/dist" && sha256sum aiglass-*-"$VER".bin > SHA256SUMS-"$VER".txt )
ls -la "$FW/dist"
echo "Flash: open web-flasher/index.html (see README) or"
echo "  python -m esptool --chip esp32s3 write_flash 0x0 dist/aiglass-<board>-$VER.bin"
