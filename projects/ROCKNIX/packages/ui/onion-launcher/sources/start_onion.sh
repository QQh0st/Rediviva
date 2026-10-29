#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2019-present Shanti Gilbert (https://github.com/shantigilbert)
# Copyright (C) 2023 JELOS (https://github.com/JustEnoughLinuxOS)
# Copyright (C) 2026-present ROCKNIX contributors

. /etc/profile

mark_boot() {
  echo "$1 uptime=$(awk '{print $1}' /proc/uptime 2>/dev/null || echo '?')" >>/storage/boot-time.log 2>/dev/null || true
}
mark_boot "onion-start"

export SDL_AUDIODRIVER=pulseaudio

TZ=$(get_setting system.timezone)
if [ -n "${TZ}" ]; then
  echo -n "TIMEZONE=${TZ}" > /storage/.cache/timezone
  echo -n "${TZ}" >/storage/.cache/system_timezone
  # tz-data.service already applied this file during sysinit.
  if [ "$(readlink /var/run/localtime 2>/dev/null || true)" != "/usr/share/zoneinfo/${TZ}" ]; then
    systemctl restart tz-data.service
  fi
fi

MYLOCALE=$(get_setting system.language)
if [[ -n "${MYLOCALE}" ]]
then
  unset I18NPATH LANG LANGUAGE LOCPATH

  MYCHARMAP="UTF-8"
  MYLANG="${MYLOCALE}.${MYCHARMAP}"
  MYLOCPATH="/storage/.config/emulationstation"

  if [ ! -e "${MYLOCPATH}/locale/${MYLANG}/LC_NAME" ]; then
    performance
    I18NPATH="/usr/share/i18n"
    localedef -i ${MYLOCALE} \
              -c \
              -v \
              -f ${MYCHARMAP} \
              ${MYLOCPATH}/locale/${MYLANG} >/var/log/start_onion.log 2>&1
    ${DEVICE_CPU_GOVERNOR}
  fi

  export LOCPATH="${MYLOCPATH}/locale"
  export LANG=${MYLANG}
  export LANGUAGE=${MYLANG}
  systemctl import-environment LANG
  systemctl import-environment LOCPATH
  systemctl import-environment I18NPATH
  systemctl import-environment LANGUAGE
fi

if [ -f /etc/profile.d/999-export ]; then
  for VARIABLE in $(cat /etc/profile.d/999-export | grep _ | sed 's/export//g; s/^\W//g; s/\\//g')
  do
    systemctl import-environment ${VARIABLE}
  done
fi

unset LC_ALL
if [[ -z "${LANG:-}" ]]; then
  export LANG=en_US.UTF-8
  export LANGUAGE=en_US.UTF-8
fi

set_kill set "onion-launcher"
mark_boot "onion-exec"
exec /usr/bin/onion-launcher
