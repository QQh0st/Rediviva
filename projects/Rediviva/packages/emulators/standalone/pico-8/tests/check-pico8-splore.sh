#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Host check for the PICO-8 Splore boot script. No firmware image is built.
# The script writes through a temporary pico-8 folder, the same way the
# device writes through /storage/roms/pico-8 after automount.

set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
SCRIPT="${ROOT}/sources/autostart/common/010-pico8"
WORK="$(mktemp -d)"
trap 'rm -rf "${WORK}"' EXIT

fail() {
  echo "FAIL: $*" >&2
  exit 1
}

PICO="${WORK}/pico-8"
CFG="${WORK}/system.cfg"
SPLORE="${PICO}/Splore.png"

mkdir -p "${PICO}"
printf 'audio.volume=100\n' > "${CFG}"

run_script() {
  REDIVIVA_PICO_DIR="${PICO}" J_CONF="${CFG}" sh "${SCRIPT}"
}

# Visible PICO-8: create Splore.png when the folder exists.
run_script
[ -f "${SPLORE}" ] || fail "visible PICO-8 did not write Splore.png"

# .disable_splore still skips Splore.png.
rm -f "${SPLORE}"
touch "${PICO}/.disable_splore"
run_script
[ ! -e "${SPLORE}" ] || fail ".disable_splore did not skip Splore.png"
rm -f "${PICO}/.disable_splore"

# Hidden PICO-8: do not recreate a missing Splore.png. Hiding itself
# never deletes files; this only checks the boot script.
printf 'launcher.hide.pico8=1\n' > "${CFG}"
run_script
[ ! -e "${SPLORE}" ] || fail "hidden PICO-8 recreated Splore.png"

# An existing Splore.png stays when PICO-8 is hidden.
printf 'keep-me\n' > "${SPLORE}"
run_script
grep -q 'keep-me' "${SPLORE}" || fail "hidden PICO-8 changed Splore.png"

# Visible again: write Splore.png back when it is missing.
rm -f "${SPLORE}"
printf 'launcher.hide.pico8=0\n' > "${CFG}"
run_script
[ -f "${SPLORE}" ] || fail "visible PICO-8 did not write Splore.png"

# The script must talk to the pico-8 folder it was given.
[ ! -e "${WORK}/games-internal" ] || fail "script wrote games-internal"
[ ! -e "${WORK}/games-external" ] || fail "script wrote games-external"

echo "pico8 splore checks passed"
