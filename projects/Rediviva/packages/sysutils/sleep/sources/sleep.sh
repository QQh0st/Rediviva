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

# Seconds to wait for bluetooth.service stop or start. A stalled unit
# must not leave the panel blank before suspend, or hold wake.
BLUETOOTH_TIMEOUT=5

# Seconds to wait for the sleep haptic pulse. The helper itself waits
# 0.20 s. A stuck motor must not hold suspend or wake.
RUMBLE_PULSE_TIMEOUT=1

# Seconds at the end of post, still blanked, during which a power press
# or a lid close is ignored. pre takes long enough that a second press
# is common, and the press that woke the device is delivered to logind
# on the way up. A lid close in that same window must not start another
# sleep. A press or a lid close after this window suspends as usual.
POWER_KEY_QUIET_SEC=2

# systemd-inhibit pid. The .cmd file is the held command. Killing either
# drops the handle-power-key lock.
POWER_KEY_GUARD_PID=/run/sleep.power-key-guard.pid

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
    # Same bound as the Wi-Fi disconnect: TERM, then KILL after 2 s.
    if command -v timeout >/dev/null 2>&1; then
      if ! timeout -k 2 "${BLUETOOTH_TIMEOUT}" \
          systemctl ${1} bluetooth >>${EVENTLOG} 2>&1; then
        logger -t sleep "bluetooth ${1} failed or timed out"
      fi
    else
      systemctl ${1} bluetooth >>${EVENTLOG} 2>&1
    fi
  fi
}

