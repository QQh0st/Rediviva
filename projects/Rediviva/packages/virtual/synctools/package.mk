# SPDX-License-Identifier: GPL-2.0
# Copyright (C) 2023 JELOS (https://github.com/JustEnoughLinuxOS)

PKG_NAME="synctools"
PKG_LICENSE="GPLv2"
PKG_SITE="https://rocknix.org"
PKG_SECTION="virtual"
PKG_LONGDESC="Local sync tools metapackage."

# rsync and syncthing stay. rclone and the cloud backup tools left the image.
PKG_DEPENDS_TARGET="rsync syncthing"

