#!/bin/sh
# Host check for the H700 shutdown quiesce script.
# Fake backlight sysfs, a stand-in amixer, and a stand-in sleep.
# No firmware image is built.

set -eu

ROOT=$(CDPATH='' cd -- "$(dirname "$0")/../../../../../.." && pwd)
SCRIPT="${ROOT}/projects/Rediviva/packages/hardware/quirks/platforms/H700/bin/shutdown-quiesce"
UNIT="${ROOT}/projects/Rediviva/packages/hardware/quirks/system.d/rediviva-shutdown-quiesce.service"
PKG="${ROOT}/projects/Rediviva/packages/hardware/quirks/package.mk"
WORK=$(mktemp -d)
trap 'rm -rf "${WORK}"' EXIT

fail() {
  printf 'FAIL %s\n' "$1" >&2
  exit 1
}

assert_eq() {
  if [ "$1" != "$2" ]; then
    printf 'FAIL %s\n  got:  [%s]\n  want: [%s]\n' "$3" "$1" "$2" >&2
    exit 1
  fi
}

BIN="${WORK}/bin"
mkdir -p "${BIN}"

cat >"${BIN}/amixer" <<'EOF'
#!/bin/sh
printf '%s\n' "$*" >>"${AMIXER_LOG}"
exit "${AMIXER_RC:-0}"
EOF

cat >"${BIN}/sleep" <<'EOF'
#!/bin/sh
printf '%s\n' "$*" >>"${SLEEP_LOG}"
EOF
chmod 755 "${BIN}/amixer" "${BIN}/sleep"

AMIXER_LOG="${WORK}/amixer.log"
SLEEP_LOG="${WORK}/sleep.log"
ERR="${WORK}/err"
export AMIXER_LOG SLEEP_LOG

make_panel() {
  _dir=$1
  _brightness=$2
  _power=$3
  mkdir -p "${_dir}"
  printf '%s\n' "${_brightness}" >"${_dir}/brightness"
  printf '%s\n' "${_power}" >"${_dir}/bl_power"
}

run_quiesce() {
  : >"${AMIXER_LOG}"
  : >"${SLEEP_LOG}"
  : >"${ERR}"
  rc=0
  # PATH is only the stubs, so a host amixer cannot satisfy command -v.
  # The kernel still honors the script's /bin/sh shebang. -u drops a
  # caller environment so each case sets only the overrides it passes.
  env -u BACKLIGHT_SYS -u AMIXER -u QUIESCE_SLEEP \
    "$@" PATH="${BIN}" "${SCRIPT}" >"${WORK}/out" 2>"${ERR}" || rc=$?
  assert_eq "${rc}" 0 "exit status"
  if [ -s "${ERR}" ]; then
    fail "unexpected stderr: $(cat "${ERR}")"
  fi
  if [ -s "${WORK}/out" ]; then
    fail "unexpected stdout: $(cat "${WORK}/out")"
  fi
}

[ -x "${SCRIPT}" ] || fail "shutdown-quiesce is not executable"
[ -f "${UNIT}" ] || fail "missing unit"
[ -f "${PKG}" ] || fail "missing package.mk"

# Two panels, plus a directory with no bl_power. Brightness stays put.
SYS="${WORK}/backlight"
make_panel "${SYS}/panel0" 180 0
make_panel "${SYS}/panel1" 40 1
mkdir -p "${SYS}/nodriver"
printf '%s\n' 90 >"${SYS}/nodriver/brightness"

run_quiesce BACKLIGHT_SYS="${SYS}" AMIXER="${BIN}/amixer" QUIESCE_SLEEP=0
assert_eq "$(cat "${SYS}/panel0/bl_power")" "4" "panel0 bl_power"
assert_eq "$(cat "${SYS}/panel1/bl_power")" "4" "panel1 bl_power"
assert_eq "$(cat "${SYS}/panel0/brightness")" "180" "panel0 brightness"
assert_eq "$(cat "${SYS}/panel1/brightness")" "40" "panel1 brightness"
assert_eq "$(cat "${SYS}/nodriver/brightness")" "90" "nodriver brightness"
assert_eq "$(cat "${AMIXER_LOG}")" "-c0 sset DAC off" "amixer arguments"
assert_eq "$(cat "${SLEEP_LOG}")" "0" "overridden sleep"

# Production default sleep is 0.3s. The stub records the argument.
run_quiesce BACKLIGHT_SYS="${SYS}" AMIXER="${BIN}/amixer"
assert_eq "$(cat "${SLEEP_LOG}")" "0.3" "default sleep"
assert_eq "$(cat "${SYS}/panel0/brightness")" "180" "brightness after default sleep"

# Empty class directory: no literal glob path is created.
EMPTY="${WORK}/empty-backlight"
mkdir -p "${EMPTY}"
run_quiesce BACKLIGHT_SYS="${EMPTY}" AMIXER="${BIN}/amixer" QUIESCE_SLEEP=0
if [ -e "${EMPTY}/*/bl_power" ] || [ -e "${EMPTY}/*" ]; then
  fail "literal glob path was created"
