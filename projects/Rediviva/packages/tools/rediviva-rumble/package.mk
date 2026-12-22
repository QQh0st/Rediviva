# SPDX-License-Identifier: GPL-2.0-only

PKG_NAME="rediviva-rumble"
PKG_VERSION="1.0"
PKG_LICENSE="GPL-2.0-only"
PKG_SITE="https://github.com/QQh0st/Rediviva"
PKG_DEPENDS_TARGET="toolchain"
PKG_LONGDESC="Short haptic pulse for hotkeys, sleep, and wake."
PKG_TOOLCHAIN="manual"

make_target() {
  make -C ${PKG_BUILD} clean
  make -C ${PKG_BUILD} \
    CC="${CC}" \
    CFLAGS="${CFLAGS} -Wall -Wextra" \
    LDFLAGS="${LDFLAGS}"
}

makeinstall_target() {
  mkdir -p ${INSTALL}/usr/bin
  cp ${PKG_BUILD}/rediviva-rumble-pulse ${INSTALL}/usr/bin/rediviva-rumble-pulse
  chmod 755 ${INSTALL}/usr/bin/rediviva-rumble-pulse
}
