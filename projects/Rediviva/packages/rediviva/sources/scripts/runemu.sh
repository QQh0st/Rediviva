#!/bin/bash

# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2019-present Shanti Gilbert (https://github.com/shantigilbert)
# Copyright (C) 2023 JELOS (https://github.com/JustEnoughLinuxOS)

# Settings, CPU/GPU governors, and gpu_profiling. The session already
# exported device variables, so this does not read every profile.d file.
# /etc/os-release is read by 001-functions. A second copy here is not used.
_REDIVIVA_LAUNCH_ENV="$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/launch-env.sh"
if [ -f "${_REDIVIVA_LAUNCH_ENV}" ]; then
  # shellcheck disable=SC1090
  . "${_REDIVIVA_LAUNCH_ENV}"
  rediviva_launch_env full
  rediviva_install_cfg_cache
else
  # shellcheck disable=SC1091
  . /etc/profile
fi
unset _REDIVIVA_LAUNCH_ENV

# Clock changes happen immediately before the emulator, not here.
# Setup is reading and writing config. It does not need the performance
# governor, and a switch made this early used to stay on for the whole
# game. Light systems run on the system governor. The heavy systems
# (n64, dreamcast, psp, saturn, nds) take the boost clock. See cpu-clock.sh.
_REDIVIVA_CPU_CLOCK="$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/cpu-clock.sh"
if [ -f "${_REDIVIVA_CPU_CLOCK}" ]; then
  # shellcheck disable=SC1090
  . "${_REDIVIVA_CPU_CLOCK}"
fi
unset _REDIVIVA_CPU_CLOCK

# GPU max_freq is independent of the CPU boost clock. See gpu-clock.sh.
_REDIVIVA_GPU_CLOCK="$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/gpu-clock.sh"
if [ -f "${_REDIVIVA_GPU_CLOCK}" ]; then
  # shellcheck disable=SC1090
  . "${_REDIVIVA_GPU_CLOCK}"
fi
unset _REDIVIVA_GPU_CLOCK

# Command line schema
# $1 = Game/Port
# $2 = Platform
# $3 = Core
# $4 = Emulator