fi
assert_eq "$(cat "${AMIXER_LOG}")" "-c0 sset DAC off" "amixer still runs with no panels"

# Missing backlight root.
run_quiesce BACKLIGHT_SYS="${WORK}/missing-backlight" AMIXER="${BIN}/amixer" QUIESCE_SLEEP=0
assert_eq "$(cat "${AMIXER_LOG}")" "-c0 sset DAC off" "amixer still runs with no sysfs"
assert_eq "$(cat "${SYS}/panel0/brightness")" "180" "brightness after missing sysfs"
assert_eq "$(cat "${SYS}/panel0/bl_power")" "4" "earlier blank is left as-is"

# amixer binary missing. PATH has sleep only, and AMIXER is unset.
rm -f "${BIN}/amixer"
run_quiesce BACKLIGHT_SYS="${SYS}" QUIESCE_SLEEP=0
assert_eq "$(cat "${SYS}/panel0/bl_power")" "4" "blank without amixer"
assert_eq "$(cat "${SYS}/panel0/brightness")" "180" "brightness without amixer"
if [ -s "${AMIXER_LOG}" ]; then
  fail "amixer ran though the binary is missing"
fi

# Absolute AMIXER that is not on disk.
printf '%s\n' 0 >"${SYS}/panel0/bl_power"
run_quiesce BACKLIGHT_SYS="${SYS}" AMIXER="${WORK}/no-such-amixer" QUIESCE_SLEEP=0
assert_eq "$(cat "${SYS}/panel0/bl_power")" "4" "blank when amixer path is missing"
assert_eq "$(cat "${SYS}/panel0/brightness")" "180" "brightness when amixer path is missing"
if [ -s "${AMIXER_LOG}" ]; then
  fail "missing absolute amixer was executed"
fi

# Mixer control rejected: amixer exits non-zero, shutdown still proceeds.
cat >"${BIN}/amixer" <<'EOF'
#!/bin/sh
printf '%s\n' "$*" >>"${AMIXER_LOG}"
exit 1
EOF
chmod 755 "${BIN}/amixer"
printf '%s\n' 0 >"${SYS}/panel1/bl_power"
run_quiesce BACKLIGHT_SYS="${SYS}" AMIXER="${BIN}/amixer" QUIESCE_SLEEP=0
assert_eq "$(cat "${AMIXER_LOG}")" "-c0 sset DAC off" "failed control still uses the DAC mute"
assert_eq "$(cat "${SYS}/panel1/bl_power")" "4" "blank when amixer fails"
assert_eq "$(cat "${SYS}/panel1/brightness")" "40" "brightness when amixer fails"

# A bl_power node that is not a regular file is skipped. Brightness
# stays, and the mute still runs. A directory is used because root can
# still write a mode-000 file.
rm -f "${SYS}/panel0/bl_power"
mkdir "${SYS}/panel0/bl_power"
run_quiesce BACKLIGHT_SYS="${SYS}" AMIXER="${BIN}/amixer" QUIESCE_SLEEP=0
assert_eq "$(cat "${SYS}/panel0/brightness")" "180" "unwritable node leaves brightness"
assert_eq "$(cat "${AMIXER_LOG}")" "-c0 sset DAC off" "mute still runs after a write error"
rmdir "${SYS}/panel0/bl_power"

# The script must not write brightness. Comments may name the file.
if grep -E '^[^#]*brightness' "${SCRIPT}" | grep -q .; then
  fail "shutdown-quiesce references brightness outside a comment"
fi

# Unit and package wiring. ExecStop is the path package.mk installs.
grep -q '^After=sway\.service$' "${UNIT}" || fail "unit After="
grep -q '^Type=oneshot$' "${UNIT}" || fail "unit Type="
grep -q '^RemainAfterExit=yes$' "${UNIT}" || fail "unit RemainAfterExit="
grep -q '^ExecStart=/bin/true$' "${UNIT}" || fail "unit ExecStart="
grep -q '^ExecStop=/usr/bin/shutdown-quiesce$' "${UNIT}" || fail "unit ExecStop="
grep -q '^WantedBy=graphical\.target$' "${UNIT}" || fail "unit WantedBy="
grep -q 'enable_service rediviva-shutdown-quiesce\.service' "${PKG}" || fail "service not enabled"
# The makefile line is literal. INSTALL is a build-system variable.
# shellcheck disable=SC2016
grep -F -q 'chmod 0755 ${INSTALL}/usr/bin/shutdown-quiesce' "${PKG}" || fail "script mode"
grep -q 'system.d/rediviva-shutdown-quiesce\.service' "${PKG}" || fail "unit not installed by package.mk"

printf 'ok\n'
