#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Host check for force-quit. No firmware image and no H700 pad.
# execute_kill is pulled out of input_sense. killall is a stub.

set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
REPO="$(cd "${HERE}/../../../../../.." && pwd)"
INPUT="${REPO}/projects/Rediviva/packages/sysutils/system-utils/sources/scripts/input_sense"
WORK="$(mktemp -d)"
KILL_FILE="/tmp/.process-kill-data"
SAVED_KILL=""
HAD_KILL=0

cleanup() {
    rm -rf "${WORK}"
    if [ "${HAD_KILL}" -eq 1 ]; then
        printf '%s\n' "${SAVED_KILL}" > "${KILL_FILE}"
    else
        rm -f "${KILL_FILE}"
    fi
}
trap cleanup EXIT

fail() {
    echo "FAIL $*" >&2
    exit 1
}

[ -f "${INPUT}" ] || fail "input_sense is missing"
bash -n "${INPUT}"

if [ -e "${KILL_FILE}" ]; then
    HAD_KILL=1
    SAVED_KILL="$(cat "${KILL_FILE}")"
fi

# Keep the shipped function, not a rewritten copy.
eval "$(awk '/^execute_kill\(\)/,/^}/' "${INPUT}")"

LOG="${WORK}/killall.log"
killall() {
    printf '%s\n' "$*" >> "${LOG}"
}

DEBUG=false

echo "onion-launcher only"
printf '%s\n' 'onion-launcher' > "${KILL_FILE}"
: > "${LOG}"
execute_kill
[ ! -s "${LOG}" ] || fail "kill file with only onion-launcher called killall: $(cat "${LOG}")"
[ "$(cat "${KILL_FILE}")" = "onion-launcher" ] || fail "execute_kill rewrote the lid-close kill file"

echo "retroarch onion-launcher"
printf '%s\n' 'retroarch onion-launcher' > "${KILL_FILE}"
: > "${LOG}"
execute_kill
[ "$(cat "${LOG}")" = "retroarch" ] || fail "mixed kill file killed [$(cat "${LOG}")], want retroarch"
[ "$(cat "${KILL_FILE}")" = "retroarch onion-launcher" ] || fail "execute_kill rewrote the mixed kill file"

echo "standalone flag list"
printf '%s\n' '-9 ppsspp' > "${KILL_FILE}"
: > "${LOG}"
execute_kill
[ "$(cat "${LOG}")" = "-9 ppsspp" ] || fail "ppsspp kill file became [$(cat "${LOG}")]"

echo "menu is the hotkey A prefix"
grep -q 'BTN_HOTKEY_A_MODIFIER="${KEYA_MODIFIER}"' "${INPUT}" \
    || fail "hotkey A does not default to the FN_A Menu event"
if grep -q 'BTN_HOTKEY_A_MODIFIER="BTN_TL"' "${INPUT}"; then
    fail "hotkey A still defaults to L1"
fi
if grep -q '/usr/bin/rediviva-screenshot' "${INPUT}"; then
    fail "input_sense still binds a screenshot action"
fi
if grep -q '/usr/bin/mangohud_set' "${INPUT}"; then
    fail "input_sense still binds a MangoHud action"
fi
if grep -q '/usr/bin/game-guides-tool' "${INPUT}"; then
    fail "input_sense still binds a game-guides action"
fi
grep -q 'note_combo_button a ' "${INPUT}" || fail "Menu + A combo note is missing"
grep -q 'note_combo_button y ' "${INPUT}" || fail "Menu + Y combo note is missing"
grep -q 'note_combo_button x ' "${INPUT}" || fail "Menu + X combo note is missing"
grep -q "(\*'(BTN_TL), value '\*)" "${INPUT}" || fail "plain L1 is not tracked for Menu + L1"

echo "execute_kill checks ok"
