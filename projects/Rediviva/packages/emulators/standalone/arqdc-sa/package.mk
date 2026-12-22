# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026-present Rediviva

PKG_NAME="arqdc-sa"
# v1.1. The annotated tag peels to this commit.
PKG_VERSION="ff305640d4de2cf052f5efa151a98eb18319f84d"
PKG_SHA256="c2c208a5e9590be077308474bc043999d74ec4be9532acc839f6e31a07ec877d"
PKG_LICENSE="GPL-2.0-or-later"
PKG_SITE="https://github.com/Arqulation/arqDC"
PKG_URL="${PKG_SITE}/archive/${PKG_VERSION}.tar.gz"
PKG_SOURCE_DIR="arqDC-${PKG_VERSION}"
PKG_DEPENDS_TARGET="toolchain SDL2 zlib"
PKG_LONGDESC="Standalone arqDC. The libretro core is not installed."
PKG_TOOLCHAIN="cmake"

# The GitHub archive does not contain git submodules. v1.1 records this
# arqulators commit, and the app will not configure without it.
ARQULATORS_VERSION="759487aefd092e8451ccda057ad2dd98f5639a37"
ARQULATORS_SHA256="87c53578512ec281c339fd686e4114a9dcbd53dd55ecbc3577a994c14cc2dea5"
ARQULATORS_URL="https://github.com/Arqulation/Arqulators/archive/${ARQULATORS_VERSION}.tar.gz"

# Build the app only. The libretro core is not installed.
PKG_CMAKE_OPTS_TARGET="-DARQ_DC_APP=ON"
PKG_MAKE_OPTS_TARGET="arq_dc-app"

post_unpack() {
  local archive="${SOURCES}/${PKG_NAME}/Arqulators-${ARQULATORS_VERSION}.tar.gz"

  mkdir -p "${SOURCES}/${PKG_NAME}"
  if [ ! -f "${archive}" ]; then
    # The toolchain library path can make wget load the wrong libssl.
    env -u LD_LIBRARY_PATH wget -O "${archive}.part" "${ARQULATORS_URL}"
    mv "${archive}.part" "${archive}"
  fi
  if ! echo "${ARQULATORS_SHA256}  ${archive}" | sha256sum -c -; then
    rm -f "${archive}"
    exit 1
  fi
  # The arqDC archive contains an empty arqulators directory. Remove it
  # first, or mv nests the pinned tree inside that directory.
  rm -rf "${PKG_BUILD}/arqulators"
  tar -xzf "${archive}" -C "${PKG_BUILD}"
  mv "${PKG_BUILD}/Arqulators-${ARQULATORS_VERSION}" "${PKG_BUILD}/arqulators"
}

makeinstall_target() {
  mkdir -p ${INSTALL}/usr/bin
  cp -a arq_dc ${INSTALL}/usr/bin
  cp -a ${PKG_DIR}/scripts/start_arq_dc.sh ${INSTALL}/usr/bin

  mkdir -p ${INSTALL}/usr/config/arq_dc
  cp -a ${PKG_DIR}/config/frontend.cfg ${INSTALL}/usr/config/arq_dc
  cp -a ${PKG_DIR}/config/arq_dc.cfg ${INSTALL}/usr/config/arq_dc
}