ARGUMENTS="$@"
PLATFORM="${ARGUMENTS##*-P}"  # read from -P onwards
PLATFORM="${PLATFORM%% *}"  # until a space is found
CORE="${ARGUMENTS##*--core=}"  # read from --core= onwards
CORE="${CORE%% *}"  # until a space is found
EMULATOR="${ARGUMENTS##*--emulator=}"  # read from --emulator= onwards
EMULATOR="${EMULATOR%% *}"  # until a space is found
ROMNAME="$1"
BASEROMNAME=${ROMNAME##*/}
GAMEFOLDER="${ROMNAME//${BASEROMNAME}}"

### Define the variables used throughout the script
VERBOSE=false
# Default is /var/log. A host dry-run can point this at a scratch directory.
LOG_DIRECTORY="${REDIVIVA_LOG_DIR:-/var/log}"
LOG_FILE="exec.log"
RUN_SHELL="/usr/bin/bash"
RETROARCH_TEMP_CONFIG="/storage/.config/retroarch/retroarch.cfg"
RETROARCH_APPEND_CONFIG="/tmp/.retroarch.cfg"
NETWORK_PLAY="No"
SET_SETTINGS_TMP="/tmp/shader"
OUTPUT_LOG="${LOG_DIRECTORY}/${LOG_FILE}"
SCRIPT_NAME=$(basename "$0")

### Game guides are an optional .txt beside the ROM. Most games have none.
### The tool is a separate process, so skip it unless the file is there.
### A leftover path is removed only when one was written earlier.
GAME_GUIDE_PATH_CHECK="${1%.*}.txt"
GAME_GUIDE_PATH_FILE="/storage/.config/sdl2text/game_guide.path"
if [ -f "${GAME_GUIDE_PATH_CHECK}" ]; then
  /usr/bin/game-guides-tool "${1}"
else
  GAME_GUIDE_PATH_CHECK="No Game Guide Found"
  if [ -f "${GAME_GUIDE_PATH_FILE}" ]; then
    rm -f "${GAME_GUIDE_PATH_FILE}"
  fi
fi

### Function Library
function log() {
        if [ ${LOG} == true ]
        then
                if [[ ! -d "$LOG_DIRECTORY" ]]
                then
                        mkdir -p "$LOG_DIRECTORY"
                fi
                echo "${SCRIPT_NAME}: $*" 2>&1 | tee -a ${LOG_DIRECTORY}/${LOG_FILE}
        else
                echo "${SCRIPT_NAME}: $*"
        fi
}

function loginit() {
        if [ ${LOG} == true ]
        then
                if [ -e ${LOG_DIRECTORY}/${LOG_FILE} ]
                then
                        rm -f ${LOG_DIRECTORY}/${LOG_FILE}
                fi
                cat <<EOF >${LOG_DIRECTORY}/${LOG_FILE}
Emulation Run Log - Started at $(date)

ARG1: $1
ARG2: $2
ARG3: $3
ARG4: $4
ARGS: $*
EMULATOR: ${EMULATOR}
PLATFORM: ${PLATFORM}
CORE: ${CORE}
ROM NAME: ${ROMNAME}
BASE ROM NAME: ${ROMNAME##*/}
USING CONFIG: ${RETROARCH_TEMP_CONFIG}
USING APPENDCONFIG : ${RETROARCH_APPEND_CONFIG}
GAME GUIDE PATH: ${GAME_GUIDE_PATH_CHECK}

EOF
        else
                log $0 "Emulation Run Log - Started at $(date)"
        fi
}

function quit() {
        ${VERBOSE} && log $0 "Cleaning up and exiting"
        set_kill set "onion-launcher"
        clear_screen
        # Governor, boost, and scaling_max_freq from before this game.
        # The exit hotkey killalls the emulator and this script continues,
        # so it reaches here. SIGKILL of this script does not. cpu-clock.sh
        # leaves the snapshot for the next launch and for boot.
        if declare -F rediviva_cpu_restore >/dev/null 2>&1; then
                rediviva_cpu_restore || true
        else
                DEVICE_CPU_GOVERNOR=$(get_setting system.cpugovernor)
                if [ -n "${DEVICE_CPU_GOVERNOR}" ]; then
                        ${DEVICE_CPU_GOVERNOR}
                fi
        fi
        # GPU max_freq from before this game. Independent of the CPU restore.
        if declare -F rediviva_gpu_restore >/dev/null 2>&1; then
                rediviva_gpu_restore || true
        fi
        exit $1
}

function clear_screen() {
        ${VERBOSE} && log $0 "Clearing screen"
        clear
}

### Enable logging
case $(get_setting system.loglevel) in
  off|none)
    LOG=false
  ;;
  verbose)
    LOG=true
    VERBOSE=true
  ;;
  *)
    LOG=true
  ;;
esac

### Prepare to load our emulator and game.
loginit "$1" "$2" "$3" "$4"
clear_screen
# The pairing agent stays running across a game. It only answers BlueZ
# pairing requests. Killing it by pid left bluetooth-agent.service
# inactive, and a later systemd-run did not put that service back.
set_kill stop

