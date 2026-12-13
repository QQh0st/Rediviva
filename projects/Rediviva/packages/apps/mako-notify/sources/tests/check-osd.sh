#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Host checks for the themed volume and brightness OSD.
# No compositor and no firmware image.

set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
REPO="$(cd "${ROOT}/../../../../../.." && pwd)"
WORK="$(mktemp -d)"
# The hold loop is a subshell and inherits this trap. Only the test shell
# should delete the fixture directory.
cleanup() {
    if [ "${BASHPID}" -eq "$$" ]; then
        rm -rf "${WORK}"
    fi
}
trap cleanup EXIT

fail() {
    echo "FAIL $*" >&2
    exit 1
}

need() {
    local got="$1"
    local want="$2"
    local label="$3"
    [ "${got}" = "${want}" ] || fail "${label}: got [${got}] want [${want}]"
}

config_value() {
    local file="$1"
    local section="$2"
    local key="$3"
    awk -v section="${section}" -v key="${key}" '
        BEGIN { cur = "GLOBAL"; found = 0 }
        /^#/ || /^$/ { next }
        /^\[/ {
            cur = $0
            gsub(/^\[|\]$/, "", cur)
            next
        }
        {
            if (cur != section)
                next
            eq = index($0, "=")
            if (eq < 1)
                next
            k = substr($0, 1, eq - 1)
            v = substr($0, eq + 1)
            if (k == key) {
                print v
                found = 1
                exit 0
            }
        }
        END { if (!found) exit 1 }
    ' "${file}"
}

have_key() {
    local file="$1"
    local section="$2"
    local key="$3"
    config_value "${file}" "${section}" "${key}" >/dev/null 2>&1
}

echo "compile glyph tools"
gcc -O2 -Wall -Wextra -I"${ROOT}" -o "${WORK}/render-osd-glyphs" \
    "${ROOT}/render-osd-glyphs.c" "${ROOT}/osd_png.c" -lm
gcc -O2 -Wall -Wextra -I"${ROOT}" -o "${WORK}/osd-recolor" \
    "${ROOT}/osd-recolor.c" "${ROOT}/osd_png.c"

FONT="${WORK}/NotoEmoji-Regular.ttf"
SHA="415dc6290378574135b64c808dc640c1df7531973290c4970c51fdeb849cb0c5"
URL="https://github.com/googlefonts/noto-emoji/raw/9a5261d871451f9b5183c93483cbd68ed916b1e9/fonts/NotoEmoji-Regular.ttf"
echo "fetch pinned Noto Emoji monochrome"
curl -fsSL -o "${FONT}" "${URL}"
got_sha="$(sha256sum "${FONT}" | awk '{print $1}')"
need "${got_sha}" "${SHA}" "font sha256"

check_out="$("${WORK}/render-osd-glyphs" --font "${FONT}" --check)"
printf '%s\n' "${check_out}" | grep -q '^name=Noto Emoji$' || fail "font family is not Noto Emoji"
printf '%s\n' "${check_out}" | grep -q 'Color' && fail "monochrome check printed Color" || true
printf '%s\n' "${check_out}" | grep -q '^version=Version 1.05 uh$' || fail "font version"
printf '%s\n' "${check_out}" | grep -E -q '^cmap U\+1F50A [1-9]' || fail "U+1F50A missing"
printf '%s\n' "${check_out}" | grep -E -q '^cmap U\+1F507 [1-9]' || fail "U+1F507 missing"
printf '%s\n' "${check_out}" | grep -E -q '^cmap U\+2600 [1-9]' || fail "U+2600 missing"
if "${WORK}/render-osd-glyphs" --font "${FONT}" --check --require 10FFFF >/dev/null 2>"${WORK}/missing.err"; then
    fail "missing code point was accepted"
fi
grep -q 'U+10FFFF is missing' "${WORK}/missing.err" || fail "missing code point was not reported"

python3 - << PY
import pathlib
p = pathlib.Path("${WORK}/color-font.ttf")
# Minimal TrueType directory with a CBDT table. The generator must reject it
# before rasterizing.
def be16(n):
    return n.to_bytes(2, "big")
def be32(n):
    return n.to_bytes(4, "big")
tag = b"CBDT"
offset = 12 + 16
length = 4
entry = tag + be32(0) + be32(offset) + be32(length)
header = be32(0x00010000) + be16(1) + be16(16) + be16(0) + be16(0)
p.write_bytes(header + entry + b"\0\0\0\0")
PY
if "${WORK}/render-osd-glyphs" --font "${WORK}/color-font.ttf" --check >/dev/null 2>"${WORK}/color.err"; then
    fail "color font was accepted"
fi
grep -q 'not Noto Emoji monochrome' "${WORK}/color.err" || fail "color font reason"

mkdir -p "${WORK}/glyphs"
"${WORK}/render-osd-glyphs" --font "${FONT}" --out "${WORK}/glyphs" >/dev/null
for name in volume.png volume-muted.png brightness.png; do
    [ -f "${WORK}/glyphs/${name}" ] || fail "missing template ${name}"
    sample="$("${WORK}/osd-recolor" --sample --in "${WORK}/glyphs/${name}")"
    need "$(printf '%s\n' "${sample}" | sed -n 's/^width=//p')" "128" "${name} width"
    need "$(printf '%s\n' "${sample}" | sed -n 's/^height=//p')" "128" "${name} height"
    need "$(printf '%s\n' "${sample}" | sed -n 's/^corner=//p')" "0" "${name} corner is transparent"
    need "$(printf '%s\n' "${sample}" | sed -n 's/^max_r=//p')" "0" "${name} is black"
    need "$(printf '%s\n' "${sample}" | sed -n 's/^max_g=//p')" "0" "${name} green channel"
    need "$(printf '%s\n' "${sample}" | sed -n 's/^max_b=//p')" "0" "${name} blue channel"
    max_a="$(printf '%s\n' "${sample}" | sed -n 's/^max_a=//p')"
    [ "${max_a}" -gt 200 ] || fail "${name} did not rasterize (max alpha ${max_a})"
done

"${WORK}/osd-recolor" --in "${WORK}/glyphs/volume.png" --out "${WORK}/tinted.png" \
    --color "#D8BC7E" --opacity 85
tinted="$("${WORK}/osd-recolor" --sample --in "${WORK}/tinted.png")"
need "$(printf '%s\n' "${tinted}" | sed -n 's/^max_r=//p')" "216" "tinted red"
need "$(printf '%s\n' "${tinted}" | sed -n 's/^max_g=//p')" "188" "tinted green"
need "$(printf '%s\n' "${tinted}" | sed -n 's/^max_b=//p')" "126" "tinted blue"
need "$(printf '%s\n' "${tinted}" | sed -n 's/^max_a=//p')" "217" "85 percent alpha"
need "$(printf '%s\n' "${tinted}" | sed -n 's/^corner=//p')" "0" "tinted corner stays clear"

license="${ROOT}/glyphs/LICENSE-OSD.txt"
grep -q 'SIL Open Font License' "${license}" || fail "license note"
grep -q '415dc6290378574135b64c808dc640c1df7531973290c4970c51fdeb849cb0c5' "${license}" || fail "sha in license note"
grep -q 'U+1F50A' "${license}" || fail "speaker code point in license note"
grep -q 'U+1F507' "${license}" || fail "muted speaker code point in license note"
grep -q 'U+2600' "${license}" || fail "sun code point in license note"
grep -q 'is not installed' "${license}" || fail "license note must say the font is not installed"
grep -q 'Noto Color Emoji is not the input' "${license}" || fail "license note must reject color emoji"
# The font binary is not part of the image install.
grep -q 'NotoEmoji-Regular.ttf' "${ROOT}/../package.mk" || fail "package does not pin the font"
grep -q 'must not install the font file' "${ROOT}/../package.mk" || fail "package does not guard the install"
if grep -E -q 'cp .*NotoEmoji.*\$\{INSTALL\}|cp .*NotoEmoji.*\$INSTALL' "${ROOT}/../package.mk"; then
    fail "package install copies the font"
fi
grep -q 'gdk-pixbuf' "${REPO}/projects/Rediviva/packages/apps/mako-osd/package.mk" || fail "mako depends on gdk-pixbuf"
grep -q '\-Dicons=enabled' "${REPO}/projects/Rediviva/packages/apps/mako-osd/package.mk" || fail "icons are not required"

echo "mako style"
STYLE="${ROOT}/osd-style"
NOTIFY="${ROOT}/osd-notify"
chmod +x "${STYLE}" "${NOTIFY}"

expect_level() {
    local file="$1"
    local section="$2"
    local anchor="$3"
    need "$(config_value "${file}" "${section}" anchor)" "${anchor}" "${section} anchor"
    need "$(config_value "${file}" "${section}" width)" "300" "${section} width"
    need "$(config_value "${file}" "${section}" margin)" "10" "${section} margin"
    need "$(config_value "${file}" "${section}" outer-margin)" "0" "${section} outer-margin"
    need "$(config_value "${file}" "${section}" default-timeout)" "2500" "${section} timeout"
    need "$(config_value "${file}" "${section}" format)" "" "${section} format"
    need "$(config_value "${file}" "${section}" max-icon-size)" "48" "${section} icon size"
    need "$(config_value "${file}" "${section}" icon-location)" "left" "${section} icon side"
}

expect_colors() {
    local file="$1"
    local text="$2"
    local track="$3"
    local border="$4"
    local fill="$5"
    need "$(config_value "${file}" GLOBAL text-color)" "${text}" "global text"
    need "$(config_value "${file}" GLOBAL background-color)" "${track}" "global track"
    need "$(config_value "${file}" GLOBAL border-color)" "${border}" "global border"
    need "$(config_value "${file}" "app-name=osd-volume" progress-color)" "over ${fill}" "volume fill"
    need "$(config_value "${file}" "app-name=osd-brightness" progress-color)" "over ${fill}" "brightness fill"
    need "$(config_value "${file}" "app-name=osd-screenshot" text-color)" "${text}" "screenshot text"
    need "$(config_value "${file}" "app-name=osd-screenshot" background-color)" "${track}" "screenshot track"
    need "$(config_value "${file}" "app-name=rediviva-upgrade" text-color)" "${text}" "upgrade text"
    need "$(config_value "${file}" "app-name=rediviva-upgrade" background-color)" "${track}" "upgrade track"
    need "$(config_value "${file}" "app-name=rediviva-upgrade" border-color)" "${border}" "upgrade border"
    need "$(config_value "${file}" "app-name=rediviva-upgrade" border-size)" "0" "upgrade border size"
    if have_key "${file}" "app-name=osd-screenshot" progress-color; then
        fail "screenshot criteria set a progress color"
    fi
    if have_key "${file}" "app-name=osd-screenshot" value; then
        fail "screenshot criteria set a value"
    fi
}

print_style() {
    OSD_THEME_DIR="$1" OSD_SHARE_DIR="${WORK}/empty-share" "${STYLE}" print
}

default_theme="${REPO}/projects/Rediviva/packages/ui/onion-launcher/sources/themes/default"
cfg="${WORK}/default.cfg"
print_style "${default_theme}" > "${cfg}"
need "$(config_value "${cfg}" GLOBAL layer)" "overlay" "layer"
need "$(config_value "${cfg}" GLOBAL anchor)" "top-center" "global anchor"
need "$(config_value "${cfg}" GLOBAL width)" "400" "global width"
need "$(config_value "${cfg}" GLOBAL margin)" "10" "global margin"
need "$(config_value "${cfg}" GLOBAL outer-margin)" "0" "global outer-margin"
need "$(config_value "${cfg}" GLOBAL format)" "%s" "global format"
need "$(config_value "${cfg}" GLOBAL default-timeout)" "1500" "global timeout"
expect_level "${cfg}" "app-name=osd-brightness" "top-left"
expect_level "${cfg}" "app-name=osd-volume" "top-right"
need "$(config_value "${cfg}" "app-name=osd-screenshot" anchor)" "top-center" "screenshot anchor"
need "$(config_value "${cfg}" "app-name=osd-screenshot" width)" "400" "screenshot width"
need "$(config_value "${cfg}" "app-name=osd-screenshot" margin)" "10" "screenshot margin"
need "$(config_value "${cfg}" "app-name=osd-screenshot" format)" "%s" "screenshot format"
need "$(config_value "${cfg}" "app-name=osd-screenshot" default-timeout)" "1500" "screenshot timeout"
need "$(config_value "${cfg}" GLOBAL font)" "monospace 30" "global font unchanged"
if have_key "${cfg}" GLOBAL padding; then
    fail "global criteria set padding"
fi
if have_key "${cfg}" GLOBAL height; then
    fail "global criteria set a height"
fi
if have_key "${cfg}" "app-name=osd-brightness" height; then
    fail "brightness criteria set a height"
fi
if have_key "${cfg}" "app-name=osd-volume" font; then
    fail "volume criteria set a font"
fi
if have_key "${cfg}" "app-name=osd-screenshot" height; then
    fail "screenshot criteria set a height"
fi
need "$(config_value "${cfg}" "app-name=rediviva-upgrade" anchor)" "top-center" "upgrade anchor"
need "$(config_value "${cfg}" "app-name=rediviva-upgrade" width)" "580" "upgrade width"
need "$(config_value "${cfg}" "app-name=rediviva-upgrade" height)" "180" "upgrade height"
need "$(config_value "${cfg}" "app-name=rediviva-upgrade" font)" "sans-serif 15" "upgrade font"
need "$(config_value "${cfg}" "app-name=rediviva-upgrade" padding)" "12" "upgrade padding"
need "$(config_value "${cfg}" "app-name=rediviva-upgrade" margin)" "10" "upgrade margin"
need "$(config_value "${cfg}" "app-name=rediviva-upgrade" outer-margin)" "0" "upgrade outer margin"
need "$(config_value "${cfg}" "app-name=rediviva-upgrade" default-timeout)" "10000" "upgrade timeout"
need "$(config_value "${cfg}" "app-name=rediviva-upgrade" format)" "%s" "upgrade format"
need "$(config_value "${cfg}" "app-name=rediviva-upgrade" icons)" "0" "upgrade icons"
need "$(config_value "${cfg}" "app-name=rediviva-upgrade" text-alignment)" "center" "upgrade alignment"
expect_colors "${cfg}" "#F4EBDDD9" "#2B2A28D9" "#D8BC7ED9" "#E8A0CCD9"
grep -q '^# osd-icon=#D8BC7E$' "${cfg}" || fail "default glyph color"
grep -q '^# osd-opacity=85$' "${cfg}" || fail "default opacity comment"

mkdir -p "${WORK}/custom"
cat > "${WORK}/custom/theme.json" << 'EOF'
{
  "name": "OSD Sample",
  "colors": {
    "background": "#111111",
    "highlight": "#222222",
    "hint": "#333333",
    "title": "#444444",
    "icon": "#555555"
  },
  "osd": {
    "fill": "#ABC",
    "track": "#010203",
    "border": "#0A0B0C",
    "text": "#ABCDEF",
    "icon": "#102030",
    "opacity": 50
  }
}
EOF
print_style "${WORK}/custom" > "${WORK}/custom.cfg"
expect_colors "${WORK}/custom.cfg" "#ABCDEF80" "#01020380" "#0A0B0C80" "#AABBCC80"
grep -q '^# osd-icon=#102030$' "${WORK}/custom.cfg" || fail "custom glyph color"
grep -q '^# osd-opacity=50$' "${WORK}/custom.cfg" || fail "custom opacity"

mkdir -p "${WORK}/clamp"
printf '%s\n' '{ "osd": { "opacity": 140 } }' > "${WORK}/clamp/theme.json"
print_style "${WORK}/clamp" > "${WORK}/clamp.cfg"
need "$(config_value "${WORK}/clamp.cfg" GLOBAL text-color)" "#F4EBDDFF" "clamped opacity"

mkdir -p "${WORK}/low"
printf '%s\n' '{ "osd": { "opacity": -4 } }' > "${WORK}/low/theme.json"
print_style "${WORK}/low" > "${WORK}/low.cfg"
need "$(config_value "${WORK}/low.cfg" GLOBAL text-color)" "#F4EBDD00" "zero opacity"

mkdir -p "${WORK}/fraction"
printf '%s\n' '{ "osd": { "opacity": 85.5 } }' > "${WORK}/fraction/theme.json"
print_style "${WORK}/fraction" > "${WORK}/fraction.cfg"
need "$(config_value "${WORK}/fraction.cfg" GLOBAL text-color)" "#F4EBDDD9" "fractional opacity ignored"

mkdir -p "${WORK}/textop"
printf '%s\n' '{ "osd": { "opacity": "90" } }' > "${WORK}/textop/theme.json"
print_style "${WORK}/textop" > "${WORK}/textop.cfg"
need "$(config_value "${WORK}/textop.cfg" GLOBAL text-color)" "#F4EBDDD9" "string opacity ignored"

mkdir -p "${WORK}/noicon/themes/default"
cp "${default_theme}/theme.json" "${WORK}/noicon/themes/default/theme.json"
mkdir -p "${WORK}/hintonly"
printf '%s\n' '{ "colors": { "hint": "#112233" } }' > "${WORK}/hintonly/theme.json"
print_style "${WORK}/hintonly" > "${WORK}/hintonly.cfg"
grep -q '^# osd-icon=#112233$' "${WORK}/hintonly.cfg" || fail "icon falls back to hint"

mkdir -p "${WORK}/state/themes/Builtin"
printf '%s\n' '{ "colors": { "highlight": "#010101" } }' > "${WORK}/state/themes/Builtin/theme.json"
printf '%s\n' "${WORK}/state/themes/Builtin" > "${WORK}/state/current-theme"
OSD_THEME_DIR="" OSD_STATE_DIR="${WORK}/state" OSD_SHARE_DIR="${WORK}/noicon" \
    "${STYLE}" print > "${WORK}/retired.cfg"
need "$(config_value "${WORK}/retired.cfg" "app-name=osd-volume" progress-color)" "over #E8A0CCD9" "retired theme uses Default"

echo "notify fields"
cache="${WORK}/cache"
export OSD_GLYPH_DIR="${WORK}/glyphs"
export OSD_CACHE_DIR="${cache}"
export OSD_RECOLOR="${WORK}/osd-recolor"
export OSD_MAKO_CONFIG="${WORK}/mako.cfg"
export OSD_THEME_DIR="${default_theme}"
export OSD_SHARE_DIR="${WORK}/empty-share"
notify_out="$(OSD_VOLUME=40 "${NOTIFY}" --dry-run volume -no-es)"
need "$(printf '%s\n' "${notify_out}" | sed -n 's/^app-name=//p')" "osd-volume" "volume app"
need "$(printf '%s\n' "${notify_out}" | sed -n 's/^category=//p')" "osd-volume" "volume category"
need "$(printf '%s\n' "${notify_out}" | sed -n 's/^value=//p')" "40" "volume value"
need "$(printf '%s\n' "${notify_out}" | sed -n 's/^tag=//p')" "osd-volume" "volume tag"
need "$(printf '%s\n' "${notify_out}" | sed -n 's/^timeout=//p')" "-1" "server timeout"
need "$(printf '%s\n' "${notify_out}" | sed -n 's/^icon=//p')" "${cache}/volume.png" "volume icon"
need "$(printf '%s\n' "${notify_out}" | sed -n 's/^summary=//p')" "" "volume has no text"
need "$(printf '%s\n' "${notify_out}" | sed -n 's/^flag=//p')" "-no-es" "volume keeps -no-es"
[ -f "${cache}/volume.png" ] || fail "volume glyph was not recolored"
mute_out="$(OSD_VOLUME=0 "${NOTIFY}" --dry-run volume)"
need "$(printf '%s\n' "${mute_out}" | sed -n 's/^value=//p')" "0" "mute value"
need "$(printf '%s\n' "${mute_out}" | sed -n 's/^icon=//p')" "${cache}/volume-muted.png" "mute glyph"
bright_out="$(OSD_BRIGHTNESS=5 "${NOTIFY}" --dry-run brightness)"
need "$(printf '%s\n' "${bright_out}" | sed -n 's/^app-name=//p')" "osd-brightness" "brightness app"
need "$(printf '%s\n' "${bright_out}" | sed -n 's/^value=//p')" "5" "brightness percent"
need "$(printf '%s\n' "${bright_out}" | sed -n 's/^icon=//p')" "${cache}/brightness.png" "brightness glyph"
shot_out="$("${NOTIFY}" --dry-run screenshot -no-ra)"
need "$(printf '%s\n' "${shot_out}" | sed -n 's/^app-name=//p')" "osd-screenshot" "screenshot app"
need "$(printf '%s\n' "${shot_out}" | sed -n 's/^summary=//p')" "Screenshot Saved" "screenshot text"
need "$(printf '%s\n' "${shot_out}" | sed -n 's/^flag=//p')" "-no-ra" "screenshot flag"
printf '%s\n' "${shot_out}" | grep -q '^value=' && fail "screenshot sent a value hint" || true
need "$(config_value "${OSD_MAKO_CONFIG}" "app-name=osd-volume" anchor)" "top-right" "written volume anchor"
need "$(config_value "${OSD_MAKO_CONFIG}" "app-name=osd-brightness" anchor)" "top-left" "written brightness anchor"

echo "style skips a rewrite when the theme is unchanged"
mkdir -p "${WORK}/bin" "${WORK}/fast-theme" "${WORK}/fast-cache"
RELOAD_LOG="${WORK}/reload.log"
: > "${RELOAD_LOG}"
cat > "${WORK}/bin/makoctl" << EOF
#!/bin/bash
printf 'reload\n' >> "${RELOAD_LOG}"
EOF
chmod +x "${WORK}/bin/makoctl"
cp "${WORK}/custom/theme.json" "${WORK}/fast-theme/theme.json"
fast_apply() {
    PATH="${WORK}/bin:${PATH}" \
        OSD_THEME_DIR="${WORK}/fast-theme" \
        OSD_CACHE_DIR="${WORK}/fast-cache" \
        OSD_MAKO_CONFIG="${WORK}/fast.cfg" \
        OSD_GLYPH_DIR="${WORK}/glyphs" \
        OSD_RECOLOR="$1" \
        OSD_SHARE_DIR="${WORK}/empty-share" \
        OSD_SKIP_RELOAD= \
        "${STYLE}" apply
}
fast_apply "${WORK}/osd-recolor"
need "$(grep -c '^reload$' "${RELOAD_LOG}")" "1" "first apply reloads mako"
cp "${WORK}/fast.cfg" "${WORK}/fast.before"
cat > "${WORK}/bin/osd-recolor" << 'EOF'
#!/bin/bash
echo "recolor ran" >&2
exit 1
EOF
chmod +x "${WORK}/bin/osd-recolor"
fast_apply "${WORK}/bin/osd-recolor"
cmp -s "${WORK}/fast.cfg" "${WORK}/fast.before" || fail "unchanged theme rewrote the mako config"
need "$(grep -c '^reload$' "${RELOAD_LOG}")" "1" "unchanged theme reloaded mako"
rm -f "${WORK}/fast.cfg"
fast_apply "${WORK}/bin/osd-recolor"
[ -f "${WORK}/fast.cfg" ] || fail "missing config was not written"
need "$(grep -c '^reload$' "${RELOAD_LOG}")" "2" "missing config did not reload mako"
# mtime is whole seconds. Wait so the edit cannot share the stamp's second.
/bin/sleep 1.1
python3 - "${WORK}/fast-theme/theme.json" << 'PY'
import pathlib, sys
path = pathlib.Path(sys.argv[1])
path.write_text(path.read_text().replace('"opacity": 50', '"opacity": 40'))
PY
fast_apply "${WORK}/osd-recolor"
need "$(config_value "${WORK}/fast.cfg" GLOBAL text-color)" "#ABCDEF66" "theme change recolored text"
need "$(grep -c '^reload$' "${RELOAD_LOG}")" "3" "theme change did not reload mako"
fast_apply "${WORK}/bin/osd-recolor"
need "$(grep -c '^reload$' "${RELOAD_LOG}")" "3" "second apply after a theme change reloaded mako"

echo "hold repeat"
LOG="${WORK}/repeat.log"
: > "${LOG}"
mkdir -p "${WORK}/bin"
cat > "${WORK}/bin/volume" << EOF
#!/bin/bash
printf 'adjust volume %s %s\n' "\$1" "\$(date +%s%N)" >> "${LOG}"
EOF
cat > "${WORK}/bin/brightness" << EOF
#!/bin/bash
printf 'adjust brightness %s %s\n' "\$1" "\$(date +%s%N)" >> "${LOG}"
EOF
cat > "${WORK}/bin/osd-notify" << EOF
#!/bin/bash
printf 'notify %s\n' "\$*" >> "${LOG}"
EOF
chmod +x "${WORK}/bin/volume" "${WORK}/bin/brightness" "${WORK}/bin/osd-notify"
export PATH="${WORK}/bin:${PATH}"
export OSD_NOTIFY_BIN="${WORK}/bin/osd-notify"
# shellcheck disable=SC1091
. "${ROOT}/osd-repeat.sh"
need "${OSD_REPEAT_INTERVAL}" "0.25" "repeat constant"
if grep -E -q 'VOLUME_REPEAT|0\.3|sleep 0\.1' "${ROOT}/osd-repeat.sh" \
    "${REPO}/projects/Rediviva/packages/sysutils/system-utils/sources/scripts/input_sense"; then
    fail "old two-phase volume timer is still present"
fi
grep -q 'osd_on_level_event brightness' \
    "${REPO}/projects/Rediviva/packages/sysutils/system-utils/sources/scripts/input_sense" \
    || fail "brightness hold does not use the level timer"
grep -q 'osd_on_level_event volume "${direction}" 2' \
    "${REPO}/projects/Rediviva/packages/sysutils/system-utils/sources/scripts/input_sense" \
    || fail "evdev value 2 is not ignored"
grep -q 'OSD_REPEAT_LIB' \
    "${REPO}/projects/Rediviva/packages/sysutils/system-utils/sources/scripts/input_sense" \
    || fail "input_sense does not source the repeat helper"

: > "${LOG}"
start_osd_repeat volume up
stop_osd_repeat
adjusts="$(grep -c '^adjust volume up ' "${LOG}" || true)"
need "${adjusts}" "1" "first step is immediate and the loop has not stepped yet"
notified=0
for _ in 1 2 3 4 5 6 7 8 9 10; do
    if grep -q '^notify volume$' "${LOG}"; then
        notified=1
        break
    fi
    /bin/sleep 0.05
done
[ "${notified}" -eq 1 ] || fail "first step notifies"

: > "${LOG}"
osd_on_level_event volume up 2
[ ! -s "${LOG}" ] || fail "evdev value 2 stepped or notified"

: > "${LOG}"
OSD_REPEAT_INTERVAL=0.05
start_osd_repeat brightness down
/bin/sleep 0.22
stop_osd_repeat
OSD_REPEAT_INTERVAL=0.25
mapfile -t stamps < <(awk '/^adjust brightness down / { print $4 }' "${LOG}")
count="${#stamps[@]}"
[ "${count}" -ge 3 ] || fail "brightness hold did not repeat (${count} steps)"
[ "${count}" -le 8 ] || fail "brightness hold ran too fast (${count} steps)"
gap1=$((stamps[1] - stamps[0]))
gap2=$((stamps[2] - stamps[1]))
# Nanoseconds. 0.05s is 50000000. Allow scheduler slack, and reject a shrinking gap.
[ "${gap1}" -gt 20000000 ] || fail "first repeat gap too small (${gap1})"
[ "${gap2}" -gt $((gap1 / 2)) ] || fail "repeat accelerated (${gap1} then ${gap2})"

echo "hold drops a notify while the previous send is running"
SLOW_LOG="${WORK}/slow.log"
: > "${SLOW_LOG}"
: > "${LOG}"
cat > "${WORK}/bin/osd-notify" << EOF
#!/bin/bash
printf 'notify %s\n' "\$*" >> "${SLOW_LOG}"
sleep 0.4
EOF
chmod +x "${WORK}/bin/osd-notify"
export OSD_NOTIFY_BIN="${WORK}/bin/osd-notify"
OSD_REPEAT_INTERVAL=0.05
start_osd_repeat volume up
/bin/sleep 0.2
stop_osd_repeat
OSD_REPEAT_INTERVAL=0.25
if [ -n "${OSD_NOTIFY_PID}" ]; then
    kill "${OSD_NOTIFY_PID}" 2>/dev/null || true
    wait "${OSD_NOTIFY_PID}" 2>/dev/null || true
    OSD_NOTIFY_PID=""
fi
slow_notifies="$(grep -c '^notify ' "${SLOW_LOG}" || true)"
slow_adjusts="$(grep -c '^adjust volume up ' "${LOG}" || true)"
need "${slow_notifies}" "1" "hold started a second notify while the first was running"
[ "${slow_adjusts}" -ge 3 ] || fail "hold stopped adjusting while a notify was running (${slow_adjusts})"
if grep -q -- '-no-es' "${ROOT}/osd-repeat.sh" \
    "${REPO}/projects/Rediviva/packages/sysutils/system-utils/sources/scripts/input_sense"; then
    fail "level notify still asks mako-notify to query sway"
fi
if grep -q 'dbus_pending_call_block' "${ROOT}/mako-notify.cpp"; then
    fail "mako-notify still waits for the notification reply"
fi
grep -q 'OSD_STYLE_APPLIED' "${ROOT}/mako-notify.cpp" || fail "mako-notify does not skip a second style apply"
if grep -q '001-functions' "${ROOT}/osd-notify"; then
    fail "osd-notify still sources profile.d"
fi

if command -v pkg-config >/dev/null 2>&1 && pkg-config --exists dbus-1; then
    echo "mako-notify dry-run"
    dbus_cflags="$(pkg-config --cflags dbus-1)"
    dbus_libs="$(pkg-config --libs dbus-1)"
    g++ -O2 -Wall -Wextra ${dbus_cflags} -o "${WORK}/mako-notify" "${ROOT}/mako-notify.cpp" ${dbus_libs}
    dry="$("${WORK}/mako-notify" --dry-run --app-name osd-volume --category osd-volume \
        --icon "${cache}/volume.png" --value 40 --tag osd-volume --timeout -1 -no-es)"
    need "$(printf '%s\n' "${dry}" | sed -n 's/^app-name=//p')" "osd-volume" "binary app-name"
    need "$(printf '%s\n' "${dry}" | sed -n 's/^value=//p')" "40" "binary value"
    need "$(printf '%s\n' "${dry}" | sed -n 's/^icon=//p')" "${cache}/volume.png" "binary icon"
    need "$(printf '%s\n' "${dry}" | sed -n 's/^timeout=//p')" "-1" "binary timeout"
    shot="$("${WORK}/mako-notify" --dry-run --app-name osd-screenshot "Screenshot Saved")"
    printf '%s\n' "${shot}" | grep -q '^value=' && fail "binary screenshot sent value" || true
    need "$(printf '%s\n' "${shot}" | sed -n 's/^summary=//p')" "Screenshot Saved" "binary summary"
    need "$(printf '%s\n' "${shot}" | sed -n 's/^body=//p')" "" "binary body is empty"
fi

echo "settings under set -u"
FUNCTIONS="${REPO}/projects/Rediviva/packages/rediviva/profile.d/001-functions"
[ -f "${FUNCTIONS}" ] || fail "001-functions is missing"
mkdir -p "${WORK}/cfgdir"
CFG="${WORK}/cfgdir/system.cfg"
printf '%s\n' \
    'audio.volume=40' \
    'display.brightness=55' \
    'gb.volume=10' \
    'gb["Quest"].audio.volume=15' \
    > "${CFG}"
(
    set -euo pipefail
    export J_CONF="${CFG}"
    export OSD_FUNCTIONS="${FUNCTIONS}"
    unset OSD_VOLUME OSD_BRIGHTNESS
    # shellcheck disable=SC1090
    . "${FUNCTIONS}"
    need "$(get_setting audio.volume)" "40" "one-argument get_setting"
    need "$(get_setting volume gb)" "10" "two-argument get_setting"
    need "$(get_setting audio.volume gb Quest)" "15" "three-argument get_setting"
    vol="$("${NOTIFY}" --dry-run volume 2>"${WORK}/cfgdir/volume.err")"
    bri="$("${NOTIFY}" --dry-run brightness 2>"${WORK}/cfgdir/brightness.err")"
    shot="$("${NOTIFY}" --dry-run screenshot 2>"${WORK}/cfgdir/screenshot.err")"
    need "$(printf '%s\n' "${vol}" | sed -n 's/^value=//p')" "40" "volume read from system.cfg"
    need "$(printf '%s\n' "${vol}" | sed -n 's/^app-name=//p')" "osd-volume" "volume app from system.cfg"
    need "$(printf '%s\n' "${bri}" | sed -n 's/^value=//p')" "55" "brightness read from system.cfg"
    need "$(printf '%s\n' "${bri}" | sed -n 's/^app-name=//p')" "osd-brightness" "brightness app from system.cfg"
    need "$(printf '%s\n' "${shot}" | sed -n 's/^summary=//p')" "Screenshot Saved" "screenshot with settings sourced"
    printf '%s\n' "${shot}" | grep -q '^value=' && fail "screenshot sent a value after sourcing settings" || true
    if grep -q 'unbound variable' "${WORK}/cfgdir/volume.err" "${WORK}/cfgdir/brightness.err" "${WORK}/cfgdir/screenshot.err"; then
        fail "settings lookup hit an unbound variable"
    fi
)
empty="${WORK}/cfgdir/empty.cfg"
: > "${empty}"
set +e
fail_rc=0
J_CONF="${empty}" OSD_FUNCTIONS="${FUNCTIONS}" OSD_VOLUME= OSD_BRIGHTNESS= \
    "${NOTIFY}" --dry-run volume >"${WORK}/cfgdir/missing.out" 2>"${WORK}/cfgdir/missing.err" || fail_rc=$?
set -e
[ "${fail_rc}" -ne 0 ] || fail "missing audio.volume exited 0"
grep -q '^osd-notify:' "${WORK}/cfgdir/missing.err" || fail "missing audio.volume was not logged"
grep -q 'unbound variable' "${WORK}/cfgdir/missing.err" && fail "missing audio.volume still trips set -u" || true
[ ! -s "${WORK}/cfgdir/missing.out" ] || fail "missing audio.volume still printed a popup"

PREC="${WORK}/cfgdir/precedence.cfg"
printf '%s\n' \
    'system.audio.volume=7' \
    'audio.volume=40' \
    'global.display.brightness=12' \
    > "${PREC}"
prec_vol="$(J_CONF="${PREC}" "${NOTIFY}" --dry-run volume)"
prec_bri="$(J_CONF="${PREC}" "${NOTIFY}" --dry-run brightness)"
need "$(printf '%s\n' "${prec_vol}" | sed -n 's/^value=//p')" "7" "system.audio.volume wins"
need "$(printf '%s\n' "${prec_bri}" | sed -n 's/^value=//p')" "12" "global.display.brightness is used"

echo "a second osd-notify does not wait on the lock"
LOCK="${WORK}/held.lock"
flock "${LOCK}" -c "sleep 3" &
holder=$!
held=0
for _ in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20; do
    if ! flock -n "${LOCK}" -c "true"; then
        held=1
        break
    fi
    /bin/sleep 0.02
done
[ "${held}" -eq 1 ] || fail "could not hold the notify lock"
drop_start="$(date +%s%N)"
set +e
drop_rc=0
OSD_NOTIFY_LOCK="${LOCK}" J_CONF="${CFG}" "${NOTIFY}" volume \
    >"${WORK}/cfgdir/drop.out" 2>"${WORK}/cfgdir/drop.err" || drop_rc=$?
set -e
drop_end="$(date +%s%N)"
kill "${holder}" 2>/dev/null || true
wait "${holder}" 2>/dev/null || true
[ "${drop_rc}" -eq 0 ] || fail "busy osd-notify exited ${drop_rc}"
[ ! -s "${WORK}/cfgdir/drop.out" ] || fail "busy osd-notify printed a popup"
drop_ms=$(( (drop_end - drop_start) / 1000000 ))
[ "${drop_ms}" -lt 500 ] || fail "busy osd-notify waited ${drop_ms} ms"

echo "gdk-pixbuf loaders.cache"
bash "${REPO}/projects/Rediviva/packages/graphics/gdk-pixbuf/config/test-loaders-cache.sh"

echo "osd checks ok"
