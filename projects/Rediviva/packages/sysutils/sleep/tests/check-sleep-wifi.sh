#!/bin/bash
# SPDX-License-Identifier: GPL-2.0
# Copyright (C) 2024-present ROCKNIX (https://github.com/ROCKNIX)

# Host check for the system-sleep hook.
# iwctl, wifictl, settings, amixer, and systemd-inhibit are stubs.
# No firmware image is built. logind itself is not running here.

set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
SCRIPT="${ROOT}/sources/sleep.sh"
WORK="$(mktemp -d)"
BIN="${WORK}/bin"
TRACE="${WORK}/trace"
LOGGER="${WORK}/logger"
PIDS="${WORK}/pids"
OUT="${WORK}/stdout"
ERR="${WORK}/stderr"
RC="${WORK}/rc"
POST_RC="${WORK}/post-rc"
PROFILE="${WORK}/profile"
STATE="${WORK}/state"
UPPER="${WORK}/upper"
OVWORK="${WORK}/ovwork"

fail() {
  echo "FAIL: $*" >&2
  if [ -f "${TRACE}" ]; then
    echo "--- trace ---" >&2
    cat "${TRACE}" >&2
  fi
  if [ -f "${LOGGER}" ]; then
    echo "--- logger ---" >&2
    cat "${LOGGER}" >&2
  fi
  if [ -f "${ERR}" ]; then
    echo "--- stderr ---" >&2
    cat "${ERR}" >&2
  fi
  exit 1
}

stop_guard() {
  local pidfile="${STATE}/guard-at-savestate.pid"
  local pid
  if [ -s "${pidfile}" ]; then
    pid=$(cat "${pidfile}")
    if [ -n "${pid}" ]; then
      kill -KILL "${pid}" 2>/dev/null || true
    fi
  fi
}

cleanup() {
  if [ -f "${PIDS}" ]; then
    while read -r pid; do
      [ -n "${pid}" ] || continue
      kill -KILL "${pid}" 2>/dev/null || true
    done < "${PIDS}"
  fi
  stop_guard
  rm -rf "${WORK}"
}
trap cleanup EXIT

[ -f "${SCRIPT}" ] || fail "sleep hook is missing"
bash -n "${SCRIPT}"

# A few seconds, matching the comment on WIFI_DISCONNECT_TIMEOUT.
timeout_secs=$(awk -F= '$1 == "WIFI_DISCONNECT_TIMEOUT" { print $2; exit }' "${SCRIPT}")
case "${timeout_secs}" in
  ''|*[!0-9]*) fail "disconnect timeout is not a whole number" ;;
esac
if [ "${timeout_secs}" -lt 1 ] || [ "${timeout_secs}" -gt 5 ]; then
  fail "disconnect timeout ${timeout_secs}s is not a few seconds"
fi

# post still only brings the radio back. pre owns the disconnect.
if awk '/^  post\)/,/^esac/' "${SCRIPT}" | grep -q 'iwctl'; then
  fail "post calls iwctl"
fi
if ! awk '/^  post\)/,/^esac/' "${SCRIPT}" | grep -q 'nohup wifictl enable'; then
  fail "post no longer enables wifi"
fi

# About two seconds, matching the comment on POWER_KEY_QUIET_SEC.
quiet_secs=$(awk -F= '$1 == "POWER_KEY_QUIET_SEC" { print $2; exit }' "${SCRIPT}")
if [ "${quiet_secs}" != "2" ]; then
  fail "power-key quiet window is [${quiet_secs}], want 2"
fi

bt_secs=$(awk -F= '$1 == "BLUETOOTH_TIMEOUT" { print $2; exit }' "${SCRIPT}")
case "${bt_secs}" in
  ''|*[!0-9]*) fail "bluetooth timeout is not a whole number" ;;
esac
if [ "${bt_secs}" -lt 1 ] || [ "${bt_secs}" -gt 8 ]; then
  fail "bluetooth timeout ${bt_secs}s is not a few seconds"
fi
if ! grep -q 'timeout -k 2' "${SCRIPT}"; then
  fail "bluetooth stop/start is not bounded with timeout -k 2"
fi

