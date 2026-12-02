#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Host check for the gdk-pixbuf loader cache. No cross toolchain.

set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
WRITER="${HERE}/write-loaders-cache.sh"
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
[ -f "${WRITER}" ] || fail "cache writer is missing"
[ ! -f "${HERE}/install-loaders-cache.sh" ] || fail "cache rewriter is still present"
grep -q 'libpixbufloader-png.so' "${CATALOG}" || fail "catalog does not name the png loader"

# Plant every catalog loader except svg. svg is not built by this package.
plant_modules() {
    local root="$1"
    local libdir="$2"
    local skip="${3:-}"
    local dir="${root}${libdir}/gdk-pixbuf-2.0/2.10.0/loaders"
    local line base
    mkdir -p "${dir}"
    while IFS= read -r line || [ -n "${line}" ]; do
        base="$(printf '%s\n' "${line}" | sed -n 's#^.*/\(libpixbufloader-[^"]*\.so\)"$#\1#p')"
        [ -n "${base}" ] || continue
        if [ "${base}" = "libpixbufloader-svg.so" ]; then
            continue
        fi
        if [ -n "${skip}" ] && [ "${base}" = "${skip}" ]; then
            continue
        fi
        : > "${dir}/${base}"
    done < "${CATALOG}"
}

expect_module() {
    local cache="$1"
    local path="$2"
    local name="$3"
    awk -v path="\"${path}\"" -v name="\"${name}\" " '
        $0 == path {
            getline
            if (index($0, name) == 1) {
                found = 1
            }
        }
        END { exit found ? 0 : 1 }
    ' "${cache}" || fail "${name} is not recorded at ${path}"
}

reject_library() {
    local cache="$1"
    if grep -q 'libgdk_pixbuf-2.0.so' "${cache}"; then
        fail "${cache} names the main library"
    fi
}

# Non-x11 install: loader .so files, including png, and no main library.
echo "module install"
MOD="${WORK}/modules"
plant_modules "${MOD}" /usr/lib
bash "${WRITER}" --install "${MOD}" --libdir /usr/lib --catalog "${CATALOG}" --require png
CACHE="${MOD}/usr/lib/gdk-pixbuf-2.0/2.10.0/loaders.cache"
[ -f "${CACHE}" ] || fail "module cache was not written"
expect_module "${CACHE}" \
    /usr/lib/gdk-pixbuf-2.0/2.10.0/loaders/libpixbufloader-png.so png
expect_module "${CACHE}" \
    /usr/lib/gdk-pixbuf-2.0/2.10.0/loaders/libpixbufloader-jpeg.so jpeg
expect_module "${CACHE}" \
    /usr/lib/gdk-pixbuf-2.0/2.10.0/loaders/libpixbufloader-gif.so gif
reject_library "${CACHE}"
if grep -q 'libpixbufloader-svg.so' "${CACHE}" || grep -q '^"svg" ' "${CACHE}"; then
    fail "module cache kept svg, which this package does not build"
fi
# The png block keeps the catalog mime and magic. Only the path changes.
awk '
    $0 == "\"/usr/lib/gdk-pixbuf-2.0/2.10.0/loaders/libpixbufloader-png.so\"" { keep = 1 }
    keep { print }
    keep && $0 == "" { exit }
' "${CACHE}" > "${WORK}/png-block.txt"
grep -q '"image/png"' "${WORK}/png-block.txt" || fail "png block lost image/png"
grep -q 'PNG' "${WORK}/png-block.txt" || fail "png block lost the png signature"

# A loader .so that the catalog does not describe fails the build.
echo "unknown module"
UNK="${WORK}/unknown"
plant_modules "${UNK}" /usr/lib
: > "${UNK}/usr/lib/gdk-pixbuf-2.0/2.10.0/loaders/libpixbufloader-zzz.so"
set +e
bash "${WRITER}" --install "${UNK}" --libdir /usr/lib --catalog "${CATALOG}" --require png \
    >"${WORK}/unknown.out" 2>"${WORK}/unknown.err"
unk_rc=$?
set -e
[ "${unk_rc}" -ne 0 ] || fail "an uncatalogued loader was accepted"
grep -q 'libpixbufloader-zzz.so' "${WORK}/unknown.err" || fail "unknown loader was not named"

# Non-x11 requires the png module. Other modules do not satisfy that.
echo "missing png module"
NOPNG="${WORK}/nopng"
plant_modules "${NOPNG}" /usr/lib libpixbufloader-png.so
set +e
bash "${WRITER}" --install "${NOPNG}" --libdir /usr/lib --catalog "${CATALOG}" --require png \
    >"${WORK}/nopng.out" 2>"${WORK}/nopng.err"
