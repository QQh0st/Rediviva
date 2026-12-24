#!/bin/bash
# SPDX-License-Identifier: GPL-2.0
# Copyright (C) 2024-present ROCKNIX (https://github.com/ROCKNIX)

# Host fixture for rediviva-bluetooth. bluetoothctl and pactl are stubs.
# The script's exit codes and the list, scan, and audio-output lines are
# checked here. Nothing in this file is a real device address.

set -eu

root=$(cd "$(dirname "$0")/.." && pwd)
btctl="${root}/sources/scripts/rediviva-bluetooth"
work=$(mktemp -d)
trap 'rm -rf "${work}"' EXIT

bin="${work}/bin"
state="${work}/state"
sys="${work}/sys"
cache="${work}/cache"
backup="${work}/backup"
empty="${work}/empty-sys"
agent="${work}/agent-status"
mkdir -p "${bin}" "${state}/dev" "${sys}/hci0" "${cache}" "${backup}" "${empty}"

# Every bluetoothctl and pactl in the helper has to go through run_to,
# which is the timeout wrapper. A bare call would miss the limit.
if grep -n -E 'bluetoothctl|pactl' "${btctl}" | grep -v -E 'run_to|#'; then
  echo "bluetoothctl or pactl is not behind timeout"
  exit 1
fi

printf '%s\n' 'AA:BB:CC:DD:EE:11' > "${sys}/hci0/address"

cat > "${bin}/bluetoothctl" <<'EOF'
#!/bin/sh
printf 'invoke %s\n' "$*" >> "${BTCTL_STUB_STATE}/log"
printf '%s\n' "$*" >> "${BTCTL_STUB_STATE}/log"