# Unblank is the last step in post, after volume, brightness, and quirks.
# The host has no /usr/lib/autostart, so the quirk itself cannot be installed.
awk '
  /^  post\)/ { inpost = 1; next }
  inpost && /^[[:space:]]*;;/ { exit }
  inpost && /^[[:space:]]*#/ { next }
  inpost && /^[[:space:]]*$/ { next }
  inpost { n++; line[n] = $0 }
  END {
    if (n == 0) exit 1
    if (line[n] !~ /unblank_panel/) exit 1
    unmute = bright = quirk = unblank = 0
    for (i = 1; i <= n; i++) {
      if (line[i] ~ /unmute_audio/) unmute = i
      if (line[i] ~ /brightness set/) bright = i
      if (line[i] ~ /quirks post/) quirk = i
      if (line[i] ~ /unblank_panel/) unblank = i
    }
    if (unmute == 0 || bright == 0 || quirk == 0 || unblank == 0) exit 1
    if (unmute >= unblank || bright >= unblank || quirk >= unblank) exit 1
  }
' "${SCRIPT}" || fail "unblank is not the last step in post"

mkdir -p "${BIN}"

# "disconnected" contains the substring "connected". The hook has to
# read the state word, and this stub keeps the real spacing.
cat > "${BIN}/iwctl" <<'EOF'
#!/bin/sh
printf '%s\n' "iwctl $*" >> "${SLEEP_WIFI_TRACE}"
if [ "$1" = "station" ] && [ "$3" = "show" ]; then
  if [ "${IWCTL_CONNECTED}" = "1" ]; then
    printf '%s\n' '            State                 connected'
  else
    printf '%s\n' '            State                 disconnected'
  fi
  exit 0
fi
if [ "$1" = "station" ] && [ "$3" = "disconnect" ]; then
  if [ "${IWCTL_HANG}" = "1" ]; then
    # exec keeps this pid. TERM is ignored, so timeout -k is what stops it.
    echo $$ >> "${SLEEP_WIFI_PIDS}"
    trap '' TERM
    exec sleep "${IWCTL_HANG_SECONDS}"
  fi
  if [ "${IWCTL_FAIL}" = "1" ]; then
    exit 1
  fi
  exit 0
fi
exit 0
EOF

cat > "${BIN}/wifictl" <<'EOF'
#!/bin/sh
printf '%s\n' "wifictl $*" >> "${SLEEP_WIFI_TRACE}"
exit 0
EOF

cat > "${BIN}/systemctl" <<'EOF'
#!/bin/sh
printf '%s\n' "systemctl $*" >> "${SLEEP_WIFI_TRACE}"
if [ "${SYSTEMCTL_BT_HANG}" = "1" ] && [ "$1" = "stop" ] && [ "$2" = "bluetooth" ]; then
  echo $$ >> "${SLEEP_WIFI_PIDS}"
  trap '' TERM
  exec sleep "${SYSTEMCTL_BT_HANG_SECONDS}"
fi
exit 0
EOF

cat > "${BIN}/logger" <<'EOF'
#!/bin/sh
# logger -t <tag> <message>
shift 2
printf '%s\n' "$*" >> "${SLEEP_WIFI_LOGGER}"
exit 0
EOF

cat > "${BIN}/amixer" <<'EOF'
#!/bin/sh
printf '%s\n' "amixer $*" >> "${SLEEP_WIFI_TRACE}"
# scontrols is how the hook decides the named mixer exists.
if [ "$1" = "-c" ] && [ "$3" = "scontrols" ]; then
  if [ -n "${AMIXER_CONTROLS}" ]; then
    printf '%s\n' "${AMIXER_CONTROLS}"
  fi
fi
exit 0
EOF

# Exec the command so the hook's pid is the held process. A real
# systemd-inhibit would keep the lock until that process dies.
cat > "${BIN}/systemd-inhibit" <<'EOF'
#!/bin/sh
printf '%s\n' "systemd-inhibit $*" >> "${SLEEP_WIFI_TRACE}"
while [ $# -gt 0 ]; do
  case "$1" in
    --*) shift ;;
    *) break ;;
  esac
done
exec "$@"
EOF