nopng_rc=$?
set -e
[ "${nopng_rc}" -ne 0 ] || fail "a non-x11 install without the png module was accepted"
grep -q 'libpixbufloader-png.so is not installed' "${WORK}/nopng.err" \
    || fail "missing png module was not reported"

# The build check rejects a cache that names a missing loader, and one
# that names the main library even when that library file exists.
echo "cache check"
bash "${WRITER}" --check "${CACHE}" --install "${MOD}" --require png
rm -f "${MOD}/usr/lib/gdk-pixbuf-2.0/2.10.0/loaders/libpixbufloader-png.so"
set +e
bash "${WRITER}" --check "${CACHE}" --install "${MOD}" --require png \
    >"${WORK}/missing.out" 2>"${WORK}/missing.err"
miss_rc=$?
set -e
[ "${miss_rc}" -ne 0 ] || fail "a cache that names a missing loader was accepted"
grep -q 'libpixbufloader-png.so, which is not installed' "${WORK}/missing.err" \
    || fail "missing loader path was not named"
: > "${MOD}/usr/lib/gdk-pixbuf-2.0/2.10.0/loaders/libpixbufloader-png.so"

LIBCACHE="${WORK}/library.cache"
mkdir -p "${MOD}/usr/lib"
: > "${MOD}/usr/lib/libgdk_pixbuf-2.0.so.0"
{
    echo '"/usr/lib/libgdk_pixbuf-2.0.so.0"'
    echo '"png" 5 "gdk-pixbuf" "PNG" "LGPL"'
    echo
} > "${LIBCACHE}"
set +e
bash "${WRITER}" --check "${LIBCACHE}" --install "${MOD}" --require png \
    >"${WORK}/library.out" 2>"${WORK}/library.err"
lib_rc=$?
set -e
[ "${lib_rc}" -ne 0 ] || fail "a cache that names the main library was accepted"
grep -q 'not a loader module' "${WORK}/library.err" || fail "main library path was not rejected"

# x11 keeps png and jpeg built in, so those .so files are absent and are
# not required. Installed modules are still recorded. svg stays omitted.
echo "x11 modules"
X11="${WORK}/x11"
mkdir -p "${X11}/usr/lib/gdk-pixbuf-2.0/2.10.0/loaders"
: > "${X11}/usr/lib/gdk-pixbuf-2.0/2.10.0/loaders/libpixbufloader-gif.so"
: > "${X11}/usr/lib/libgdk_pixbuf-2.0.so.0"
bash "${WRITER}" --install "${X11}" --libdir /usr/lib --catalog "${CATALOG}"
XCACHE="${X11}/usr/lib/gdk-pixbuf-2.0/2.10.0/loaders.cache"
expect_module "${XCACHE}" \
    /usr/lib/gdk-pixbuf-2.0/2.10.0/loaders/libpixbufloader-gif.so gif
reject_library "${XCACHE}"
if grep -q 'libpixbufloader-png.so' "${XCACHE}"; then
    fail "x11 cache names the png .so that was not installed"
fi
if grep -q 'libpixbufloader-svg.so' "${XCACHE}"; then
    fail "x11 cache names the svg loader that was not installed"
fi

# Arm compat install: modules exist only under usr/lib32. The cache is
# written there. It does not use a /usr/lib cache or the aarch64 pass.
echo "lib32-only install"
L32ONLY="${WORK}/lib32-only"
plant_modules "${L32ONLY}" /usr/lib32
set +e
bash "${WRITER}" --install "${L32ONLY}" --libdir /usr/lib --catalog "${CATALOG}" --require png \
    >"${WORK}/lib32-wrong.out" 2>"${WORK}/lib32-wrong.err"
wrong_rc=$?
set -e
[ "${wrong_rc}" -ne 0 ] || fail "lib32 install accepted a /usr/lib cache"
grep -q 'no loader modules installed under /usr/lib/' "${WORK}/lib32-wrong.err" \
    || fail "lib32 install did not report the empty /usr/lib loader directory"
bash "${WRITER}" --install "${L32ONLY}" --libdir /usr/lib32 --catalog "${CATALOG}" --require png
L32ONLY_CACHE="${L32ONLY}/usr/lib32/gdk-pixbuf-2.0/2.10.0/loaders.cache"
[ -f "${L32ONLY_CACHE}" ] || fail "lib32-only cache was not written"
expect_module "${L32ONLY_CACHE}" \
    /usr/lib32/gdk-pixbuf-2.0/2.10.0/loaders/libpixbufloader-png.so png
