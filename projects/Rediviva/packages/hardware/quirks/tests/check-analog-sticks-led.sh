#!/bin/sh
# Host checks for the stick-LED apply helper.
# Parses theme.json, refuses the UART command when the device flag is
# unset, covers off, low, medium, and high, and checks that the stick
# UART is chosen from a fake sysfs tree.

set -eu

ROOT=$(CDPATH='' cd -- "$(dirname "$0")/../../../../../.." && pwd)
HELPER="${ROOT}/projects/Rediviva/packages/hardware/quirks/platforms/H700/bin/analog_sticks_led_apply"
DISPATCH="${ROOT}/projects/Rediviva/packages/sysutils/system-utils/sources/scripts/analog_sticks_led_apply"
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

UART="${WORK}/uart"
LOG="${WORK}/uart.log"
SERIAL="${WORK}/serial-node"
BACKLIGHT="${WORK}/backlight"
: >"${SERIAL}"
: >"${BACKLIGHT}"
cat >"${UART}" <<'EOF'
#!/bin/sh
printf '%s\n' "$*" >>"${ANALOG_LED_LOG}"
EOF
chmod 755 "${UART}"

run_apply() {
  : >"${LOG}"
  if [ -n "${ANALOG_LED_SH:-}" ]; then
    # shellcheck disable=SC2086
    env -u DEVICE_ANALOG_STICKS_LED_CONTROL \
      DEVICE_ANALOG_STICKS_LED_CONTROL="${FLAG}" \
      ANALOG_LED_CONTROL="${UART}" \
      ANALOG_LED_LOG="${LOG}" \
      ANALOG_LED_SERIAL="${SERIAL}" \
      ANALOG_LED_BACKLIGHT="${BACKLIGHT}" \
      ANALOG_LED_PROFILE="${PROFILE}" \
      J_CONF="${CFG}" \
      ONION_STATE_DIR="${STATE}" \
      ONION_SHARE="${SHARE}" \
      "${ANALOG_LED_SH}" "${HELPER}" ${ARGS}
  else
    # shellcheck disable=SC2086
    env -u DEVICE_ANALOG_STICKS_LED_CONTROL \
      DEVICE_ANALOG_STICKS_LED_CONTROL="${FLAG}" \
      ANALOG_LED_CONTROL="${UART}" \
      ANALOG_LED_LOG="${LOG}" \
      ANALOG_LED_SERIAL="${SERIAL}" \
      ANALOG_LED_BACKLIGHT="${BACKLIGHT}" \
      ANALOG_LED_PROFILE="${PROFILE}" \
      J_CONF="${CFG}" \
      ONION_STATE_DIR="${STATE}" \
      ONION_SHARE="${SHARE}" \
      "${HELPER}" ${ARGS}
  fi
}

setup_tree() {
  STATE="${WORK}/state"
  SHARE="${WORK}/share"
  CFG="${WORK}/system.cfg"
  PROFILE="${WORK}/profile"
  mkdir -p "${STATE}" "${SHARE}/themes/default" "${WORK}/custom"
  printf '%s\n' '# empty profile' >"${PROFILE}"
  printf '%s\n' 'analogsticks.brightness=medium' >"${CFG}"
  cat >"${SHARE}/themes/default/theme.json" <<'EOF'
{ "colors": { "highlight": "#E8A0CC" } }
EOF
  rm -f "${STATE}/current-theme"
  FLAG=true
  ARGS=
}

call() {
  run_apply || fail "helper exited ${?} for ${1}"
  if [ ! -f "${LOG}" ]; then
    fail "missing uart log for ${1}"
  fi
  got=$(awk 'NR==1 { print; exit }' "${LOG}")
  assert_eq "${got}" "$2" "$1"
}

setup_tree

# Flag unset: profile does not set it, so the UART command is not run.
FLAG=
PROFILE="${WORK}/profile"
run_apply || fail "unset flag should exit 0"
if [ -s "${LOG}" ]; then
  fail "UART ran with the flag unset: $(cat "${LOG}")"
fi

# Flag explicitly not true.
FLAG=false
run_apply || fail "false flag should exit 0"
if [ -s "${LOG}" ]; then
  fail "UART ran with the flag false"
