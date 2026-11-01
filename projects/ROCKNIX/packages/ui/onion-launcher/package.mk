# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026-present ROCKNIX contributors

PKG_NAME="onion-launcher"
PKG_VERSION="1.0.0"
PKG_LICENSE="GPL-2.0-or-later"
PKG_SITE="local"
PKG_URL=""
PKG_DEPENDS_TARGET="toolchain SDL2 SDL2_image SDL2_ttf"
PKG_LONGDESC="Onion-style launcher for ROCKNIX."
PKG_TOOLCHAIN="make"

# All launcher code lives in sources/. Edit it there directly; there are
# no patches or generated fix-ups applied at build time.

makeinstall_target() {
  make install DESTDIR=${INSTALL} PREFIX=/usr
  mkdir -p ${INSTALL}/usr/bin
  cp -a ${PKG_DIR}/sources/start_onion.sh ${INSTALL}/usr/bin
  cp -a ${PKG_DIR}/sources/onion-set-language ${INSTALL}/usr/bin
  chmod 0755 ${INSTALL}/usr/bin/start_onion.sh ${INSTALL}/usr/bin/onion-set-language
}

post_install() {
  enable_service onion-launcher.service
}