### Determine which emulator we're launching and make appropriate adjustments before launching.
${VERBOSE} && log $0 "Configuring for ${EMULATOR}"
case ${EMULATOR} in
  retroarch)
    # Most launches have no netplay.mode line. del_setting takes the
    # system.cfg lock and rewrites the file with sed -i, which is a stall
    # on the SD card. Skip that unless the line is actually present.
    if [ -n "${J_CONF:-}" ] && [ -f "${J_CONF}" ] && grep -q '^netplay\.mode=' "${J_CONF}"; then
      del_setting netplay.mode
    fi

    case ${ARGUMENTS} in
      *"--host"*)
        ${VERBOSE} && log $0 "Setup netplay host."
        NETWORK_PLAY="${ARGUMENTS##*--host}"  # read from --host onwards
        NETWORK_PLAY="${NETWORK_PLAY%%--nick*}"  # until --nick is found
        NETWORK_PLAY="--host ${NETWORK_PLAY} --nick"
        set_setting netplay.mode "host"
      ;;
      *"--connect"*)
        ${VERBOSE} && log $0 "Setup netplay client."
        NETWORK_PLAY="${ARGUMENTS##*--connect}"  # read from --connect onwards
        NETWORK_PLAY="${NETWORK_PLAY%%--nick*}"  # until --nick is found
        NETWORK_PLAY="--connect ${NETWORK_PLAY} --nick"
        set_setting netplay.mode "client"
      ;;
      *"--netplaymode spectator"*)
        ${VERBOSE} && log $0 "Setup netplay spectator."
        set_setting "netplay.mode" "spectator"
      ;;
    esac

    ### Set set_kill to kill the appropriate retroarch
    set_kill set "retroarch retroarch32"

    ### H700 libretro cores are the 64-bit build. gpsp and desmume are not shipped.
    RABIN="retroarch"
    # Default binary. A host dry-run can set RETROARCH_BIN to a stub.
    if [ -z "${RETROARCH_BIN:-}" ]; then
      RETROARCH_BIN="/usr/bin/${RABIN}"
    fi

    ### Configure specific emulator requirements
    case ${CORE} in
      freej2me*)
        ${VERBOSE} && log $0 "Setup freej2me requirements."
        /usr/bin/freej2me.sh
        JAVA_HOME='/storage/jdk'
        export JAVA_HOME
        PATH="$JAVA_HOME/bin:$PATH"
        export PATH
        export _JAVA_OPTIONS="-Djava.awt.headless=true"
      ;;
      easyrpg*)
        # easyrpg needs runtime files to be downloaded on the first run
        ${VERBOSE} && log $0 "Setup easyrpg requirements."
        /usr/bin/easyrpg.sh
      ;;
    esac


    RUNTHIS='${EMUPERF} ${RETROARCH_BIN} -L /tmp/cores/${CORE}_libretro.so --config ${RETROARCH_TEMP_CONFIG} --appendconfig ${RETROARCH_APPEND_CONFIG} "${ROMNAME}"'

    CONTROLLERCONFIG="${ARGUMENTS#*--controllers=*}"

    if [[ "${ARGUMENTS}" == *"-state_slot"* ]]
    then
      CONTROLLERCONFIG="${CONTROLLERCONFIG%% -state_slot*}"  # until -state is found
      SNAPSHOT="${ARGUMENTS#*-state_slot *}" # -state_slot x
      SNAPSHOT="${SNAPSHOT%% -*}"
        if [[ "${ARGUMENTS}" == *"-autosave"* ]]; then
          CONTROLLERCONFIG="${CONTROLLERCONFIG%% -autosave*}"  # until -autosave is found
          AUTOSAVE="${ARGUMENTS#*-autosave *}" # -autosave x
          AUTOSAVE="${AUTOSAVE%% -*}"
        else
          AUTOSAVE=""
        fi
    else
      CONTROLLERCONFIG="${CONTROLLERCONFIG%% --*}"  # until a -- is found
      SNAPSHOT=""
      AUTOSAVE=""
    fi

    # Configure platform specific requirements
    case ${PLATFORM} in
      "atomiswave")
        rm ${ROMNAME}.nvmem*
      ;;
      "scummvm")
        GAMEDIR=$(cat "${ROMNAME}" | awk 'BEGIN {FS="\""}; {print $2}')
        cd "${GAMEDIR}"
        RUNTHIS='${RUN_SHELL} /usr/bin/start_scummvm.sh libretro .'
      ;;
    esac

    ### Configure retroarch
    if [ -e "${SET_SETTINGS_TMP}" ]
    then
      rm -f "${SET_SETTINGS_TMP}"
    fi
    ${VERBOSE} && log $0 "Execute setsettings (${PLATFORM} ${ROMNAME} ${CORE} --controllers=${CONTROLLERCONFIG} --autosave=${AUTOSAVE} --snapshot=${SNAPSHOT})"
    # Same directory on the image (/usr/bin) and in a checkout.
    SETSETTINGS_BIN="$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/setsettings.sh"
    if [ ! -f "${SETSETTINGS_BIN}" ]; then
      SETSETTINGS_BIN="/usr/bin/setsettings.sh"
    fi
    ( "${SETSETTINGS_BIN}" "${PLATFORM}" "${ROMNAME}" "${CORE}" --controllers="${CONTROLLERCONFIG}" --autosave="${AUTOSAVE}" --snapshot="${SNAPSHOT}" >${SET_SETTINGS_TMP} )

    ### Enable RetroArch Network Control for this session so the sleep hook
    ### (sleep-savestate) and the dual-screen UI can send save-state commands.
    echo 'network_cmd_enable = "true"' >> "${RETROARCH_APPEND_CONFIG}"
    echo 'network_cmd_port = "55355"'  >> "${RETROARCH_APPEND_CONFIG}"

    ### Dual-screen devices: thumbnails and the achievements proxy for the bottom-screen UI.
    if [ "${DEVICE_HAS_DUAL_SCREEN}" = "true" ]; then
      echo 'savestate_thumbnail_enable = "true"' >> "${RETROARCH_APPEND_CONFIG}"
      echo 'cheevos_custom_host = "http://127.0.0.1:4874"' >> "${RETROARCH_APPEND_CONFIG}"

      if ! pgrep -f 'python3 .*/lowerdeck/ra_proxy\.py' >/dev/null 2>&1; then
        ( python3 /usr/share/lowerdeck/ra_proxy.py >/dev/null 2>&1 ) &
        for _ in 1 2 3 4 5 6 7 8 9 10; do
          netstat -ln 2>/dev/null | grep -q ':4874 ' && break
          sleep 0.1
        done
      fi
    fi

    ### If setsettings wrote data in the background, grab it and assign it to EXTRAOPTS
    if [ -e "${SET_SETTINGS_TMP}" ]
    then
      EXTRAOPTS=$(cat ${SET_SETTINGS_TMP})
      rm -f ${SET_SETTINGS_TMP}
      ${VERBOSE} && log $0 "Extra Options: ${EXTRAOPTS}"
    fi

    if [[ ${EXTRAOPTS} != 0 ]]; then
      RUNTHIS=$(echo ${RUNTHIS} | sed "s|--config|${EXTRAOPTS} --config|")
    fi
  ;;
  *)
    case ${PLATFORM} in
      "setup")
        RUNTHIS='${RUN_SHELL} "${ROMNAME}"'
      ;;
      "ports")
      if [[ "${ROMNAME,,}" == *".appimage" ]]; then
        RUNTHIS='${EMUPERF} "${ROMNAME}"'
      else
        RUNTHIS='${EMUPERF} ${RUN_SHELL} "${ROMNAME}"'
      fi
        chmod +x "${ROMNAME}"
        sed -i "/^ACTIVE_GAME=/c\ACTIVE_GAME=\"${ROMNAME}\"" /storage/.config/PortMaster/mapper.txt
        sed -i "/^ACTIVE_PLATFORM=/c\ACTIVE_PLATFORM=\"${PLATFORM}\"" /storage/.config/PortMaster/mapper.txt
      ;;
      "windows")
        RUNTHIS='${EMUPERF} ${RUN_SHELL} "${ROMNAME}"'
        # Hook into Portmaster control mapping
        sed -i "/^ACTIVE_GAME=/c\ACTIVE_GAME=\"${ROMNAME}\"" /storage/.config/PortMaster/mapper.txt
        sed -i "/^ACTIVE_PLATFORM=/c\ACTIVE_PLATFORM=\"${PLATFORM}\"" /storage/.config/PortMaster/mapper.txt
      ;;
      "shell")
        RUNTHIS='${RUN_SHELL} "${ROMNAME}"'
      ;;
      *)
        RUNTHIS='${RUN_SHELL} "/usr/bin/start_${CORE%-*}.sh" "${ROMNAME}" "${PLATFORM}"'
      ;;
    esac
  ;;
