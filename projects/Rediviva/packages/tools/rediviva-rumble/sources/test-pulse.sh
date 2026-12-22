#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-only
# Host check for the haptic pulse helper and the hotkey wiring around it.
# No firmware image and no H700 pad.

set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
REPO="$(cd "${HERE}/../../../../../.." && pwd)"
WORK="$(mktemp -d)"
trap 'rm -rf "${WORK}"' EXIT

fail() {
    echo "FAIL $*" >&2
    exit 1
}

need() {
    local got="$1"
    local want="$2"
    local label="$3"
    if [ "${got}" != "${want}" ]; then
        fail "${label}: got [${got}] want [${want}]"
    fi
}

make -C "${HERE}" clean >/dev/null
make -C "${HERE}" >/dev/null
HELPER="${HERE}/rediviva-rumble-pulse"
[ -x "${HELPER}" ] || fail "helper did not build"

# rumble.enabled=0 must skip the motor, even with no pad attached.
printf 'rumble.enabled=0\n' > "${WORK}/off.cfg"
start_ns="$(date +%s%N)"
REDIVIVA_RUMBLE_CFG="${WORK}/off.cfg" "${HELPER}"
end_ns="$(date +%s%N)"
elapsed_ms=$(( (end_ns - start_ns) / 1000000 ))
[ "${elapsed_ms}" -lt 150 ] || fail "disabled rumble waited ${elapsed_ms} ms"

# A missing setting means on. With no pad the helper still returns at once.
: > "${WORK}/missing.cfg"
REDIVIVA_RUMBLE_CFG="${WORK}/missing.cfg" "${HELPER}"

# sysfs rumble_enable=0 also skips the pulse.
printf 'rumble.enabled=1\n' > "${WORK}/on.cfg"
printf '0\n' > "${WORK}/rumble_enable"
REDIVIVA_RUMBLE_CFG="${WORK}/on.cfg" REDIVIVA_RUMBLE_SYSFS="${WORK}/rumble_enable" "${HELPER}"

INPUT="${REPO}/projects/Rediviva/packages/sysutils/system-utils/sources/scripts/input_sense"
bash -n "${INPUT}"
grep -q 'rediviva-rumble-pulse' "${INPUT}" || fail "input_sense does not start the pulse helper"
grep -q 'pulse_hotkey' "${INPUT}" || fail "input_sense has no pulse_hotkey"
if grep -q 'wifictl' "${INPUT}"; then
    fail "input_sense still calls wifictl"
fi
grep -q 'Menu + Start + Volume used to toggle Wi-Fi' "${INPUT}" \
    || fail "Wi-Fi shortcut removal comment is missing"
grep -q 'QUIT_ARMED' "${INPUT}" || fail "confirm-quit arm flag is missing"
grep -q 'BTN_DPAD_RIGHT' "${INPUT}" || fail "D-pad Right is not watched"
grep -q 'key.dpad.events' "${INPUT}" || fail "brightness D-pad gate is missing"

RACFG="${REPO}/projects/Rediviva/packages/emulators/libretro/retroarch/sources/H700/retroarch.cfg"
PADCFG="${REPO}/projects/Rediviva/packages/emulators/libretro/retroarch/retroarch-joypads/gamepads/H700 Gamepad.cfg"
need "$(awk -F'= ' '/^input_screenshot_btn/ { gsub(/"/, "", $2); print $2 }' "${RACFG}")" "1" "cfg screenshot"
need "$(awk -F'= ' '/^input_shader_toggle_btn/ { gsub(/"/, "", $2); print $2 }' "${RACFG}")" "0" "cfg shader toggle"
need "$(awk -F'= ' '/^input_runahead_toggle_btn/ { gsub(/"/, "", $2); print $2 }' "${RACFG}")" "16" "cfg runahead"
need "$(awk -F'= ' '/^input_reset_btn/ { gsub(/"/, "", $2); print $2 }' "${RACFG}")" "nul" "cfg reset stays unbound"
need "$(awk -F'= ' '/^input_rewind_btn/ { gsub(/"/, "", $2); print $2 }' "${RACFG}")" "6" "cfg rewind"
need "$(awk -F'= ' '/^input_screenshot_btn/ { gsub(/"/, "", $2); print $2 }' "${PADCFG}")" "1" "autoconfig screenshot"
need "$(awk -F'= ' '/^input_shader_toggle_btn/ { gsub(/"/, "", $2); print $2 }' "${PADCFG}")" "0" "autoconfig shader toggle"
need "$(awk -F'= ' '/^input_runahead_toggle_btn/ { gsub(/"/, "", $2); print $2 }' "${PADCFG}")" "16" "autoconfig runahead"
need "$(awk -F'= ' '/^input_fps_toggle_btn/ { gsub(/"/, "", $2); print $2 }' "${PADCFG}")" "2" "autoconfig FPS"
need "$(awk -F'= ' '/^input_rewind_btn/ { gsub(/"/, "", $2); print $2 }' "${PADCFG}")" "6" "autoconfig rewind"

grep -q 'input_screenshot_btn = "${input_a_btn}"' \
    "${REPO}/projects/Rediviva/packages/rediviva/sources/scripts/setsettings.sh" \
    || fail "configure_hotkeys does not bind screenshot"
grep -q 'input_shader_toggle_btn = "${input_b_btn}"' \
    "${REPO}/projects/Rediviva/packages/rediviva/sources/scripts/setsettings.sh" \
    || fail "configure_hotkeys does not bind shader toggle"
grep -q 'input_runahead_toggle_btn = "${input_right_btn}"' \
    "${REPO}/projects/Rediviva/packages/rediviva/sources/scripts/setsettings.sh" \
    || fail "configure_hotkeys does not bind runahead"

grep -q '^rumble.enabled=1$' \
    "${REPO}/projects/Rediviva/packages/rediviva/config/system/configs/system.cfg" \
    || fail "system.cfg does not ship rumble.enabled=1"
grep -q '^global.rewind=0$' \
    "${REPO}/projects/Rediviva/packages/rediviva/config/system/configs/system.cfg" \
    || fail "global.rewind default changed"

PRE="${REPO}/projects/Rediviva/packages/hardware/quirks/platforms/H700/sleep.d/pre/005-rumble"
POST="${REPO}/projects/Rediviva/packages/hardware/quirks/platforms/H700/sleep.d/post/005-rumble"
[ -x "${PRE}" ] || fail "sleep pre rumble hook is not executable"
[ -x "${POST}" ] || fail "sleep post rumble hook is not executable"
grep -q 'rediviva-rumble-pulse --wait' "${PRE}" || fail "sleep pre does not wait for the pulse"
grep -q 'rediviva-rumble-pulse --wait' "${POST}" || fail "sleep post does not call the pulse helper"

echo "rumble pulse checks ok"
