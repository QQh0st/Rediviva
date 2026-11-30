# SPDX-License-Identifier: GPL-2.0
# Copyright (C) 2024-present ROCKNIX (https://github.com/ROCKNIX)

. ${ROOT}/packages/network/iwd/package.mk

pre_configure_target() {
  export LIBS="-lncurses -ltinfo"
}

post_makeinstall_target() {
  rm -rf ${INSTALL}/usr/lib/systemd/system

  mkdir -p ${INSTALL}/etc/iwd
  case "${DEVICE}" in
    *)      cp -P ${PKG_DIR}/sources/main.conf        ${INSTALL}/etc/iwd/main.conf ;;
  esac

  mkdir -p ${INSTALL}/usr/bin
  cp -P ${PKG_DIR}/scripts/iwd-migrate ${INSTALL}/usr/bin/iwd-migrate
  cp -P ${PKG_DIR}/scripts/iwd-online ${INSTALL}/usr/bin/iwd-online
  chmod 0755 ${INSTALL}/usr/bin/iwd-migrate ${INSTALL}/usr/bin/iwd-online
}

post_install() {
  enable_service iwd.service
  enable_service iwd-migrate.service
  enable_service network-online.service
}
