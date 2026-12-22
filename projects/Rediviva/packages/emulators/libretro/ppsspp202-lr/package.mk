# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026-present Rediviva

PKG_NAME="ppsspp202-lr"
# v2.0.2. The annotated tag peels to this commit. The official release
# tarball already contains the submodules, including ext/ffmpeg.
PKG_VERSION="2.0.2"
PKG_SHA256="e3d26045861453796908c3319fef7e2ffd55ebe8af269b8dfc903f1206849462"
PKG_LICENSE="GPL-2.0-or-later"
PKG_SITE="https://github.com/hrydgard/ppsspp"
PKG_URL="https://github.com/hrydgard/ppsspp/releases/download/v${PKG_VERSION}/ppsspp-${PKG_VERSION}.tar.xz"
PKG_SOURCE_DIR="ppsspp-${PKG_VERSION}"
PKG_DEPENDS_TARGET="toolchain SDL2 libzip zstd ffmpeg"
PKG_LONGDESC="PPSSPP 2.0.2 libretro core, installed beside ppsspp-lr."

if [ ! "${OPENGL}" = "no" ]; then
  PKG_DEPENDS_TARGET+=" ${OPENGL} glu libglvnd glew"
  PKG_CMAKE_OPTS_TARGET+=" -DUSING_FBDEV=OFF \
                           -DUSING_GLES2=OFF"
fi

if [ "${OPENGLES_SUPPORT}" = yes ]; then
  PKG_DEPENDS_TARGET+=" ${OPENGLES}"
  PKG_CMAKE_OPTS_TARGET+=" -DUSING_FBDEV=ON \
                           -DUSING_EGL=OFF \
                           -DUSING_GLES2=ON \
                           -DVULKAN=OFF \
                           -DUSE_VULKAN_DISPLAY_KHR=OFF \
                           -DUSING_X11_VULKAN=OFF"
fi

if [ "${VULKAN_SUPPORT}" = "yes" ]; then
  PKG_DEPENDS_TARGET+=" ${VULKAN}"
  PKG_CMAKE_OPTS_TARGET+=" -DUSE_VULKAN_DISPLAY_KHR=ON \
                           -DVULKAN=ON \
                           -DEGL_NO_X11=1 \
                           -DMESA_EGL_NO_X11_HEADERS=1"
else
  PKG_CMAKE_OPTS_TARGET+=" -DVULKAN=OFF"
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

PKG_CMAKE_OPTS_TARGET+=" -DUSE_SYSTEM_FFMPEG=ON \
                         -DBUILD_SHARED_LIBS=OFF \
                         -DANDROID=OFF \
                         -DWIN32=OFF \
                         -DAPPLE=OFF \
                         -DLIBRETRO=ON \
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
  # Cortex-A53 has no ARMv8.1 atomics. Keep the same outline-atomics
  # disable that the v1.20.4 core uses on this toolchain.
  export CFLAGS="${CFLAGS} -mno-outline-atomics"
  export CXXFLAGS="${CXXFLAGS} -mno-outline-atomics"
}

makeinstall_target() {
  mkdir -p ${INSTALL}/usr/lib/libretro
  # Keep the v1.20.4 core filename. This core is a second file.
  cp -a lib/ppsspp_libretro.so ${INSTALL}/usr/lib/libretro/ppsspp202_libretro.so

  mkdir -p ${INSTALL}/usr/lib/libretro
  cat > ${INSTALL}/usr/lib/libretro/ppsspp202_libretro.info <<'EOF'
display_name = "PPSSPP 2.0.2"
authors = "Henrik Rydgard"
supported_extensions = "elf|iso|cso|prx|pbp|chd"
corename = "PPSSPP"
manufacturer = "Sony"
categories = "Emulator"
systemname = "PlayStation Portable"
systemid = "psp"
database = "Sony - PlayStation Portable"
license = "GPLv2"
permissions = ""
display_version = "2.0.2"
supports_no_game = "false"
firmware_count = 0
EOF
}
