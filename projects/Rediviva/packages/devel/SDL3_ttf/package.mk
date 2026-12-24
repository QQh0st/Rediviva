# SPDX-License-Identifier: Zlib
# Copyright (C) 2026-present Rediviva

PKG_NAME="SDL3_ttf"
PKG_VERSION="3.2.2"
PKG_SHA256="63547d58d0185c833213885b635a2c0548201cc8f301e6587c0be1a67e1e045d"
PKG_LICENSE="Zlib"
PKG_SITE="https://github.com/libsdl-org/SDL_ttf"
PKG_URL="https://github.com/libsdl-org/SDL_ttf/releases/download/release-${PKG_VERSION}/${PKG_NAME}-${PKG_VERSION}.tar.gz"
PKG_DEPENDS_TARGET="toolchain SDL3 freetype harfbuzz"
PKG_LONGDESC="TrueType font library for SDL3."
PKG_TOOLCHAIN="cmake"

# The release tarball does not vendor FreeType or HarfBuzz. Linux builds
# use the system copies. Samples are off. Plutosvg is not packaged, so
# color emoji in SDL3_ttf stays off. PPSSPP standalone needs this library.
PKG_CMAKE_OPTS_TARGET="-DBUILD_SHARED_LIBS=ON \
                       -DSDLTTF_VENDORED=OFF \
                       -DSDLTTF_HARFBUZZ=ON \
                       -DSDLTTF_PLUTOSVG=OFF \
                       -DSDLTTF_SAMPLES=OFF \
                       -DSDLTTF_INSTALL=ON"