cat > "${BIN}/brightness" <<'EOF'
#!/bin/sh
printf '%s\n' "brightness $*" >> "${SLEEP_WIFI_TRACE}"
if [ -r /sys/class/backlight/panel/bl_power ]; then
  cp /sys/class/backlight/panel/bl_power "${SLEEP_STATE}/bl-at-brightness"
fi
exit 0
EOF

cat > "${BIN}/ledcontrol" <<'EOF'
#!/bin/sh
exit 0
EOF

chmod 0755 "${BIN}/iwctl" "${BIN}/wifictl" "${BIN}/systemctl" "${BIN}/logger" \
  "${BIN}/amixer" "${BIN}/systemd-inhibit" "${BIN}/brightness" "${BIN}/ledcontrol"

mkdir -p "${UPPER}" "${OVWORK}" "${STATE}"
# Absolute path. The hook calls /usr/bin/sleep-savestate, so the test
# overlays this file onto /usr/bin inside the mount namespace.
cat > "${UPPER}/sleep-savestate" <<'EOF'
#!/bin/sh
mkdir -p "${SLEEP_STATE}"
# The inhibitor is backgrounded. Wait until it has logged, then snapshot,
# still before this step appends its own line.
i=0
while [ "${i}" -lt 40 ]; do
  if grep -q 'systemd-inhibit' "${SLEEP_WIFI_TRACE}" 2>/dev/null; then
    break
  fi
  i=$((i + 1))
  sleep 0.05
done
cp "${SLEEP_WIFI_TRACE}" "${SLEEP_STATE}/trace-at-savestate" 2>/dev/null || true
cp /sys/class/backlight/panel/bl_power "${SLEEP_STATE}/bl-at-savestate" 2>/dev/null || true
cp /sys/class/backlight/panel/brightness "${SLEEP_STATE}/brightness-at-savestate" 2>/dev/null || true
if [ -s /run/sleep.power-key-guard.pid ]; then
  cp /run/sleep.power-key-guard.pid "${SLEEP_STATE}/guard-at-savestate.pid"
  printf '%s\n' set > "${SLEEP_STATE}/guard-at-savestate"
else
  printf '%s\n' missing > "${SLEEP_STATE}/guard-at-savestate"
fi
printf '%s\n' sleep-savestate >> "${SLEEP_WIFI_TRACE}"
exit 0
EOF
chmod 0755 "${UPPER}/sleep-savestate"

cat > "${UPPER}/rediviva-rumble-pulse" <<'EOF'
#!/bin/sh
printf '%s\n' "rediviva-rumble-pulse $*" >> "${SLEEP_WIFI_TRACE}"
exit 0
EOF
chmod 0755 "${UPPER}/rediviva-rumble-pulse"

cat > "${PROFILE}" <<'EOF'
log() {
  return 0
}
get_setting() {
  case "$1" in
    wifi.enabled) printf '%s\n' "${WIFI_ENABLED}" ;;
    controllers.bluetooth.enabled) printf '%s\n' "${BLUETOOTH_ENABLED:-0}" ;;
    audio.volume) printf '%s\n' "${AUDIO_VOLUME:-40}" ;;
    display.brightness) printf '%s\n' "${DISPLAY_BRIGHTNESS:-10}" ;;
  esac
}
EOF

# The hook sources /etc/profile and writes /var/log/sleep.log. A private
# mount namespace keeps both off the host.
cat > "${WORK}/run-pre.sh" <<'EOF'
#!/bin/bash
set -eu
mount -t tmpfs tmpfs /var/log
mount -t tmpfs tmpfs /run
# Hide any real backlight. The host often has no panel at all.
mount -t tmpfs tmpfs /sys/class
mkdir -p /sys/class/backlight/panel
printf '200\n' > /sys/class/backlight/panel/brightness
printf '0\n' > /sys/class/backlight/panel/bl_power
mount -t overlay overlay \
  -o "lowerdir=/usr/bin,upperdir=${SLEEP_UPPER},workdir=${SLEEP_OVERLAY_WORK}" \
  /usr/bin
