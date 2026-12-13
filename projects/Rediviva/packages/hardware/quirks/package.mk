# SPDX-License-Identifier: GPL-2.0
# Copyright (C) 2023 JELOS (https://github.com/JustEnoughLinuxOS)

PKG_NAME="quirks"
PKG_VERSION=""
PKG_LICENSE="GPLv2"
PKG_SITE=""
PKG_URL=""
PKG_DEPENDS_TARGET="toolchain autostart"
PKG_LONGDESC="Quirks is a simple package that provides device quirks."
PKG_TOOLCHAIN="manual"

makeinstall_target() {
  mkdir -p ${INSTALL}/usr/lib/autostart/quirks/platforms
  mkdir -p ${INSTALL}/usr/lib/autostart/quirks/devices
  if [ -d "${PKG_DIR}/devices" ]; then
    cp -a "${PKG_DIR}/devices/." "${INSTALL}/usr/lib/autostart/quirks/devices/"
  fi
  if [ -d "${PKG_DIR}/platforms/${DEVICE}" ]; then
    cp -r "${PKG_DIR}/platforms/${DEVICE}" ${INSTALL}/usr/lib/autostart/quirks/platforms/
  fi
  chmod -R 0755 ${INSTALL}/usr/lib/autostart/quirks

  # rediviva-shutdown-quiesce.service ExecStop calls this path.
  # The copy above also ships the script under the H700 quirk tree.
  if [ -f "${PKG_DIR}/platforms/${DEVICE}/bin/shutdown-quiesce" ]; then
    mkdir -p ${INSTALL}/usr/bin
    cp "${PKG_DIR}/platforms/${DEVICE}/bin/shutdown-quiesce" ${INSTALL}/usr/bin/shutdown-quiesce
    chmod 0755 ${INSTALL}/usr/bin/shutdown-quiesce
  fi

  # scripts/install copies system.d as well. This puts the unit in the
  # package staging tree next to the script it runs.
  if [ -f "${PKG_DIR}/system.d/rediviva-shutdown-quiesce.service" ]; then
    mkdir -p ${INSTALL}/usr/lib/systemd/system
    cp "${PKG_DIR}/system.d/rediviva-shutdown-quiesce.service" ${INSTALL}/usr/lib/systemd/system/
  fi
}

post_install() {
  enable_service led-poweroff.service
  enable_service rediviva-shutdown-quiesce.service
}
