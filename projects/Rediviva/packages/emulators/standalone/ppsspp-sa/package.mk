# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026-present Rediviva

PKG_NAME="ppsspp-sa"
# v2.0.2. The official release tarball already contains the submodules.
PKG_VERSION="2.0.2"
PKG_SHA256="e3d26045861453796908c3319fef7e2ffd55ebe8af269b8dfc903f1206849462"
PKG_LICENSE="GPL-2.0-or-later"
PKG_SITE="https://github.com/hrydgard/ppsspp"
PKG_URL="https://github.com/hrydgard/ppsspp/releases/download/v${PKG_VERSION}/ppsspp-${PKG_VERSION}.tar.xz"
PKG_SOURCE_DIR="ppsspp-${PKG_VERSION}"
PKG_DEPENDS_TARGET="toolchain SDL3 SDL3_ttf libzip zlib ffmpeg gamecontrollerdb"
PKG_LONGDESC="Standalone PPSSPP 2.0.2 for PSP and PSP Minis."

if [ "${OPENGL_SUPPORT}" = "yes" ] && [ ! "${PREFER_GLES}" = "yes" ]; then
  PKG_DEPENDS_TARGET+=" ${OPENGL} glu libglvnd glew"
  PKG_CMAKE_OPTS_TARGET+=" -DUSING_FBDEV=OFF \
                           -DUSING_GLES2=OFF"
elif [ "${OPENGLES_SUPPORT}" = "yes" ]; then
  PKG_DEPENDS_TARGET+=" ${OPENGLES}"
  PKG_CMAKE_OPTS_TARGET+=" -DUSING_FBDEV=ON \
                           -DUSING_EGL=OFF \
                           -DUSING_GLES2=ON"
fi

if [ "${VULKAN_SUPPORT}" = "yes" ]; then
  PKG_DEPENDS_TARGET+=" ${VULKAN}"
  PKG_CMAKE_OPTS_TARGET+=" -DUSE_VULKAN_DISPLAY_KHR=ON \
                           -DVULKAN=ON \
                           -DUSING_X11_VULKAN=OFF"
else
  PKG_CMAKE_OPTS_TARGET+=" -DVULKAN=OFF \
                           -DUSE_VULKAN_DISPLAY_KHR=OFF \
                           -DUSING_X11_VULKAN=OFF"
fi

if [ "${DISPLAYSERVER}" = "wl" ]; then
  PKG_DEPENDS_TARGET+=" wayland ${WINDOWMANAGER}"
  PKG_CMAKE_OPTS_TARGET+=" -DUSE_WAYLAND_WSI=ON"
else
  PKG_CMAKE_OPTS_TARGET+=" -DUSE_WAYLAND_WSI=OFF"
fi

case ${TARGET_ARCH} in
  aarch64) PKG_CMAKE_OPTS_TARGET+=" -DFORCED_CPU=aarch64" ;;
esac

# LIBRETRO stays off, so CMake builds the SDL3 frontend. That frontend
# requires SDL3 and SDL3_ttf on Linux.
PKG_CMAKE_OPTS_TARGET+=" -DUSE_SYSTEM_FFMPEG=ON \
                         -DCMAKE_BUILD_TYPE=Release \
                         -DCMAKE_SYSTEM_NAME=Linux \
                         -DBUILD_SHARED_LIBS=OFF \
                         -DANDROID=OFF \
                         -DWIN32=OFF \
                         -DAPPLE=OFF \
                         -DLIBRETRO=OFF \
                         -DCMAKE_CROSSCOMPILING=ON \
                         -DUSING_QT_UI=OFF \
                         -DUNITTEST=OFF \
                         -DSIMULATOR=OFF \
                         -DHEADLESS=OFF \
                         -DUSE_DISCORD=OFF"

post_unpack() {
  # fix cross compiling
  find ${PKG_BUILD} -name flags.make -exec sed -i "s:isystem :I:g" \{} \;
  find ${PKG_BUILD} -name build.ninja -exec sed -i "s:isystem :I:g" \{} \;
}

pre_configure_target() {
  export CFLAGS="${CFLAGS} -mno-outline-atomics -Wno-error -DEGL_NO_X11=1 -DMESA_EGL_NO_X11_HEADERS=1"
  export CXXFLAGS="${CXXFLAGS} -mno-outline-atomics -Wno-error -DEGL_NO_X11=1 -DMESA_EGL_NO_X11_HEADERS=1"
  export CPPFLAGS="${CPPFLAGS} -Wno-error -DEGL_NO_X11=1 -DMESA_EGL_NO_X11_HEADERS=1"
}

makeinstall_target() {
  mkdir -p ${INSTALL}/usr/bin
  # The SDL frontend target is PPSSPPSDL. The installed name stays ppsspp,
  # which is already on the launcher kill list.
  cp -a PPSSPPSDL ${INSTALL}/usr/bin/ppsspp
  cp -a ${PKG_DIR}/scripts/start_ppsspp.sh ${INSTALL}/usr/bin
  cp -a ${PKG_DIR}/scripts/ppsspp-save-load-migrate.sh ${INSTALL}/usr/bin

  # PPSSPP looks for assets beside the binary and in /usr/share/ppsspp/assets.
  # gamecontrollerdb installs the H700 mapping on the rootfs at
  # /usr/config/SDL-GameControllerDB, not in the sysroot, so the assets
  # directory links to that file.
  mkdir -p ${INSTALL}/usr/share/ppsspp/assets
  cp -a ${PKG_BUILD}/assets/. ${INSTALL}/usr/share/ppsspp/assets/
  ln -sf /usr/config/SDL-GameControllerDB/gamecontrollerdb.txt \
    ${INSTALL}/usr/share/ppsspp/assets/gamecontrollerdb.txt

  # First-run seed. start_ppsspp.sh copies these into the memstick only
  # when the matching PSP/SYSTEM file is missing. factoryreset restores
  # the same files after it deletes the memstick.
  mkdir -p ${INSTALL}/usr/config/ppsspp
  cp -a ${PKG_DIR}/config/ppsspp.ini ${INSTALL}/usr/config/ppsspp
  cp -a ${PKG_DIR}/config/controls.ini ${INSTALL}/usr/config/ppsspp
}
