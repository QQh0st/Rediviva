#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Host check for the gdk-pixbuf loader cache. No cross toolchain.

set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
INSTALLER="${HERE}/install-loaders-cache.sh"
CATALOG="${HERE}/loaders.cache"
WORK="$(mktemp -d)"
cleanup() {
    rm -rf "${WORK}"
}
trap cleanup EXIT

fail() {
    echo "FAIL $*" >&2
    exit 1
}

[ -f "${CATALOG}" ] || fail "catalog is missing"
grep -q 'libpixbufloader-png.so' "${CATALOG}" || fail "catalog does not name the png loader"

# Wayland install: the library is present and the loader directory is not.
WAY="${WORK}/wayland"
mkdir -p "${WAY}/usr/lib"
: > "${WAY}/usr/lib/libgdk_pixbuf-2.0.so.0"
bash "${INSTALLER}" --install "${WAY}" --libdir /usr/lib --static "${CATALOG}"
CACHE="${WAY}/usr/lib/gdk-pixbuf-2.0/2.10.0/loaders.cache"
[ -f "${CACHE}" ] || fail "wayland cache was not written"
if grep -q 'libpixbufloader-' "${CACHE}"; then
    fail "wayland cache still names a loader .so"
fi
grep -q '"/usr/lib/libgdk_pixbuf-2.0.so.0"' "${CACHE}" || fail "wayland cache does not point at the library"
grep -q '^"png" ' "${CACHE}" || fail "wayland cache has no png module"
grep -q '^"jpeg" ' "${CACHE}" || fail "wayland cache has no jpeg module"
if grep -q '^"svg" ' "${CACHE}"; then
    fail "wayland cache kept svg, which this package does not build"
fi
# A planted missing loader path must fail the same check the build runs.
CORRUPT="${WORK}/corrupt"
mkdir -p "${CORRUPT}/usr/lib"
: > "${CORRUPT}/usr/lib/libgdk_pixbuf-2.0.so.0"
bash "${INSTALLER}" --install "${CORRUPT}" --libdir /usr/lib --static "${CATALOG}"
CCACHE="${CORRUPT}/usr/lib/gdk-pixbuf-2.0/2.10.0/loaders.cache"
rm -f "${CORRUPT}/usr/lib/libgdk_pixbuf-2.0.so.0"
set +e
bash "${INSTALLER}" --install "${CORRUPT}" --libdir /usr/lib --static "${CATALOG}" \
    >"${WORK}/missing-lib.out" 2>"${WORK}/missing-lib.err"
missing_rc=$?
set -e
[ "${missing_rc}" -ne 0 ] || fail "missing library did not fail the build"
grep -q 'is not installed' "${WORK}/missing-lib.err" || fail "missing library was not reported"