mount --bind "${SLEEP_PROFILE}" /etc/profile
export PATH="${SLEEP_BIN}:${PATH}"
mkdir -p "${SLEEP_STATE}"
set +e
bash "${SLEEP_SCRIPT}" pre >"${SLEEP_OUT}" 2>"${SLEEP_ERR}"
pre_rc=$?
post_rc=0
if [ "${SLEEP_RUN_POST}" = "1" ]; then
  bash "${SLEEP_SCRIPT}" post >"${SLEEP_OUT}" 2>"${SLEEP_ERR}"
  post_rc=$?
fi
set -e
cp /sys/class/backlight/panel/bl_power "${SLEEP_STATE}/bl-after"
cp /sys/class/backlight/panel/brightness "${SLEEP_STATE}/brightness-after"
if [ -s /run/sleep.power-key-guard.pid ]; then
  cp /run/sleep.power-key-guard.pid "${SLEEP_STATE}/guard-after.pid"
else
  : > "${SLEEP_STATE}/guard-after.pid"
fi
printf '%s\n' "${pre_rc}" > "${SLEEP_RC}"
printf '%s\n' "${post_rc}" > "${SLEEP_POST_RC}"
EOF

export SLEEP_SCRIPT="${SCRIPT}"
export SLEEP_PROFILE="${PROFILE}"
export SLEEP_BIN="${BIN}"
export SLEEP_WIFI_TRACE="${TRACE}"
export SLEEP_WIFI_LOGGER="${LOGGER}"
export SLEEP_WIFI_PIDS="${PIDS}"
export SLEEP_OUT="${OUT}"
export SLEEP_ERR="${ERR}"
export SLEEP_RC="${RC}"
export SLEEP_POST_RC="${POST_RC}"
export SLEEP_STATE="${STATE}"
export SLEEP_UPPER="${UPPER}"
export SLEEP_OVERLAY_WORK="${OVWORK}"
export SLEEP_RUN_POST=0
export DEVICE_AUDIO_MIXER=Master
export AMIXER_CONTROLS="Simple mixer control 'Master',0"
export AUDIO_VOLUME=40
export DISPLAY_BRIGHTNESS=10
export WIFI_ENABLED=0
export BLUETOOTH_ENABLED=0
export IWCTL_CONNECTED=0
export IWCTL_HANG=0
export IWCTL_FAIL=0
export IWCTL_HANG_SECONDS=60
export SYSTEMCTL_BT_HANG=0
export SYSTEMCTL_BT_HANG_SECONDS=60

run_pre() {
  stop_guard
  : > "${TRACE}"
  : > "${LOGGER}"
  : > "${PIDS}"
  : > "${OUT}"
  : > "${ERR}"
  rm -f "${RC}" "${POST_RC}"
  rm -rf "${STATE}" "${OVWORK}"
  mkdir -p "${STATE}" "${OVWORK}"
  set +e
  unshare --user --map-root-user --mount bash "${WORK}/run-pre.sh"
  set -e
  [ -f "${RC}" ] || fail "pre hook did not finish"
  if [ "$(cat "${RC}")" != "0" ]; then
    fail "pre hook exited $(cat "${RC}")"
  fi
  if [ "${SLEEP_RUN_POST}" = "1" ]; then
    [ -f "${POST_RC}" ] || fail "post hook did not finish"
    if [ "$(cat "${POST_RC}")" != "0" ]; then
      fail "post hook exited $(cat "${POST_RC}")"
    fi
  fi
}

has_line() {
  grep -F -x -q -- "$1" "${TRACE}"
}

refuse_line() {
  if has_line "$1"; then
    fail "$2"
  fi
}

assert_continued() {
  has_line "systemctl stop input" || fail "pre did not continue to the rest of the hook"
  refuse_line "wifictl enable" "post ran during pre"
}

assert_disconnect_before_disable() {
  awk '
    $0 == "iwctl station wlan0 show" { show = NR }
    $0 == "iwctl station wlan0 disconnect" { disc = NR }
    $0 == "wifictl disable" { off = NR }
    $0 == "systemctl stop input" { cont = NR }
    END {
      if (show == 0 || disc == 0 || off == 0 || cont == 0) exit 1
      if (show >= disc || disc >= off || off >= cont) exit 1
    }
  ' "${TRACE}" || fail "disconnect did not run before wifictl disable"
}

