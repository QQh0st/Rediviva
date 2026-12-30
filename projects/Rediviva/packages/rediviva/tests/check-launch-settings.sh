#!/bin/bash
# Host dry-run for the game-launch path. No firmware image is built.
# Timings here are this VM. They are not the H700 /proc/uptime numbers.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
REPO="$(cd "${ROOT}/../../../.." && pwd)"
SETSETTINGS="${ROOT}/sources/scripts/setsettings.sh"
RUNEMU="${ROOT}/sources/scripts/runemu.sh"
LAUNCH_ENV="${ROOT}/sources/scripts/launch-env.sh"
GUIDE="${REPO}/projects/Rediviva/packages/apps/sdl2text/scripts/game-guides-tool"
TEMPLATE="${ROOT}/config/system/configs/system.cfg"
RACFG="${REPO}/projects/Rediviva/packages/emulators/libretro/retroarch/sources/H700/retroarch.cfg"
WORK="$(mktemp -d)"
trap 'rm -rf "${WORK}" /tmp/.retroarch.cfg /tmp/shader /tmp/.retroarch.lock /tmp/.process-kill-data' EXIT

fail() {
  echo "FAIL: $*" >&2
  exit 1
}

assert_eq() {
  local got="$1"
  local want="$2"
  local label="$3"
  if [ "${got}" != "${want}" ]; then
    fail "${label}: got [${got}] want [${want}]"
  fi
}

append_value() {
  awk -v key="$1" '
    $0 ~ "^" key "[[:space:]]*=" {
      value=$0
      sub("^" key "[[:space:]]*=[[:space:]]*\"", "", value)
      sub("\"[[:space:]]*$", "", value)
      print value
      exit
    }
  ' "$2"
}

bash -n "${LAUNCH_ENV}"
bash -n "${SETSETTINGS}"
bash -n "${RUNEMU}"
bash -n "${GUIDE}"

