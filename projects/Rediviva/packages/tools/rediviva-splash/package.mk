# SPDX-License-Identifier: GPL-2.0-only

PKG_NAME="rediviva-splash"
PKG_VERSION="1.0"
PKG_LICENSE="GPL-2.0-only"
PKG_SITE="https://github.com/QQh0st/Rediviva"
PKG_DEPENDS_INIT="toolchain"
PKG_DEPENDS_TARGET="toolchain"
PKG_LONGDESC="Animated Lewisia rediviva boot splash. The picture lives on the system image. The initramfs only gets the player."
PKG_TOOLCHAIN="manual"

make_init() {
  make -C ${PKG_BUILD} clean
  make -C ${PKG_BUILD} \
    CC="${CC}" \
    CFLAGS="${CFLAGS} -Wall -Wextra" \
    LDFLAGS="${LDFLAGS}"
}

make_target() {
  make_init
}

makeinstall_init() {
  mkdir -p ${INSTALL}/usr/bin
  cp ${PKG_BUILD}/rediviva-splash ${INSTALL}/usr/bin/rediviva-splash
  chmod 755 ${INSTALL}/usr/bin/rediviva-splash
}

makeinstall_target() {
  makeinstall_init
  mkdir -p ${INSTALL}/usr/share/rediviva-splash
  cp ${PKG_DIR}/assets/bloom.rvbl ${INSTALL}/usr/share/rediviva-splash/bloom.rvbl
  cp ${PKG_DIR}/NOTICE.txt ${PKG_DIR}/PROVENANCE.txt ${PKG_DIR}/CC-BY-4.0.txt ${PKG_DIR}/FORMAT.txt \
    ${INSTALL}/usr/share/rediviva-splash/
  cp ${PKG_DIR}/scripts/rediviva-splash-stop ${INSTALL}/usr/bin/rediviva-splash-stop
  chmod 755 ${INSTALL}/usr/bin/rediviva-splash-stop
  mkdir -p ${INSTALL}/usr/lib/systemd/system/sway.service.d
  cp ${PKG_DIR}/system.d/rediviva-splash.conf \
    ${INSTALL}/usr/lib/systemd/system/sway.service.d/rediviva-splash.conf
}
