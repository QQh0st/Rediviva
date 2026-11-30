# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2022-present JELOS (https://github.com/JustEnoughLinuxOS)

PKG_NAME="gpudriver"
PKG_VERSION=""
PKG_LICENSE="GPLv2"
PKG_SITE=""
PKG_URL=""
PKG_DEPENDS_TARGET=""
PKG_TOOLCHAIN="manual"
PKG_LONGDESC="GPU driver util for switching between panfrost and libmali"

post_makeinstall_target() {
  mkdir -p "${INSTALL}/usr/bin/"
  cp -v "${PKG_BUILD}/bin/gpudriver" "${INSTALL}/usr/bin/"
  
  # H700 uses panfrost and has no GPU device-tree overlay.
  PAN="panfrost"
  DTB_OVERLAY_LOAD=""
  DTB_OVERLAY_UNLOAD=""
  
  sed -e "s/@PAN@/${PAN}/g" \
      -i  ${INSTALL}/usr/bin/gpudriver

  sed -e "s/@DTB_OVERLAY_LOAD@/${DTB_OVERLAY_LOAD}/g" \
      -i  ${INSTALL}/usr/bin/gpudriver

  sed -e "s/@DTB_OVERLAY_UNLOAD@/${DTB_OVERLAY_UNLOAD}/g" \
      -i  ${INSTALL}/usr/bin/gpudriver
}