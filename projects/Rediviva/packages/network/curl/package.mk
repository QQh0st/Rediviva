# SPDX-License-Identifier: curl
# Copyright (C) 2026-present Rediviva

PKG_NAME="curl"
PKG_VERSION="8.24.0"
PKG_SHA256="fc2186817a3966cc99567da5d7284bcd5ed0538d654a634f666ebeeeebe4b174"
PKG_LICENSE="curl"
PKG_SITE="https://curl.se"
PKG_URL="https://curl.se/download/${PKG_NAME}-${PKG_VERSION}.tar.xz"
PKG_DEPENDS_TARGET="toolchain zlib openssl"
PKG_LONGDESC="Command line tool and library for transferring data with URLs."
PKG_TOOLCHAIN="configure"

# Flycast standalone links libcurl. This image has no HTTP/2, PSL, or
# compression libraries for curl, so those stay off. OpenSSL is already
# in the image. Cross-compilation skips curl's CA path detection, so the
# target CA bundle is set here to /etc/ssl/cacert.pem. That path is the
# runtime symlink to /run/rediviva/cacert.pem. --without-ca-path keeps
# curl from looking for hashed certificates in a CA directory.
PKG_CONFIGURE_OPTS_TARGET="--with-openssl=${SYSROOT_PREFIX}/usr \
                           --with-ca-bundle=/etc/ssl/cacert.pem \
                           --without-ca-path \
                           --without-libpsl \
                           --without-nghttp2 \
                           --without-nghttp3 \
                           --without-ngtcp2 \
                           --without-brotli \
                           --without-zstd \
                           --without-libidn2 \
                           --without-librtmp \
                           --without-libssh2 \
                           --disable-ldap \
                           --disable-ldaps \
                           --disable-manual \
                           --disable-docs \
                           --disable-static \
                           --enable-shared"
