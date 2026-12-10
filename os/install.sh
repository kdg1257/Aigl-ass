#!/bin/bash
# Install AiGlass on an existing Raspberry Pi OS Lite (trixie, 64-bit) — no custom image needed.
#   1) Flash "Raspberry Pi OS Lite (64-bit)" with Raspberry Pi Imager (set Wi-Fi + SSH there)
#   2) Copy this os/ folder and the app/ folder to the Pi, e.g.  scp -r os app <user>@<pi>.local:
#   3) ssh in and run:  sudo ./os/install.sh --app ./app [--hostname]
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
APP="$HERE/../app"
SET_HOSTNAME=0

while [ $# -gt 0 ]; do
	case "$1" in
	--app) APP="$2"; shift 2 ;;
	--hostname) SET_HOSTNAME=1; shift ;;
	-h|--help) sed -n 2,6p "$0"; exit 0 ;;
	*) echo "unknown option $1" >&2; exit 2 ;;
	esac
done

[ "$(id -u)" = 0 ] || { echo "run with sudo" >&2; exit 1; }
[ -d /boot/firmware ] || { echo "/boot/firmware missing — needs Raspberry Pi OS bookworm/trixie" >&2; exit 1; }
. /etc/os-release
[ "${VERSION_CODENAME:-}" = trixie ] || echo "WARNING: tested on trixie, this is ${VERSION_CODENAME:-unknown}" >&2
[ "$(dpkg --print-architecture)" = arm64 ] || echo "WARNING: 64-bit (arm64) OS recommended" >&2

# overlay files (keep an existing aiglass.toml)
rsync -a --exclude 'boot/firmware/aiglass.toml' "$HERE/rootfs/" /
[ -e /boot/firmware/aiglass.toml ] || install -m 644 "$HERE/rootfs/boot/firmware/aiglass.toml" /boot/firmware/

if [ "$SET_HOSTNAME" = 1 ]; then
	hostnamectl set-hostname aiglass
	sed -i -E 's/^(127\.0\.1\.1\s+).*/\1aiglass/' /etc/hosts
fi

APP_SRC=""
[ -d "$APP/aiglass" ] && APP_SRC="$(cd "$APP" && pwd)"
AIGLASS_MODE=device AIGLASS_APP_SRC="$APP_SRC" AIGLASS_PACKAGES="$HERE/packages.txt" \
	bash "$HERE/scripts/aiglass-setup.sh"

systemctl daemon-reload
echo
echo "Installed. Edit /boot/firmware/aiglass.toml (API key, Wi-Fi), then: sudo reboot"