expect_module "${L32ONLY_CACHE}" \
    /usr/lib32/gdk-pixbuf-2.0/2.10.0/loaders/libpixbufloader-gif.so gif
reject_library "${L32ONLY_CACHE}"
if grep -q '"/usr/lib/' "${L32ONLY_CACHE}"; then
    fail "lib32-only cache names /usr/lib"
fi
if grep -q 'libpixbufloader-svg.so' "${L32ONLY_CACHE}"; then
    fail "lib32-only cache names the svg loader that was not installed"
fi
rm -f "${L32ONLY}/usr/lib32/gdk-pixbuf-2.0/2.10.0/loaders/libpixbufloader-png.so"
set +e
bash "${WRITER}" --check "${L32ONLY_CACHE}" --install "${L32ONLY}" --require png \
    >"${WORK}/lib32-miss.out" 2>"${WORK}/lib32-miss.err"
l32_rc=$?
set -e
[ "${l32_rc}" -ne 0 ] || fail "lib32 cache naming a missing png module was accepted"
grep -q 'not installed' "${WORK}/lib32-miss.err" || fail "lib32 miss was not reported"

# package.mk builds modules on non-x11 and generates the cache from them.
PKG="${HERE}/../package.mk"
grep -q 'write-loaders-cache.sh' "${PKG}" || fail "package.mk does not generate the cache"
grep -q 'builtin_loaders=none' "${PKG}" || fail "package.mk does not build loader modules"
grep -q 'BUILD_OPTS_TARGET_LIBDIR' "${PKG}" || fail "package.mk does not use the build libdir"
grep -q -- '--require png' "${PKG}" || fail "package.mk does not require the png module"
if grep -q 'builtin_loaders=all' "${PKG}"; then
    fail "package.mk still builds every loader into the library"
fi
if grep -q 'install-loaders-cache.sh' "${PKG}"; then
    fail "package.mk still runs the cache rewriter"
fi
if grep -F -q -- '--libdir /usr/lib' "${PKG}"; then
    fail "package.mk hardcodes /usr/lib"
fi
LIB32="${HERE}/../../../compat/lib32/package.mk"
if grep -q 'install-loaders-cache.sh' "${LIB32}" || grep -q 'rewrite-lib32' "${LIB32}"; then
    fail "lib32 package still rewrites the pixbuf cache"
fi
if grep -q 'write-loaders-cache.sh' "${LIB32}"; then
    fail "lib32 package generates the cache instead of the arm pass"
fi

# The host gif loader is a real module. A cache this script writes for it
# must match gdk-pixbuf-query-loaders, and gdk-pixbuf must load a GIF
# through that cache. The same entry pointed at the main library must not.
host_gif=""
for candidate in \
    /usr/lib/x86_64-linux-gnu/gdk-pixbuf-2.0/2.10.0/loaders/libpixbufloader-gif.so \
    /usr/lib/gdk-pixbuf-2.0/2.10.0/loaders/libpixbufloader-gif.so
do
    if [ -e "${candidate}" ]; then
        host_gif="${candidate}"
        break
    fi
done
host_query=""
for candidate in \
    /usr/lib/x86_64-linux-gnu/gdk-pixbuf-2.0/gdk-pixbuf-query-loaders \
    /usr/bin/gdk-pixbuf-query-loaders
do
    if [ -x "${candidate}" ]; then
        host_query="${candidate}"
        break
    fi
done
if [ -n "${host_gif}" ] && [ -n "${host_query}" ] && pkg-config --exists gdk-pixbuf-2.0 && command -v gcc >/dev/null; then
    echo "host gif module"
    host_libdir="$(printf '%s\n' "${host_gif}" | sed 's#/gdk-pixbuf-2.0/2.10.0/loaders/libpixbufloader-gif.so$##')"
    HOST="${WORK}/host"
    host_dir="${HOST}${host_libdir}/gdk-pixbuf-2.0/2.10.0/loaders"
    mkdir -p "${host_dir}"
    ln -s "${host_gif}" "${host_dir}/libpixbufloader-gif.so"
    bash "${WRITER}" --install "${HOST}" --libdir "${host_libdir}" --catalog "${CATALOG}"
    HCACHE="${HOST}${host_libdir}/gdk-pixbuf-2.0/2.10.0/loaders.cache"
    "${host_query}" "${host_gif}" | sed '/^#/d;/^$/d' > "${WORK}/query-gif.txt"
    sed '/^#/d;/^$/d' "${HCACHE}" > "${WORK}/cache-gif.txt"
    diff -u "${WORK}/query-gif.txt" "${WORK}/cache-gif.txt" > "${WORK}/gif-diff.txt" \
        || fail "generated gif block does not match gdk-pixbuf-query-loaders"
    python3 - "${WORK}/dot.gif" << 'PY'