esac

### Execution time.
clear_screen
${VERBOSE} && log $0 "executing game: ${ROMNAME}"
${VERBOSE} && log $0 "script to execute: ${RUNTHIS}"

### Set the cores to use. H700 has no big.LITTLE masks, so the lookup
### would only ever assign an empty EMUPERF.
if [ -n "${FAST_CORES:-}" ] || [ -n "${SLOW_CORES:-}" ]; then
  CORES=$(get_setting "cores" "${PLATFORM}" "${ROMNAME##*/}")
  ${VERBOSE} && log $0 "Configure big.little (${CORES})"
  case ${CORES} in
    little)
      EMUPERF="${SLOW_CORES}"
    ;;
    big)
      EMUPERF="${FAST_CORES}"
    ;;
    *)
      unset EMUPERF
    ;;
  esac
else
  unset EMUPERF
fi

### Configure GPU performance mode
GPUPERF=$(get_setting "gpuperf" "${PLATFORM}" "${ROMNAME##*/}")
if [ ! -z ${GPUPERF} ]
then
  ${VERBOSE} && log $0 "Set GPU performance to (${GPUPERF})"
  gpu_performance_level ${GPUPERF}
  get_gpu_performance_level >/tmp/.gpu_performance_level
fi

if [ "${DEVICE_HAS_FAN}" = "true" ]
then
  ### Saved before a per-game profile overwrites it. H700 has no fan,
  ### so this block, and the restore after the game, does not run there.
  COOLINGPROFILE=$(get_setting cooling.profile)
  ### Set any custom fan profile (make this better!)
  GAMEFAN=$(get_setting "cooling.profile" "${PLATFORM}" "${ROMNAME##*/}")
  if [ ! -z "${GAMEFAN}" ]
  then
    ${VERBOSE} && log $0 "Set fan profile to (${GAMEFAN})"
    set_setting cooling.profile ${GAMEFAN}
    systemctl restart fancontrol
  fi
