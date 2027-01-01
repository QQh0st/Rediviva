#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Host check for the screenshot popup. No compositor and no firmware image.

set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
SCRIPT="${HERE}/rediviva-screenshot"
REPO="$(cd "${HERE}/../../../../../.." && pwd)"
WORK="$(mktemp -d)"
cleanup() {
    rm -rf "${WORK}"
}
trap cleanup EXIT

fail() {
    echo "FAIL $*" >&2
    exit 1
}

[ -f "${SCRIPT}" ] || fail "screenshot script is missing"
command -v jq >/dev/null || fail "jq is missing"

BIN="${WORK}/bin"
mkdir -p "${BIN}"
CFG="${WORK}/system.cfg"
: > "${CFG}"
GRIM_LOG="${WORK}/grim.log"
NOTIFY_LOG="${WORK}/notify.log"
GRIM_MODE="${WORK}/grim.mode"
PGREP_RC="${WORK}/pgrep.rc"
echo ok > "${GRIM_MODE}"
echo 1 > "${PGREP_RC}"

cat > "${BIN}/grim" << 'EOF'
#!/bin/bash
printf '%s\n' "$*" >> "${GRIM_LOG}"
path="${*: -1}"
mode="$(cat "${GRIM_MODE}")"
case "${mode}" in
    fail)
        exit 1
        ;;
    empty)
        : > "${path}"
        exit 0
        ;;
    *)
        printf 'x' > "${path}"
        exit 0
        ;;
esac
EOF

cat > "${BIN}/osd-notify" << 'EOF'
#!/bin/bash
printf '%s\n' "$*" >> "${NOTIFY_LOG}"
EOF

cat > "${BIN}/pgrep" << 'EOF'
#!/bin/bash
exit "$(cat "${PGREP_RC}")"
EOF

cat > "${BIN}/swaymsg" << 'EOF'
#!/bin/bash
printf '%s\n' '{"type":"con","focused":true,"rect":{"x":0,"y":0,"width":640,"height":480}}'
EOF

chmod +x "${BIN}/grim" "${BIN}/osd-notify" "${BIN}/pgrep" "${BIN}/swaymsg"

cat > "${WORK}/profile" << EOF
get_setting() {
    awk -F= -v key="\$1" '\$1 == key { print \$2; exit }' "${CFG}"
}
set_setting() {
    printf '%s=%s\n' "\$1" "\$2" >> "${CFG}"
}
EOF

export GRIM_LOG NOTIFY_LOG GRIM_MODE PGREP_RC
export PATH="${BIN}:${PATH}"
export REDIVIVA_PROFILE="${WORK}/profile"

run() {
    local dir="$1"
    mkdir -p "${dir}"
    REDIVIVA_SCREENSHOT_DIR="${dir}" bash "${SCRIPT}"
}

echo "disabled by default"
: > "${GRIM_LOG}"
: > "${NOTIFY_LOG}"
set +e
run "${WORK}/off" >"${WORK}/off.out" 2>"${WORK}/off.err"
off_rc=$?
set -e
[ "${off_rc}" -eq 1 ] || fail "unset setting exited ${off_rc}"
grep -q 'rediviva.screenshot.enabled=0' "${CFG}" || fail "unset setting was not stored as 0"
[ ! -s "${GRIM_LOG}" ] || fail "disabled run called grim"
[ ! -s "${NOTIFY_LOG}" ] || fail "disabled run called osd-notify"

echo "explicitly off"
printf '%s\n' 'rediviva.screenshot.enabled=0' > "${CFG}"
: > "${GRIM_LOG}"
: > "${NOTIFY_LOG}"
set +e
run "${WORK}/zero" >"${WORK}/zero.out" 2>"${WORK}/zero.err"
zero_rc=$?
set -e
[ "${zero_rc}" -eq 1 ] || fail "setting 0 exited ${zero_rc}"
[ ! -s "${NOTIFY_LOG}" ] || fail "setting 0 called osd-notify"

echo "successful save"
printf '%s\n' 'rediviva.screenshot.enabled=1' > "${CFG}"
echo ok > "${GRIM_MODE}"
echo 1 > "${PGREP_RC}"
: > "${GRIM_LOG}"
: > "${NOTIFY_LOG}"
run "${WORK}/ok" >"${WORK}/ok.out" 2>"${WORK}/ok.err"
[ -s "${WORK}/ok/"*.png ] || fail "successful save wrote no png"
grep -q '0,0 640x480' "${GRIM_LOG}" || fail "grim was not given the focused geometry"
[ "$(cat "${NOTIFY_LOG}")" = "screenshot" ] || fail "notify was [$(cat "${NOTIFY_LOG}")]"

echo "failed save"
echo fail > "${GRIM_MODE}"
: > "${NOTIFY_LOG}"
set +e
run "${WORK}/fail" >"${WORK}/fail.out" 2>"${WORK}/fail.err"
fail_rc=$?
set -e
[ "${fail_rc}" -eq 1 ] || fail "failed grim exited ${fail_rc}"
[ ! -s "${NOTIFY_LOG}" ] || fail "failed save called osd-notify"

echo "empty file"
echo empty > "${GRIM_MODE}"
: > "${NOTIFY_LOG}"
set +e
run "${WORK}/empty" >"${WORK}/empty.out" 2>"${WORK}/empty.err"
empty_rc=$?
set -e
[ "${empty_rc}" -eq 1 ] || fail "empty file exited ${empty_rc}"
[ ! -s "${NOTIFY_LOG}" ] || fail "empty file called osd-notify"

echo "retroarch running"
echo ok > "${GRIM_MODE}"
echo 0 > "${PGREP_RC}"
: > "${GRIM_LOG}"
: > "${NOTIFY_LOG}"
set +e
run "${WORK}/ra" >"${WORK}/ra.out" 2>"${WORK}/ra.err"
ra_rc=$?
set -e
[ "${ra_rc}" -eq 1 ] || fail "retroarch skip exited ${ra_rc}"
[ ! -s "${GRIM_LOG}" ] || fail "retroarch skip called grim"
[ ! -s "${NOTIFY_LOG}" ] || fail "retroarch skip called osd-notify"

INPUT="${REPO}/projects/Rediviva/packages/sysutils/system-utils/sources/scripts/input_sense"
# System screenshot is RetroArch Menu + A, not an L1 bind in input_sense.
if grep -q 'BTN_HOTKEY_A_MODIFIER="BTN_TL"' "${INPUT}"; then
    fail "hotkey modifier is still BTN_TL"
fi
grep -q 'BTN_HOTKEY_A_MODIFIER="${KEYA_MODIFIER}"' "${INPUT}" \
    || fail "hotkey modifier does not follow the Menu FN_A event"
if grep -q '/usr/bin/rediviva-screenshot' "${INPUT}"; then
    fail "input_sense still calls rediviva-screenshot"
fi
if grep -q 'osd_notify_detached screenshot' "${INPUT}"; then
    fail "hotkey also notifies, so a save would show two popups"
fi
grep -q 'note_combo_button a ' "${INPUT}" \
    || fail "Menu + A combo note is missing"

SHIPPED="${REPO}/projects/Rediviva/packages/rediviva/config/system/configs/system.cfg"
if grep -q 'rediviva.screenshot.enabled' "${SHIPPED}"; then
    fail "shipped system.cfg sets rediviva.screenshot.enabled"
fi

echo "screenshot popup checks ok"