assert_no_failure_log() {
  if [ -s "${LOGGER}" ]; then
    fail "disconnect was logged as a failure"
  fi
}

assert_failure_log() {
  if ! grep -F -x -q -- "wlan0 disconnect failed or timed out" "${LOGGER}"; then
    fail "disconnect failure was not logged"
  fi
}

echo "wifi enabled and connected"
WIFI_ENABLED=1
IWCTL_CONNECTED=1
IWCTL_HANG=0
IWCTL_FAIL=0
run_pre
assert_disconnect_before_disable
assert_no_failure_log
assert_continued

echo "wifi disabled"
WIFI_ENABLED=0
IWCTL_CONNECTED=1
IWCTL_HANG=0
IWCTL_FAIL=0
run_pre
refuse_line "iwctl station wlan0 show" "show ran while wifi was disabled"
refuse_line "iwctl station wlan0 disconnect" "disconnect ran while wifi was disabled"
refuse_line "wifictl disable" "wifictl disable ran while wifi was disabled"
assert_no_failure_log
assert_continued

echo "wifi enabled, station not connected"
WIFI_ENABLED=1
IWCTL_CONNECTED=0
IWCTL_HANG=0
IWCTL_FAIL=0
run_pre
has_line "iwctl station wlan0 show" || fail "show did not run"
refuse_line "iwctl station wlan0 disconnect" "disconnect ran while the station was down"
has_line "wifictl disable" || fail "wifictl disable did not run"
assert_no_failure_log
assert_continued

echo "disconnect command fails"
WIFI_ENABLED=1
IWCTL_CONNECTED=1
IWCTL_HANG=0
IWCTL_FAIL=1
run_pre
assert_disconnect_before_disable
assert_failure_log
assert_continued

echo "hanging iwctl is cut off"
WIFI_ENABLED=1
IWCTL_CONNECTED=1
IWCTL_HANG=1
IWCTL_FAIL=0
start=$(date +%s)
run_pre
elapsed=$(( $(date +%s) - start ))
# timeout plus the kill-after second, plus slack for the rest of pre.
# The stub sleeps much longer, so a missing timeout fails this bound.
limit=$((timeout_secs + 8))
if [ "${elapsed}" -ge "${limit}" ]; then
  fail "hanging iwctl ran for ${elapsed}s (bound ${limit}s)"
fi
assert_disconnect_before_disable
assert_failure_log
assert_continued
if [ -s "${PIDS}" ]; then
  while read -r pid; do
    [ -n "${pid}" ] || continue
    if kill -0 "${pid}" 2>/dev/null; then
      fail "hanging iwctl pid ${pid} is still running"
    fi
  done < "${PIDS}"
else
  fail "hanging iwctl never started"
fi

echo "blank, mute, and power-key and lid guard"
WIFI_ENABLED=0
IWCTL_CONNECTED=0
IWCTL_HANG=0
IWCTL_FAIL=0
SLEEP_RUN_POST=1
start=$(date +%s)
run_pre
elapsed=$(( $(date +%s) - start ))
SLEEP_RUN_POST=0
# The quiet window is a real sleep at the end of post.
if [ "${elapsed}" -lt "${quiet_secs}" ] || [ "${elapsed}" -ge 8 ]; then
  fail "quiet window took ${elapsed}s"
fi
snapshot="${STATE}/trace-at-savestate"
[ -f "${snapshot}" ] || fail "savestate did not record the trace"
grep -F -x -q "amixer -c 0 -M set Master mute" "${snapshot}" \
  || fail "mute did not run before savestate"
grep -F -q "rediviva-rumble-pulse --wait" "${snapshot}" \
  || fail "haptic pulse did not run before savestate"
grep -F -q "systemd-inhibit --what=handle-power-key:handle-lid-switch --who=sleep --why=sleep transition --mode=block" "${snapshot}" \
  || fail "power-key and lid guard did not start before savestate"
if grep -F -q -- "--what=sleep" "${snapshot}"; then
  fail "guard took a sleep inhibitor"
fi
if grep -F -x -q "sleep-savestate" "${snapshot}"; then
  fail "savestate snapshot includes itself"
