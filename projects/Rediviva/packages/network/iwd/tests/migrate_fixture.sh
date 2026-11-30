#!/bin/bash
# SPDX-License-Identifier: GPL-2.0
# Copyright (C) 2024-present ROCKNIX (https://github.com/ROCKNIX)

# Host fixture for iwd-migrate. Fake passphrases are compared in place.
# A failure message never includes a secret.

set -eu

root=$(cd "$(dirname "$0")/.." && pwd)
script="${root}/scripts/iwd-migrate"
work=$(mktemp -d)
trap 'rm -rf "${work}"' EXIT

out="${work}/stdout"
err="${work}/stderr"
iwd="${work}/iwd"
nm="${work}/NetworkManager/system-connections"
cfg="${work}/system.cfg"
: > "${out}"
: > "${err}"

mkdir -p "${iwd}" "${nm}"

# Pre-existing iwd profile must be kept, including its mode.
printf '%s\n' 'KEEP' > "${iwd}/Cafe.psk"
chmod 0600 "${iwd}/Cafe.psk"

s_cafe='cafe-secret'
s_space='space-secret'
s_dot='dot-secret'
s_hidden='hidden-secret'
s_hex='abababababababababababababababababababababababababababababababab'
s_cfg='cfg-secret'

write_nm() {
  local name="$1"
  local body="$2"
  printf '%s\n' "${body}" > "${nm}/${name}.nmconnection"
  chmod 0600 "${nm}/${name}.nmconnection"
}

write_nm Cafe "$(cat <<EOF
[connection]
id=Cafe
type=wifi

[wifi]
ssid=Cafe

[wifi-security]
key-mgmt=wpa-psk
psk=${s_cafe}
EOF
)"

write_nm 'My Network' "$(cat <<EOF
[wifi]
ssid=My Network

[wifi-security]
key-mgmt=wpa-psk
psk=${s_space}
EOF
)"

write_nm dot "$(cat <<EOF
[wifi]
ssid=a.b

[wifi-security]
key-mgmt=wpa-psk
psk=${s_dot}
EOF
)"

write_nm Guest "$(cat <<EOF
[wifi]
ssid=Guest

[wifi-security]
key-mgmt=none
EOF
)"

write_nm Hidden "$(cat <<EOF
[wifi]
ssid=HiddenNet
hidden=true

[wifi-security]
key-mgmt=wpa-psk
psk=${s_hidden}
EOF
)"

write_nm hexkey "$(cat <<EOF
[wifi]
ssid=HexNet

[wifi-security]
key-mgmt=wpa-psk
psk=${s_hex}
EOF
)"

cat > "${cfg}" <<EOF
wifi.enabled=1
wifi.ssid=CfgNet
wifi.key=${s_cfg}
wifi.country=US
wifi.ssid=
wifi.key=
EOF
chmod 0600 "${cfg}"

run_migrate() {
  : > "${out}"
  : > "${err}"
  IWD_MIGRATE_IWD="${iwd}" \
    IWD_MIGRATE_NM="${work}/NetworkManager" \
    IWD_MIGRATE_CFG="${cfg}" \
    "${script}" > "${out}" 2> "${err}"
}

assert_quiet() {
  local secret
  if [ -s "${out}" ] || [ -s "${err}" ]; then
    echo "migrate produced output" >&2
    exit 1
  fi
  for secret in "${s_cafe}" "${s_space}" "${s_dot}" "${s_hidden}" "${s_hex}" "${s_cfg}"; do
    if grep -F -q -- "${secret}" "${out}" "${err}" "${iwd}/.migrated" "${cfg}"; then
      echo "secret appeared on output, the stamp, or system.cfg" >&2
      exit 1
    fi
  done
}

mode_of() {
  stat -c %a "$1"
}

expect_file() {
  local path="$1"
  local body="$2"
  local got
  if [ ! -f "${path}" ]; then
    echo "missing $(basename "${path}")" >&2
    exit 1
  fi
  got=$(mode_of "${path}")
  if [ "${got}" != "600" ]; then
    echo "mode ${got} on $(basename "${path}")" >&2
    exit 1
  fi
  printf '%s\n' "${body}" > "${work}/expect"
  if ! cmp -s "${work}/expect" "${path}"; then
    echo "contents differ for $(basename "${path}")" >&2
    exit 1
  fi
}

run_migrate
assert_quiet

if ! cmp -s <(printf '%s\n' 'KEEP') "${iwd}/Cafe.psk"; then
  echo "existing Cafe profile was replaced" >&2
  exit 1
fi
if [ "$(mode_of "${iwd}/Cafe.psk")" != "600" ]; then
  echo "existing Cafe profile mode changed" >&2
  exit 1
fi

expect_file "${iwd}/My Network.psk" "$(cat <<EOF
[Security]
Passphrase=${s_space}
EOF
)"

expect_file "${iwd}/=612e62.psk" "$(cat <<EOF
[Security]
Passphrase=${s_dot}
EOF
)"

expect_file "${iwd}/Guest.open" "$(printf '%s\n' '[Settings]')"

expect_file "${iwd}/HiddenNet.psk" "$(cat <<EOF
[Security]
Passphrase=${s_hidden}

[Settings]
Hidden=true
EOF
)"

expect_file "${iwd}/HexNet.psk" "$(cat <<EOF
[Security]
PreSharedKey=${s_hex}
EOF
)"

expect_file "${iwd}/CfgNet.psk" "$(cat <<EOF
[Security]
Passphrase=${s_cfg}
EOF
)"

if [ -e "${work}/NetworkManager" ]; then
  echo "NetworkManager directory still present" >&2
  exit 1
fi
if grep -q -E '^wifi\.(ssid|key)=' "${cfg}"; then
  echo "system.cfg still has a retired wifi line" >&2
  exit 1
fi
grep -q '^wifi.enabled=1$' "${cfg}"
grep -q '^wifi.country=US$' "${cfg}"
if [ ! -f "${iwd}/.migrated" ]; then
  echo "stamp missing" >&2
  exit 1
fi

before=$(find "${iwd}" "${cfg}" -type f -printf '%p %m\n' | sort)
run_migrate
assert_quiet
after=$(find "${iwd}" "${cfg}" -type f -printf '%p %m\n' | sort)
if [ "${before}" != "${after}" ]; then
  echo "second run changed files" >&2
  exit 1
fi
if ! cmp -s <(printf '%s\n' 'KEEP') "${iwd}/Cafe.psk"; then
  echo "second run changed the kept profile" >&2
  exit 1
fi

echo "migrate fixture ok"
