#!/bin/bash
# Build the AiGlass OS image with pi-gen in Docker.
#   ./build.sh                 -> deploy/aiglass-os-YYYY-MM-DD.img.xz
# Env:
#   PIGEN_REF        pi-gen branch/commit (default: arm64 = Raspberry Pi OS trixie arm64)
#   APP_DIR          app source (default: ../app)
#   FIRST_USER_PASS  initial password of user "aiglass" (default "aiglass", must change at first login)
#   PUBKEY_SSH_FIRST_USER  authorized_keys content for "aiglass"
#   CONTINUE=1       resume a failed build in the existing container
# Needs: Linux (or WSL2/macOS with Docker Desktop), docker, git, ~20 GB free disk.
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
PIGEN_REF="${PIGEN_REF:-arm64}"
APP_DIR="${APP_DIR:-$HERE/../app}"
WORK="${WORK:-$HERE/.build}"
PIGEN="$WORK/pi-gen"
DEPLOY="$HERE/deploy"
STAGE="$PIGEN/stage-aiglass"

die() { echo "build.sh: $*" >&2; exit 1; }
command -v docker >/dev/null || die "docker not found"
command -v git >/dev/null || die "git not found"

# 1) pi-gen checkout
mkdir -p "$WORK"
if [ ! -d "$PIGEN/.git" ]; then
	git clone https://github.com/RPi-Distro/pi-gen.git "$PIGEN"
fi
git -C "$PIGEN" fetch --depth 1 origin "$PIGEN_REF"
git -C "$PIGEN" checkout -q -f FETCH_HEAD
git -C "$PIGEN" clean -fdq -e work -e deploy
echo "pi-gen: $PIGEN_REF @ $(git -C "$PIGEN" rev-parse --short HEAD)"

# 2) our stage + files
rm -rf "$STAGE"
cp -a "$HERE/pi-gen/stage-aiglass" "$STAGE"
F="$STAGE/01-aiglass/files"
mkdir -p "$F/scripts"
cp -a "$HERE/rootfs" "$F/rootfs"
cp -a "$HERE/scripts/aiglass-setup.sh" "$F/scripts/"
[ -f "$HERE/scripts/GALMURI-OFL.txt" ] && cp "$HERE/scripts/GALMURI-OFL.txt" "$F/scripts/"
sed -e 's/#.*//' -e '/^[[:space:]]*$/d' "$HERE/packages.txt" >> "$STAGE/00-packages/00-packages-nr"

if [ -d "$APP_DIR/aiglass" ]; then
	rsync -a --exclude '__pycache__' --exclude '.venv' --exclude '.git' --exclude '.pytest_cache' \
		"$APP_DIR/" "$F/app/"
	echo "app: $(cd "$APP_DIR" && pwd)"
else
	echo "WARNING: $APP_DIR/aiglass not found — building an image WITHOUT the app" >&2
	echo "         (install later with: sudo aiglass-install-app <dir>)" >&2
fi

# only export our image (not the plain Lite one from stage2)
touch "$PIGEN/stage2/SKIP_IMAGES"
for s in stage3 stage4 stage5; do touch "$PIGEN/$s/SKIP" "$PIGEN/$s/SKIP_IMAGES"; done

# 3) config (env vars override the defaults in config.aiglass)
(
	set -a
	# shellcheck source=config.aiglass
	. "$HERE/config.aiglass"
	set +a
	for v in IMG_NAME PI_GEN_RELEASE RELEASE DEPLOY_COMPRESSION COMPRESSION_LEVEL TARGET_HOSTNAME \
		LOCALE_DEFAULT KEYBOARD_KEYMAP KEYBOARD_LAYOUT TIMEZONE_DEFAULT WPA_COUNTRY \
		FIRST_USER_NAME FIRST_USER_PASS DISABLE_FIRST_BOOT_USER_RENAME ENABLE_SSH \
		PUBKEY_SSH_FIRST_USER PUBKEY_ONLY_SSH ENABLE_CLOUD_INIT STAGE_LIST; do
		printf '%s=%q\n' "$v" "${!v}"
	done
) > "$PIGEN/config"

# 4) build
( cd "$PIGEN" && CONTINUE="${CONTINUE:-0}" ./build-docker.sh )

# 5) collect
mkdir -p "$DEPLOY"
img="$(ls -t "$PIGEN"/deploy/*aiglass-os*.img.xz 2>/dev/null | head -n1 || true)"
[ -n "$img" ] || die "no image found in $PIGEN/deploy"
out="$DEPLOY/aiglass-os-$(date +%F).img.xz"
cp "$img" "$out"
( cd "$DEPLOY" && sha256sum "$(basename "$out")" > "$(basename "$out").sha256" )
echo "OK: $out"