assert_eq "$(awk -v key=ai_service_enable '
  $1 == key && $2 == "=" { gsub(/"/, "", $3); print $3; exit }
' "${RACFG}")" "false" "base cfg ai_service_enable"
assert_eq "$(awk -v key=gamemode_enable '
  $1 == key && $2 == "=" { gsub(/"/, "", $3); print $3; exit }
' "${RACFG}")" "false" "base cfg gamemode_enable"

# Cache precedence against the file-backed get_setting.
# shellcheck disable=SC1090
. "${LAUNCH_ENV}"
rediviva_launch_env functions
eval "$(declare -f get_setting | sed '1s/^get_setting /orig_get_setting /')"
KIRBY="Kirby's Adventure (USA) (Rev 1).nes"
PREC="${WORK}/precedence.cfg"
cat > "${PREC}" << ENDCFG
nes["${KIRBY}"].shaderset=per-game shader
nes["${KIRBY}"].videofilter=
nes["Rockman 2 (Japan).nes"].cores=little
nes.shaderset=platform shader
system.shaderset=system shader
global.shaderset=global shader
shaderset=bare shader
nes.rewind=1
global.rewind=0
system.loglevel=none
global.loglevel=verbose
cores=bare-cores
global.cores=global-cores
gb["Tetris.gb"].gambatte.palette=GB - DMG
controllers.bluetooth.enabled=0
global.netplay.port=55435
ENDCFG
export J_CONF="${PREC}"
rediviva_install_cfg_cache
# The parent must already hold the table. A command substitution must
# not be what fills it.
if [ "${REDIVIVA_CFG_LOADED:-0}" != 1 ] || [ "${#REDIVIVA_CFG[@]}" -lt 1 ]; then
  fail "cache was not loaded in the parent shell"
fi
cmp_setting() {
  local label="$1"
  shift
  local orig cached
  orig="$(orig_get_setting "$@")"
  cached="$(get_setting "$@")"
  assert_eq "${cached}" "${orig}" "${label}"
}
cmp_setting "per-game kirby shader" shaderset nes "${KIRBY}"
cmp_setting "empty per-game falls through" videofilter nes "${KIRBY}"
cmp_setting "per-platform shader" shaderset nes "Other (USA).nes"
cmp_setting "per-platform rewind beats global" rewind nes "${KIRBY}"
cmp_setting "bare cores beats global.cores" cores nes "Nope (USA).nes"
cmp_setting "system.loglevel bare key" system.loglevel
cmp_setting "group system.loglevel" loglevel system
cmp_setting "palette with spaces" gambatte.palette gb Tetris.gb
cmp_setting "parentheses in the rom name" cores nes "Rockman 2 (Japan).nes"
cmp_setting "dotted key global.netplay.port" global.netplay.port
assert_eq "$(get_setting shaderset nes "${KIRBY}")" "per-game shader" "kirby per-game value"
assert_eq "$(get_setting cores nes "Nope (USA).nes")" "bare-cores" "bare key before global.key"

# Same keys, many times. This is the host VM, not the handheld.
lookup_ms() {
  local impl="$1"
  local i start end
  start="$(date +%s%N)"
  for ((i = 0; i < 200; i++)); do
    "${impl}" shaderset nes "${KIRBY}" >/dev/null
    "${impl}" rewind nes "${KIRBY}" >/dev/null
    "${impl}" system.loglevel >/dev/null
    "${impl}" smooth psx "Final Fantasy VII (USA) (Disc 1).chd" >/dev/null
  done
  end="$(date +%s%N)"
  echo $(( (end - start) / 1000000 ))
}
ORIG_MS="$(lookup_ms orig_get_setting)"
CACHE_MS="$(lookup_ms get_setting)"
echo "lookup timing on this VM: 800 calls, file awk ${ORIG_MS} ms, cache ${CACHE_MS} ms"

# netplay.mode is removed only when the line is present.
NP="${WORK}/netplay.cfg"
cp "${TEMPLATE}" "${NP}"
before="$(cksum "${NP}")"
export J_CONF="${NP}"
rediviva_load_cfg
if [ -f "${J_CONF}" ] && grep -q '^netplay\.mode=' "${J_CONF}"; then
  del_setting netplay.mode
fi
after="$(cksum "${NP}")"
assert_eq "${after}" "${before}" "absent netplay.mode does not rewrite system.cfg"
printf '%s\n' 'netplay.mode=host' >> "${NP}"
export J_CONF="${NP}"
rediviva_load_cfg
if [ -f "${J_CONF}" ] && grep -q '^netplay\.mode=' "${J_CONF}"; then
  del_setting netplay.mode
fi
if grep -q '^netplay\.mode=' "${NP}"; then
  fail "present netplay.mode was not removed"
fi

# Guide tool no longer reads the full profile. No argument and no path
# file exits 1, which is the "nothing to show" path.
set +e
bash -x "${GUIDE}" >"${WORK}/guide.out" 2>"${WORK}/guide.trace"
guide_rc=$?
set -e
assert_eq "${guide_rc}" "1" "game-guides-tool without a guide"
if grep -q '/etc/profile' "${WORK}/guide.trace"; then
  fail "game-guides-tool sourced /etc/profile"
fi

launch_setsettings() {
  local platform="$1"
  local rom="$2"
  local core="$3"
  local cfg="$4"
  local dir="${WORK}/ra-${platform}-${core}"
  mkdir -p "${dir}/roms/savestates" "${dir}"
  cp "${RACFG}" "${dir}/retroarch.cfg"
  local out="${dir}/append.cfg"
  J_CONF="${cfg}" \
    UI_SERVICE="sway.service onion-launcher.service" \
    QUIRK_DEVICE="dry-run" \
    RETROARCH_PATH="${dir}" \
    TMP_CONFIG="${out}" \
    SYSTEM_CONFIG="${cfg}" \
    ROMS_DIR="${dir}/roms" \
    BEZEL_DIR="${dir}/bezels" \
    bash "${SETSETTINGS}" "${platform}" "${rom}" "${core}" >"${dir}/stdout.txt" 2>"${dir}/stderr.txt"
  printf '%s\n' "${dir}"
}

expect_common() {
  local file="$1"
  local label="$2"
  # Unset videofilter writes nothing. A saved RetroArch filter stays.
  if grep -q '^video_filter[[:space:]]*=' "${file}"; then
    fail "${label} wrote video_filter when no launcher filter was chosen"
  fi
  if grep -q 'filters/.*/video/$' "${file}" || grep -q 'filters/.*/video/"' "${file}"; then
    fail "${label} video_filter is a directory"
  fi
  if grep -q '^false =' "${file}"; then
    fail "${label} wrote false ="
  fi
  assert_eq "$(append_value ai_service_enable "${file}")" "false" "${label} ai service off"
  assert_eq "$(append_value config_save_on_exit "${file}")" "false" "${label} config save"
  assert_eq "$(append_value gamemode_enable "${file}")" "false" "${label} gamemode"
  assert_eq "$(append_value video_shader_enable "${file}")" "true" "${label} shader on"
  assert_eq "$(append_value video_shader "${file}")" "crt/zfast-crt-hdmask.slangp" "${label} shader"
  assert_eq "$(append_value savestate_auto_load "${file}")" "true" "${label} autoload"
  assert_eq "$(append_value savestate_auto_save "${file}")" "true" "${label} autosave"
}

cp "${TEMPLATE}" "${WORK}/system.cfg"
NES_ROM="${WORK}/roms/Kirby's Adventure (USA) (Rev 1).nes"
PSX_ROM="${WORK}/roms/Final Fantasy VII (USA) (Disc 1).chd"
mkdir -p "${WORK}/roms"
: > "${NES_ROM}"
: > "${PSX_ROM}"

nes_dir="$(launch_setsettings nes "${NES_ROM}" nestopia "${WORK}/system.cfg")"
psx_dir="$(launch_setsettings psx "${PSX_ROM}" pcsx_rearmed "${WORK}/system.cfg")"
expect_common "${nes_dir}/append.cfg" "nes"
expect_common "${psx_dir}/append.cfg" "psx"
assert_eq "$(append_value rewind_enable "${nes_dir}/append.cfg")" "true" "nes rewind"
assert_eq "$(append_value rewind_granularity "${nes_dir}/append.cfg")" "2" "nes rewind step"
assert_eq "$(append_value audio_rewind_mute "${nes_dir}/append.cfg")" "true" "nes rewind mute"
assert_eq "$(append_value rewind_enable "${psx_dir}/append.cfg")" "false" "psx rewind stays off"
if grep -q '/32bit/video/' "${psx_dir}/append.cfg"; then
  fail "unset psx filter still wrote the 32-bit directory"
fi
if grep -q '/64bit/video/' "${nes_dir}/append.cfg"; then
  fail "unset nes filter still wrote the 64-bit directory"
fi
grep -q -- '--set-shader /tmp/shaders/crt/zfast-crt-hdmask.slangp' "${nes_dir}/stdout.txt" || fail "nes shader command"
grep -q -- '--set-shader /tmp/shaders/crt/zfast-crt-hdmask.slangp' "${psx_dir}/stdout.txt" || fail "psx shader command"

# A chosen filter still becomes a file path. pcsx_rearmed is the aarch64
# core, so PlayStation uses the 64-bit filter directory too.
cp "${TEMPLATE}" "${WORK}/filter.cfg"
printf '%s\n' 'nes.videofilter=Normal2x' 'psx.videofilter=Scanline' >> "${WORK}/filter.cfg"
nes_f="$(launch_setsettings nes "${NES_ROM}" nestopia "${WORK}/filter.cfg")"
psx_f="$(launch_setsettings psx "${PSX_ROM}" pcsx_rearmed "${WORK}/filter.cfg")"
assert_eq "$(append_value video_filter "${nes_f}/append.cfg")" \
  "/usr/share/retroarch/filters/64bit/video/Normal2x" "nes filter file"
assert_eq "$(append_value video_filter "${psx_f}/append.cfg")" \
  "/usr/share/retroarch/filters/64bit/video/Scanline" "psx filter file"
assert_eq "$(append_value video_filter_dir "${nes_f}/append.cfg")" \
  "/usr/share/retroarch/filters/64bit/video/" "nes filter dir"
assert_eq "$(append_value audio_filter_dir "${psx_f}/append.cfg")" \
  "/usr/share/retroarch/filters/64bit/audio" "psx audio filter dir"

# Unset videofilter must leave the saved filter keys in retroarch.cfg.
# Other launch keys, such as the shader and core paths, still update.
UNSET_DIR="${WORK}/unset-filter"
mkdir -p "${UNSET_DIR}/roms/savestates"
cp "${RACFG}" "${UNSET_DIR}/retroarch.cfg"
sed -i 's|^video_filter = .*|video_filter = "/usr/share/retroarch/filters/64bit/video/Normal2x"|' \
  "${UNSET_DIR}/retroarch.cfg"
J_CONF="${WORK}/system.cfg" \
  UI_SERVICE="sway.service onion-launcher.service" \
  QUIRK_DEVICE="dry-run" \
  RETROARCH_PATH="${UNSET_DIR}" \
  TMP_CONFIG="${UNSET_DIR}/append.cfg" \
  SYSTEM_CONFIG="${WORK}/system.cfg" \
  ROMS_DIR="${UNSET_DIR}/roms" \
  BEZEL_DIR="${UNSET_DIR}/bezels" \
  bash "${SETSETTINGS}" nes "${NES_ROM}" nestopia >"${UNSET_DIR}/stdout.txt"
if grep -q '^video_filter[[:space:]]*=' "${UNSET_DIR}/append.cfg"; then
  fail "unset filter wrote video_filter to the append config"
fi
grep -q '^video_filter_dir = "/usr/share/retroarch/filters/64bit/video"$' \
  "${UNSET_DIR}/retroarch.cfg" || fail "unset filter lost video_filter_dir"
grep -q '^audio_filter_dir = "/usr/share/retroarch/filters/64bit/audio"$' \
  "${UNSET_DIR}/retroarch.cfg" || fail "unset filter lost audio_filter_dir"
grep -q '^video_filter = "/usr/share/retroarch/filters/64bit/video/Normal2x"$' \
  "${UNSET_DIR}/retroarch.cfg" || fail "unset filter lost the saved RetroArch filter"

# A chosen launcher filter overrides the launch and still leaves the
# saved retroarch.cfg keys in place.
cp "${RACFG}" "${UNSET_DIR}/retroarch.cfg"
sed -i 's|^video_filter = .*|video_filter = "/usr/share/retroarch/filters/64bit/video/Normal2x"|' \
  "${UNSET_DIR}/retroarch.cfg"
J_CONF="${WORK}/filter.cfg" \
  UI_SERVICE="sway.service onion-launcher.service" \
  QUIRK_DEVICE="dry-run" \
  RETROARCH_PATH="${UNSET_DIR}" \
  TMP_CONFIG="${UNSET_DIR}/append-chosen.cfg" \
  SYSTEM_CONFIG="${WORK}/filter.cfg" \
  ROMS_DIR="${UNSET_DIR}/roms" \
  BEZEL_DIR="${UNSET_DIR}/bezels" \
  bash "${SETSETTINGS}" nes "${NES_ROM}" nestopia >"${UNSET_DIR}/stdout-chosen.txt"
grep -q '^video_filter = "/usr/share/retroarch/filters/64bit/video/Normal2x"$' \
  "${UNSET_DIR}/retroarch.cfg" || fail "chosen filter deleted the saved RetroArch filter"
grep -q '^video_filter_dir = "/usr/share/retroarch/filters/64bit/video"$' \
  "${UNSET_DIR}/retroarch.cfg" || fail "chosen filter deleted video_filter_dir"

# clear_setting matches the whole key. Clearing video_filter must keep
# video_filter_dir.
ANCHOR="${WORK}/anchor.cfg"
cat > "${ANCHOR}" << 'EOF'
video_filter = "Normal2x"
video_filter_dir = "/usr/share/retroarch/filters/64bit/video"
EOF
# Load only the two helpers. setsettings.sh itself launches a game.
eval "$(sed -n '/^function clear_setting()/,/^}/p; /^function flush_settings()/,/^}/p' "${SETSETTINGS}")"
log() { :; }
RETROARCH_CONFIG="${ANCHOR}"
TMP_CONFIG="${WORK}/anchor-append.cfg"
: > "${TMP_CONFIG}"
clear_setting video_filter
flush_settings
if grep -q '^video_filter[[:space:]]*=' "${ANCHOR}"; then
  fail "anchored clear left video_filter"
fi
grep -q '^video_filter_dir = "/usr/share/retroarch/filters/64bit/video"$' "${ANCHOR}" \
  || fail "clearing video_filter deleted video_filter_dir"

# Existing cards: restore a missing dir, rewrite the stock path, keep a
# custom path, and leave a second run unchanged.
POST="${REPO}/projects/Rediviva/packages/rediviva/sources/post-update"
MIG="${WORK}/migrate.cfg"
cat > "${MIG}" << 'EOF'
audio_filter_dir = "~/.config/retroarch/filters/audio"
video_filter = ""
EOF
bash "${POST}" --migrate-filters "${MIG}"
grep -q '^video_filter_dir = "/usr/share/retroarch/filters/64bit/video"$' "${MIG}" \
  || fail "migration did not restore missing video_filter_dir"
grep -q '^audio_filter_dir = "/usr/share/retroarch/filters/64bit/audio"$' "${MIG}" \
  || fail "migration did not rewrite the stock audio_filter_dir"
cp "${MIG}" "${WORK}/migrate-once.cfg"
bash "${POST}" --migrate-filters "${MIG}"
cmp "${WORK}/migrate-once.cfg" "${MIG}" || fail "migration rerun was not a no-op"

STOCK="${WORK}/migrate-stock.cfg"
cat > "${STOCK}" << 'EOF'
audio_filter_dir = "~/.config/retroarch/filters/audio"
video_filter_dir = "~/.config/retroarch/filters/video"
EOF
bash "${POST}" --migrate-filters "${STOCK}"
grep -q '^video_filter_dir = "/usr/share/retroarch/filters/64bit/video"$' "${STOCK}" \
  || fail "migration did not rewrite the stock video_filter_dir"
grep -q '^audio_filter_dir = "/usr/share/retroarch/filters/64bit/audio"$' "${STOCK}" \
  || fail "migration did not rewrite the stock audio_filter_dir on the stock fixture"

CUSTOM="${WORK}/migrate-custom.cfg"
cat > "${CUSTOM}" << 'EOF'
audio_filter_dir = "/storage/filters/audio"
video_filter_dir = "/storage/filters/video"
EOF
cp "${CUSTOM}" "${WORK}/migrate-custom-before.cfg"
bash "${POST}" --migrate-filters "${CUSTOM}"
cmp "${WORK}/migrate-custom-before.cfg" "${CUSTOM}" || fail "migration rewrote a custom filter dir"

# An explicit service choice still turns the translator on.
cp "${TEMPLATE}" "${WORK}/ai.cfg"
printf '%s\n' 'global.ai_service_enabled=1' >> "${WORK}/ai.cfg"
ai_dir="$(launch_setsettings nes "${NES_ROM}" nestopia "${WORK}/ai.cfg")"
assert_eq "$(append_value ai_service_enable "${ai_dir}/append.cfg")" "true" "explicit ai service"

# One setsettings run under strace: awk should not be the settings reader.
mkdir -p "${WORK}/strace-ra" "${WORK}/strace-roms/savestates"
cp "${RACFG}" "${WORK}/strace-ra/retroarch.cfg"
strace -f -e trace=execve -o "${WORK}/ss.strace" \
  env J_CONF="${WORK}/system.cfg" \
    UI_SERVICE="sway.service onion-launcher.service" \
    QUIRK_DEVICE="dry-run" \
    RETROARCH_PATH="${WORK}/strace-ra" \
    TMP_CONFIG="${WORK}/strace-append.cfg" \
    SYSTEM_CONFIG="${WORK}/system.cfg" \
    ROMS_DIR="${WORK}/strace-roms" \
    BEZEL_DIR="${WORK}/strace-bezels" \
  bash "${SETSETTINGS}" nes "${NES_ROM}" nestopia >"${WORK}/strace-ss.out"
AWK_EXECS="$(grep -c 'execve("/usr/bin/awk"' "${WORK}/ss.strace" || true)"
SYNC_EXECS="$(grep -c 'execve("/usr/bin/sync"' "${WORK}/ss.strace" || true)"
echo "setsettings execs on this VM: awk ${AWK_EXECS}, sync ${SYNC_EXECS}"
if [ "${AWK_EXECS}" -gt 5 ]; then
  fail "setsettings still execs awk ${AWK_EXECS} times"
fi
assert_eq "${SYNC_EXECS}" "0" "setsettings sync"

# Full runemu, stub retroarch, session variables already exported.
STUB="${WORK}/retroarch"
cat > "${STUB}" << 'EOF'
#!/bin/bash
printf '%s\n' "$*" > "${STUB_LOG}"
prev=""
append=""
for arg in "$@"; do
  if [ "${prev}" = "--appendconfig" ]; then
    append="${arg}"
  fi
  prev="${arg}"
done
if [ -n "${append}" ] && [ -f "${append}" ]; then
  cp "${append}" "${STUB_APPEND}"
fi
exit 0
EOF
chmod +x "${STUB}"

run_emu() {
  local platform="$1"
  local rom="$2"
  local core="$3"
  local trace="$4"
  local dir="${WORK}/emu-${platform}"
  mkdir -p "${dir}"
  cp "${RACFG}" "${dir}/retroarch.cfg"
  export J_CONF="${WORK}/system.cfg"
  export UI_SERVICE="sway.service onion-launcher.service"
  export QUIRK_DEVICE="dry-run"
  export RETROARCH_PATH="${dir}"
  export RETROARCH_BIN="${STUB}"
  export REDIVIVA_LOG_DIR="${dir}"
  export ROMS_DIR="${WORK}/emu-roms"
  export BEZEL_DIR="${WORK}/emu-bezels"
  export STUB_LOG="${dir}/stub.args"
  export STUB_APPEND="${dir}/stub.append"
  mkdir -p "${WORK}/emu-roms/savestates" "${WORK}/emu-bezels"
  rm -f /tmp/.retroarch.cfg
  if [ -n "${trace}" ]; then
    bash -x "${RUNEMU}" "${rom}" "-P${platform}" "--core=${core}" --emulator=retroarch \
      >"${dir}/stdout.txt" 2>"${trace}"
  else
    bash "${RUNEMU}" "${rom}" "-P${platform}" "--core=${core}" --emulator=retroarch \
      >"${dir}/stdout.txt" 2>"${dir}/stderr.txt"
  fi
  printf '%s\n' "${dir}"
}

nes_emu="$(run_emu nes "${NES_ROM}" nestopia "${WORK}/nes.trace")"
psx_emu="$(run_emu psx "${PSX_ROM}" pcsx_rearmed "")"
expect_common "${nes_emu}/stub.append" "nes launch"
expect_common "${psx_emu}/stub.append" "psx launch"
assert_eq "$(append_value network_cmd_enable "${nes_emu}/stub.append")" "true" "nes network_cmd"
assert_eq "$(append_value network_cmd_port "${nes_emu}/stub.append")" "55355" "nes network port"
assert_eq "$(append_value network_cmd_enable "${psx_emu}/stub.append")" "true" "psx network_cmd"
assert_eq "$(append_value network_cmd_port "${psx_emu}/stub.append")" "55355" "psx network port"
assert_eq "$(append_value rewind_enable "${nes_emu}/stub.append")" "true" "nes launch rewind"
assert_eq "$(append_value rewind_enable "${psx_emu}/stub.append")" "false" "psx launch rewind"
grep -q -- '--appendconfig /tmp/.retroarch.cfg' "${nes_emu}/stub.args" || fail "nes stub append path"
grep -q 'nestopia_libretro.so' "${nes_emu}/stub.args" || fail "nes core"
grep -q 'pcsx_rearmed_libretro.so' "${psx_emu}/stub.args" || fail "psx core"
grep -q -- '--set-shader /tmp/shaders/crt/zfast-crt-hdmask.slangp' "${nes_emu}/stub.args" || fail "nes stub shader"
if grep -q 'game-guides-tool' "${WORK}/nes.trace"; then
  fail "runemu called game-guides-tool with no guide file"
fi
if grep -q '\. /etc/profile' "${WORK}/nes.trace" || grep -q ' /etc/profile$' "${WORK}/nes.trace"; then
  fail "runemu sourced /etc/profile"
fi
if grep -q 'del_setting netplay.mode' "${WORK}/nes.trace"; then
  fail "runemu deleted netplay.mode when the line was absent"
fi
if grep -E 'get_setting "?cores|rediviva_cfg_get "?cores' "${WORK}/nes.trace"; then
  fail "runemu looked up cores without big.LITTLE masks"
fi
# The cfg text itself contains cooling.profile=quiet. That shows up when
# the file is loaded. A lookup is a get_setting/rediviva_cfg_get call.
if grep -E 'get_setting "?cooling\.profile|rediviva_cfg_get "?cooling\.profile' "${WORK}/nes.trace"; then
  fail "runemu looked up cooling.profile without a fan"
fi
OSREL="$(grep -c '/etc/os-release' "${WORK}/nes.trace" || true)"
echo "runemu -x os-release reads on this VM: ${OSREL}"
echo "launch setting checks passed"
