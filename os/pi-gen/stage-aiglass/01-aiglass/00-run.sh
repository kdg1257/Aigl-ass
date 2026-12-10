#!/bin/bash -e
# pi-gen sub-stage: install AiGlass OS files + app into the image.
# build.sh stages these into ./files before the build:
#   files/rootfs/   -> overlay tree copied onto /
#   files/scripts/  -> aiglass-setup.sh
#   files/app/      -> WS4 app source (aiglass package + requirements.txt)

FILES="$(pwd)/files"

# 1) overlay tree (never overwrite a user's existing aiglass.toml)
rsync -a --exclude 'boot/firmware/aiglass.toml' "${FILES}/rootfs/" "${ROOTFS_DIR}/"
if [ ! -e "${ROOTFS_DIR}/boot/firmware/aiglass.toml" ]; then
	install -m 644 "${FILES}/rootfs/boot/firmware/aiglass.toml" "${ROOTFS_DIR}/boot/firmware/aiglass.toml"
fi

# 2) app source + setup script into a temp dir inside the rootfs
rm -rf "${ROOTFS_DIR}/tmp/aiglass-build"
install -d "${ROOTFS_DIR}/tmp/aiglass-build"
cp -a "${FILES}/scripts/aiglass-setup.sh" "${ROOTFS_DIR}/tmp/aiglass-build/"
if [ -d "${FILES}/app" ]; then
	cp -a "${FILES}/app" "${ROOTFS_DIR}/tmp/aiglass-build/app"
fi

# 3) run the shared setup inside the chroot
on_chroot <<- CHEOF
	AIGLASS_MODE=image AIGLASS_USER="${FIRST_USER_NAME}" \
	AIGLASS_APP_SRC=/tmp/aiglass-build/app \
	bash /tmp/aiglass-build/aiglass-setup.sh
CHEOF

rm -rf "${ROOTFS_DIR}/tmp/aiglass-build"