fi

# Profile can supply the flag when the environment does not.
FLAG=
printf '%s\n' 'DEVICE_ANALOG_STICKS_LED_CONTROL=true' >"${PROFILE}"
call "profile exports the flag" "160 232 160 204 232 160 204"
printf '%s\n' '# empty profile' >"${PROFILE}"
FLAG=true

# Missing UART node, then missing backlight node.
hide="${SERIAL}"
SERIAL="${WORK}/missing-tty"
run_apply || fail "missing tty should exit 0"
if [ -s "${LOG}" ]; then
  fail "UART ran without the serial node"
fi
SERIAL="${hide}"
hide="${BACKLIGHT}"
BACKLIGHT="${WORK}/missing-led"
run_apply || fail "missing backlight should exit 0"
if [ -s "${LOG}" ]; then
  fail "UART ran without rgb:kbd_backlight"
fi
BACKLIGHT="${hide}"

# Default theme, no current-theme, shipped medium.
call "default highlight at medium" "160 232 160 204 232 160 204"

# colors.led wins, including a one-line file and a #RGB value.
# #ABC -> 170, 187, 204.
cat >"${WORK}/custom/theme.json" <<'EOF'
{"colors":{"led":"#ABC","highlight":"#112233"}}
EOF
printf '%s\n' "${WORK}/custom" >"${STATE}/current-theme"
printf '%s\n' 'analogsticks.brightness=high' >"${CFG}"
call "colors.led #RGB at high" "255 170 187 204 170 187 204"

# Invalid colors.led falls back to highlight.
cat >"${WORK}/custom/theme.json" <<'EOF'
{
  "colors": {
    "led": "nope",
    "highlight": "#112233"
  }
}
EOF
printf '%s\n' 'analogsticks.brightness=low' >"${CFG}"
call "invalid led uses highlight" "64 17 34 51 17 34 51"

# Missing colors.led uses highlight. Short hex that is not #RGB too.
cat >"${WORK}/custom/theme.json" <<'EOF'
{ "colors": { "led": "#12", "highlight": "#00FF80" } }
EOF
call "short led uses highlight" "64 0 255 128 0 255 128"

# Missing highlight falls back to Default's highlight.
cat >"${WORK}/custom/theme.json" <<'EOF'
{ "colors": { "list": "#FFFFFF" } }
EOF
printf '%s\n' 'analogsticks.brightness=medium' >"${CFG}"
call "missing highlight uses Default" "160 232 160 204 232 160 204"

# Invalid highlight, and Default's highlight also missing, uses #E8A0CC.
cat >"${WORK}/custom/theme.json" <<'EOF'
{ "colors": { "highlight": "blue" } }
EOF
cat >"${SHARE}/themes/default/theme.json" <<'EOF'
{ "colors": { "background": "#2B2A28" } }
EOF
call "missing Default highlight uses #E8A0CC" "160 232 160 204 232 160 204"

# Restore Default so later fallbacks are the documented color.
cat >"${SHARE}/themes/default/theme.json" <<'EOF'
{ "colors": { "highlight": "#010203", "led": "#FFFFFF" } }
EOF
# Active theme has no colors. Default's highlight is used, not Default's led.
cat >"${WORK}/custom/theme.json" <<'EOF'
{ "name": "Plain" }
EOF
call "fallback is Default highlight, not Default led" "160 1 2 3 1 2 3"

# Builtin and Dusk load Default. Default here has highlight only, so the
# sticks follow that highlight rather than the retired theme's led.
cat >"${SHARE}/themes/default/theme.json" <<'EOF'
{ "colors": { "highlight": "#010203" } }
EOF
# Builtin and Dusk paths load Default even when that folder has its own color.
mkdir -p "${WORK}/retired/themes/Builtin" "${WORK}/dusk/themes/dusk"
cat >"${WORK}/retired/themes/Builtin/theme.json" <<'EOF'
{ "colors": { "led": "#FFFFFF", "highlight": "#FFFFFF" } }
EOF
cat >"${WORK}/dusk/themes/dusk/theme.json" <<'EOF'
{ "colors": { "led": "#00FF00" } }
EOF
printf '%s\n' "${WORK}/retired/themes/Builtin" >"${STATE}/current-theme"
call "Builtin path uses Default" "160 1 2 3 1 2 3"
printf '%s\n' "${WORK}/dusk/themes/dusk" >"${STATE}/current-theme"
call "dusk path uses Default" "160 1 2 3 1 2 3"

