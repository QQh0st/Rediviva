#!/bin/bash
# SPDX-License-Identifier: GPL-2.0
# Copyright (C) 2024-present ROCKNIX (https://github.com/ROCKNIX)

# Host check for the system-sleep Wi-Fi disconnect.
# iwctl, wifictl, and settings are stubs. No firmware image is built.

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
PROFILE="${WORK}/profile"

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

cleanup() {
  if [ -f "${PIDS}" ]; then
    while read -r pid; do
      [ -n "${pid}" ] || continue
      kill -KILL "${pid}" 2>/dev/null || true
    done < "${PIDS}"
  fi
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
exit 0
EOF

cat > "${BIN}/logger" <<'EOF'
#!/bin/sh
# logger -t <tag> <message>
shift 2
printf '%s\n' "$*" >> "${SLEEP_WIFI_LOGGER}"
exit 0
EOF

chmod 0755 "${BIN}/iwctl" "${BIN}/wifictl" "${BIN}/systemctl" "${BIN}/logger"

cat > "${PROFILE}" <<'EOF'
log() {
  return 0
}
get_setting() {
  if [ "$1" = "wifi.enabled" ]; then
    printf '%s\n' "${WIFI_ENABLED}"
  fi
}
EOF

# The hook sources /etc/profile and writes /var/log/sleep.log. A private
# mount namespace keeps both off the host.
cat > "${WORK}/run-pre.sh" <<'EOF'
#!/bin/bash
set -eu
mount -t tmpfs tmpfs /var/log
mount -t tmpfs tmpfs /run
mount --bind "${SLEEP_PROFILE}" /etc/profile
export PATH="${SLEEP_BIN}:${PATH}"
bash "${SLEEP_SCRIPT}" pre >"${SLEEP_OUT}" 2>"${SLEEP_ERR}"
printf '%s\n' "$?" > "${SLEEP_RC}"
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
export WIFI_ENABLED=0
export IWCTL_CONNECTED=0
export IWCTL_HANG=0
export IWCTL_FAIL=0
export IWCTL_HANG_SECONDS=60

run_pre() {
  : > "${TRACE}"
  : > "${LOGGER}"
  : > "${PIDS}"
  : > "${OUT}"
  : > "${ERR}"
  rm -f "${RC}"
  set +e
  unshare --user --map-root-user --mount bash "${WORK}/run-pre.sh"
  set -e
  [ -f "${RC}" ] || fail "pre hook did not finish"
  if [ "$(cat "${RC}")" != "0" ]; then
    fail "pre hook exited $(cat "${RC}")"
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

echo "sleep wifi disconnect ok"