import sys
open(sys.argv[1], "wb").write(bytes.fromhex(
    "47494638396101000100800000ffffff00000021f90401000000002c"
    "000000000100010000020144003b"
))
PY
    gcc -o "${WORK}/pix" "${HERE}/pix-load.c" $(pkg-config --cflags --libs gdk-pixbuf-2.0)
    if ! GDK_PIXBUF_MODULE_FILE="${HCACHE}" "${WORK}/pix" "${WORK}/dot.gif" >"${WORK}/gif-ok.txt" 2>"${WORK}/gif-ok.err"; then
        cat "${WORK}/gif-ok.err" >&2
        fail "host gdk-pixbuf did not load a GIF through the generated cache"
    fi
    grep -q '^OK ' "${WORK}/gif-ok.txt" || fail "host GIF load did not report a size"
    echo "host gif loaded: $(cat "${WORK}/gif-ok.txt")"
    {
        echo "\"${host_libdir}/libgdk_pixbuf-2.0.so.0\""
        echo '"gif" 4 "gdk-pixbuf" "GIF" "LGPL"'
        echo '"image/gif" ""'
        echo '"gif" ""'
        echo '"GIF8" "" 100'
        echo
    } > "${WORK}/gif-library.cache"
    set +e
    GDK_PIXBUF_MODULE_FILE="${WORK}/gif-library.cache" "${WORK}/pix" "${WORK}/dot.gif" \
        >"${WORK}/gif-lib.txt" 2>"${WORK}/gif-lib.err"
    gif_lib_rc=$?
    set -e
    [ "${gif_lib_rc}" -ne 0 ] || fail "host gdk-pixbuf loaded a GIF through the main library"
    echo "host gif rejected via main library: $(tr '\n' ' ' < "${WORK}/gif-lib.err")"
    if python3 -c 'import gi; gi.require_version("GdkPixbuf", "2.0"); from gi.repository import GdkPixbuf' >/dev/null 2>&1; then
        gi_load() {
            GDK_PIXBUF_MODULE_FILE="$1" python3 - "$2" << 'PY'
import sys
import gi
gi.require_version("GdkPixbuf", "2.0")
from gi.repository import GdkPixbuf
try:
    pixbuf = GdkPixbuf.Pixbuf.new_from_file(sys.argv[1])
except Exception as error:
    print(f"FAIL {error}")
    sys.exit(1)
print(f"OK {pixbuf.get_width()}x{pixbuf.get_height()}")
PY
        }
        if ! gi_load "${HCACHE}" "${WORK}/dot.gif" >"${WORK}/gi-gif.txt" 2>"${WORK}/gi-gif.err"; then
            cat "${WORK}/gi-gif.err" >&2
            fail "GdkPixbuf did not load a GIF through the generated cache"
        fi
        echo "host GdkPixbuf gif: $(cat "${WORK}/gi-gif.txt")"
        set +e
        gi_load "${WORK}/gif-library.cache" "${WORK}/dot.gif" >"${WORK}/gi-bad.txt" 2>"${WORK}/gi-bad.err"
        gi_bad_rc=$?
        set -e
        [ "${gi_bad_rc}" -ne 0 ] || fail "GdkPixbuf loaded a GIF through the main library"
        echo "host GdkPixbuf gif via main library: $(tr '\n' ' ' < "${WORK}/gi-bad.txt")"
    else
        echo "host GdkPixbuf typelib skipped"
    fi
    if [ -f /tmp/glyphs/volume.png ]; then
        set +e
        GDK_PIXBUF_MODULE_FILE="${HCACHE}" "${WORK}/pix" /tmp/glyphs/volume.png \
            >"${WORK}/png-host.txt" 2>"${WORK}/png-host.err"
        png_rc=$?
        set -e
        if [ "${png_rc}" -eq 0 ]; then
            echo "host png with no png module: $(cat "${WORK}/png-host.txt") (built-in on this host)"
        else
            echo "host png with no png module failed: $(tr '\n' ' ' < "${WORK}/png-host.err")"
        fi
    fi
else
    echo "host gif module load skipped"
fi

echo "loaders.cache checks ok"
