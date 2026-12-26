# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026-present ROCKNIX (https://github.com/ROCKNIX)

# DSperate 2.1.1 stays on the image so a user who still has 2.x save
# states can keep loading them. 4.6.0 cannot read those .dss files.
# This package is not a second ES core. start_dsperate.sh picks the
# binary from /storage/.config/dsperate/version.

PKG_NAME="dsperate-legacy-sa"
PKG_VERSION="2.1.1"
PKG_SHA256="8900c145e81608e8fbee764c2525614e69972334c56fc56ccbccb6e86ffa3dc4"
PKG_LICENSE="GPL-3.0-or-later"
PKG_SITE="https://github.com/beebono/DSperate"
PKG_URL="${PKG_SITE}/releases/download/v${PKG_VERSION}/dsperate-v${PKG_VERSION}-linux-${TARGET_ARCH}.tar.gz"
PKG_SOURCE_DIR="dsperate-v${PKG_VERSION}-linux-${TARGET_ARCH}"
PKG_DEPENDS_TARGET="toolchain SDL2"
PKG_LONGDESC="DSperate 2.1.1, kept so existing 2.x Nintendo DS save states still load."
PKG_TOOLCHAIN="manual"

makeinstall_target() {
  mkdir -p ${INSTALL}/usr/bin
    cp -a ${PKG_BUILD}/dsperate ${INSTALL}/usr/bin/dsperate-legacy
}
