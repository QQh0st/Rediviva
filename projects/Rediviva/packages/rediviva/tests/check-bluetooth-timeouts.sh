#!/bin/bash
# SPDX-License-Identifier: GPL-2.0
# Copyright (C) 2024-present ROCKNIX (https://github.com/ROCKNIX)

# Host check that launcher Bluetooth budgets sit above the helper's
# documented worst-case waits. run_progress adds 3000 ms of grace.

set -eu

pkg=$(cd "$(dirname "$0")/.." && pwd)
ui="${pkg}/../ui/onion-launcher/sources/src/ui.c"
helper="${pkg}/sources/scripts/rediviva-bluetooth"

need_define() {
  name=$1
  min=$2
  value=$(sed -n "s/^#define ${name} //p" "${ui}" | head -n 1)
  if [ -z "${value}" ]; then
    echo "missing ${name} in ui.c"
    exit 1
  fi
  if [ "${value}" -lt "${min}" ]; then
    echo "${name} is ${value}, need at least ${min}"
    exit 1
  fi
}

# enable: systemctl start 5 + wait 5 + agent start 5 + agent wait 10
# + power on 4 = 29 s, plus timeout -k grace.
need_define BT_MS_ENABLE 35000
# scan 12: power on 4 + scan 14 + metadata 12 = 30 s.
need_define BT_MS_SCAN 35000
# pair/connect: stack_up ~29 + info + 7 s pre-scan + 12 pair + 8 trust
# + 12 connect + confirm + type + 10 s sink.
need_define BT_MS_PAIR 80000
need_define BT_MS_DISABLE 12000
need_define BT_MS_DISCONNECT 26000
need_define BT_MS_FORGET 20000
need_define BT_MS_AUDIO_SET 25000
need_define BT_MS_STATUS 10000
need_define BT_MS_LIST 12000
need_define BT_MS_AUDIO_LIST 18000

if ! grep -q 'BT_MS_ENABLE' "${ui}" || ! grep -q 'run_capture_rc_to' "${ui}"; then
  echo "launcher is missing bounded Bluetooth waits"
  exit 1
fi
if grep -n 'rediviva-bluetooth' "${ui}" | grep -q 'run_capture_rc('; then
  echo "a Bluetooth launcher call still uses unbounded run_capture_rc"
  exit 1
fi
if ! grep -q 'is_timeout' "${helper}"; then
  echo "helper does not treat timeout exit codes"
  exit 1
fi
if ! grep -q '137' "${helper}"; then
  echo "helper does not mention SIGKILL timeout status 137"
  exit 1
fi
if ! grep -q 'load_info_batch' "${helper}"; then
  echo "helper does not batch device metadata"
  exit 1
fi
if ! grep -q 'scan_keep' "${helper}"; then
  echo "helper does not filter unnamed scan beacons"
  exit 1
fi

echo "bluetooth timeout check ok"
