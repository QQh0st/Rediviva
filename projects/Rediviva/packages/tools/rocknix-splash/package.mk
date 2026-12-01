# SPDX-License-Identifier: GPL-2.0
# Copyright (C) 2025 ROCKNIX (https://github.com/ROCKNIX)

PKG_NAME="rocknix-splash"
# 9d295bcb74be2282e32c6b614efbea6036974ba8 is not published; the archive 404s.
# 91af561 is the public commit that still draws the wordmark with the same program.
PKG_VERSION="91af561ceb48440b520ef60385705589cf9bd890"
PKG_SHA256="aac2f213a4f2edd6cf3f633cb17fa42d4753b7f2498dd6495e117b986e34a3e9"
PKG_LICENSE="GPL"
PKG_SITE="https://rocknix.org"
PKG_URL="https://github.com/ROCKNIX/${PKG_NAME}/archive/${PKG_VERSION}.tar.gz"
PKG_DEPENDS_INIT="toolchain"
PKG_LONGDESC="Boot splash. The Rediviva wordmark and the 640-wide console font come from the launcher Roboto files."

pre_make_init() {
  cp ${PKG_DIR}/wordmark.inc ${PKG_BUILD}/wordmark.inc
}

pre_make_target() {
  pre_make_init
}

# The upstream Makefile installs $(DESTDIR)/usr/bin/rocknix-splash
# (PREFIX=/usr, BINDIR=$(PREFIX)/bin). Only the initramfs build depends
# on this package (rocknix-splash:init), and that install renames the
# binary. A running system does not have /usr/bin/rediviva-wordmark-splash.
# The package name stays rocknix-splash because PKG_URL is the upstream
# rocknix-splash archive.
rename_wordmark_splash() {
  if [ -f "${INSTALL}/usr/bin/rocknix-splash" ]; then
    mv "${INSTALL}/usr/bin/rocknix-splash" "${INSTALL}/usr/bin/rediviva-wordmark-splash"
  fi
}

post_makeinstall_init() {
  mkdir -p ${INSTALL}/usr/share/consolefonts
  cp ${PKG_DIR}/consolefonts/rediviva-roboto.psfu ${INSTALL}/usr/share/consolefonts/
  cp ${PKG_DIR}/consolefonts/Roboto-OFL.txt ${INSTALL}/usr/share/consolefonts/
  rename_wordmark_splash
}

post_makeinstall_target() {
  rename_wordmark_splash
}