fi

### Display mode for emulation
DISPLAY_MODE=$(get_setting "display_mode" "${PLATFORM}" "${ROMNAME##*/}")
if [ ! -z "${DISPLAY_MODE}" ] && [ "${DISPLAY_MODE}" != "default" ]
then
  set_refresh_rate "${DISPLAY_MODE}"
fi

FORCEPACK=$(get_setting "forcepack" "${PLATFORM}" "${ROMNAME##*/}")
if [ ! -z "${FORCEPACK}" ] && [ "${FORCEPACK}" = "On" ]
then
    ${VERBOSE} && log $0 "Enabling panfrost forcepack"
    export PAN_MESA_DEBUG=forcepack
fi

### Offline all but the number of threads we need for this game if configured.
NUMTHREADS=$(get_setting "threads" "${PLATFORM}" "${ROMNAME##*/}")
if [ -n "${NUMTHREADS}" ] &&
   [ ! ${NUMTHREADS} = "default" ]
then
  ${VERBOSE} && log $0 "Configure active cores (${NUMTHREADS})"
  onlinethreads ${NUMTHREADS} 0
fi

### Governor and boost clock, immediately before the emulator starts.
if declare -F rediviva_cpu_launch >/dev/null 2>&1; then
  rediviva_cpu_launch "${PLATFORM}" "${ROMNAME##*/}"
fi

### Per-system GPU cap, independent of the CPU boost clock.
if declare -F rediviva_gpu_launch >/dev/null 2>&1; then
  rediviva_gpu_launch "${PLATFORM}" "${ROMNAME##*/}"
fi

### Check whether MangoHud is supported and enabled
if [ "${DEVICE_MANGOHUD_SUPPORT}" == "true" ]; then
  MANGOHUD_ENABLED=$(get_setting "rediviva.mangohud.enabled"  "${PLATFORM}" "${ROMNAME##*/}")
  if [ "${MANGOHUD_ENABLED}" = "1" ]; then
    # Enable GPU profiling and MangoHud
    gpu_profiling "on"
    RUNTHIS="/usr/bin/mangohud ${RUNTHIS}"
    ${VERBOSE} && log $0 "Enabling MangoHud"
  fi
fi

# If the rom is a shell script just execute it, useful for DOSBOX and ScummVM scan scripts
if [[ "${ROMNAME}" == *".sh" ]] && [ ! "${PLATFORM}" = "ports" ] && [ ! "${PLATFORM}" = "windows" ]; then
        ${VERBOSE} && log $0 "Executing shell script ${ROMNAME}"
        "${ROMNAME}" &>>${OUTPUT_LOG}
        ret_error=$?
else
        ${VERBOSE} && log $0 "Executing $(eval echo ${RUNTHIS})"
        eval ${RUNTHIS} &>>${OUTPUT_LOG}
        ret_error=$?
