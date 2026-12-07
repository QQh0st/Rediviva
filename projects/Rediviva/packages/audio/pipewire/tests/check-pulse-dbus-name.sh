#!/bin/bash
# SPDX-License-Identifier: GPL-2.0
# Copyright (C) 2024-present ROCKNIX (https://github.com/ROCKNIX)

# Host check: pipewire-pulse drops the org.pulseaudio.Server bus name
# with the empty server.dbus-name option. No D-Bus policy file is added.

set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
CONF="${ROOT}/config/50-no-pulse-dbus-name.conf"
PKG="${ROOT}/package.mk"

fail() {
  echo "FAIL: $*" >&2
  exit 1
}

[ -f "${CONF}" ] || fail "pipewire-pulse drop-in is missing"
grep -q 'server.dbus-name = ""' "${CONF}" || fail "dbus name is not turned off"
grep -q 'pulse.properties' "${CONF}" || fail "drop-in does not set pulse.properties"
if grep -q '<policy' "${CONF}"; then
  fail "drop-in is a D-Bus policy"
fi
grep -q 'pipewire-pulse.conf.d' "${PKG}" || fail "package.mk does not install the drop-in"
grep -q '50-no-pulse-dbus-name.conf' "${PKG}" || fail "package.mk does not name the drop-in"
if find "${ROOT}" -name '*.conf' | grep -q 'dbus-1'; then
  fail "a D-Bus policy was added beside the config option"
fi

echo "pipewire-pulse dbus name checks ok"