# A saved directory with no theme.json uses Default.
mkdir -p "${WORK}/empty-theme"
printf '%s\n' "${WORK}/empty-theme" >"${STATE}/current-theme"
call "directory without theme.json uses Default" "160 1 2 3 1 2 3"

# Brightness steps. Color stays Default highlight #010203.
rm -f "${STATE}/current-theme"
printf '%s\n' 'analogsticks.brightness=off' >"${CFG}"
call "off is 0" "0 1 2 3 1 2 3"
printf '%s\n' 'analogsticks.brightness=low' >"${CFG}"
call "low is 64" "64 1 2 3 1 2 3"
printf '%s\n' 'analogsticks.brightness=medium' >"${CFG}"
call "medium is 160" "160 1 2 3 1 2 3"
printf '%s\n' 'analogsticks.brightness=high' >"${CFG}"
call "high is 255" "255 1 2 3 1 2 3"

# Missing key and an unknown word are medium. The file is not rewritten.
printf '%s\n' 'audio.volume=60' >"${CFG}"
call "missing brightness is medium" "160 1 2 3 1 2 3"
assert_eq "$(cat "${CFG}")" "audio.volume=60" "helper must not write system.cfg"
printf '%s\n' 'analogsticks.brightness=High' >"${CFG}"
call "unknown brightness is medium" "160 1 2 3 1 2 3"
assert_eq "$(cat "${CFG}")" "analogsticks.brightness=High" "helper must not replace a saved value"

# Sleep and shutdown force brightness 0 and leave the saved value.
ARGS=off
call "off argument forces 0" "0 1 2 3 1 2 3"
assert_eq "$(cat "${CFG}")" "analogsticks.brightness=High" "off must not change the saved brightness"
ARGS=

# Dispatcher runs the same helper and forwards the argument.
FLAG=true
ARGS=off
: >"${LOG}"
if [ -n "${ANALOG_LED_SH:-}" ]; then
  env DEVICE_ANALOG_STICKS_LED_CONTROL=true \
    ANALOG_LED_IMPL="${HELPER}" \
    ANALOG_LED_CONTROL="${UART}" \
    ANALOG_LED_LOG="${LOG}" \
    ANALOG_LED_SERIAL="${SERIAL}" \
    ANALOG_LED_BACKLIGHT="${BACKLIGHT}" \
    ANALOG_LED_PROFILE="${PROFILE}" \
    J_CONF="${CFG}" \
    ONION_STATE_DIR="${STATE}" \
    ONION_SHARE="${SHARE}" \
    "${ANALOG_LED_SH}" "${DISPATCH}" off || fail "dispatcher exited non-zero"
else
  env DEVICE_ANALOG_STICKS_LED_CONTROL=true \
    ANALOG_LED_IMPL="${HELPER}" \
    ANALOG_LED_CONTROL="${UART}" \
    ANALOG_LED_LOG="${LOG}" \
    ANALOG_LED_SERIAL="${SERIAL}" \
    ANALOG_LED_BACKLIGHT="${BACKLIGHT}" \
    ANALOG_LED_PROFILE="${PROFILE}" \
    J_CONF="${CFG}" \
    ONION_STATE_DIR="${STATE}" \
    ONION_SHARE="${SHARE}" \
    "${DISPATCH}" off || fail "dispatcher exited non-zero"
fi
got=$(awk 'NR==1 { print; exit }' "${LOG}")
assert_eq "${got}" "0 1 2 3 1 2 3" "dispatcher forwards off"