run_cmd() {
  cmd="${1:-}"
  mac=$(printf '%s' "${2:-}" | tr 'a-f' 'A-F')
  devdir="${BTCTL_STUB_STATE}/dev/${mac}"

  emit_info() {
    name=$(cat "${devdir}/name" 2>/dev/null || echo "${mac}")
    printf 'Device %s\n' "${mac}"
    printf '\tName: %s\n' "${name}"
    printf '\tAlias: %s\n' "${name}"
    if [ -f "${devdir}/class" ]; then
      printf '\tClass: %s\n' "$(cat "${devdir}/class")"
    fi
    if [ -f "${devdir}/icon" ]; then
      printf '\tIcon: %s\n' "$(cat "${devdir}/icon")"
    fi
    if [ -f "${devdir}/appearance" ]; then
      printf '\tAppearance: %s\n' "$(cat "${devdir}/appearance")"
    fi
    printf '\tPaired: %s\n' "$(cat "${devdir}/paired" 2>/dev/null || echo no)"
    printf '\tTrusted: %s\n' "$(cat "${devdir}/trusted" 2>/dev/null || echo no)"
    printf '\tConnected: %s\n' "$(cat "${devdir}/connected" 2>/dev/null || echo no)"
    if [ -f "${devdir}/uuid" ]; then
      printf '\tUUID: Audio (%s)\n' "$(cat "${devdir}/uuid")"
    fi
  }

  list_flag() {
    flag="$1"
    for dir in "${BTCTL_STUB_STATE}/dev"/*; do
      [ -d "${dir}" ] || continue
      if [ "$(cat "${dir}/${flag}" 2>/dev/null)" = "yes" ]; then
        id=$(basename "${dir}")
        printf 'Device %s %s\n' "${id}" "$(cat "${dir}/name")"
      fi
    done
  }

  case "${cmd}" in
    show)
      printf '\033[0;94mController AA:BB:CC:DD:EE:11\033[0m\n'
      printf '\033[0;92m\tPowered: %s\033[0m\n' "$(cat "${BTCTL_STUB_STATE}/powered" 2>/dev/null || echo yes)"
      ;;
    power)
      printf '%s\n' "${2:-}" > "${BTCTL_STUB_STATE}/powered"
      ;;
    info)
      [ -d "${devdir}" ] || return 1
      emit_info
      ;;
    devices)
      case "${2:-}" in
        Paired) list_flag paired ;;
        Trusted) list_flag trusted ;;
        Connected) list_flag connected ;;
        *) list_flag paired; list_flag trusted ;;
      esac
      ;;
    scan)
      cat "${BTCTL_STUB_STATE}/scan"
      ;;
    pair)
      if [ -f "${BTCTL_STUB_STATE}/pair_rc" ]; then
        return "$(cat "${BTCTL_STUB_STATE}/pair_rc")"
      fi
      mkdir -p "${devdir}"
      printf 'yes\n' > "${devdir}/paired"
      ;;
    trust)
      mkdir -p "${devdir}"
      printf 'yes\n' > "${devdir}/trusted"
      ;;
    connect)
      if [ "$(cat "${devdir}/paired" 2>/dev/null)" != "yes" ]; then
        return 1
      fi
      printf 'yes\n' > "${devdir}/connected"
      ;;
    disconnect)
      printf 'no\n' > "${devdir}/connected"
      ;;
    remove)
      rm -rf "${devdir}"
      if [ -n "${BTCTL_CACHE:-}" ]; then
        find "${BTCTL_CACHE}/bluetooth" -type d -name "${mac}" -exec rm -rf {} + 2>/dev/null || true
      fi
      ;;
    quit|exit)
      return 0
      ;;
    *)
      return 1
      ;;
  esac
  return 0
}

while [ $# -gt 0 ]; do
  case "$1" in
    --timeout)
      shift 2
      ;;
    --)
      shift
      ;;
    *)
      break
      ;;
  esac
done

if [ $# -eq 0 ]; then
  # One session for list and scan metadata. Commands arrive on stdin.
  rc=0
  while IFS= read -r line; do
    printf '%s\n' "${line}" >> "${BTCTL_STUB_STATE}/log"
    set -- ${line}
    [ "${1:-}" = "quit" ] || [ "${1:-}" = "exit" ] && break
    run_cmd "$@" || rc=$?
  done
  exit 0
fi

run_cmd "$@"
exit $?
EOF

cat > "${bin}/pactl" <<'EOF'
#!/bin/sh
printf '%s\n' "$*" >> "${BTCTL_STUB_STATE}/plog"
if [ "$1" = "list" ] && [ "$2" = "sinks" ]; then
  cat "${BTCTL_STUB_STATE}/sinks"
  exit 0
fi
if [ "$1" = "list" ] && [ "$2" = "short" ] && [ "$3" = "sinks" ]; then
  cat "${BTCTL_STUB_STATE}/short-sinks"
  exit 0
fi
if [ "$1" = "list" ] && [ "$2" = "short" ] && [ "$3" = "sink-inputs" ]; then
  cat "${BTCTL_STUB_STATE}/inputs"
  exit 0
fi
if [ "$1" = "get-default-sink" ]; then
  cat "${BTCTL_STUB_STATE}/default"
  exit 0
fi
if [ "$1" = "set-default-sink" ]; then
  printf '%s\n' "$2" > "${BTCTL_STUB_STATE}/default"
  exit 0
fi
if [ "$1" = "move-sink-input" ]; then
  printf 'move %s %s\n' "$2" "$3" >> "${BTCTL_STUB_STATE}/moves"
  exit 0
fi
exit 1
EOF

cat > "${bin}/systemctl" <<'EOF'
#!/bin/sh
name=""
for arg in "$@"; do
  case "${arg}" in
    bluetooth|bluetooth-agent) name="${arg}" ;;
  esac
done
case "$1" in
  is-active)
    [ -f "${BTCTL_STUB_STATE}/up-${name}" ]
    exit $?
    ;;
  start)
    if [ -f "${BTCTL_STUB_STATE}/fail-start" ]; then
      exit 1
    fi
    : > "${BTCTL_STUB_STATE}/up-${name}"
    if [ "${name}" = "bluetooth-agent" ]; then
      printf '%s\n' "${BTCTL_LIVE_PID}" > "${BTCTL_AGENT_STATUS}"
    fi
    ;;
  stop)
    rm -f "${BTCTL_STUB_STATE}/up-${name}"
    # bluetooth.service BindsTo drops the agent when bluetoothd stops.
    if [ "${name}" = "bluetooth" ] || [ "${name}" = "bluetooth-agent" ]; then
      rm -f "${BTCTL_STUB_STATE}/up-bluetooth-agent"
      rm -f "${BTCTL_AGENT_STATUS}"
    fi
    ;;
esac
exit 0
EOF

cat > "${bin}/get_setting" <<'EOF'
#!/bin/sh
cat "${BTCTL_STUB_STATE}/setting" 2>/dev/null || true
exit 0
EOF

cat > "${bin}/set_setting" <<'EOF'
#!/bin/sh
printf '%s\n' "$2" > "${BTCTL_STUB_STATE}/setting"
exit 0
EOF

cat > "${bin}/rfkill" <<'EOF'
#!/bin/sh
exit 0
EOF

chmod 0755 "${bin}/"*

add_dev() {
  mac="$1"
  name="$2"
  paired="$3"
  trusted="$4"
  connected="$5"
  dir="${state}/dev/${mac}"
  mkdir -p "${dir}"
  printf '%s\n' "${name}" > "${dir}/name"
  printf '%s\n' "${paired}" > "${dir}/paired"
  printf '%s\n' "${trusted}" > "${dir}/trusted"
  printf '%s\n' "${connected}" > "${dir}/connected"
  if [ -n "${6:-}" ]; then
    printf '%s\n' "$6" > "${dir}/icon"
  fi
  if [ -n "${7:-}" ]; then
    printf '%s\n' "$7" > "${dir}/class"
  fi
  if [ -n "${8:-}" ]; then
    printf '%s\n' "$8" > "${dir}/appearance"
  fi
}

add_dev "AA:BB:CC:DD:EE:01" "Pro Controller" yes yes yes "" "0x000508"
add_dev "AA:BB:CC:DD:EE:02" "Room Buds" yes yes no "audio-headphones"
add_dev "AA:BB:CC:DD:EE:03" "Desk Keyboard" yes no no "input-keyboard"
add_dev "AA:BB:CC:DD:EE:04" "A & B <C>" no yes no
add_dev "AA:BB:CC:DD:EE:05" "Stale Pocket" no no no "" "" "0x03c4"
add_dev "AA:BB:CC:DD:EE:06" "Ble Pad" no no no "" "" "0x03c4"

cat > "${state}/scan" <<'EOF'
[CHG] Controller AA:BB:CC:DD:EE:11 Discovering: yes
[CHG] Device AA:BB:CC:DD:EE:01 RSSI: -40
[CHG] Device AA:BB:CC:DD:EE:02 Paired: yes
[NEW] Device AA:BB:CC:DD:EE:06 Ble Pad
[CHG] Device AA:BB:CC:DD:EE:05 RSSI: -70
EOF

cat > "${state}/sinks" <<'EOF'
Sink #0
	State: RUNNING
	Name: alsa_output.platform-soc.stereo-fallback
	Description: Built-in Speaker
	Active Port: analog-output-speaker
Sink #1
	Name: alsa_output.platform-soc.headphones
	Description: Headphones
	Active Port: analog-output-headphones
Sink #2
	Name: bluez_output.AA_BB_CC_DD_EE_02.1
	Description: Room Buds
	Active Port: unknown
EOF
printf '%s\n' 'alsa_output.platform-soc.stereo-fallback' > "${state}/default"
printf '%s\n' 'bluez_output.AA_BB_CC_DD_EE_02.1' > "${state}/short-sinks"
printf '%s\n' '7 1 1 protocol' > "${state}/inputs"
printf '%s\n' 'yes' > "${state}/powered"
printf '%s\n' '1' > "${state}/setting"
: > "${state}/up-bluetooth"
printf '%s\n' "$$" > "${agent}"

run_bt() {
  env PATH="${bin}:${PATH}" \
    BTCTL_STUB_STATE="${state}" \
    BTCTL_SYS_BT="${sys}" \
    BTCTL_CACHE="${cache}" \
    BTCTL_BACKUP_DIR="${backup}" \
    BTCTL_AGENT_STATUS="${agent}" \
    BTCTL_LIVE_PID="$$" \
    "${btctl}" "$@"
}

expect_rc() {
  want=$1
  shift
  set +e
  "$@" > "${out}" 2> "${err}"
  got=$?
  set -e
  if [ "${got}" -ne "${want}" ]; then
    echo "$* exited ${got}, wanted ${want}"
    echo "--- stdout ---"
    cat "${out}"
    echo "--- stderr ---"
    cat "${err}"
    exit 1
  fi
}

out="${work}/out"
err="${work}/err"

run_bt status > "${out}" 2> "${err}"
cat > "${work}/expect" <<'EOF'
state enabled
adapter hci0
address AA:BB:CC:DD:EE:11
agent running
service running
powered yes
EOF
cmp -s "${out}" "${work}/expect" || { echo "status mismatch"; cat "${out}"; exit 1; }

# The H700 sysfs node has no address file. show still carries the MAC.
rm -f "${sys}/hci0/address"
run_bt status > "${out}" 2> "${err}"
if ! grep -q '^address AA:BB:CC:DD:EE:11$' "${out}"; then
  echo "status did not read the controller MAC from show"
  cat "${out}"
  exit 1
fi
if ! grep -q '^powered yes$' "${out}"; then
  echo "colored show hid Powered"
  cat "${out}"
  exit 1
fi
printf '%s\n' 'AA:BB:CC:DD:EE:11' > "${sys}/hci0/address"

expect_rc 2 env PATH="${bin}:${PATH}" BTCTL_STUB_STATE="${state}" \
  BTCTL_SYS_BT="${empty}" BTCTL_AGENT_STATUS="${agent}" BTCTL_LIVE_PID="$$" \
  "${btctl}" status
if ! grep -q '^state no-adapter$' "${out}"; then
  echo "no-adapter state missing"
  exit 1
fi

printf '%s\n' '0' > "${state}/setting"
run_bt status > "${out}" 2> "${err}"
if ! grep -q '^state disabled$' "${out}"; then
  echo "disabled state missing"
  cat "${out}"
  exit 1
fi
printf '%s\n' '1' > "${state}/setting"

run_bt list > "${out}" 2> "${err}"
cat > "${work}/expect" <<'EOF'
connected gamepad AA:BB:CC:DD:EE:01 Pro Controller
saved other AA:BB:CC:DD:EE:04 A & B <C>
saved other AA:BB:CC:DD:EE:03 Desk Keyboard
saved audio AA:BB:CC:DD:EE:02 Room Buds
EOF
cmp -s "${out}" "${work}/expect" || { echo "list mismatch"; cat "${out}"; exit 1; }
: > "${state}/log"
run_bt list > "${out}" 2> "${err}"
if grep -q -- '-- info ' "${state}/log"; then
  echo "list forked bluetoothctl -- info per device"
  cat "${state}/log"
  exit 1
fi
if grep -q -- '-- devices ' "${state}/log"; then
  echo "list forked bluetoothctl -- devices per filter"
  cat "${state}/log"
  exit 1
fi

: > "${state}/log"
printf '%s\n' '0' > "${state}/setting"
expect_rc 1 run_bt scan 2
if grep -q 'scan on' "${state}/log" || grep -q 'power on' "${state}/log"; then
  echo "disabled scan touched the radio"
  exit 1
fi
printf '%s\n' '1' > "${state}/setting"

: > "${state}/log"
run_bt scan 2 > "${out}" 2> "${err}"
cat > "${work}/expect" <<'EOF'
seen gamepad AA:BB:CC:DD:EE:06 Ble Pad
seen gamepad AA:BB:CC:DD:EE:05 Stale Pocket
EOF
cmp -s "${out}" "${work}/expect" || { echo "scan mismatch"; cat "${out}"; exit 1; }
if ! grep -q 'scan on' "${state}/log"; then
  echo "scan did not run"
  exit 1
fi
if grep -q -- '-- info ' "${state}/log"; then
  echo "scan forked bluetoothctl -- info per device"
  cat "${state}/log"
  exit 1
fi
if [ "$(grep -c '^invoke' "${state}/log")" -gt 4 ]; then
  echo "scan started too many bluetoothctl processes"
  cat "${state}/log"
  exit 1
fi

# bluetoothctl 5.83 wraps the brackets in color, readline markers, and CR.
add_dev "AA:BB:CC:DD:EE:07" "Color Pad" no no no "" "" "0x03c4"
{
  printf '\001\033[0;94m\002[CHG]\001\033[0m\002 Device AA:BB:CC:DD:EE:05 RSSI: -70\r\n'
  printf '\033[0;92m[NEW]\033[0m Device AA:BB:CC:DD:EE:07 Color Pad\r\n'
  printf '\033[0;93m[CHG]\033[0m Device AA:BB:CC:DD:EE:02 Paired: yes\r\n'
} > "${state}/scan"
run_bt scan 2 > "${out}" 2> "${err}"
cat > "${work}/expect" <<'EOF'
seen gamepad AA:BB:CC:DD:EE:07 Color Pad
seen gamepad AA:BB:CC:DD:EE:05 Stale Pocket
EOF
cmp -s "${out}" "${work}/expect" || { echo "colored scan mismatch"; cat "${out}"; exit 1; }

: > "${state}/log"
rm -f "${state}/pair_rc"
add_dev "AA:BB:CC:DD:EE:21" "New Pad" no no no "" "" "0x000508"
run_bt pair "aa:bb:cc:dd:ee:21" > "${out}" 2> "${err}"
if ! grep -q 'pair AA:BB:CC:DD:EE:21' "${state}/log"; then
  echo "pair did not normalize the MAC"
  exit 1
fi
if ! grep -q 'trust AA:BB:CC:DD:EE:21' "${state}/log"; then
  echo "pair did not trust"
  exit 1
fi
if ! grep -q 'connect AA:BB:CC:DD:EE:21' "${state}/log"; then
  echo "pair did not connect"
  exit 1
fi
if grep -q 'remove AA:BB:CC:DD:EE:21' "${state}/log"; then
  echo "successful pair removed the device"
  exit 1
fi

# An address with no cache entry is "not available" until discovery runs.
rm -rf "${state}/dev/AA:BB:CC:DD:EE:30"
rm -f "${state}/pair_rc"
: > "${state}/log"
run_bt pair "AA:BB:CC:DD:EE:30" > "${out}" 2> "${err}"
scan_at=$(grep -n 'scan on' "${state}/log" | head -n 1 | cut -d: -f1)
pair_at=$(grep -n ' pair AA:BB:CC:DD:EE:30' "${state}/log" | head -n 1 | cut -d: -f1)
if [ -z "${scan_at}" ] || [ -z "${pair_at}" ] || [ "${scan_at}" -ge "${pair_at}" ]; then
  echo "pair did not discover before pairing"
  cat "${state}/log"
  exit 1
fi
if ! grep -q -- '--timeout 6 scan on' "${state}/log"; then
  echo "pair discovery was not the 6 second scan"
  cat "${state}/log"
  exit 1
fi
if [ "$(cat "${state}/dev/AA:BB:CC:DD:EE:30/paired")" != "yes" ] || \
   [ "$(cat "${state}/dev/AA:BB:CC:DD:EE:30/connected")" != "yes" ]; then
  echo "uncached pair did not finish paired and connected"
  exit 1
fi

printf '%s\n' '1' > "${state}/pair_rc"
add_dev "AA:BB:CC:DD:EE:22" "Off Pad" no no no "" "" "0x000508"
: > "${state}/log"
expect_rc 1 run_bt pair "AA:BB:CC:DD:EE:22"
if ! grep -q 'remove AA:BB:CC:DD:EE:22' "${state}/log"; then
  echo "failed pair did not remove the half-paired device"
  exit 1
fi

printf '%s\n' '124' > "${state}/pair_rc"
add_dev "AA:BB:CC:DD:EE:23" "Slow Pad" no no no "" "" "0x000508"
expect_rc 3 run_bt pair "AA:BB:CC:DD:EE:23"

# timeout -k 2 reports 137 when bluetoothctl ignores SIGTERM.
printf '%s\n' '137' > "${state}/pair_rc"
add_dev "AA:BB:CC:DD:EE:26" "Stuck Pad" no no no "" "" "0x000508"
expect_rc 3 run_bt pair "AA:BB:CC:DD:EE:26"

rm -f "${state}/pair_rc"
add_dev "AA:BB:CC:DD:EE:24" "Quiet Buds" no no no "audio-headphones"
: > "${state}/log"
printf '%s\n' '' > "${state}/short-sinks"
expect_rc 5 run_bt pair "AA:BB:CC:DD:EE:24"
if grep -q 'remove AA:BB:CC:DD:EE:24' "${state}/log"; then
  echo "audio miss removed a connected device"
  exit 1
fi
if [ "$(cat "${state}/dev/AA:BB:CC:DD:EE:24/paired")" != "yes" ]; then
  echo "audio miss left the device unpaired"
  exit 1
fi

printf '%s\n' 'bluez_output.AA_BB_CC_DD_EE_25.1' > "${state}/short-sinks"
add_dev "AA:BB:CC:DD:EE:25" "Loud Buds" no no no "audio-headphones"
run_bt pair "AA:BB:CC:DD:EE:25" > "${out}" 2> "${err}"

: > "${state}/fail-start"
rm -f "${state}/up-bluetooth" "${agent}"
expect_rc 4 run_bt pair "AA:BB:CC:DD:EE:21"
rm -f "${state}/fail-start"
: > "${state}/up-bluetooth"
printf '%s\n' "$$" > "${agent}"

run_bt disconnect "AA:BB:CC:DD:EE:01" > "${out}" 2> "${err}"
if [ "$(cat "${state}/dev/AA:BB:CC:DD:EE:01/connected")" != "no" ]; then
  echo "disconnect left the device connected"
  exit 1
fi

mkdir -p "${cache}/bluetooth/AA:BB:CC:DD:EE:11/AA:BB:CC:DD:EE:02"
printf '%s\n' keep > "${cache}/bluetooth/AA:BB:CC:DD:EE:11/KEEP"
printf '%s\n' info > "${cache}/bluetooth/AA:BB:CC:DD:EE:11/AA:BB:CC:DD:EE:02/info"
run_bt forget "aa:bb:cc:dd:ee:02" > "${out}" 2> "${err}"
if [ ! -f "${cache}/bluetooth/AA:BB:CC:DD:EE:11/KEEP" ]; then
  echo "forget deleted the cache directory"
  exit 1
fi
if [ -d "${cache}/bluetooth/AA:BB:CC:DD:EE:11/AA:BB:CC:DD:EE:02" ]; then
  echo "forget left the device cache in place"
  exit 1
fi
if [ ! -f "${backup}/bluetooth.tar" ]; then
  echo "forget did not refresh the backup"
  exit 1
fi
if tar tf "${backup}/bluetooth.tar" | grep -q 'AA:BB:CC:DD:EE:02'; then
  echo "backup still contains the forgotten device"
  exit 1
fi
if ! tar tf "${backup}/bluetooth.tar" | grep -q 'KEEP'; then
  echo "backup lost the rest of the cache"
  exit 1
fi

printf '%s\n' '0' > "${state}/setting"
rm -f "${state}/up-bluetooth" "${agent}"
run_bt enable > "${out}" 2> "${err}"
if [ "$(cat "${state}/setting")" != "1" ]; then
  echo "enable did not store the setting"
  exit 1
fi
if [ ! -f "${state}/up-bluetooth" ] || [ ! -f "${agent}" ]; then
  echo "enable did not start the stack"
  exit 1
fi
run_bt disable > "${out}" 2> "${err}"
if [ "$(cat "${state}/setting")" != "0" ]; then
  echo "disable did not store the setting"
  exit 1
fi
if [ -f "${state}/up-bluetooth" ] || [ -f "${agent}" ]; then
  echo "disable left the stack running"
  exit 1
fi
printf '%s\n' '1' > "${state}/setting"
: > "${state}/up-bluetooth"
printf '%s\n' "$$" > "${agent}"

expect_rc 2 env PATH="${bin}:${PATH}" BTCTL_STUB_STATE="${state}" \
  BTCTL_SYS_BT="${empty}" BTCTL_AGENT_STATUS="${agent}" BTCTL_LIVE_PID="$$" \
  "${btctl}" pair "AA:BB:CC:DD:EE:21"

run_bt audio-output list > "${out}" 2> "${err}"
cat > "${work}/expect" <<'EOF'
active speaker alsa_output.platform-soc.stereo-fallback Built-in Speaker
available headphones alsa_output.platform-soc.headphones Headphones
available bluetooth bluez_output.AA_BB_CC_DD_EE_02.1 Room Buds
EOF
cmp -s "${out}" "${work}/expect" || { echo "audio list mismatch"; cat "${out}"; exit 1; }

run_bt audio-output get > "${out}" 2> "${err}"
cat > "${work}/expect" <<'EOF'
active speaker alsa_output.platform-soc.stereo-fallback Built-in Speaker
EOF
cmp -s "${out}" "${work}/expect" || { echo "audio get mismatch"; cat "${out}"; exit 1; }

: > "${state}/moves"
run_bt audio-output set bluez_output.AA_BB_CC_DD_EE_02.1 > "${out}" 2> "${err}"
if [ "$(cat "${state}/default")" != "bluez_output.AA_BB_CC_DD_EE_02.1" ]; then
  echo "set did not change the default sink"
  exit 1
fi
if ! grep -q 'move 7 bluez_output.AA_BB_CC_DD_EE_02.1' "${state}/moves"; then
  echo "set did not move the playing stream"
  exit 1
fi
expect_rc 1 run_bt audio-output set missing-sink

mkdir -p "${cache}/bluetooth"
printf '%s\n' marker > "${cache}/bluetooth/marker"
run_bt save > "${out}" 2> "${err}"
rm -rf "${cache}/bluetooth"
run_bt restore > "${out}" 2> "${err}"
if [ "$(cat "${cache}/bluetooth/marker")" != "marker" ]; then
  echo "restore did not bring the cache back"
  exit 1
fi

expect_rc 1 run_bt pair 'not-a-mac'

# Unnamed MAC-only other beacons stay off the scan list. A real name,
# or an audio / controller classification, keeps the row.
add_dev "AA:BB:CC:DD:EE:08" "AA:BB:CC:DD:EE:08" no no no
add_dev "AA:BB:CC:DD:EE:09" "AA-BB-CC-DD-EE-09" no no no "" "" "0x03c4"
add_dev "AA:BB:CC:DD:EE:0A" "AA:BB:CC:DD:EE:0A" no no no "audio-headphones"
add_dev "AA:BB:CC:DD:EE:0B" "Named Beacon" no no no
add_dev "AA:BB:CC:DD:EE:0C" "AA:BB:CC:DD:EE:0C" no no no "input-keyboard"
cat > "${state}/scan" <<'EOF'
[NEW] Device AA:BB:CC:DD:EE:08 AA:BB:CC:DD:EE:08
[NEW] Device AA:BB:CC:DD:EE:09 AA-BB-CC-DD-EE-09
[NEW] Device AA:BB:CC:DD:EE:0A AA:BB:CC:DD:EE:0A
[NEW] Device AA:BB:CC:DD:EE:0B Named Beacon
[NEW] Device AA:BB:CC:DD:EE:0C AA:BB:CC:DD:EE:0C
EOF
run_bt scan 2 > "${out}" 2> "${err}"
if grep -q 'AA:BB:CC:DD:EE:08' "${out}"; then
  echo "scan kept an unnamed other beacon"
  cat "${out}"
  exit 1
fi
if ! grep -q 'seen gamepad AA:BB:CC:DD:EE:09' "${out}"; then
  echo "scan dropped an unnamed controller"
  cat "${out}"
  exit 1
fi
if ! grep -q 'seen audio AA:BB:CC:DD:EE:0A' "${out}"; then
  echo "scan dropped unnamed audio"
  cat "${out}"
  exit 1
fi
if ! grep -q 'seen other AA:BB:CC:DD:EE:0B Named Beacon' "${out}"; then
  echo "scan dropped a named other device"
  cat "${out}"
  exit 1
fi
if ! grep -q 'seen other AA:BB:CC:DD:EE:0C' "${out}"; then
  echo "scan dropped an unnamed keyboard"
  cat "${out}"
  exit 1
fi

# The fixture grep at the top already requires timeout around
# bluetoothctl. systemctl start and stop have to be bounded too.
if grep -n 'systemctl start\|systemctl stop' "${btctl}" | grep -v -E 'run_to|#'; then
  echo "systemctl start or stop is not behind timeout"
  exit 1
fi

echo "rediviva-bluetooth fixture ok"
