#!/bin/bash
# SPDX-License-Identifier: GPL-2.0
# Copyright (C) 2022-24 JELOS (https://github.com/JustEnoughLinuxOS)
# Copyright (C) 2024-present ROCKNIX (https://github.com/ROCKNIX)

. /etc/profile

if [ -e "/sys/firmware/devicetree/base/model" ]; then
  QUIRK_DEVICE=$(tr -d '\0' </sys/firmware/devicetree/base/model 2>/dev/null)
fi
QUIRK_DEVICE="$(echo ${QUIRK_DEVICE} | sed -e "s#[/]#-#g")"

EVENTLOG="/var/log/sleep.log"

# Raw backlight value held across suspend. On the RG35XX Pro the panel
# stays black after resume when the value at suspend is below about 140
# (setting 1/20 is raw 124 of max 2499). The constant below is a margin
# over that measurement. Post still restores the saved setting, so the
# awake range stays 1 to 20. Device quirks are scripts under sleep.d, so
# this one value covers every board. Other handhelds are unverified.
BACKLIGHT_WAKE_FLOOR=175

# Seconds to wait for a station disconnect. Long enough for the deauth
# frame to leave, short enough that a stuck iwctl cannot hold suspend.
# The kill-after second is the hard stop if the process ignores TERM.
WIFI_DISCONNECT_TIMEOUT=3

headphones() {
  if [ "${DEVICE_FAKE_JACKSENSE}" == "true" ]; then
    log $0 "Headphone sense: ${1}"
    systemctl ${1} headphones >>${EVENTLOG} 2>&1
  fi
}

inputsense() {
  log $0 "Input sense: ${1}"
  systemctl ${1} input >>${EVENTLOG} 2>&1
}

powerstate() {
  log $0 "Power state: ${1}"
  systemctl ${1} powerstate >>${EVENTLOG} 2>&1
}

bluetooth() {
  if [ "$(get_setting controllers.bluetooth.enabled)" == "1" ]; then
    log $0 "Bluetooth: ${1}"
    systemctl ${1} bluetooth >>${EVENTLOG} 2>&1
  fi
}

modules() {
  log $0 "Modules: ${1}"
  case ${1} in
    stop)
      KEEP=""
      for LIST in /usr/lib/autostart/quirks/platforms/"${HW_DEVICE}"/modules.keep \
                  /usr/lib/autostart/quirks/devices/"${QUIRK_DEVICE}"/modules.keep; do
        [ -e "${LIST}" ] && KEEP="${KEEP} $(cat "${LIST}")"
      done
      if [ -e "/usr/config/modules.bad" ]; then
        for module in $(cat /usr/config/modules.bad); do
          case " ${KEEP} " in *" ${module} "*) continue ;; esac
          EXISTS=$(lsmod | grep ${module})
          if [ $? = 0 ]; then
            echo ${module} >>/tmp/modules.load
            modprobe -r ${module} >>${EVENTLOG} 2>&1
          fi
        done
      fi
      ;;
    start)
      if [ -e "/tmp/modules.load" ]; then
        for module in $(cat /tmp/modules.load); do
          MODCNT=0
          MODATTEMPTS=10
          while true; do
            if (( "${MODCNT}" < "${MODATTEMPTS}" )); then
              modprobe ${module%% *} >>${EVENTLOG} 2>&1
              if [ $? = 0 ]; then
                break
              fi
            else
              break
            fi
            MODCNT=$((${MODCNT} + 1))
            sleep .5
          done
        done
        rm -f /tmp/modules.load
      fi
      ;;
  esac
}

