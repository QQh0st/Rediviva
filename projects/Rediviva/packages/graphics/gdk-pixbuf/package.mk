# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2009-2012 Stephan Raue (stephan@openelec.tv)
# Copyright (C) 2016-present Team LibreELEC (https://libreelec.tv)

PKG_NAME="gdk-pixbuf"
PKG_VERSION="2.42.10"
PKG_SHA256="ee9b6c75d13ba096907a2e3c6b27b61bcd17f5c7ebeab5a5b439d2f2e39fe44b"
PKG_LICENSE="OSS"
PKG_SITE="http://www.gtk.org/"
PKG_URL="https://www.mirrorservice.org/sites/ftp.gnome.org//pub/GNOME/sources/gdk-pixbuf/${PKG_VERSION:0:4}/gdk-pixbuf-${PKG_VERSION}.tar.xz"
PKG_DEPENDS_TARGET="toolchain glib libjpeg-turbo libpng jasper shared-mime-info tiff zlib"
PKG_DEPENDS_CONFIG="shared-mime-info"
PKG_LONGDESC="GdkPixbuf is a a GNOME library for image loading and manipulation."

configure_package() {
  if [ "${DISPLAYSERVER}" = "x11" ]; then
    PKG_DEPENDS_TARGET+=" libX11"
  fi
}

pre_configure_target() {
  PKG_MESON_OPTS_TARGET="--wrap-mode=nodownload \
                         -Dgtk_doc=false \
                         -Ddocs=false \
                         -Dintrospection=disabled \
                         -Dman=false \
                         -Drelocatable=false \
                         -Dinstalled_tests=false \
                         -Dtests=false"

  # Built-in loaders are not used through a loaders.cache path. none
  # installs every enabled loader as libpixbufloader-*.so. The default
  # leaves png and jpeg built in, so dropping =all would still omit
  # libpixbufloader-png.so. x11 keeps the meson default.
  if [ "${DISPLAYSERVER}" != "x11" ]; then
    PKG_MESON_OPTS_TARGET+=" -Dbuiltin_loaders=none"
  fi

  export TARGET_LDFLAGS="-L${SYSROOT_PREFIX}/usr/lib -lz"
}

post_makeinstall_target() {
  # BUILD_OPTS_TARGET_LIBDIR is /usr/lib32 for the arm compat pass and
  # /usr/lib for aarch64. Meson installs loader modules under that
  # libdir. This pass writes its own cache from those files. The arm
  # cache does not wait for the aarch64 pass.
  if [ "${DISPLAYSERVER}" != "x11" ]; then
    bash "${PKG_DIR}/config/write-loaders-cache.sh" \
      --install "${INSTALL}" \
      --libdir "${BUILD_OPTS_TARGET_LIBDIR}" \
      --catalog "${PKG_DIR}/config/loaders.cache" \
      --require png
  else
    bash "${PKG_DIR}/config/write-loaders-cache.sh" \
      --install "${INSTALL}" \
      --libdir "${BUILD_OPTS_TARGET_LIBDIR}" \
      --catalog "${PKG_DIR}/config/loaders.cache"
  fi
}
