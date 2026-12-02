#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Host check for the shared-mime-info cache. No cross toolchain.

set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
WRITER="${HERE}/write-mime-cache.sh"
WORK="$(mktemp -d)"
cleanup() {
    rm -rf "${WORK}"
}
trap cleanup EXIT

fail() {
    echo "FAIL $*" >&2
    exit 1
}

[ -x "${WRITER}" ] || fail "mime cache writer is missing"
command -v update-mime-database >/dev/null || fail "host update-mime-database is missing"
[ -f /tmp/glyphs/volume.png ] || fail "volume.png is missing"

plant_packages() {
    local root="$1"
    mkdir -p "${root}/usr/share/mime/packages"
    cat > "${root}/usr/share/mime/packages/png.xml" << 'EOF'
<?xml version="1.0" encoding="UTF-8"?>
<mime-info xmlns="http://www.freedesktop.org/standards/shared-mime-info">
  <mime-type type="image/png">
    <comment>PNG image</comment>
    <magic>
      <match type="string" value="\x89PNG\r\n\x1A\n" offset="0"/>
    </magic>
    <glob pattern="*.png"/>
  </mime-type>
</mime-info>
EOF
}

guess_type() {
    local share="$1"
    local file="$2"
    XDG_DATA_HOME="${WORK}/empty-home" XDG_DATA_DIRS="${share}" python3 - "${file}" << 'PY'
import sys
import gi
gi.require_version("Gio", "2.0")
from gi.repository import Gio
data = open(sys.argv[1], "rb").read(64)
guessed, uncertain = Gio.content_type_guess(sys.argv[1], data)
print(f"{guessed} uncertain={uncertain}")
PY
}

mkdir -p "${WORK}/empty-home"
PKG_PNG="/tmp/glyphs/volume.png"
NOEXT="${WORK}/volume"
cp "${PKG_PNG}" "${NOEXT}"

# The device tree: packages/ only. Gio cannot see image/png.
echo "packages only"
BARE="${WORK}/bare"
plant_packages "${BARE}"
[ ! -e "${BARE}/usr/share/mime/mime.cache" ] || fail "bare tree already has a cache"
bare_guess="$(guess_type "${BARE}/usr/share" "${NOEXT}")"
echo "packages only: ${bare_guess}"
case "${bare_guess}" in
    image/png*) fail "packages-only tree recognized a PNG" ;;
esac

echo "generated cache"
GEN="${WORK}/gen"
plant_packages "${GEN}"
bash "${WRITER}" \
    --mime-dir "${GEN}/usr/share/mime" \
    --updater "$(command -v update-mime-database)"
[ -s "${GEN}/usr/share/mime/mime.cache" ] || fail "mime.cache was not written"
# Major version 1, minor version 2, stored big endian.
header="$(od -An -t x1 -N 4 "${GEN}/usr/share/mime/mime.cache" | tr -d ' \n')"
[ "${header}" = "00010002" ] || fail "mime.cache header is ${header}"
gen_guess="$(guess_type "${GEN}/usr/share" "${NOEXT}")"
echo "generated cache: ${gen_guess}"
case "${gen_guess}" in
    "image/png uncertain=False") ;;
    *) fail "generated cache did not recognize a PNG (${gen_guess})" ;;
esac
named_guess="$(guess_type "${GEN}/usr/share" "${PKG_PNG}")"
echo "generated cache named png: ${named_guess}"
case "${named_guess}" in
    image/png*) ;;
    *) fail "generated cache did not recognize volume.png (${named_guess})" ;;
esac

if command -v gdk-pixbuf-csource >/dev/null; then
    set +e
    XDG_DATA_HOME="${WORK}/empty-home" XDG_DATA_DIRS="${BARE}/usr/share" \
        gdk-pixbuf-csource "${NOEXT}" >"${WORK}/csource-bare.out" 2>"${WORK}/csource-bare.err"
    bare_cs=$?
    set -e
    [ "${bare_cs}" -ne 0 ] || fail "gdk-pixbuf-csource loaded a PNG with no mime.cache"
    grep -q 'recognize the image file format' "${WORK}/csource-bare.err" \
        || fail "gdk-pixbuf-csource did not report an unrecognized format"
    echo "csource packages only: $(tr '\n' ' ' < "${WORK}/csource-bare.err")"
    XDG_DATA_HOME="${WORK}/empty-home" XDG_DATA_DIRS="${GEN}/usr/share" \
        gdk-pixbuf-csource "${NOEXT}" >"${WORK}/csource-gen.out" 2>"${WORK}/csource-gen.err"
    [ -s "${WORK}/csource-gen.out" ] || fail "gdk-pixbuf-csource wrote no output"
    echo "csource generated cache: OK ($(wc -c < "${WORK}/csource-gen.out") bytes)"
else
    echo "gdk-pixbuf-csource skipped"
fi

echo "missing updater"
set +e
bash "${WRITER}" --mime-dir "${GEN}/usr/share/mime" --updater "${WORK}/no-such-updater" \
    >"${WORK}/no-updater.out" 2>"${WORK}/no-updater.err"
no_rc=$?
set -e
[ "${no_rc}" -ne 0 ] || fail "a missing updater was accepted"
grep -q 'is not installed' "${WORK}/no-updater.err" || fail "missing updater was not reported"

echo "updater writes nothing"
cat > "${WORK}/empty-updater" << 'EOF'
#!/bin/bash
exit 0
EOF
chmod +x "${WORK}/empty-updater"
EMPTY="${WORK}/empty"
plant_packages "${EMPTY}"
set +e
bash "${WRITER}" --mime-dir "${EMPTY}/usr/share/mime" --updater "${WORK}/empty-updater" \
    >"${WORK}/empty.out" 2>"${WORK}/empty.err"
empty_rc=$?
set -e
[ "${empty_rc}" -ne 0 ] || fail "a cache that was not written was accepted"
grep -q 'mime.cache was not written' "${WORK}/empty.err" || fail "missing cache was not reported"

echo "missing packages"
set +e
bash "${WRITER}" --mime-dir "${WORK}/nowhere" --updater "$(command -v update-mime-database)" \
    >"${WORK}/nopkg.out" 2>"${WORK}/nopkg.err"
nopkg_rc=$?
set -e
[ "${nopkg_rc}" -ne 0 ] || fail "a tree with no packages directory was accepted"
grep -q 'packages was not installed' "${WORK}/nopkg.err" || fail "missing packages was not reported"

PKG="${HERE}/../package.mk"
grep -q 'write-mime-cache.sh' "${PKG}" || fail "package.mk does not write the mime cache"
grep -q 'TOOLCHAIN}/bin/update-mime-database' "${PKG}" || fail "package.mk does not use the host updater"
if awk '
    /post_makeinstall_target/ { in_post = 1 }
    in_post && /if \[.*WINDOWMANAGER/ { found = 1 }
    END { exit found ? 0 : 1 }
' "${PKG}"; then
    fail "mime cache generation is still gated on WINDOWMANAGER"
fi
H700="${HERE}/../../../../devices/H700/options"
grep -q 'WINDOWMANAGER="swaywm-env"' "${H700}" || fail "H700 window manager is not swaywm-env"

echo "mime.cache checks ok"
