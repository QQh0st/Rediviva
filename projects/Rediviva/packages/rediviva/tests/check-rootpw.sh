#!/bin/bash
# SPDX-License-Identifier: GPL-2.0
# Copyright (C) 2024-present ROCKNIX (https://github.com/ROCKNIX)

# Host check for the boot-time root password.
# setrootpass and the settings helpers are stubs. No firmware image is built.
#
# First boot is the boot where /storage/.cache/samba/smbpasswd has no
# root line. usercache has already copied a shadow hash, so the shadow
# file is not the signal. The Services menu calls setrootpass directly.

set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
SCRIPT="${ROOT}/autostart/007-rootpw"
UI="$(cd "$(dirname "$0")/../../ui/onion-launcher/sources/src" && pwd)/ui.c"
WORK="$(mktemp -d)"
BIN="${WORK}/bin"
TRACE="${WORK}/trace"
OUT="${WORK}/stdout"
ERR="${WORK}/stderr"
RC="${WORK}/rc"
STATE="${WORK}/state"
FUNCTIONS="${WORK}/functions"
SEED="${WORK}/seed"

fail() {
  echo "FAIL: $*" >&2
  if [ -f "${TRACE}" ]; then
    echo "--- trace ---" >&2
    cat "${TRACE}" >&2
  fi
  if [ -f "${ERR}" ]; then
    echo "--- stderr ---" >&2
    cat "${ERR}" >&2
  fi
  exit 1
}

STORAGE_MADE=0
cleanup() {
  rm -rf "${WORK}"
  if [ "${STORAGE_MADE}" = 1 ]; then
    sudo rmdir /storage 2>/dev/null || true
  fi
}
trap cleanup EXIT

[ -f "${SCRIPT}" ] || fail "007-rootpw is missing"
[ -f "${UI}" ] || fail "launcher ui.c is missing"
sh -n "${SCRIPT}"

# The boot script must not create the empty file samba-root-sync deletes.
if grep -q 'touch .*/smbpasswd' "${SCRIPT}"; then
  fail "007-rootpw creates an empty smbpasswd"
fi

# Settings -> Services -> Generate New Password calls setrootpass itself.
if ! grep -q 'Generate New Password' "${UI}"; then
  fail "Services menu has no Generate New Password row"
fi
if ! grep -q 'rootpass-new' "${UI}"; then
  fail "Services menu has no rootpass-new action"
fi
if ! grep -q '"setrootpass"' "${UI}"; then
  fail "Generate New Password does not call setrootpass"
fi
if grep -q '007-rootpw' "${UI}"; then
  fail "the menu depends on the boot script"
fi

mkdir -p "${BIN}" "${STATE}"
cat > "${FUNCTIONS}" <<'EOF'
tocon() {
  printf 'tocon [%s]\n' "$*" >> "${ROOTPW_TRACE}"
}
get_setting() {
  if [ "$1" = "root.password" ]; then
    printf '%s\n' "${ROOTPW_SETTING}"
  fi
}
EOF

cat > "${BIN}/setrootpass" <<'EOF'
#!/bin/sh
printf 'setrootpass [%s]\n' "$1" >> "${ROOTPW_TRACE}"
exit 0
EOF
chmod 0755 "${BIN}/setrootpass"

if [ ! -d /storage ]; then
  sudo mkdir -p /storage
  STORAGE_MADE=1
fi

cat > "${WORK}/run.sh" <<'EOF'
#!/bin/bash
set -eu
mount -t tmpfs tmpfs /storage
mount -t tmpfs tmpfs /etc/profile.d
cp "${ROOTPW_FUNCTIONS}" /etc/profile.d/001-functions
export PATH="${ROOTPW_BIN}:${PATH}"
if [ -n "${ROOTPW_SEED}" ]; then
  mkdir -p /storage/.cache/samba
  cp "${ROOTPW_SEED}" /storage/.cache/samba/smbpasswd
