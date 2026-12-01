# SPDX-License-Identifier: GPL-2.0
# Copyright (C) 2026-present ROCKNIX (https://github.com/ROCKNIX)

PKG_NAME="mako-notify"
PKG_VERSION="1.05uh"
PKG_LICENSE="GPL"
PKG_SITE="https://github.com/googlefonts/noto-emoji"
PKG_URL="https://github.com/googlefonts/noto-emoji/raw/9a5261d871451f9b5183c93483cbd68ed916b1e9/fonts/NotoEmoji-Regular.ttf"
PKG_SOURCE_NAME="NotoEmoji-Regular-1.05uh.ttf"
PKG_SHA256="415dc6290378574135b64c808dc640c1df7531973290c4970c51fdeb849cb0c5"
PKG_DEPENDS_TARGET="toolchain dbus"
PKG_LONGDESC="On-screen messages for sway, plus themed volume and brightness bars"
PKG_TOOLCHAIN="make"

unpack() {
  mkdir -p ${PKG_BUILD}
  cp -f ${SOURCES}/${PKG_NAME}/${PKG_SOURCE_NAME} ${PKG_BUILD}/NotoEmoji-Regular.ttf
}

pre_make_target() {
  mkdir -p ${PKG_BUILD}/glyphs
  /usr/bin/gcc -O2 -Wall -Wextra -o ${PKG_BUILD}/render-osd-glyphs \
    ${PKG_BUILD}/render-osd-glyphs.c ${PKG_BUILD}/osd_png.c -lm
  ${PKG_BUILD}/render-osd-glyphs \
    --font ${PKG_BUILD}/NotoEmoji-Regular.ttf \
    --out ${PKG_BUILD}/glyphs
}

makeinstall_target() {
  mkdir -p ${INSTALL}/usr/bin
  mkdir -p ${INSTALL}/usr/lib/osd
  mkdir -p ${INSTALL}/usr/share/osd/glyphs
  cp -a ${PKG_BUILD}/mako-notify ${INSTALL}/usr/bin
  cp -a ${PKG_BUILD}/osd-recolor ${INSTALL}/usr/bin
  cp -a ${PKG_BUILD}/osd-notify ${PKG_BUILD}/osd-style ${INSTALL}/usr/bin
  chmod 0755 ${INSTALL}/usr/bin/osd-notify ${INSTALL}/usr/bin/osd-style
  cp -a ${PKG_BUILD}/osd-repeat.sh ${INSTALL}/usr/lib/osd/repeat.sh
  cp -a ${PKG_BUILD}/glyphs/volume.png \
    ${PKG_BUILD}/glyphs/volume-muted.png \
    ${PKG_BUILD}/glyphs/brightness.png \
    ${INSTALL}/usr/share/osd/glyphs/
  cp -a ${PKG_BUILD}/glyphs/LICENSE-OSD.txt ${INSTALL}/usr/share/osd/glyphs/
  # The Noto Emoji file is a build input. The image gets the three PNGs only.
  if find ${INSTALL} \( -iname 'NotoEmoji*' -o -iname 'NotoColorEmoji*' \) | grep -q .; then
    echo "osd glyphs must not install the font file" >&2
    exit 1
  fi
}
