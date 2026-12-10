#!/bin/bash
# AiGlass OS setup — shared by the pi-gen stage (inside the image chroot)
# and install.sh (directly on a running Raspberry Pi OS Lite).
#
# Environment:
#   AIGLASS_MODE      image | device   (image = pi-gen chroot)
#   AIGLASS_USER      service/login user (default: aiglass)
#   AIGLASS_APP_SRC   path to the app source (dir with aiglass/ + requirements.txt)
#   AIGLASS_ROOT      target root (default: /) — used by tests
#   AIGLASS_SKIP_APT  1 = don't apt-get install (pi-gen already did)
#   AIGLASS_SKIP_PIP  1 = don't create venv / pip install (tests)
#   AIGLASS_SKIP_SYSTEMCTL 1 = don't call systemctl (tests)
set -euo pipefail

MODE="${AIGLASS_MODE:-device}"
AUSER="${AIGLASS_USER:-aiglass}"
APP_SRC="${AIGLASS_APP_SRC:-}"
R="${AIGLASS_ROOT:-}"            # "" means /
BOOT="${R}/boot/firmware"
SELF_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

GALMURI_TAG="v2.40.4"
GALMURI_URL="https://raw.githubusercontent.com/quiple/galmuri/${GALMURI_TAG}/dist"
declare -A GALMURI_SHA=(
	[Galmuri11.ttf]=2c709890595668f7bdb6df408420fda957dde0288e95b31a1cc17a2ab98b4b4f
	[Galmuri9.ttf]=5cb68052ee0a15571747e91c20f145e24b51bb459c6cd58226fafee78d9c0b16
)

log() { echo "[aiglass-setup] $*"; }
warn() { echo "[aiglass-setup] WARNING: $*" >&2; }

# ---------------------------------------------------------------- apt
install_packages() {
	[ "${AIGLASS_SKIP_APT:-0}" = "1" ] && return 0
	local list="${AIGLASS_PACKAGES:-${SELF_DIR}/../packages.txt}"
	local pkgs
	pkgs="$(sed -e 's/#.*//' "$list" | xargs)"
	log "apt install: $pkgs"
	apt-get update
	# shellcheck disable=SC2086
	DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends $pkgs
}

# ---------------------------------------------------------------- config.txt
CFG_BEGIN="# >>> aiglass >>> (managed by aiglass-setup, do not edit inside)"
CFG_END="# <<< aiglass <<<"
CFG_BLOCK='[all]
dtparam=spi=on
dtparam=i2c_arm=on
dtparam=audio=off
dtoverlay=googlevoicehat-soundcard
camera_auto_detect=1
gpu_mem=64
disable_splash=1
boot_delay=0
dtoverlay=disable-bt'

patch_config_txt() {
	local f="${BOOT}/config.txt" tmp
	[ -f "$f" ] || { warn "$f not found, creating"; touch "$f"; }
	tmp="$(mktemp)"
	# drop an old managed block, disable conflicting lines, trim trailing blanks
	awk -v b="$CFG_BEGIN" -v e="$CFG_END" '
		$0 == b { skip = 1; next }
		$0 == e { skip = 0; next }
		skip { next }
		/^dtparam=audio=on/ { $0 = "#" $0 "  # disabled by aiglass (I2S audio)" }
		{ lines[++n] = $0 }
		END { while (n > 0 && lines[n] ~ /^[ \t]*$/) n--; for (i = 1; i <= n; i++) print lines[i] }
	' "$f" > "$tmp"
	printf '\n%s\n%s\n%s\n' "$CFG_BEGIN" "$CFG_BLOCK" "$CFG_END" >> "$tmp"
	cat "$tmp" > "$f"   # keep the original file (FAT: no rename games)
	rm -f "$tmp"
	log "patched $f"
}

# ---------------------------------------------------------------- user
setup_user() {
	local groups="video gpio spi i2c audio render"
	for g in gpio spi i2c; do
		chroot_or_host groupadd -f -r "$g"
	done
	if ! chroot_or_host id -u "$AUSER" >/dev/null 2>&1; then
		log "creating user $AUSER"
		chroot_or_host useradd -m -s /bin/bash -U "$AUSER"
		chroot_or_host passwd -l "$AUSER" >/dev/null
	fi
	for g in $groups; do
		if chroot_or_host getent group "$g" >/dev/null; then
			chroot_or_host usermod -aG "$g" "$AUSER"
		fi
	done
	if [ "$MODE" = "image" ]; then
		# pi-gen sets FIRST_USER_PASS; force a new password on first login.
		chroot_or_host chage -d 0 "$AUSER"
	fi
}

