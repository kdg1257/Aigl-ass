# third_party — pinned copies of external ESP-IDF components

The AiGlass firmware builds **without the ESP Component Registry** (`IDF_COMPONENT_MANAGER=0`),
so these components are vendored here at fixed versions. The root `CMakeLists.txt` adds this
folder to `EXTRA_COMPONENT_DIRS`.

| Component | Version | Source | License |
|---|---|---|---|
| `esp32-camera` | v2.2.0 | https://github.com/espressif/esp32-camera | Apache-2.0 |
| `esp_jpeg` | 1.3.2 (idf-extra-components @ a5714cb) | https://github.com/espressif/idf-extra-components/tree/master/esp_jpeg | Apache-2.0 (TJpgDec: BSD-like) |
| `mdns` | 1.15.1 (esp-protocols tag `mdns-v1.15.1`) | https://github.com/espressif/esp-protocols/tree/master/components/mdns | Apache-2.0 |
| `littlefs` | v1.23.4 (esp_littlefs + littlefs submodule) | https://github.com/joltwallet/esp_littlefs | MIT / BSD-3 |

Removed from the copies: `.git`, examples, tests.

## Local patches
1. `esp32-camera/CMakeLists.txt`: `set(req driver esp_jpeg)` — the registry normally injects the
   `esp_jpeg` dependency; with the component manager off it must be listed explicitly.

## Updating
Run `tools/update_third_party.sh` (clones the pinned tags again and re-applies the patch),
then rebuild both boards with `tools/build.sh`.
