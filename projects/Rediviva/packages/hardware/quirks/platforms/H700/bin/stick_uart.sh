# SPDX-License-Identifier: GPL-2.0
# Copyright (C) 2026-present Rediviva

# Find the analog-stick MCU serial node.
#
# The controller is the UART at 5001400.serial. Which ttyS number that
# is depends on probe order. Scan /sys/class/tty/ttyS* and follow each
# device link. The first node whose resolved path contains
# 5001400.serial is the stick port. If none match, use /dev/ttyS2.
#
# ANALOG_LED_SERIAL, when set, wins and the scan is skipped.
# ANALOG_LED_SYS_TTY points the scan at another directory. Tests use it.

find_stick_uart() {
  if [ -n "${ANALOG_LED_SERIAL:-}" ]; then
    printf '%s\n' "${ANALOG_LED_SERIAL}"
    return 0
  fi

  _class="${ANALOG_LED_SYS_TTY:-/sys/class/tty}"
  # The glob stays literal when the directory is empty. The -e test
  # skips that, and the fallback below still applies.
  for _tty in "${_class}"/ttyS*; do
    [ -e "${_tty}/device" ] || continue
    _dev=$(readlink -f "${_tty}/device" 2>/dev/null || true)
    case "${_dev}" in
      *5001400.serial*)
        _name=${_tty##*/}
        printf '%s\n' "/dev/${_name}"
        return 0
        ;;
    esac
  done

  printf '%s\n' /dev/ttyS2
}