fi
set +e
sh "${ROOTPW_SCRIPT}" >"${ROOTPW_OUT}" 2>"${ROOTPW_ERR}"
rc=$?
set -e
printf '%s\n' "${rc}" > "${ROOTPW_RC}"
if [ -d /storage/.cache/samba ]; then
  printf '%s\n' yes > "${ROOTPW_STATE}/dir"
else
  printf '%s\n' no > "${ROOTPW_STATE}/dir"
fi
if [ -e /storage/.cache/samba/smbpasswd ]; then
  cp /storage/.cache/samba/smbpasswd "${ROOTPW_STATE}/smbpasswd"
  printf '%s\n' present > "${ROOTPW_STATE}/smb-exists"
else
  printf '%s\n' absent > "${ROOTPW_STATE}/smb-exists"
  : > "${ROOTPW_STATE}/smbpasswd"
fi
EOF
chmod 0755 "${WORK}/run.sh"

export ROOTPW_SCRIPT="${SCRIPT}"
export ROOTPW_FUNCTIONS="${FUNCTIONS}"
export ROOTPW_BIN="${BIN}"
export ROOTPW_TRACE="${TRACE}"
export ROOTPW_OUT="${OUT}"
export ROOTPW_ERR="${ERR}"
export ROOTPW_RC="${RC}"
export ROOTPW_STATE="${STATE}"
export ROOTPW_SETTING="Rediviva"
export ROOTPW_SEED=""

run_rootpw() {
  : > "${TRACE}"
  : > "${OUT}"
  : > "${ERR}"
  rm -f "${RC}" "${STATE}/dir" "${STATE}/smb-exists" "${STATE}/smbpasswd"
  set +e
  unshare --user --map-root-user --mount bash "${WORK}/run.sh"
  set -e
  [ -f "${RC}" ] || fail "007-rootpw did not finish"
  if [ "$(cat "${RC}")" != "0" ]; then
    fail "007-rootpw exited $(cat "${RC}")"
  fi
}

has_line() {
  grep -F -x -q -- "$1" "${TRACE}"
}

echo "no samba account yet"
ROOTPW_SEED=""
ROOTPW_SETTING="Rediviva"
run_rootpw
has_line "tocon [Setting root password...]" || fail "first boot did not announce the password"
has_line "setrootpass [Rediviva]" || fail "first boot did not call setrootpass"
[ "$(cat "${STATE}/dir")" = "yes" ] || fail "samba cache directory was not created"
[ "$(cat "${STATE}/smb-exists")" = "absent" ] || fail "boot script created smbpasswd itself"

echo "empty smbpasswd"
: > "${SEED}"
ROOTPW_SEED="${SEED}"
run_rootpw
has_line "setrootpass [Rediviva]" || fail "empty smbpasswd skipped setrootpass"
[ -f "${STATE}/smbpasswd" ] || fail "empty smbpasswd disappeared"
[ ! -s "${STATE}/smbpasswd" ] || fail "boot script wrote the empty smbpasswd"

echo "no stored password yet"
ROOTPW_SEED=""
ROOTPW_SETTING=""
run_rootpw
has_line "setrootpass []" || fail "missing setting was not passed through"
ROOTPW_SETTING="Rediviva"

echo "other samba account, no root"
printf '%s\n' 'nobody:0:X:Y:[U          ]:LCT-0:' > "${SEED}"
ROOTPW_SEED="${SEED}"
run_rootpw
has_line "setrootpass [Rediviva]" || fail "a file without root skipped setrootpass"

echo "root account already installed"
printf '%s\n' 'root:0:XXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXX:HASH:[U          ]:LCT-1:' > "${SEED}"
ROOTPW_SEED="${SEED}"
run_rootpw
if grep -q '^setrootpass ' "${TRACE}"; then
  fail "setrootpass ran when the root account already existed"
fi
if grep -q '^tocon ' "${TRACE}"; then
  fail "later boot still announced the password"
fi
[ "$(cat "${STATE}/dir")" = "yes" ] || fail "samba cache directory was removed"
cmp -s "${SEED}" "${STATE}/smbpasswd" || fail "later boot rewrote smbpasswd"

echo "root password boot checks ok"