# Short pulse on the H700 pad. The helper talks to /dev/input and the
# platform rumble_enable node. modules.bad only unloads USB gadget and
# Wi-Fi modules, so the joypad stays loaded across suspend. timeout
# keeps a stuck motor from holding pre or post.
pulse_haptic() {
  if [ ! -x /usr/bin/rediviva-rumble-pulse ]; then
    return 0
  fi
  log $0 "Haptic pulse."
  if command -v timeout >/dev/null 2>&1; then
    timeout -k 1 "${RUMBLE_PULSE_TIMEOUT}" \
      /usr/bin/rediviva-rumble-pulse --wait >>${EVENTLOG} 2>&1 || true
  else
    /usr/bin/rediviva-rumble-pulse --wait >>${EVENTLOG} 2>&1 || true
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

# bl_power is the backlight class switch: 4 powers the panel down and 0
# brings it back. The brightness file is left alone. Writing brightness
# 0 would also go dark, and the RG35XX Pro then stays black after resume
# because that raw value is below BACKLIGHT_WAKE_FLOOR. A framebuffer
# blank node is not always there on this DRM pipeline, and asking the
# compositor can block. The write uses the same bound as brightness.
set_backlight_power() {
  local value="$1"
  local path

  for path in /sys/class/backlight/*/bl_power; do
    [ -e "${path}" ] || continue
    if ! write_backlight_raw "${value}" "${path}" 2>>"${EVENTLOG}"; then
      log "$0" "Backlight ${path}: power ${value} failed."
    fi
  done
}

blank_panel() {
  set_backlight_power 4
}

unblank_panel() {
  set_backlight_power 0
}

# DEVICE_AUDIO_MIXER is unset on the H700. amixer then prints
# "Wrong scontrol identifier" for the empty name. The DAC switch in the
# platform sleep.d scripts is what mutes this board. Only a mixer this
# device named, and that the card actually has, is touched here.
MIXER_READY=""

mixer_ready() {
  if [ -n "${MIXER_READY}" ]; then
    [ "${MIXER_READY}" = "yes" ]
    return
  fi
  MIXER_READY="no"
  if [ -z "${DEVICE_AUDIO_MIXER}" ]; then
    return 1
  fi
  if amixer -c 0 scontrols 2>/dev/null \
      | grep -F -q "Simple mixer control '${DEVICE_AUDIO_MIXER}'"
  then
    MIXER_READY="yes"
    return 0
  fi
  return 1
}

# Mute switch, not a zero volume. Restoring a percentage later does not
# clear the switch on its own.
mute_audio() {
  mixer_ready || return 0
  amixer -c 0 -M set "${DEVICE_AUDIO_MIXER}" mute >>"${EVENTLOG}" 2>&1 || true
}

unmute_audio() {
  mixer_ready || return 0
  amixer -c 0 -M set "${DEVICE_AUDIO_MIXER}" unmute >>"${EVENTLOG}" 2>&1 || true
}

# logind suspends on the power key (HandlePowerKey=suspend) and on the
# lid (HandleLidSwitch=suspend). One handle inhibitor covers both, so a
# second press or a lid close during entry and the quiet window cannot
# start another sleep. The lock is taken in the background so blanking
# is not delayed, held across suspend, and dropped at the end of post.
# It is not a sleep inhibitor: that would block the suspend this hook
# is already inside.
arm_power_key_guard() {
  local pid=""

  # A live lock from a sleep that is already in progress is enough.
  # A pid file left behind by a crash is not.
  if [ -s "${POWER_KEY_GUARD_PID}" ]; then
    pid=$(cat "${POWER_KEY_GUARD_PID}")
    if [ -n "${pid}" ] && kill -0 "${pid}" 2>/dev/null; then
      return 0
    fi
    rm -f "${POWER_KEY_GUARD_PID}" "${POWER_KEY_GUARD_PID}.cmd"
  fi
  if ! command -v systemd-inhibit >/dev/null 2>&1; then
    logger -t sleep "power key guard unavailable"
    return 0
  fi
  # tail, not "sleep infinity": busybox sleep has no infinity.
  systemd-inhibit --what=handle-power-key:handle-lid-switch --who=sleep \
      --why="sleep transition" --mode=block \
      sh -c 'echo $$ > "$1"; exec tail -f /dev/null' _ "${POWER_KEY_GUARD_PID}.cmd" \
      >/dev/null 2>&1 &
  echo $! > "${POWER_KEY_GUARD_PID}"
}

release_power_key_guard() {
  local pid cmd

  pid=""
  cmd=""
  sleep "${POWER_KEY_QUIET_SEC}"
  if [ -s "${POWER_KEY_GUARD_PID}.cmd" ]; then
    cmd=$(cat "${POWER_KEY_GUARD_PID}.cmd")
  fi
  if [ -s "${POWER_KEY_GUARD_PID}" ]; then
    pid=$(cat "${POWER_KEY_GUARD_PID}")
  fi
  if [ -n "${cmd}" ]; then
    kill "${cmd}" 2>/dev/null || true
  fi
  if [ -n "${pid}" ]; then
    kill "${pid}" 2>/dev/null || true
    wait "${pid}" 2>/dev/null || true
  fi
  rm -f "${POWER_KEY_GUARD_PID}" "${POWER_KEY_GUARD_PID}.cmd"
}

case $1 in
  pre)
    # One sleep cycle, one log. Each step used to truncate this file, so
    # the last silent command left it empty.
    : >"${EVENTLOG}" 2>/dev/null || true

    # The guard is forked and returns at once, so it does not delay the
    # blank. Pulse, blank, and mute are the first visible steps, before
    # savestate, Wi-Fi, and the rest. A second press or a lid close during
    # those steps must not start another suspend or cancel this one.
    arm_power_key_guard
    pulse_haptic
    log $0 "Blanking the panel."
    blank_panel
    log $0 "Muting audio."
    mute_audio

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
    # Pulse as soon as userspace is back, before modules and services.
    pulse_haptic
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

    if mixer_ready; then
      DEVICE_VOLUME=$(get_setting "audio.volume" 2>/dev/null)
      log $0 "Restoring volume to ${DEVICE_VOLUME}%."
      unmute_audio
      amixer -c 0 -M set "${DEVICE_AUDIO_MIXER}" ${DEVICE_VOLUME}% >>${EVENTLOG} 2>&1 || true
    fi

    BRIGHTNESS=$(get_setting display.brightness)
    log $0 "Restoring brightness to ${BRIGHTNESS}."
    brightness set ${BRIGHTNESS} >>${EVENTLOG} 2>&1

    BRIGHTNESS_2=$(get_setting display.brightness2)
    if [ -n "${BRIGHTNESS_2}" ]; then
        log $0 "Restoring brightness for display 2 to ${BRIGHTNESS_2}."
        brightness set 2 ${BRIGHTNESS_2} >>${EVENTLOG} 2>&1
    fi

    quirks post
    # Still blank through the quiet window, then show a ready screen.
    release_power_key_guard
    unblank_panel
    ;;
esac