fi

### Cleanup stays on the game's governor. quit() puts the saved
### governor, boost, and scaling_max_freq back.

clear_screen

### Disable touch on the secondary screen for dual screen devices
if [[ "${DEVICE_HAS_DUAL_SCREEN}" == "true" ]]; then
  # Disable touch events for Retroid Pocket devices to prevent focus loss
  if [[ "${QUIRK_DEVICE}" == "Retroid Pocket 5" || "${QUIRK_DEVICE}" == "Retroid Pocket Flip2" || "${QUIRK_DEVICE}" == "Retroid Pocket Mini" || "${QUIRK_DEVICE}" == "Retroid Pocket Mini V2" ]]; then
    swaymsg input "0:0:generic_ft5x06_(a0)" events disabled
    swaymsg input "0:0:generic_ft5x06_(8d)" events disabled
  fi
fi

### Go back to system display mode , if we had specialized mode defined
DISPLAY_MODE=$(get_setting "display_mode" "${PLATFORM}" "${ROMNAME##*/}")
if [ ! -z "${DISPLAY_MODE}" ] && [ "${DISPLAY_MODE}" != "default" ]
then
  DISPLAY_MODE=$(get_setting "system.display_mode")
  DISPLAY_OUTPUT=$(/usr/bin/wlr-randr | awk 'NR==1{print $1;}')
  if [ -z "${DISPLAY_MODE}" ]; then
    # if we have no system mode use the displays preferred mode
    /usr/bin/wlr-randr --output ${DISPLAY_OUTPUT} --preferred
  else
    # If we have user specifed system mode set that
    set_refresh_rate "${DISPLAY_MODE}"
  fi
fi

### Restore cooling profile.
if [ "${DEVICE_HAS_FAN}" = "true" ]
then
  ${VERBOSE} && log $0 "Restore system cooling profile (${COOLINGPROFILE})"
  set_setting cooling.profile ${COOLINGPROFILE}
  systemctl restart fancontrol &
fi

### Restore system GPU performance mode
GPUPERF=$(get_setting "system.gpuperf")
if [ ! -z ${GPUPERF} ]
then
  ${VERBOSE} && log $0 "Restore system GPU performance mode (${GPUPERF})"
  gpu_performance_level ${GPUPERF} &
else
  ${VERBOSE} && log $0 "Restore system GPU performance mode (auto)"
  gpu_performance_level auto &
fi
rm -f /tmp/.gpu_performance_level 2>/dev/null

### Reset the number of cores to use.
NUMTHREADS=$(get_setting "system.threads")
${VERBOSE} && log $0 "Restore active threads (${NUMTHREADS})"
if [ -n "${NUMTHREADS}" ]
then
        onlinethreads ${NUMTHREADS} 0 &
else
        onlinethreads all 1 &
fi

### Disable GPU profiling
gpu_profiling "off"

### Backup save games
CLOUD_BACKUP=$(get_setting "cloud.backup")
if [ "${CLOUD_BACKUP}" = "1" ]
then
  INETUP=$(/usr/bin/amionline >/dev/null 2>&1)
  if [ $? == 0 ]
  then
    log $0 "backup saves to the cloud."
    /usr/bin/run /usr/bin/cloud_backup
  fi
fi

${VERBOSE} && log $0 "Checking errors: ${ret_error} "
### Report how the launch ended. EmulationStation records play count, play time
### and last-played only on 0 (FileData::launchGame) and passes the same code to
### whatever runs after the game. The global exit hotkey (input_sense, execute_kill) ends
### a standalone emulator with killall -9 and RetroArch with SIGTERM, so 137 and
### 143 are the player leaving, not a failed launch: a clean exit. Every other
### non-zero status still collapses to 1 -- ES keeps 200-300 for messages it can
### name, and an emulator's own codes would land in that range.
case "${ret_error}" in
  0)
        quit 0
  ;;
  137|143)
        log $0 "emulator ended by signal (${ret_error}, the exit hotkey); a clean exit"
        quit 0
  ;;
  *)
        log $0 "exiting with ${ret_error}"
        quit 1
  ;;
esac
