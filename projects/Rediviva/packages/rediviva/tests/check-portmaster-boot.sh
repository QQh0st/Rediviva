#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Host check for the PortMaster boot script. No firmware image is built.
# The script writes through a temporary roms root, the same way the
# device writes through /storage/roms after automount.

set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
SCRIPT="${ROOT}/autostart/010-portmaster"
WORK="$(mktemp -d)"
trap 'rm -rf "${WORK}"' EXIT

fail() {
  echo "FAIL: $*" >&2
  exit 1
}

ROMS="${WORK}/roms"
CFG="${WORK}/system.cfg"
PORTS="${ROMS}/ports"
LAUNCHER="${PORTS}/PortMaster.sh"

mkdir -p "${ROMS}"
printf 'audio.volume=100\n' > "${CFG}"

run_script() {
  REDIVIVA_ROMS="${ROMS}" J_CONF="${CFG}" sh "${SCRIPT}"
}

# Missing ports folder: create it and write the launcher.
run_script
[ -d "${PORTS}" ] || fail "ports folder was not created"
[ -f "${LAUNCHER}" ] || fail "PortMaster.sh was not written"
grep -q 'start_portmaster.sh' "${LAUNCHER}" || fail "launcher does not start PortMaster"
grep -q '/etc/profile' "${LAUNCHER}" || fail "launcher does not source /etc/profile"
[ -x "${LAUNCHER}" ] || fail "PortMaster.sh is not executable"

# A second run leaves the existing launcher alone.
printf 'keep-me\n' > "${LAUNCHER}"
chmod 0755 "${LAUNCHER}"
run_script
grep -q 'keep-me' "${LAUNCHER}" || fail "existing PortMaster.sh was overwritten"

# Hidden Ports: do not recreate a missing launcher, and do not create
# the folder when it is gone. Hiding itself never deletes files; this
# only checks the boot script.
rm -f "${LAUNCHER}"
printf 'launcher.hide.ports=1\n' > "${CFG}"
run_script
[ ! -e "${LAUNCHER}" ] || fail "hidden Ports recreated PortMaster.sh"

rm -rf "${PORTS}"
run_script
[ ! -e "${PORTS}" ] || fail "hidden Ports recreated the ports folder"

# Visible again: write the launcher back.
printf 'launcher.hide.ports=0\n' > "${CFG}"
run_script
[ -f "${LAUNCHER}" ] || fail "visible Ports did not write PortMaster.sh"

# The script must talk to the roms root it was given, not to a sibling
# games-internal or games-external path.
[ ! -e "${WORK}/games-internal" ] || fail "script wrote games-internal"
[ ! -e "${WORK}/games-external" ] || fail "script wrote games-external"

echo "portmaster boot checks passed"
