#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026-present Rediviva

# Minimal environment for a game launch.
#
# /etc/profile sources every file in /etc/profile.d and
# /storage/.config/profile.d. runemu.sh, setsettings.sh, and the game
# guide tool each used to do that, and several of those files read
# /etc/os-release again. A launch only needs the helpers below.
# Shell functions are not inherited, so each process sources them.
# Device variables (UI_SERVICE, QUIRK_DEVICE, DEVICE_HAS_FAN, the core
# masks) are already exported by the session. They are read from the
# profile directories only when this process was started without them,
# which is a standalone CLI call.
#
# Source this file. Running it as a command does nothing useful.

if [ "${BASH_SOURCE[0]}" = "$0" ]; then
  echo "launch-env.sh is sourced by runemu.sh and setsettings.sh" >&2
  exit 1
fi

# Source one profile snippet. The image keeps these in /etc/profile.d.
# A checkout keeps the same files next to this package so a host dry-run
# can load them without the image.
rediviva_source_named() {
  local name="$1"
  local path=""
  local here=""

  if [ -f "/etc/profile.d/${name}" ]; then
    path="/etc/profile.d/${name}"
  else
    here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
    if [ -f "${here}/../../profile.d/${name}" ]; then
      path="${here}/../../profile.d/${name}"
    elif [ -f "${here}/../../../hardware/quirks/profile.d/${name}" ]; then
      path="${here}/../../../hardware/quirks/profile.d/${name}"
    fi
  fi
  if [ -z "${path}" ]; then
    return 1
  fi
  # shellcheck disable=SC1090
  . "${path}"
}

# mode is "full" (runemu.sh: settings, governors, gpu) or "functions"
# (setsettings.sh: settings only).
rediviva_launch_env() {
  local mode="${1:-full}"
  local inherited=0
  local cfg=""

  case "${REDIVIVA_LAUNCH_ENV_MODE:-}" in
    full)
      return 0
      ;;
    functions)
      if [ "${mode}" = "functions" ]; then
        return 0
      fi
      ;;
  esac

  # Checked before 001-functions reads /etc/os-release, which can set
  # HW_DEVICE on its own. UI_SERVICE and QUIRK_DEVICE come from the
  # session profile and are the sign that those files were already read.
  if [ -n "${UI_SERVICE:-}" ] || [ -n "${QUIRK_DEVICE:-}" ]; then
    inherited=1
  fi

  if [ "${REDIVIVA_LAUNCH_ENV_MODE:-}" != "functions" ]; then
    if ! rediviva_source_named 001-functions; then
      # A partial install still has the full profile. The normal image
      # takes the named file above and does not reach this.
      # shellcheck disable=SC1091
      . /etc/profile
    fi
  fi

  if [ "${mode}" = "full" ]; then
    rediviva_source_named 099-freqfunctions || true
    rediviva_source_named 101-gpu-functions || true
  fi

  if [ "${inherited}" -eq 0 ]; then
    if [ -d /storage/.config/profile.d ]; then
      for cfg in /storage/.config/profile.d/*; do
        [ -f "${cfg}" ] || continue
        # 099-freqfunctions already reads 010-governors when it is present.
        case "${cfg}" in
          */010-governors)
            if [ "${mode}" = "full" ]; then
              continue
            fi
            ;;
        esac
        # shellcheck disable=SC1090
        . "${cfg}"
      done
    fi
    # Exports device variables the snippets and /etc/os-release just set.
    rediviva_source_named 999-export || true
  fi

  REDIVIVA_LAUNCH_ENV_MODE="${mode}"
}

# One pass over system.cfg. Later lookups are array hits.
#
# Precedence matches get_setting in profile.d/001-functions:
#   1. platform["rom"].key
#   2. platform.key
#   3. system.key
#   4. bare key
#   5. global.key
# An empty value is a miss, and the first non-empty line for a key wins.
# The value is the text after the first "=". The per-game awk in
# 001-functions prints the last "=" field; shipped values do not contain
# another "=".
rediviva_load_cfg() {
  local file="${J_CONF:-/storage/.config/system/configs/system.cfg}"
  local line="" key="" val=""

  declare -gA REDIVIVA_CFG
  REDIVIVA_CFG=()
  REDIVIVA_CFG_LOADED=1
  if [ ! -f "${file}" ]; then
    return 0
  fi
  while IFS= read -r line || [ -n "${line}" ]; do
    case "${line}" in
      ''|\#*)
        continue
        ;;
      *=*)
        ;;
      *)
        continue
        ;;
    esac
    key="${line%%=*}"
    val="${line#*=}"
    if [ -z "${REDIVIVA_CFG[${key}]+x}" ]; then
      REDIVIVA_CFG["${key}"]="${val}"
    fi
  done < "${file}"
}

