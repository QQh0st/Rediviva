# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026-present ROCKNIX contributors

PKG_NAME="onion-launcher"
PKG_VERSION="1.0.0"
PKG_LICENSE="GPL-2.0-or-later"
PKG_SITE="local"
PKG_URL=""
PKG_DEPENDS_TARGET="toolchain SDL2 SDL2_image SDL2_ttf"
PKG_LONGDESC="Onion-style launcher for ROCKNIX. Replaces EmulationStation on H700."
PKG_TOOLCHAIN="make"

makeinstall_target() {
  make install DESTDIR=${INSTALL} PREFIX=/usr
}
