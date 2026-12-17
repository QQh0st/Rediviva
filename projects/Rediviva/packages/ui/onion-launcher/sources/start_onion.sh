#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2019-present Shanti Gilbert (https://github.com/shantigilbert)
# Copyright (C) 2023 JELOS (https://github.com/JustEnoughLinuxOS)
# Copyright (C) 2026-present ROCKNIX contributors

# English only. The launcher always uses C.UTF-8. userconfig-setup
# compiles that one locale into /storage/.config/locale on first boot
# and again after an OS image change. No other locale is compiled.
onion_boot_locale() {
  export LANG=C.UTF-8
  export LANGUAGE=C.UTF-8
  export LOCPATH="/storage/.config/locale"
}

if [ "${ONION_BOOT_TEST:-}" = 1 ]; then
  return 0 2>/dev/null || exit 0
fi

. /etc/profile

mark_boot() {
  echo "$1 uptime=$(awk '{print $1}' /proc/uptime 2>/dev/null || echo '?')" >>/storage/boot-time.log 2>/dev/null || true
}
mark_boot "onion-start"

export SDL_AUDIODRIVER=pulseaudio
# Pulse is the menu path. If that open fails, the launcher retries ALSA
# and this name is the PipeWire plugin, not a hardware card.
export AUDIODEV=pipewire

TZ=$(get_setting system.timezone)
if [ -n "${TZ}" ]; then
  echo -n "TIMEZONE=${TZ}" > /storage/.cache/timezone
  echo -n "${TZ}" >/storage/.cache/system_timezone
  # tz-data.service already applied this file during sysinit.
  if [ "$(readlink /var/run/localtime 2>/dev/null || true)" != "/usr/share/zoneinfo/${TZ}" ]; then
    systemctl restart tz-data.service
  fi
fi

onion_boot_locale
unset LC_ALL

# system.autotime is the launcher's NTP switch. Missing means on.
# timedatectl talks to timedated, so this stays in the background and the
# launcher is not held up on the network or on dbus.
(
  auto=$(get_setting system.autotime 2>/dev/null || true)
  case "${auto}" in
    0|false|off|no) timedatectl set-ntp false >/dev/null 2>&1 || true ;;
    *) timedatectl set-ntp true >/dev/null 2>&1 || true ;;
  esac
) >/dev/null 2>&1 &

# pid 1 is still finishing boot here. Importing the environment waits on it,
# so the launcher goes up first and these calls follow in the background.
(
  systemctl import-environment LANG LANGUAGE >/dev/null 2>&1 || true
  if [ -n "${LOCPATH:-}" ]; then
    systemctl import-environment LOCPATH >/dev/null 2>&1 || true
  else
    systemctl unset-environment LOCPATH >/dev/null 2>&1 || true
  fi
  if [ -f /etc/profile.d/999-export ]; then
    for VARIABLE in $(grep _ /etc/profile.d/999-export | sed 's/export//g; s/^\W//g; s/\\//g')
    do
      systemctl import-environment ${VARIABLE} >/dev/null 2>&1 || true
    done
  fi
) &

set_kill set "onion-launcher"
mark_boot "onion-exec lang=${LANG}"
exec /usr/bin/onion-launcher