# Dispatcher with the flag unset does not reach the UART command.
: >"${LOG}"
env -u DEVICE_ANALOG_STICKS_LED_CONTROL \
  ANALOG_LED_IMPL="${HELPER}" \
  ANALOG_LED_CONTROL="${UART}" \
  ANALOG_LED_LOG="${LOG}" \
  ANALOG_LED_SERIAL="${SERIAL}" \
  ANALOG_LED_BACKLIGHT="${BACKLIGHT}" \
  ANALOG_LED_PROFILE="${PROFILE}" \
  J_CONF="${CFG}" \
  ONION_STATE_DIR="${STATE}" \
  ONION_SHARE="${SHARE}" \
  "${DISPATCH}" || fail "dispatcher unset flag should exit 0"
if [ -s "${LOG}" ]; then
  fail "dispatcher ran the UART command with the flag unset"
fi

# The stick UART is whichever ttyS* device link resolves to a path
# containing 5001400.serial. ANALOG_LED_SERIAL wins over that scan.
UART_LIB="${ROOT}/projects/Rediviva/packages/hardware/quirks/platforms/H700/bin/stick_uart.sh"
H_UART="${ROOT}/projects/Rediviva/packages/hardware/quirks/platforms/H700/bin/analog_sticks_ledcontrol"
V_UART="${ROOT}/projects/Rediviva/packages/hardware/quirks/devices/Anbernic RG40XX V/bin/analog_sticks_ledcontrol"
FIND_SH="${ANALOG_LED_SH:-sh}"

for script in "${HELPER}" "${H_UART}" "${V_UART}"; do
  grep -q 'find_stick_uart' "${script}" || fail "missing finder in ${script}"
  if grep -q '/dev/ttyS1' "${script}"; then
    fail "hardcoded ttyS1 in ${script}"
  fi
done

link_tty() {
  _root=$1
  _name=$2
  _addr=$3
  mkdir -p "${_root}/class/tty/${_name}" "${_root}/devices/platform/soc/${_addr}"
  ln -s "../../../devices/platform/soc/${_addr}" "${_root}/class/tty/${_name}/device"
}

find_port() {
  _sys=$1
  _override=${2-}
  if [ -n "${_override}" ]; then
    # $1 is for the inner shell. It must stay quoted.
    # shellcheck disable=SC2016
    _got=$(
      ANALOG_LED_SERIAL="${_override}" \
        ANALOG_LED_SYS_TTY="${_sys}" \
        "${FIND_SH}" -c '. "$1"; find_stick_uart' _ "${UART_LIB}"
    )
  else
    # shellcheck disable=SC2016
    _got=$(
      env -u ANALOG_LED_SERIAL \
        ANALOG_LED_SYS_TTY="${_sys}" \
        "${FIND_SH}" -c '. "$1"; find_stick_uart' _ "${UART_LIB}"
    )
  fi
  printf '%s\n' "${_got}"
}

SYS_MATCH="${WORK}/sys-match"
link_tty "${SYS_MATCH}" ttyS0 5000000.serial
link_tty "${SYS_MATCH}" ttyS2 5001400.serial
link_tty "${SYS_MATCH}" ttyS3 serial8250
assert_eq "$(find_port "${SYS_MATCH}/class/tty")" "/dev/ttyS2" "matched on ttyS2"

SYS_OTHER="${WORK}/sys-other"
link_tty "${SYS_OTHER}" ttyS0 5000000.serial
link_tty "${SYS_OTHER}" ttyS2 5000400.serial
link_tty "${SYS_OTHER}" ttyS5 5001400.serial
assert_eq "$(find_port "${SYS_OTHER}/class/tty")" "/dev/ttyS5" "matched on another ttyS number"

SYS_NONE="${WORK}/sys-none"
link_tty "${SYS_NONE}" ttyS0 5000000.serial
link_tty "${SYS_NONE}" ttyS3 serial8250
assert_eq "$(find_port "${SYS_NONE}/class/tty")" "/dev/ttyS2" "no match falls back to ttyS2"

assert_eq "$(find_port "${SYS_OTHER}/class/tty" "/dev/override-port")" "/dev/override-port" "override wins over detection"

DEFAULT_JSON="${ROOT}/projects/Rediviva/packages/ui/onion-launcher/sources/themes/default/theme.json"
grep -q '"highlight": "#E8A0CC"' "${DEFAULT_JSON}" || fail "Default highlight changed"
grep -q '"led": "#FF3CA0"' "${DEFAULT_JSON}" || fail "Default colors.led"

printf 'ok\n'