quirks() {
  for QUIRK in /usr/lib/autostart/quirks/platforms/"${HW_DEVICE}"/sleep.d/${1}/* \
               /usr/lib/autostart/quirks/devices/"${QUIRK_DEVICE}"/sleep.d/${1}/*; do
    [ -x "${QUIRK}" ] || continue
    "${QUIRK}" >>${EVENTLOG} 2>&1
  done
}

# Bound a stuck PWM period-ready wait so this write cannot block suspend.
# The brightness tool uses the same bound on this sysfs file.
write_backlight_raw() {
  local value="$1"
  local path="$2"

  if command -v timeout >/dev/null 2>&1; then
    timeout -k 1 2 sh -c 'printf "%s\n" "$1" > "$2"' _ "${value}" "${path}"
  else
    printf '%s\n' "${value}" > "${path}"
  fi
}

# Raise a too-dim panel before suspend. Leaves the saved setting alone.
raise_backlight_for_suspend() {
  local bl current new

  # No match leaves the glob literal. Skip a missing or unreadable file.
  for bl in /sys/class/backlight/*/brightness; do
    [ -f "${bl}" ] || continue
    [ -r "${bl}" ] || continue
    current=$(<"${bl}") || continue
    case "${current}" in
      ''|*[!0-9]*) continue ;;
    esac
    # Base 10. A leading zero would otherwise be read as octal.
    current=$((10#$current))
    if [ "${current}" -ge "${BACKLIGHT_WAKE_FLOOR}" ]; then
      continue
    fi
    if ! write_backlight_raw "${BACKLIGHT_WAKE_FLOOR}" "${bl}" 2>>"${EVENTLOG}"; then
      log "$0" "Backlight ${bl}: raw ${current} is below ${BACKLIGHT_WAKE_FLOOR}, write failed."
      printf '%s backlight %s: %s write of %s failed\n' "$(date)" "${bl}" "${current}" "${BACKLIGHT_WAKE_FLOOR}" >>"${EVENTLOG}"
      continue
    fi
    new=$(<"${bl}") || new="unknown"
    log "$0" "Backlight ${bl}: raw ${current} raised to ${new} for suspend."
    printf '%s backlight %s: %s -> %s\n' "$(date)" "${bl}" "${current}" "${new}" >>"${EVENTLOG}"
  done
}

# iwd prints "disconnected", and that word contains "connected", so
# compare the state field. The same bound as the disconnect keeps a
# stuck query from holding suspend.
wifi_station_connected() {
  local state

  state=$(timeout -k 1 "${WIFI_DISCONNECT_TIMEOUT}" \
    iwctl station wlan0 show 2>/dev/null \
    | awk '$1 == "State" { print $2; exit }')
  [ "${state}" = "connected" ]
}

case $1 in
  pre)
    # One sleep cycle, one log. Each step used to truncate this file, so
    # the last silent command left it empty.
    : >"${EVENTLOG}" 2>/dev/null || true

    log $0 "Saving the running game."
    /usr/bin/sleep-savestate >>${EVENTLOG} 2>&1

    if [ "$(get_setting wifi.enabled)" == "1" ]; then
      log $0 "Disabling WIFI."
      # Disconnect while the radio is still up. wifictl disable cuts
      # power, and suspend can win that race before a deauth frame
      # leaves. The access point then keeps the station, the next
      # handshake times out, and iwd backs off for a long time. A
      # finished disconnect sends DEAUTH_LEAVING. A failure is logged
      # and suspend continues.
      if wifi_station_connected; then
        if ! timeout -k 1 "${WIFI_DISCONNECT_TIMEOUT}" \
            iwctl station wlan0 disconnect >>"${EVENTLOG}" 2>&1; then
          logger -t sleep "wlan0 disconnect failed or timed out"
        fi
      fi
      nohup wifictl disable >>${EVENTLOG} 2>&1
    fi

    headphones stop
    inputsense stop
    bluetooth stop
    powerstate stop
    modules stop
    quirks pre
    touch /run/.last_sleep_time
    raise_backlight_for_suspend
    ;;
  post)
    ledcontrol
    modules start
    powerstate start
    headphones start
    inputsense start
    bluetooth start

    if [ "$(get_setting wifi.enabled)" == "1" ]; then
      log $0 "Enabling WIFI."
      nohup wifictl enable >>${EVENTLOG} 2>&1
    fi

    DEVICE_VOLUME=$(get_setting "audio.volume" 2>/dev/null)
    log $0 "Restoring volume to ${DEVICE_VOLUME}%."
    amixer -c 0 -M set "${DEVICE_AUDIO_MIXER}" ${DEVICE_VOLUME}% >>${EVENTLOG} 2>&1

    BRIGHTNESS=$(get_setting display.brightness)
    log $0 "Restoring brightness to ${BRIGHTNESS}."
    brightness set ${BRIGHTNESS} >>${EVENTLOG} 2>&1

    BRIGHTNESS_2=$(get_setting display.brightness2)
    if [ -n "${BRIGHTNESS_2}" ]; then
        log $0 "Restoring brightness for display 2 to ${BRIGHTNESS_2}."
        brightness set 2 ${BRIGHTNESS_2} >>${EVENTLOG} 2>&1
    fi

    quirks post
    ;;
esac
