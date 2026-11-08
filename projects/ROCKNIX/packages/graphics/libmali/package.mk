# SPDX-License-Identifier: GPL-2.0
# Copyright (C) 2019-present Team LibreELEC (https://libreelec.tv)
# Copyright (C) 2023 JELOS (https://github.com/JustEnoughLinuxOS)
# Copyright (C) 2024 ROCKNIX (https://github.com/ROCKNIX)

PKG_NAME="libmali"
PKG_LICENSE="LES-PRE-20769"
PKG_SITE="https://github.com/ROCKNIX/libmali"
PKG_VERSION="0fe30426b822699f0a660268a6040fdafce229d1"
PKG_SHA256="b2d0b4904577aa1cf737f1402052a6651f84fcbc94aca0601b782ff63cc9167b"
# zip format makes extract very fast (<1s). tgz takes 20 seconds to scan the whole file
PKG_URL="${PKG_SITE}/archive/${PKG_VERSION}.zip"
PKG_DEPENDS_TARGET="toolchain libdrm patchelf:host gpudriver SDL2_glesonly gl4es"
PKG_LONGDESC="OpenGL ES user-space binary for the ARM Mali GPU family"
PKG_TOOLCHAIN="meson"
PKG_PATCH_DIRS+=" ${DEVICE}"

# patchelf is incompatible with strip, but is needed to ensure apps call wrapped functions
PKG_BUILD_FLAGS="-strip"

case "${DISPLAYSERVER}" in
  wl)
    PLATFORM="-wayland-gbm"
    PKG_DEPENDS_TARGET+=" wayland"
    ;;
  x11)
    PLATFORM="-x11-gbm"
    ;;
  *)
    PLATFORM="-gbm"
    ;;
esac

# H700 uses the Mali-G31 blob from this package when a user switches off panfrost.
OPTS=" -Dwrappers=enabled "
ZIPDIRNAME="libmali"


PKG_MESON_OPTS_TARGET+=" -Darch=${ARCH} -Dgpu=${MALI_FAMILY} -Dversion=${DRIVER_VERSION} -Dplatform=${PLATFORM} \
                       -Dkhr-header=false -Dvendor-package=true -Dhooks=true ${OPTS}"


unpack() {
  mkdir -p "${PKG_BUILD}"
  cd "${PKG_BUILD}"
  pwd
  # Extract only what is needed
  LIBNAME="libmali-${MALI_FAMILY}-${DRIVER_VERSION}${PLATFORM}.so"
  unzip -q "${SOURCES}/${PKG_NAME}/${PKG_SOURCE_NAME}" "*/hook/*" "*/include/*" "*/scripts/*" "*/meson*" "*/data/*" "*/${LIBNAME}" \
        "*/END_USER_LICENCE_AGREEMENT.txt"
  mv ${ZIPDIRNAME}*/* .
  rmdir ${ZIPDIRNAME}-*
  if [ "${MALI_FAMILY}" = "meson" ]; then
    mv data/vulkan/mali_meson.json.in data/vulkan/mali.json.in
  fi
  ln -s lib optimize_3
}

post_makeinstall_target() {
  rm -rf "${SYSROOT_PREFIX}/usr/include"   # all needed headers are installed by glvnd, mesa and wayland
  rm -rf "${INSTALL}/etc/ld.so.conf.d" "${SYSROOT_PREFIX}/etc/ld.so.conf.d"  # upstream installs ld.so config and we don't need it

  mkdir -p "${INSTALL}/usr/share/licenses/libmali"
  cp "${PKG_BUILD}/END_USER_LICENCE_AGREEMENT.txt" "${INSTALL}/usr/share/licenses/libmali/"

  # IDK how libs in ubuntu package get these dependencies. Need to specify them manually here.
  for lib in "${INSTALL}"/usr/lib*/mali/lib*.so.*; do
    patchelf --add-needed libmali-hook.so.1 "${lib}"
  done
  patchelf --add-needed libmali.so.1 "${INSTALL}"/usr/lib*/libmali-hook.so.1

}
