#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026-present Rediviva

# Per-game CPU clock for H700.
#
# n64, dreamcast, psp, saturn, and nds default to the boost clock:
# performance governor, boost enabled, then scaling_max_freq set to the
# highest value in scaling_boost_frequencies. On H700 that top turbo
# step is 1800 MHz once boost is on. Every other system uses the
# system governor and does not touch boost or the max clock, so the
# CPU stays at or below the 1416 MHz non-turbo ceiling.
#
# pspminis, naomi, and atomiswave are their own -P names. They share
# an emulator with psp or dreamcast, and they do not share this boost
# default.
#
# maxcpuclock is read like cpugovernor: the game, then the system, then
# system.maxcpuclock. 1 forces the boost clock. 0 forces it off.
# A cpugovernor line on that game or that system replaces the governor
# chosen here. It does not turn the boost clock off. system.cpugovernor
# is the governor used when the boost clock is off. It does not override
# a boosted system, so a heavy game stays on performance while that
# clock is on.
#
# An empty system.cpugovernor records schedutil when the kernel lists
# it, ondemand when it does not, and performance when neither name is
# listed. autostart applies that stored governor after the common
# scripts. A fresh boot was measured at ondemand while that was the
# stored default. Existing cards that still say ondemand are moved
# once, from post-update, and a later choice of ondemand is kept.
#
# The previous governor, boost, and scaling_max_freq are written to a
# snapshot before anything is changed. quit() in runemu.sh puts them
# back. Writing 0 to boost leaves scaling_max_freq where it was, so the
# saved cap is written on its own.
#
# SIGKILL cannot run a shell trap. The snapshot file is left in place.
# The next launch reads it before saving a new baseline, and boot runs
# `cpu-clock.sh restore` from 008-perfmode. The Menu+Select+Start hotkey
# killalls the emulator only. runemu.sh keeps running and quit() restores.
# After that script has exited, the launcher SIGKILLs leftovers in the
# session. That signal is too late to restore, and too late to undo a
# restore that already ran.
#
# This does not call turbomode and does not write enable.turbo-mode.
# REDIVIVA_CPUFREQ_ROOT, REDIVIVA_CPU_STATE_FILE, and
# REDIVIVA_CPU_MIGRATE_MARK are for the host check. On the device
# they are unset.

rediviva_cpu_root() {
  printf '%s\n' "${REDIVIVA_CPUFREQ_ROOT:-/sys/devices/system/cpu/cpufreq}"
}

rediviva_cpu_state_file() {
  if [ -n "${REDIVIVA_CPU_STATE_FILE:-}" ]; then
    printf '%s\n' "${REDIVIVA_CPU_STATE_FILE}"
    return 0
  fi
  if [ -d /storage/.config/system ] || mkdir -p /storage/.config/system 2>/dev/null; then
    printf '%s\n' /storage/.config/system/cpu-policy.saved
    return 0
  fi
  printf '%s\n' /tmp/rediviva-cpu-policy.saved
}

# One policy name per line. Names are policy plus digits.
rediviva_cpu_policies() {
  local root="$1"
  local path name
  [ -d "${root}" ] || return 0
  for path in "${root}"/policy*; do
    [ -d "${path}" ] || continue
    name="${path##*/}"
    case "${name}" in
      policy*[!0-9]*) continue ;;
      policy[0-9]*) printf '%s\n' "${name}" ;;
    esac
  done
}

rediviva_cpu_read() {
  local file="$1"
  local value=""
  [ -f "${file}" ] || return 1
  value="$(tr -d '[:space:]' < "${file}")"
  [ -n "${value}" ] || return 1
  printf '%s\n' "${value}"
}

# Missing sysfs is skipped. A missing boost file or frequency list is
# normal on a kernel that has no turbo step.
rediviva_cpu_write() {
  local file="$1"
  local value="$2"
  if [ -z "${value}" ] || [ ! -e "${file}" ]; then
    return 0
  fi
  printf '%s\n' "${value}" > "${file}" 2>/dev/null || true
}

# Highest number in the file. Order is not significant, and the value
# is not a fixed clock.
rediviva_cpu_boost_top() {
  local file="$1"
  local best="" n
  [ -f "${file}" ] || return 0
  for n in $(tr -s '[:space:]' ' ' < "${file}"); do
    case "${n}" in
      ''|*[!0-9]*) continue ;;
    esac
    if [ -z "${best}" ] || [ "${n}" -gt "${best}" ]; then
      best="${n}"
    fi
  done
  if [ -n "${best}" ]; then
    printf '%s\n' "${best}"
  fi
}

