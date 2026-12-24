# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026-present Rediviva

PKG_NAME="flycast-sa"
# Upstream flyinghead/flycast master, pinned to this commit.
# The gcc 15 glslang include is already in that tree, so the old
# 001-fix-building-with-gcc15.patch is not applied.
PKG_VERSION="6c97987589022eb883dcdc02c02ed69f1c44d247"
PKG_LICENSE="GPL-2.0-or-later"
PKG_SITE="https://github.com/flyinghead/flycast"
PKG_URL="${PKG_SITE}.git"
PKG_DEPENDS_TARGET="toolchain alsa-lib SDL2 libzip zlib curl pulseaudio libao miniupnpc libusb gamecontrollerdb"
PKG_LONGDESC="Standalone Flycast for Dreamcast, Naomi, and Atomiswave."

# H700 prefers GLES. Flycast will not compile with USE_OPENGL=OFF and
# USE_GLES=ON, so both stay on. Vulkan is off.
if [ "${OPENGL_SUPPORT}" = "yes" ]; then
  PKG_DEPENDS_TARGET+=" ${OPENGL} glu libglvnd"
  PKG_CMAKE_OPTS_TARGET+=" -DUSE_OPENGL=ON"
else
  PKG_CMAKE_OPTS_TARGET+=" -DUSE_OPENGL=OFF"
fi

if [ "${OPENGLES_SUPPORT}" = yes ] && [ "${PREFER_GLES}" = "yes" ]; then
  PKG_DEPENDS_TARGET+=" ${OPENGLES}"
  PKG_CMAKE_OPTS_TARGET+=" -DUSE_OPENGL=ON -DUSE_GLES=ON"
else
  PKG_CMAKE_OPTS_TARGET+=" -DUSE_GLES=OFF"
fi

if [ "${VULKAN_SUPPORT}" = "yes" ]; then
  PKG_DEPENDS_TARGET+=" ${VULKAN}"
  PKG_CMAKE_OPTS_TARGET+=" -DUSE_VULKAN=ON"
else
  PKG_CMAKE_OPTS_TARGET+=" -DUSE_VULKAN=OFF"
fi

# Host SDL2 is the image library. Breakpad is off: this image has no
# crash reporter for it. LIBRETRO stays off so the binary is flycast.
PKG_CMAKE_OPTS_TARGET+=" -Wno-dev \
                         -DLIBRETRO=OFF \
                         -DUSE_HOST_SDL=ON \
                         -DUSE_BREAKPAD=OFF \
                         -DWITH_SYSTEM_ZLIB=ON \
                         -DUSE_OPENMP=ON"

post_unpack() {
  sed -i 's/\-O[23]/-Ofast/' ${PKG_BUILD}/CMakeLists.txt
}

makeinstall_target() {
  mkdir -p ${INSTALL}/usr/bin
  # The cmake build directory is .${TARGET_NAME}.
  cp -a flycast ${INSTALL}/usr/bin/flycast
  cp -a ${PKG_DIR}/scripts/start_flycast.sh ${INSTALL}/usr/bin

  mkdir -p ${INSTALL}/usr/config/flycast/mappings
  cp -a ${PKG_DIR}/config/emu.cfg ${INSTALL}/usr/config/flycast
  cp -a "${PKG_DIR}/config/mappings/SDL_H700 Gamepad.cfg" \
    "${INSTALL}/usr/config/flycast/mappings/SDL_H700 Gamepad.cfg"

  # Flycast loads gamecontrollerdb.txt from its data directory. The H700
  # Gamepad mapping is installed by gamecontrollerdb into the image at
  # /usr/config/SDL-GameControllerDB. That path is on the rootfs, not in
  # the sysroot, so this package links to it instead of copying it.
  mkdir -p ${INSTALL}/usr/share/flycast
  ln -sf /usr/config/SDL-GameControllerDB/gamecontrollerdb.txt ${INSTALL}/usr/share/flycast/gamecontrollerdb.txt
}