fi
has_line "sleep-savestate" || fail "savestate did not run"
[ "$(cat "${STATE}/bl-at-savestate")" = "4" ] || fail "panel was not blank before savestate"
[ "$(cat "${STATE}/brightness-at-savestate")" = "200" ] || fail "blank wrote the brightness file"
[ "$(cat "${STATE}/guard-at-savestate")" = "set" ] || fail "power-key guard was not set before savestate"
# Brightness restore happens while the panel is still blank. Unblank is later.
[ "$(cat "${STATE}/bl-at-brightness")" = "4" ] || fail "panel was already on when brightness was restored"
[ "$(cat "${STATE}/bl-after")" = "0" ] || fail "post left the panel blank"
[ "$(cat "${STATE}/brightness-after")" = "200" ] || fail "brightness changed across sleep"
has_line "amixer -c 0 -M set Master unmute" || fail "post did not unmute"
has_line "brightness set 10" || fail "post did not restore brightness"
if [ -s "${STATE}/guard-after.pid" ]; then
  fail "power-key guard pid file was not cleared"
fi
guard_pid=$(cat "${STATE}/guard-at-savestate.pid")
if kill -0 "${guard_pid}" 2>/dev/null; then
  fail "power-key guard pid ${guard_pid} is still running"
fi
# The lid lock is the same inhibitor. Clearing it is what lets a later
# lid close suspend again. There is no separate lid handler.

echo "unset mixer is not queried"
DEVICE_AUDIO_MIXER=
AMIXER_CONTROLS="Simple mixer control 'Master',0"
WIFI_ENABLED=0
IWCTL_CONNECTED=0
IWCTL_HANG=0
IWCTL_FAIL=0
SLEEP_RUN_POST=1
run_pre
SLEEP_RUN_POST=0
if grep -q '^amixer ' "${TRACE}"; then
  fail "amixer ran with DEVICE_AUDIO_MIXER unset"
fi

echo "missing mixer control is not set"
DEVICE_AUDIO_MIXER=DAC
AMIXER_CONTROLS="Simple mixer control 'Master',0"
WIFI_ENABLED=0
SLEEP_RUN_POST=1
run_pre
SLEEP_RUN_POST=0
has_line "amixer -c 0 scontrols" || fail "scontrols was not queried"
if grep -q 'amixer -c 0 -M set' "${TRACE}"; then
  fail "amixer set ran for a missing control"
fi
DEVICE_AUDIO_MIXER=Master
AMIXER_CONTROLS="Simple mixer control 'Master',0"

echo "bluetooth enabled, stop and start are bounded"
WIFI_ENABLED=0
BLUETOOTH_ENABLED=1
SYSTEMCTL_BT_HANG=0
SLEEP_RUN_POST=1
run_pre
SLEEP_RUN_POST=0
has_line "systemctl stop bluetooth" || fail "pre did not stop bluetooth"
has_line "systemctl start bluetooth" || fail "post did not start bluetooth"
has_line "rediviva-rumble-pulse --wait" || fail "pulse helper did not run"
BLUETOOTH_ENABLED=0

echo "hanging bluetooth stop is cut off"
WIFI_ENABLED=0
BLUETOOTH_ENABLED=1
SYSTEMCTL_BT_HANG=1
start=$(date +%s)
run_pre
elapsed=$(( $(date +%s) - start ))
SYSTEMCTL_BT_HANG=0
BLUETOOTH_ENABLED=0
# timeout, plus kill-after 2s, plus slack for the rest of pre.
limit=$((bt_secs + 10))
if [ "${elapsed}" -ge "${limit}" ]; then
  fail "hanging bluetooth stop ran for ${elapsed}s (bound ${limit}s)"
fi
has_line "systemctl stop input" || fail "pre did not continue after bluetooth timeout"
if ! grep -F -x -q -- "bluetooth stop failed or timed out" "${LOGGER}"; then
  fail "bluetooth timeout was not logged"
fi
if [ -s "${PIDS}" ]; then
  while read -r pid; do
    [ -n "${pid}" ] || continue
    if kill -0 "${pid}" 2>/dev/null; then
      fail "hanging bluetooth pid ${pid} is still running"
    fi
  done < "${PIDS}"
else
  fail "hanging bluetooth stop never started"
fi

echo "sleep hook checks ok"
