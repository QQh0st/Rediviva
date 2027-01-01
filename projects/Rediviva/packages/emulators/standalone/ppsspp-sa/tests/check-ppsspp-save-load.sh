#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Host check for the PPSSPP Save/Load seed and the two-line migrate.

set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
PKG="$(cd "${HERE}/.." && pwd)"
REPO="$(cd "${HERE}/../../../../../../.." && pwd)"
SEED="${PKG}/config/controls.ini"
MIGRATE="${PKG}/scripts/ppsspp-save-load-migrate.sh"
START="${PKG}/scripts/start_ppsspp.sh"
POST="${REPO}/projects/Rediviva/packages/rediviva/sources/post-update"
TOOLS="${REPO}/projects/Rediviva/packages/virtual/emulators/sources/Start PPSSPP.sh"
WORK="$(mktemp -d)"
trap 'rm -rf "${WORK}"' EXIT

fail() {
    echo "FAIL $*" >&2
    exit 1
}

[ -f "${SEED}" ] || fail "controls.ini seed is missing"
[ -x "${MIGRATE}" ] || chmod +x "${MIGRATE}"
bash -n "${MIGRATE}"

grep -qx 'Save State = 10-110:10-192' "${SEED}" || fail "seed Save State is not M+R1"
grep -qx 'Load State = 10-110:10-193' "${SEED}" || fail "seed Load State is not M+L1"
if grep -qx 'Save State = 10-110:10-193' "${SEED}"; then
    fail "seed still saves on M+L1"
fi

grep -q 'ppsspp-save-load-migrate.sh' "${PKG}/package.mk" \
    || fail "package.mk does not install the migrate script"
grep -q 'ppsspp-save-load-migrate.sh' "${START}" \
    || fail "start_ppsspp.sh does not migrate an existing controls.ini"
grep -q 'ppsspp-save-load-migrate.sh' "${TOOLS}" \
    || fail "Start PPSSPP.sh does not migrate an existing controls.ini"
grep -q 'ppsspp-save-load-migrate.sh' "${POST}" \
    || fail "post-update does not migrate an existing controls.ini"

echo "old swapped pair"
cat > "${WORK}/old.ini" << 'EOF'
Start = 10-197
Save State = 10-110:10-193
Load State = 10-110:10-192
Screenshot = 10-110:10-189
EOF
bash "${MIGRATE}" "${WORK}/old.ini"
grep -qx 'Save State = 10-110:10-192' "${WORK}/old.ini" || fail "migrate did not set Save State to M+R1"
grep -qx 'Load State = 10-110:10-193' "${WORK}/old.ini" || fail "migrate did not set Load State to M+L1"
grep -qx 'Start = 10-197' "${WORK}/old.ini" || fail "migrate changed Start"
grep -qx 'Screenshot = 10-110:10-189' "${WORK}/old.ini" || fail "migrate changed Screenshot"

echo "already correct"
cp "${SEED}" "${WORK}/good.ini"
bash "${MIGRATE}" "${WORK}/good.ini"
cmp -s "${SEED}" "${WORK}/good.ini" || fail "migrate changed a seed that was already correct"

echo "custom remap"
cat > "${WORK}/custom.ini" << 'EOF'
Save State = 10-110:10-188
Load State = 10-110:10-191
Pause = 10-110:10-190
EOF
cp "${WORK}/custom.ini" "${WORK}/custom.before"
bash "${MIGRATE}" "${WORK}/custom.ini"
cmp -s "${WORK}/custom.before" "${WORK}/custom.ini" || fail "migrate changed a custom Save/Load remap"

echo "missing file"
bash "${MIGRATE}" "${WORK}/missing.ini"

echo "ppsspp save/load checks ok"