# ---------------------------------------------------------------- dirs, fonts
setup_dirs() {
	install -d -m 755 "${R}/opt/aiglass"
	install -d -m 750 "${R}/var/lib/aiglass"
	chroot_or_host chown "$AUSER:$AUSER" /var/lib/aiglass
	install -d -m 755 "${R}/var/lib/aiglass-os"
}

setup_fonts() {
	local d="${R}/usr/share/fonts/truetype/aiglass"
	install -d -m 755 "$d"
	local nanum="${R}/usr/share/fonts/truetype/nanum/NanumGothic.ttf"
	if [ -f "$nanum" ]; then
		ln -sf /usr/share/fonts/truetype/nanum/NanumGothic.ttf "$d/NanumGothic.ttf"
	else
		warn "NanumGothic.ttf not found (fonts-nanum missing?)"
	fi
	local f tmp
	for f in "${!GALMURI_SHA[@]}"; do
		[ -f "$d/$f" ] && echo "${GALMURI_SHA[$f]}  $d/$f" | sha256sum -c --quiet - 2>/dev/null && continue
		tmp="$(mktemp)"
		if curl -fsSL --retry 3 -o "$tmp" "${GALMURI_URL}/$f" &&
			echo "${GALMURI_SHA[$f]}  $tmp" | sha256sum -c --quiet -; then
			install -m 644 "$tmp" "$d/$f"
			log "installed $f (Galmuri ${GALMURI_TAG}, SIL OFL 1.1)"
		else
			warn "could not download $f — app falls back to NanumGothic"
		fi
		rm -f "$tmp"
	done
	if [ -f "${SELF_DIR}/GALMURI-OFL.txt" ]; then
		install -m 644 "${SELF_DIR}/GALMURI-OFL.txt" "$d/Galmuri-OFL.txt"
	fi
	command -v fc-cache >/dev/null && chroot_or_host fc-cache -f >/dev/null 2>&1 || true
}

# ---------------------------------------------------------------- app + venv
install_app() {
	if [ -z "$APP_SRC" ] || [ ! -d "$APP_SRC" ]; then
		warn "no app source given (AIGLASS_APP_SRC) — image will have no app;"
		warn "copy it later and run: sudo aiglass-install-app <dir>"
		return 0
	fi
	if [ "${AIGLASS_SKIP_PIP:-0}" = "1" ]; then
		rsync -a --delete --exclude '__pycache__' --exclude '.venv' --exclude '.git' \
			"$APP_SRC/" "${R}/opt/aiglass/app/"
		return 0
	fi
	"${R}/usr/local/sbin/aiglass-install-app" "$APP_SRC"
}

# ---------------------------------------------------------------- services
setup_services() {
	[ "${AIGLASS_SKIP_SYSTEMCTL:-0}" = "1" ] && return 0
	systemctl enable aiglass-firstboot.service aiglass.service
	# boot time: don't wait for network, the app copes with offline
	systemctl disable NetworkManager-wait-online.service 2>/dev/null || true
	# power + boot time: v1 doesn't use these
	local u
	for u in bluetooth.service hciuart.service triggerhappy.service triggerhappy.socket \
		ModemManager.service apt-daily.timer apt-daily-upgrade.timer man-db.timer \
		e2scrub_all.timer; do
		systemctl disable "$u" 2>/dev/null || true
	done
	systemctl --global disable rpi-connect.service rpi-connect-wayvnc.service 2>/dev/null || true
	systemctl enable fake-hwclock.service systemd-timesyncd.service 2>/dev/null || true
	if [ "$MODE" = "image" ]; then
		# cloud-init is turned off in the pi-gen config; make sure it can't run anyway
		install -d "${R}/etc/cloud"
		touch "${R}/etc/cloud/cloud-init.disabled"
	fi
}

chroot_or_host() {
	if [ -n "$R" ]; then chroot "$R" "$@"; else "$@"; fi
}

main() {
	[ "$(id -u)" = "0" ] || { echo "run as root" >&2; exit 1; }
	log "mode=$MODE user=$AUSER root=${R:-/}"
	install_packages
	patch_config_txt
	setup_user
	setup_dirs
	setup_fonts
	install_app
	setup_services
	log "done"
}

if [ "${BASH_SOURCE[0]}" = "$0" ]; then
	main "$@"
fi
