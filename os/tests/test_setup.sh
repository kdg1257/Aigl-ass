#!/bin/bash
# Tests patch_config_txt from scripts/aiglass-setup.sh on a stock Pi OS config.txt.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT
mkdir -p "$T/boot/firmware"
cat > "$T/boot/firmware/config.txt" <<'CFG'
# For more options and information see
# http://rptl.io/configtxt
#dtparam=i2c_arm=on
#dtparam=spi=on

# Enable audio (loads snd_bcm2835)
dtparam=audio=on

camera_auto_detect=1
display_auto_detect=1
auto_initramfs=1
dtoverlay=vc4-kms-v3d
max_framebuffers=2
disable_fw_kms_setup=1
arm_64bit=1
disable_overscan=1
arm_boost=1

[cm4]
otg_mode=1

[cm5]
dtoverlay=dwc2,dr_mode=host

[all]

CFG
export AIGLASS_ROOT="$T"
# shellcheck source=../scripts/aiglass-setup.sh
. "$HERE/../scripts/aiglass-setup.sh"
patch_config_txt
cp "$T/boot/firmware/config.txt" "$T/once"
patch_config_txt   # idempotent
diff -u "$T/once" "$T/boot/firmware/config.txt"
f="$T/boot/firmware/config.txt"
grep -q '^#dtparam=audio=on' "$f"
! grep -q '^dtparam=audio=on' "$f"
[ "$(grep -c '^# >>> aiglass' "$f")" = 1 ]
for l in dtparam=spi=on dtparam=i2c_arm=on dtparam=audio=off dtoverlay=googlevoicehat-soundcard \
	camera_auto_detect=1 gpu_mem=64 disable_splash=1 boot_delay=0 dtoverlay=disable-bt; do
	grep -qx "$l" "$f" || { echo "missing $l"; exit 1; }
done
# our block must come after [cm5] and start with [all]
awk '/^# >>> aiglass/{getline; if ($0 != "[all]") exit 1; ok=1} END{exit !ok}' "$f"
echo "--- resulting config.txt tail"; tail -14 "$f"
echo "test_setup.sh: OK"