rediviva_cpu_heavy_default() {
  case "$1" in
    n64|dreamcast|psp|saturn|nds) return 0 ;;
    *) return 1 ;;
  esac
}

rediviva_cpu_fold() {
  printf '%s' "${1:-}" | tr '[:upper:]' '[:lower:]'
}

# 0 when the boost clock should be used.
rediviva_cpu_wants_boost() {
  local platform="$1"
  local rom="$2"
  local raw="" folded=""
  if declare -F get_setting >/dev/null 2>&1; then
    raw="$(get_setting maxcpuclock "${platform}" "${rom}" || true)"
  fi
  folded="$(rediviva_cpu_fold "${raw}")"
  case "${folded}" in
    1|on|true|yes)
      return 0
      ;;
    0|off|false|no)
      return 1
      ;;
    "")
      if rediviva_cpu_heavy_default "${platform}"; then
        return 0
      fi
      return 1
      ;;
    *)
      return 1
      ;;
  esac
}

# Game line, then system line. system.cpugovernor is not an override.
rediviva_cpu_explicit_gov() {
  local platform="$1"
  local rom="$2"
  local key="" value=""
  if ! declare -F rediviva_cfg_try >/dev/null 2>&1; then
    return 0
  fi
  for key in "${platform}[\"${rom}\"].cpugovernor" "${platform}.cpugovernor"; do
    if value="$(rediviva_cfg_try "${key}")"; then
      printf '%s\n' "$(rediviva_cpu_fold "${value}")"
      return 0
    fi
  done
  return 0
}

# True when scaling_available_governors lists this name as its own word.
rediviva_cpu_gov_listed() {
  local name="$1"
  local root="" avail=""
  root="$(rediviva_cpu_root)"
  if [ -r "${root}/policy0/scaling_available_governors" ]; then
    avail="$(tr -s '[:space:]' ' ' < "${root}/policy0/scaling_available_governors")"
  fi
  case " ${avail} " in
    *" ${name} "*) return 0 ;;
  esac
  return 1
}

# What 008-perfmode stores when system.cpugovernor is empty.
# schedutil, then ondemand, then performance. A missing governors
# file is the performance branch.
rediviva_cpu_default_gov() {
  if rediviva_cpu_gov_listed schedutil; then
    printf '%s\n' schedutil
    return 0
  fi
  if rediviva_cpu_gov_listed ondemand; then
    printf '%s\n' ondemand
    return 0
  fi
  printf '%s\n' performance
}

# The S922X post-update step used this marker so the ondemand to
# schedutil move runs once. A later choice of ondemand is left alone.
rediviva_cpu_migrate_mark() {
  printf '%s\n' "${REDIVIVA_CPU_MIGRATE_MARK:-/storage/.config/.schedutil_migration_done}"
}

# Called from post-update, which already has get_setting and set_setting.
# Only the exact value ondemand moves, and only when schedutil is a
# governor the kernel lists. The marker is written either way, so this
# does not run again and does not store a governor that is not listed.
rediviva_cpu_migrate_governor() {
  local mark="" gov=""
  mark="$(rediviva_cpu_migrate_mark)"
  if [ -f "${mark}" ]; then
    return 0
  fi
  gov=""
  if declare -F get_setting >/dev/null 2>&1; then
    gov="$(get_setting system.cpugovernor || true)"
  fi
  if [ "${gov}" = "ondemand" ] && rediviva_cpu_gov_listed schedutil; then
    if ! declare -F set_setting >/dev/null 2>&1; then
      return 0
    fi
    set_setting system.cpugovernor schedutil
  fi
  mkdir -p "$(dirname "${mark}")"
  : > "${mark}"
}

# Governor for a system that is not using the boost clock.
# A stored value is used as written. An empty value follows the same
# choice 008 records, and this launch does not write the setting.
rediviva_cpu_system_gov() {
  local gov=""
  if declare -F get_setting >/dev/null 2>&1; then
    gov="$(get_setting system.cpugovernor || true)"
  fi
  if [ -n "${gov}" ]; then
    printf '%s\n' "$(rediviva_cpu_fold "${gov}")"
    return 0
  fi
  rediviva_cpu_default_gov
}

rediviva_cpu_chosen_gov() {
  local platform="$1"
  local rom="$2"
  local boost="$3"
  local gov=""
  gov="$(rediviva_cpu_explicit_gov "${platform}" "${rom}")"
  if [ -n "${gov}" ]; then
    printf '%s\n' "${gov}"
    return 0
  fi
  if [ "${boost}" -eq 1 ]; then
    printf '%s\n' performance
    return 0
  fi
  rediviva_cpu_system_gov
}

