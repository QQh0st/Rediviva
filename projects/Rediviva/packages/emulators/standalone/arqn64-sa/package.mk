# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026-present Rediviva

PKG_NAME="arqn64-sa"
# v1.7, the latest tagged release. It includes the fallback that lets the
# GL renderer start on a device with no Vulkan driver. Later main is a
# nightly described as untested, and its new work is a Vulkan path this
# image does not build.
PKG_VERSION="e30f4bc96bd12dd351088b54990e3a45afa1edfd"
PKG_SHA256="36df6d5158598907ab01ce294b62bbe563bc7186004d9c1edc9a770357a14dd9"
PKG_LICENSE="GPL-2.0-or-later"
PKG_SITE="https://github.com/Arqulation/arqN64"
PKG_URL="${PKG_SITE}/archive/${PKG_VERSION}.tar.gz"
PKG_SOURCE_DIR="arqN64-${PKG_VERSION}"
PKG_DEPENDS_TARGET="toolchain SDL2 zlib"
PKG_LONGDESC="Standalone arqN64. The libretro core is not installed."
PKG_TOOLCHAIN="cmake"

# The GitHub archive does not contain git submodules. v1.7 records this
# arqulators commit, and the app will not configure without it.
ARQULATORS_VERSION="bba251512a00b651696b77c15f46d54abb38c24c"
ARQULATORS_SHA256="a4861b2bc1681d3d7f126b06e01b4b7f5986b2c0a8a7c551f6ca038bc547e9d9"
ARQULATORS_URL="https://github.com/Arqulation/Arqulators/archive/${ARQULATORS_VERSION}.tar.gz"

# ARQ_N64_TUNE would add -mtune=cortex-a55. The H700 toolchain already
# selects cortex-a53. Build the app only; ninja is given that target below.
# The app target also compiles its shaders with a host tool. A cross
# build makes that tool with the host compiler. The tool is not installed.
PKG_CMAKE_OPTS_TARGET="-DARQ_N64_APP=ON -DARQ_N64_TUNE=OFF"
PKG_MAKE_OPTS_TARGET="arq_n64-app"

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
  # The arqN64 archive contains an empty arqulators directory. Remove it
  # first, or mv nests the pinned tree inside that directory.
  rm -rf "${PKG_BUILD}/arqulators"
  tar -xzf "${archive}" -C "${PKG_BUILD}"
  mv "${PKG_BUILD}/Arqulators-${ARQULATORS_VERSION}" "${PKG_BUILD}/arqulators"
}

makeinstall_target() {
  mkdir -p ${INSTALL}/usr/bin
  cp -a arq_n64 ${INSTALL}/usr/bin
  cp -a ${PKG_DIR}/scripts/start_arq_n64.sh ${INSTALL}/usr/bin

  mkdir -p ${INSTALL}/usr/config/arq_n64
  cp -a ${PKG_DIR}/config/frontend.cfg ${INSTALL}/usr/config/arq_n64
  cp -a ${PKG_DIR}/config/arq_n64.cfg ${INSTALL}/usr/config/arq_n64
}
