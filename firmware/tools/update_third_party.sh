#!/usr/bin/env bash
# Re-vendor third_party/ at the pinned versions (see third_party/README.md).
set -euo pipefail
FW="$(cd "$(dirname "$0")/.." && pwd)"; T="$FW/third_party"; W="$(mktemp -d)"; trap 'rm -rf "$W"' EXIT
CAMERA=v2.2.0; MDNS=mdns-v1.15.1; LITTLEFS=v1.23.4; EXTRA=a5714cb
git clone -q --depth 1 -b $CAMERA https://github.com/espressif/esp32-camera "$W/cam"
git clone -q --depth 1 -b $MDNS https://github.com/espressif/esp-protocols "$W/proto"
git clone -q --depth 1 -b $LITTLEFS --recurse-submodules --shallow-submodules https://github.com/joltwallet/esp_littlefs "$W/lfs"
git clone -q --filter=blob:none https://github.com/espressif/idf-extra-components "$W/extra"
git -C "$W/extra" checkout -q $EXTRA
rm -rf "$T/esp32-camera" "$T/mdns" "$T/littlefs" "$T/esp_jpeg"
cp -a "$W/cam" "$T/esp32-camera"; cp -a "$W/proto/components/mdns" "$T/mdns"
cp -a "$W/lfs" "$T/littlefs"; cp -a "$W/extra/esp_jpeg" "$T/esp_jpeg"
find "$T" -name .git -prune -exec rm -rf {} +
rm -rf "$T"/*/.github "$T/esp32-camera/examples" "$T/esp32-camera/test" "$T/mdns/examples" "$T/mdns/tests" \
       "$T/littlefs/example" "$T"/littlefs/test* "$T/esp_jpeg/examples" "$T/esp_jpeg/test_apps"
sed -i 's/^set(req driver)$/set(req driver esp_jpeg)  # AiGlass patch: component manager disabled, esp_jpeg vendored/' \
	"$T/esp32-camera/CMakeLists.txt"
grep -q "AiGlass patch" "$T/esp32-camera/CMakeLists.txt" || { echo "patch failed" >&2; exit 1; }
echo "third_party updated"