rediviva_cpu_apply_gov() {
  local name="$1"
  case "${name}" in
    *[!a-z0-9_]*) return 0 ;;
    "") return 0 ;;
  esac
  if declare -F "${name}" >/dev/null 2>&1; then
    "${name}"
  fi
}

rediviva_cpu_save() {
  local file root policy value tmp
  file="$(rediviva_cpu_state_file)"
  root="$(rediviva_cpu_root)"
  mkdir -p "$(dirname "${file}")"
  tmp="${file}.tmp"
  : > "${tmp}"
  if value="$(rediviva_cpu_read "${root}/boost")"; then
    printf 'boost %s\n' "${value}" >> "${tmp}"
  fi
  for policy in $(rediviva_cpu_policies "${root}"); do
    if value="$(rediviva_cpu_read "${root}/${policy}/scaling_governor")"; then
      printf '%s scaling_governor %s\n' "${policy}" "${value}" >> "${tmp}"
    fi
    if value="$(rediviva_cpu_read "${root}/${policy}/scaling_max_freq")"; then
      printf '%s scaling_max_freq %s\n' "${policy}" "${value}" >> "${tmp}"
    fi
    if value="$(rediviva_cpu_read "${root}/${policy}/boost")"; then
      printf '%s boost %s\n' "${policy}" "${value}" >> "${tmp}"
    fi
  done
  mv -f "${tmp}" "${file}"
}

# Returns 0 when a snapshot was applied. Returns 1 when there was none.
rediviva_cpu_restore() {
  local file root line kind rest field value
  file="$(rediviva_cpu_state_file)"
  if [ ! -f "${file}" ]; then
    return 1
  fi
  root="$(rediviva_cpu_root)"
  while IFS= read -r line || [ -n "${line}" ]; do
    case "${line}" in
      ''|\#*) continue ;;
    esac
    kind="${line%% *}"
    rest="${line#"${kind}" }"
    if [ "${kind}" = "boost" ]; then
      rediviva_cpu_write "${root}/boost" "${rest}"
      continue
    fi
    field="${rest%% *}"
    value="${rest#"${field}" }"
    case "${kind}" in
      policy*[!0-9]*) continue ;;
      policy[0-9]*)
        rediviva_cpu_write "${root}/${kind}/${field}" "${value}"
        ;;
    esac
  done < "${file}"
  rm -f "${file}"
  return 0
}

rediviva_cpu_enable_boost() {
  local root policy
  root="$(rediviva_cpu_root)"
  rediviva_cpu_write "${root}/boost" 1
  for policy in $(rediviva_cpu_policies "${root}"); do
    rediviva_cpu_write "${root}/${policy}/boost" 1
  done
}

rediviva_cpu_raise_max() {
  local root policy top
  root="$(rediviva_cpu_root)"
  for policy in $(rediviva_cpu_policies "${root}"); do
    top="$(rediviva_cpu_boost_top "${root}/${policy}/scaling_boost_frequencies")"
    if [ -n "${top}" ]; then
      rediviva_cpu_write "${root}/${policy}/scaling_max_freq" "${top}"
    fi
  done
}

# Save, then governor, then boost, then the highest boost step.
# Called immediately before the emulator, after launch setup.
rediviva_cpu_launch() {
  local platform="$1"
  local rom="$2"
  local boost=0 gov=""

  # A snapshot means the previous game did not reach quit().
  rediviva_cpu_restore || true

  if rediviva_cpu_wants_boost "${platform}" "${rom}"; then
    boost=1
  fi
  gov="$(rediviva_cpu_chosen_gov "${platform}" "${rom}" "${boost}")"

  if [ "${boost}" -eq 0 ] && { [ -z "${gov}" ] || ! declare -F "${gov}" >/dev/null 2>&1; }; then
    return 0
  fi

  rediviva_cpu_save
  rediviva_cpu_apply_gov "${gov}"
  if [ "${boost}" -eq 1 ]; then
    rediviva_cpu_enable_boost
    rediviva_cpu_raise_max
  fi

  if [ "${VERBOSE:-false}" = true ] && declare -F log >/dev/null 2>&1; then
    log cpu-clock "cpu clock ${platform}: governor=${gov:-unchanged} boost=${boost}"
  fi
}

if [ "${BASH_SOURCE[0]}" = "$0" ]; then
  case "${1:-}" in
    restore)
      rediviva_cpu_restore || true
      ;;
    default-governor)
      rediviva_cpu_default_gov
      ;;
    migrate-governor)
      rediviva_cpu_migrate_governor
      ;;
    *)
      echo "usage: cpu-clock.sh restore|default-governor|migrate-governor" >&2
      exit 1
      ;;
  esac
fi
