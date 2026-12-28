#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026-present Rediviva

# Per-system GPU clock for H700.
#
# Boot caps the GPU at 600 MHz unless enable.gpu-overclock is 1, which
# raises that cap to 816 MHz. This script does not change that boot
# default. A maxgpuclock line sets the cap for one game, then quit()
# puts the saved max_freq back.
#
# maxgpuclock is read like maxcpuclock: the game, then the system, then
# system.maxgpuclock. The value is a GPU step in MHz: 600, 648, 756, or
# 816. 0 is the same as 600. An empty value leaves the current cap.
# No system sets this by default, so every console stays at the boot
# cap until a line is added for hardware A/B testing.
#
# This does not call cpu-clock.sh, turbomode, or gpu_overclock, and it
# does not write enable.gpu-overclock or enable.turbo-mode.
#
# The previous max_freq is written to a snapshot before anything is
# changed. quit() in runemu.sh puts it back. SIGKILL cannot run a shell
# trap. The snapshot file is left in place. The next launch reads it
# before saving a new baseline.
#
# REDIVIVA_GPU_FREQ and REDIVIVA_GPU_STATE_FILE are for the host check.
# On the device they are unset.

rediviva_gpu_dir() {
  if [ -n "${REDIVIVA_GPU_FREQ:-}" ]; then
    printf '%s\n' "${REDIVIVA_GPU_FREQ}"
    return 0
  fi
  if [ -n "${GPU_FREQ:-}" ]; then
    printf '%s\n' "${GPU_FREQ}"
    return 0
  fi
  printf '%s\n' /sys/devices/platform/soc/1800000.gpu/devfreq/1800000.gpu
}

rediviva_gpu_state_file() {
  if [ -n "${REDIVIVA_GPU_STATE_FILE:-}" ]; then
    printf '%s\n' "${REDIVIVA_GPU_STATE_FILE}"
    return 0
  fi
  if [ -d /storage/.config/system ] || mkdir -p /storage/.config/system 2>/dev/null; then
    printf '%s\n' /storage/.config/system/gpu-policy.saved
    return 0
  fi
  printf '%s\n' /tmp/rediviva-gpu-policy.saved
}

rediviva_gpu_read() {
  local file="$1"
  local value=""
  [ -f "${file}" ] || return 1
  value="$(tr -d '[:space:]' < "${file}")"
  [ -n "${value}" ] || return 1
  printf '%s\n' "${value}"
}

# Missing sysfs is skipped. A kernel without the new OPPs still boots.
rediviva_gpu_write() {
  local file="$1"
  local value="$2"
  if [ -z "${value}" ] || [ ! -e "${file}" ]; then
    return 0
  fi
  printf '%s\n' "${value}" > "${file}" 2>/dev/null || true
}

rediviva_gpu_fold() {
  printf '%s' "${1:-}" | tr '[:upper:]' '[:lower:]'
}

# Map a maxgpuclock value to Hz. Unknown values print nothing.
rediviva_gpu_hz() {
  case "$(rediviva_gpu_fold "${1:-}")" in
    0|600|600000000)
      printf '%s\n' 600000000
      ;;
    648|648000000)
      printf '%s\n' 648000000
      ;;
    756|756000000)
      printf '%s\n' 756000000
      ;;
    816|816000000)
      printf '%s\n' 816000000
      ;;
  esac
}

# Game line, then system line, then system.maxgpuclock. Empty means
# leave the current cap.
rediviva_gpu_requested_hz() {
  local platform="$1"
  local rom="$2"
  local raw=""
  if declare -F get_setting >/dev/null 2>&1; then
    raw="$(get_setting maxgpuclock "${platform}" "${rom}" || true)"
  fi
  rediviva_gpu_hz "${raw}"
}

rediviva_gpu_save() {
  local file dir value tmp
  file="$(rediviva_gpu_state_file)"
  dir="$(rediviva_gpu_dir)"
  mkdir -p "$(dirname "${file}")"
  tmp="${file}.tmp"
  : > "${tmp}"
  if value="$(rediviva_gpu_read "${dir}/max_freq")"; then
    printf 'max_freq %s\n' "${value}" >> "${tmp}"
  fi
  mv -f "${tmp}" "${file}"
}

# Returns 0 when a snapshot was applied. Returns 1 when there was none.
rediviva_gpu_restore() {
  local file dir line kind value
  file="$(rediviva_gpu_state_file)"
  if [ ! -f "${file}" ]; then
    return 1
  fi
  dir="$(rediviva_gpu_dir)"
  while IFS= read -r line || [ -n "${line}" ]; do
    case "${line}" in
      ''|\#*) continue ;;
    esac
    kind="${line%% *}"
    value="${line#"${kind}" }"
    if [ "${kind}" = "max_freq" ]; then
      rediviva_gpu_write "${dir}/max_freq" "${value}"
    fi
  done < "${file}"
  rm -f "${file}"
  return 0
}

# Save, then apply a per-system cap when one is configured.
# Called immediately before the emulator, after launch setup.
rediviva_gpu_launch() {
  local platform="$1"
  local rom="$2"
  local dir want=""

  # A snapshot means the previous game did not reach quit().
  rediviva_gpu_restore || true

  dir="$(rediviva_gpu_dir)"
  if [ ! -e "${dir}/max_freq" ]; then
    return 0
  fi

  want="$(rediviva_gpu_requested_hz "${platform}" "${rom}")"
  if [ -z "${want}" ]; then
    return 0
  fi

  rediviva_gpu_save
  rediviva_gpu_write "${dir}/max_freq" "${want}"

  if [ "${VERBOSE:-false}" = true ] && declare -F log >/dev/null 2>&1; then
    log gpu-clock "gpu clock ${platform}: max_freq=${want}"
  fi
}

if [ "${BASH_SOURCE[0]}" = "$0" ]; then
  case "${1:-}" in
    restore)
      rediviva_gpu_restore || true
      ;;
    *)
      echo "usage: gpu-clock.sh restore" >&2
      exit 1
      ;;
  esac
fi