# Restore and prove a planted missing loader path fails the check helper.
: > "${CORRUPT}/usr/lib/libgdk_pixbuf-2.0.so.0"
bash "${INSTALLER}" --install "${CORRUPT}" --libdir /usr/lib --static "${CATALOG}"
python3 - "${CCACHE}" << 'PY'
import sys
path = sys.argv[1]
text = open(path).read()
text = text.replace(
    '"/usr/lib/libgdk_pixbuf-2.0.so.0"',
    '"/usr/lib/gdk-pixbuf-2.0/2.10.0/loaders/libpixbufloader-png.so"',
    1,
)
open(path, "w").write(text)
PY
# Shell out to the function by re-executing a one-line checker copied from
# the installer: any quoted absolute path must exist.
set +e
bash -c '
set -euo pipefail
cache="$1"
root="$2"
while IFS= read -r line || [ -n "${line}" ]; do
    if [[ ! "${line}" =~ ^\"(/[^\"]+)\"$ ]]; then
        continue
    fi
    path="${BASH_REMATCH[1]}"
    if [ ! -e "${root}${path}" ]; then
        echo "gdk-pixbuf: loaders.cache names ${path}, which is not installed" >&2
        exit 1
    fi
done < "${cache}"
' _ "${CCACHE}" "${CORRUPT}" >"${WORK}/badpath.out" 2>"${WORK}/badpath.err"
bad_rc=$?
set -e
[ "${bad_rc}" -ne 0 ] || fail "a cache that names a missing loader was accepted"
grep -q 'libpixbufloader-png.so' "${WORK}/badpath.err" || fail "missing loader path was not named"

# x11-style install: a loader .so that exists keeps its path. png stays on
# the library because its .so is not installed. svg stays omitted.
X11="${WORK}/x11"
mkdir -p "${X11}/usr/lib/gdk-pixbuf-2.0/2.10.0/loaders"
: > "${X11}/usr/lib/libgdk_pixbuf-2.0.so.0"
: > "${X11}/usr/lib/gdk-pixbuf-2.0/2.10.0/loaders/libpixbufloader-gif.so"
bash "${INSTALLER}" --install "${X11}" --libdir /usr/lib --static "${CATALOG}"
XCACHE="${X11}/usr/lib/gdk-pixbuf-2.0/2.10.0/loaders.cache"
grep -q '"/usr/lib/gdk-pixbuf-2.0/2.10.0/loaders/libpixbufloader-gif.so"' "${XCACHE}" \
    || fail "installed gif loader was rewritten"
grep -q '"/usr/lib/libgdk_pixbuf-2.0.so.0"' "${XCACHE}" || fail "builtin png was not kept"
if grep -q 'libpixbufloader-png.so' "${XCACHE}"; then
    fail "x11 cache names the png .so that was not installed"
fi
if grep -q 'libpixbufloader-svg.so' "${XCACHE}"; then
    fail "x11 cache names the svg loader that was not installed"
fi

# Arm compat install: the library is only under usr/lib32. This does not
# copy a /usr/lib cache and does not run the aarch64 rewrite.
echo "lib32-only install"
L32ONLY="${WORK}/lib32-only"
mkdir -p "${L32ONLY}/usr/lib32/gdk-pixbuf-2.0/2.10.0/loaders"
: > "${L32ONLY}/usr/lib32/libgdk_pixbuf-2.0.so.0"
: > "${L32ONLY}/usr/lib32/gdk-pixbuf-2.0/2.10.0/loaders/libpixbufloader-gif.so"
set +e
bash "${INSTALLER}" --install "${L32ONLY}" --libdir /usr/lib --static "${CATALOG}" \
    >"${WORK}/lib32-wrong.out" 2>"${WORK}/lib32-wrong.err"
wrong_rc=$?
set -e
[ "${wrong_rc}" -ne 0 ] || fail "lib32 install accepted a /usr/lib cache path"
grep -q '/usr/lib/libgdk_pixbuf-2.0.so.0 is not installed' "${WORK}/lib32-wrong.err" \
    || fail "lib32 install did not report the missing /usr/lib library"
bash "${INSTALLER}" --install "${L32ONLY}" --libdir /usr/lib32 --static "${CATALOG}"
L32ONLY_CACHE="${L32ONLY}/usr/lib32/gdk-pixbuf-2.0/2.10.0/loaders.cache"
[ -f "${L32ONLY_CACHE}" ] || fail "lib32-only cache was not written"
grep -q '"/usr/lib32/libgdk_pixbuf-2.0.so.0"' "${L32ONLY_CACHE}" \
    || fail "lib32-only cache does not point at the lib32 library"
grep -q '"/usr/lib32/gdk-pixbuf-2.0/2.10.0/loaders/libpixbufloader-gif.so"' "${L32ONLY_CACHE}" \
    || fail "lib32-only cache dropped the installed gif loader"
grep -q '^"png" ' "${L32ONLY_CACHE}" || fail "lib32-only cache has no png module"
if grep -q '"/usr/lib/libgdk_pixbuf' "${L32ONLY_CACHE}"; then
    fail "lib32-only cache names /usr/lib"
fi
if grep -q 'libpixbufloader-png.so' "${L32ONLY_CACHE}"; then
    fail "lib32-only cache names the png .so that was not installed"
fi
if grep -q 'libpixbufloader-svg.so' "${L32ONLY_CACHE}"; then
    fail "lib32-only cache names the svg loader that was not installed"
fi
rm -f "${L32ONLY}/usr/lib32/libgdk_pixbuf-2.0.so.0"
set +e
bash "${INSTALLER}" --install "${L32ONLY}" --libdir /usr/lib32 --static "${CATALOG}" \
    >"${WORK}/lib32-only-miss.out" 2>"${WORK}/lib32-only-miss.err"
only_rc=$?
set -e
[ "${only_rc}" -ne 0 ] || fail "lib32-only install accepted a missing library"
grep -q '/usr/lib32/libgdk_pixbuf-2.0.so.0 is not installed' "${WORK}/lib32-only-miss.err" \
    || fail "lib32-only miss was not reported"

# lib32: the copied cache names /usr/lib. Rewrite it and require the
# /usr/lib32 files.
L32="${WORK}/lib32"
mkdir -p "${L32}/usr/lib32"
cp -a "${WAY}/usr/lib/." "${L32}/usr/lib32/"
# The wayland cache points at /usr/lib. After the copy those paths dangle.
if bash "${INSTALLER}" --rewrite-lib32 "${L32}" >"${WORK}/lib32.out" 2>"${WORK}/lib32.err"; then
    :
else
    cat "${WORK}/lib32.err" >&2
    fail "lib32 rewrite failed"
fi
L32CACHE="${L32}/usr/lib32/gdk-pixbuf-2.0/2.10.0/loaders.cache"
grep -q '"/usr/lib32/libgdk_pixbuf-2.0.so.0"' "${L32CACHE}" || fail "lib32 cache was not rewritten"
if grep -q '"/usr/lib/libgdk_pixbuf' "${L32CACHE}"; then
    fail "lib32 cache still names /usr/lib"
fi
rm -f "${L32}/usr/lib32/libgdk_pixbuf-2.0.so.0"
# Put the dangling path back and rewrite again. The check must fail.
printf '%s\n' '"/usr/lib/libgdk_pixbuf-2.0.so.0"' > "${L32CACHE}"
printf '%s\n' '"png" 5 "gdk-pixbuf" "PNG" "LGPL"' >> "${L32CACHE}"
set +e
bash "${INSTALLER}" --rewrite-lib32 "${L32}" >"${WORK}/lib32-miss.out" 2>"${WORK}/lib32-miss.err"
l32_rc=$?
set -e
[ "${l32_rc}" -ne 0 ] || fail "lib32 cache naming a missing library was accepted"
grep -q 'is not installed' "${WORK}/lib32-miss.err" || fail "lib32 miss was not reported"

# package.mk must generate the cache instead of copying the catalog.
PKG="${HERE}/../package.mk"
grep -q 'install-loaders-cache.sh' "${PKG}" || fail "package.mk does not generate the cache"
grep -q 'BUILD_OPTS_TARGET_LIBDIR' "${PKG}" || fail "package.mk does not use the build libdir"
if grep -F -q -- '--libdir /usr/lib' "${PKG}"; then
    fail "package.mk hardcodes /usr/lib"
fi
if grep -F -q 'cp ${PKG_DIR}/config/*' "${PKG}"; then
    fail "package.mk still copies the static catalog"
fi
LIB32="${HERE}/../../../compat/lib32/package.mk"
grep -q 'rewrite-lib32' "${LIB32}" || fail "lib32 package does not rewrite the cache"

echo "loaders.cache checks ok"