# Print a cached value the way get_setting's unquoted echo does: trim
# the ends, collapse whitespace, and do not expand pathnames.
rediviva_cfg_print() {
  local val="$1"
  local word="" out="" old="$-"

  set -f
  # shellcheck disable=SC2086
  for word in ${val}; do
    if [ -n "${out}" ]; then
      out="${out} ${word}"
    else
      out="${word}"
    fi
  done
  case "${old}" in
    *f*)
      ;;
    *)
      set +f
      ;;
  esac
  if [ -n "${out}" ]; then
    printf '%s\n' "${out}"
  fi
}

# Return 0 and print the value when this exact key is present and non-empty.
rediviva_cfg_try() {
  local key="$1"
  local val=""

  if [ -z "${REDIVIVA_CFG[${key}]+x}" ]; then
    return 1
  fi
  val="${REDIVIVA_CFG[${key}]}"
  if [ -z "${val}" ]; then
    return 1
  fi
  rediviva_cfg_print "${val}"
  return 0
}

rediviva_cfg_get() {
  local key="${1:-}"
  local group="${2:-}"
  local game="${3:-}"
  local entries=0

  # A background job inherits the array. If that copy is missing, read
  # the file once in that job instead of spawning awk for every key.
  if [ "${REDIVIVA_CFG_LOADED:-0}" = 1 ]; then
    entries="${#REDIVIVA_CFG[@]}"
  fi
  if [ "${REDIVIVA_CFG_LOADED:-0}" != 1 ] || \
     { [ "${entries}" -eq 0 ] && [ -n "${J_CONF:-}" ] && [ -s "${J_CONF}" ]; }; then
    rediviva_load_cfg
  fi

  if [ -n "${game}" ]; then
    if rediviva_cfg_try "${group}[\"${game}\"].${key}"; then
      return 0
    fi
    if rediviva_cfg_try "${group}.${key}"; then
      return 0
    fi
  elif [ -n "${group}" ]; then
    if rediviva_cfg_try "${group}.${key}"; then
      return 0
    fi
  fi

  if rediviva_cfg_try "system.${key}"; then
    return 0
  fi
  if rediviva_cfg_try "${key}"; then
    return 0
  fi
  if rediviva_cfg_try "global.${key}"; then
    return 0
  fi
  return 0
}

# Replace get_setting with the cache. The load runs in this shell.
# $(get_setting ...) is a subshell, and a load done only in there would
# be thrown away, so every later lookup would read the file again.
# set_setting and del_setting still update the file, then reload here.
rediviva_install_cfg_cache() {
  if [ "${REDIVIVA_CFG_CACHE:-}" = 1 ]; then
    return 0
  fi
  if ! declare -F get_setting >/dev/null 2>&1; then
    return 0
  fi

  declare -gA REDIVIVA_CFG
  REDIVIVA_CFG_LOADED=0

  if declare -F del_setting >/dev/null 2>&1; then
    eval "$(declare -f del_setting | sed '1s/^del_setting /rediviva_file_del_setting /')"
    # shellcheck disable=SC2317
    del_setting() {
      rediviva_file_del_setting "$@"
      rediviva_load_cfg
    }
  fi
  if declare -F set_setting >/dev/null 2>&1; then
    eval "$(declare -f set_setting | sed '1s/^set_setting /rediviva_file_set_setting /')"
    # shellcheck disable=SC2317
    set_setting() {
      rediviva_file_set_setting "$@"
      rediviva_load_cfg
    }
  fi

  # shellcheck disable=SC2317
  get_setting() {
    rediviva_cfg_get "$@"
  }
  # J_CONF is already set by 001-functions or by the caller.
  rediviva_load_cfg
  REDIVIVA_CFG_CACHE=1
}
