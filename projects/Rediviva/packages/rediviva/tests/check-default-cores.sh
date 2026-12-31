#!/bin/bash
# Host check: every H700 system core, default or alternate, names a core
# the aarch64 image actually builds. A package.mk that is still in the
# tree but is not on the emulator package list does not count.
# Also checks the fresh RetroArch template. No firmware image is built.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../../../../.." && pwd)"
RECIPE="${ROOT}/projects/Rediviva/packages/virtual/emulators/package.mk"
LIBRETRO="${ROOT}/projects/Rediviva/packages/emulators/libretro"
RUNEMU="${ROOT}/projects/Rediviva/packages/rediviva/sources/scripts/runemu.sh"
COREINFO="${LIBRETRO}/core-info/package.mk"
PCSX="${LIBRETRO}/pcsx_rearmed-lr/package.mk"
TEMPLATE="${ROOT}/projects/Rediviva/packages/rediviva/config/system/configs/system.cfg"
RACFG="${ROOT}/projects/Rediviva/packages/emulators/libretro/retroarch/sources/H700/retroarch.cfg"
DEFAULTS="${ROOT}/projects/Rediviva/packages/rediviva/sources/scripts/display-defaults.sh"

fail() {
  echo "FAIL: $*" >&2
  exit 1
}

if grep -n 'pcsx_rearmed32' "${RECIPE}" "${RUNEMU}" "${COREINFO}" "${PCSX}" >/dev/null; then
  grep -n 'pcsx_rearmed32' "${RECIPE}" "${RUNEMU}" "${COREINFO}" "${PCSX}" >&2
  fail "pcsx_rearmed32 is still referenced"
fi

# The H700 image is aarch64 and builds the 32-bit helper list too.
eval "$(bash -c '
  set +u
  ARCH=aarch64
  ENABLE_32BIT=true
  . "$1"
  printf "LIBRETRO_CORES=%q\n" "${LIBRETRO_CORES}"
  printf "PKG_EMUS=%q\n" "${PKG_EMUS}"
  printf "EMUS_32BIT=%q\n" "${EMUS_32BIT}"
' _ "${RECIPE}")"

# .so names copied by a package that this image builds.
# A .so that is copied only in an ARCH=arm branch does not count.
SOS=()
for pkg in ${LIBRETRO_CORES} ${EMUS_32BIT}; do
  mk="${LIBRETRO}/${pkg}/package.mk"
  [ -f "${mk}" ] || continue
  while IFS= read -r so; do
    [ -n "${so}" ] && SOS+=("${so}")
  done < <(awk '
    FNR == 1 { arm = 0 }
    /^[[:space:]]*arm\)/ {
      if ($0 !~ /;;/)
        arm = 1
      next
    }
    arm && /^[[:space:]]*;;/ { arm = 0; next }
    arm { next }
    /^[[:space:]]*esac/ { arm = 0 }
    {
      line = $0
      while (match(line, /[A-Za-z0-9_+-]+_libretro\.so/)) {
        print substr(line, RSTART, RLENGTH)
        line = substr(line, RSTART + RLENGTH)
      }
      # fake08 copies fake08_libretro.{so,info}
      line = $0
      while (match(line, /[A-Za-z0-9_+-]+_libretro\.\{so/)) {
        print substr(line, RSTART, RLENGTH - 3) "so"
        line = substr(line, RSTART + RLENGTH)
      }
    }
  ' "${mk}")
done

have_so() {
  local name="$1"
  local so
  for so in "${SOS[@]}"; do
    [ "${so}" = "${name}" ] && return 0
  done
  return 1
}

in_emus() {
  local name="$1"
  local emu
  for emu in ${PKG_EMUS} ${EMUS_32BIT}; do
    [ "${emu}" = "${name}" ] && return 0
  done
  return 1
}

# ffmpeg is compiled into RetroArch. idtech is a folder of launch scripts.
allow() {
  case "$1" in
    ffmpeg|idtech) return 0 ;;
  esac
  return 1
}

missing=0
while read -r system emulator core flag; do
  [ -n "${core}" ] || continue
  if [ "${emulator}" != "retroarch" ]; then
    if in_emus "${emulator}"; then
      continue
    fi
    echo "${system} emulator ${emulator} is not in the image package list" >&2
    missing=1
    continue
  fi
  so="${core}_libretro.so"
  if have_so "${so}" || allow "${core}"; then
    continue
  fi
  echo "${system} core ${core} (${flag}) has no built ${so}" >&2
  missing=1
done < <(awk '
  $1 == "add_emu_core" { print $2, $3, $4, $5 }
' "${RECIPE}")

# An explicit .info copy must name a .so this image builds.
# The wildcard copy of upstream .info files is not a core assignment.
while read -r info; do
  [ -n "${info}" ] || continue
  so="${info%.info}.so"
  if have_so "${so}"; then
    continue
  fi
  echo "core info ${info} is installed without a built ${so}" >&2
  missing=1
done < <(awk '
  /_libretro\.info/ {
    dest = $0
    name = ""
    while (match(dest, /\/[A-Za-z0-9_+-]+_libretro\.info/)) {
      name = substr(dest, RSTART + 1, RLENGTH - 1)
      dest = substr(dest, RSTART + RLENGTH)
    }
    if (name != "")
      print name
  }
' "${COREINFO}" | sort -u)

cfg_value() {
  local file="$1"
  local key="$2"
  awk -v key="${key}" '
    index($0, key "=") == 1 { print substr($0, length(key) + 2); found=1; exit }
    END { if (!found) exit 1 }
  ' "${file}"
}

assert_eq() {
  local got="$1"
  local want="$2"
  local label="$3"
  if [ "${got}" != "${want}" ]; then
    echo "${label}: got [${got}] want [${want}]" >&2
    missing=1
  fi
}

assert_eq "$(cfg_value "${TEMPLATE}" global.retroarch.menu_driver)" "xmb" "menu driver"
assert_eq "$(cfg_value "${TEMPLATE}" global.incrementalsavestates)" "1" "savestate index"
assert_eq "$(cfg_value "${TEMPLATE}" global.maxincrementalsaves)" "25" "savestate keep"
assert_eq "$(cfg_value "${TEMPLATE}" global.rewind)" "0" "global rewind stays off"
assert_eq "$(cfg_value "${TEMPLATE}" global.rewindgranularity)" "2" "rewind granularity"
assert_eq "$(cfg_value "${TEMPLATE}" global.rewindaudiomute)" "true" "rewind audio mute"
assert_eq "$(cfg_value "${TEMPLATE}" nes.rewind)" "1" "nes rewind"
assert_eq "$(cfg_value "${TEMPLATE}" snes.rewind)" "1" "snes rewind"
assert_eq "$(cfg_value "${TEMPLATE}" sega32x.rewind)" "1" "32x rewind"
assert_eq "$(cfg_value "${TEMPLATE}" gb.rewind)" "1" "gb rewind"
assert_eq "$(cfg_value "${TEMPLATE}" gba.rewind)" "1" "gba rewind"
if cfg_value "${TEMPLATE}" psx.rewind >/dev/null 2>&1; then
  echo "psx.rewind is set; PS1 rewind stays off" >&2
  missing=1
fi
if cfg_value "${TEMPLATE}" n64.rewind >/dev/null 2>&1; then
  echo "n64.rewind is set; N64 rewind stays off" >&2
  missing=1
fi
if grep -q 'parallel_n64' "${TEMPLATE}"; then
  echo "system.cfg still names parallel_n64" >&2
  missing=1
fi

ra_value() {
  local key="$1"
  awk -v key="${key}" '
    $1 == key && $2 == "=" { gsub(/"/, "", $3); print $3; found=1; exit }
    END { if (!found) exit 1 }
  ' "${RACFG}"
}

assert_eq "$(ra_value menu_driver)" "xmb" "retroarch menu_driver"
assert_eq "$(ra_value audio_fastforward_mute)" "true" "fast-forward mute"
assert_eq "$(ra_value audio_rewind_mute)" "true" "rewind mute"
assert_eq "$(ra_value savestate_auto_index)" "true" "retroarch savestate index"
assert_eq "$(ra_value savestate_max_keep)" "25" "retroarch savestate keep"
assert_eq "$(ra_value rewind_enable)" "false" "global rewind_enable stays off"
assert_eq "$(ra_value video_filter)" "" "default video filter stays empty"
assert_eq "$(ra_value video_filter_dir)" "/usr/share/retroarch/filters/64bit/video" "video filter dir"
assert_eq "$(ra_value audio_filter_dir)" "/usr/share/retroarch/filters/64bit/audio" "audio filter dir"
if [ -e "${ROOT}/projects/Rediviva/packages/emulators/libretro/retroarch/sources/H700/retroarch64bit-append.cfg" ]; then
  echo "retroarch64bit-append.cfg is still in the H700 RetroArch sources" >&2
  missing=1
fi
assert_eq "$(ra_value rewind_granularity)" "2" "retroarch rewind granularity"
assert_eq "$(ra_value rewind_buffer_size)" "20971520" "rewind buffer stays 20 MB"

# An existing card keeps values it already saved. display-defaults.sh is
# what an upgrade runs, and it must not replace these keys.
WORK="$(mktemp -d)"
trap 'rm -rf "${WORK}"' EXIT
cat > "${WORK}/system.cfg" <<'EOF'
global.retroarch.menu_driver=ozone
global.incrementalsavestates=0
global.rewind=0
nes.rewind=0
nes.integerscale=0
EOF
bash "${DEFAULTS}" "${WORK}/system.cfg" >/dev/null
assert_eq "$(cfg_value "${WORK}/system.cfg" global.retroarch.menu_driver)" "ozone" "saved menu driver"
assert_eq "$(cfg_value "${WORK}/system.cfg" global.incrementalsavestates)" "0" "saved savestate index"
assert_eq "$(cfg_value "${WORK}/system.cfg" global.rewind)" "0" "saved global rewind"
assert_eq "$(cfg_value "${WORK}/system.cfg" nes.rewind)" "0" "saved nes rewind"
if cfg_value "${WORK}/system.cfg" global.maxincrementalsaves >/dev/null 2>&1; then
  echo "upgrade added maxincrementalsaves onto a card that did not have it" >&2
  missing=1
fi

# Dropped systems must not stay on the emulator list. vice-lr stays so
# C64 can still load vice_x64. Flycast, PPSSPP, arqN64, DSperate, PrBoom,
# lib32, and box86 stay because those systems and PortMaster still need them.
DROPPED_CORES="mame-lr 81-lr b2-lr bk-lr beetle-pcfx-lr freej2me-lr minivmac-lr \
               mojozork-lr mu-lr np2kai-lr opera-lr px68k-lr quasi88-lr \
               same_cdi-lr theodore-lr virtualjaguar-lr xmil-lr"
for core in ${DROPPED_CORES}; do
  if in_emus "${core}" || [[ " ${LIBRETRO_CORES} " == *" ${core} "* ]]; then
    echo "${core} is still on the emulator package list" >&2
    missing=1
  fi
done

DROPPED_SYSTEMS="gp32 bbcmicro bk zx81 x1 pc-8800 pc-9800 moto zmachine \
                 macintosh palm j2me x68000 cdi 3do atarijaguar pcfx mplayer \
                 pet vic20 c128 c16 gbh gbch gbah ggh gamegearh nesh snesh \
                 genh megadriveh"
for system in ${DROPPED_SYSTEMS}; do
  if grep -qE "^[[:space:]]*add_es_system[[:space:]]+${system}([[:space:]]|$)" "${RECIPE}"; then
    echo "${system} is still an add_es_system entry" >&2
    missing=1
  fi
  if [ -f "${ROOT}/config/emulators/${system}.conf" ]; then
    echo "config/emulators/${system}.conf is still present" >&2
    missing=1
  fi
done

KEEP_SYSTEMS="c64 naomi atomiswave pspminis n64dd ndsiware dreamcast psp n64 nds"
for system in ${KEEP_SYSTEMS}; do
  if ! grep -qE "^[[:space:]]*add_es_system[[:space:]]+${system}([[:space:]]|$)" "${RECIPE}"; then
    echo "${system} left the emulator list" >&2
    missing=1
  fi
done

if [[ " ${LIBRETRO_CORES} " != *" vice-lr "* ]]; then
  echo "vice-lr left the core list; C64 needs vice_x64" >&2
  missing=1
fi
if ! grep -q 'vice_x64_libretro.so' "${LIBRETRO}/vice-lr/package.mk"; then
  echo "vice-lr does not install vice_x64_libretro.so" >&2
  missing=1
fi
if grep -q 'vice_xpet_libretro.so\|vice_xvic_libretro.so\|vice_x128_libretro.so\|vice_xplus4_libretro.so' \
     "${LIBRETRO}/vice-lr/package.mk"; then
  echo "vice-lr still installs a Commodore core other than vice_x64" >&2
  missing=1
fi
if ! have_so "prboom_libretro.so"; then
  echo "prboom_libretro.so is not built" >&2
  missing=1
fi
if ! in_emus "flycast-sa" || ! in_emus "ppsspp-sa" || ! in_emus "arqn64-sa" || ! in_emus "dsperate-sa"; then
  echo "a kept standalone emulator left PKG_EMUS" >&2
  missing=1
fi
if ! in_emus "box86"; then
  echo "box86 left EMUS_32BIT; PortMaster armhf ports need it" >&2
  missing=1
fi
# lib32 is the 32-bit userspace copy. The image package still pulls it
# when ENABLE_32BIT is true, which PortMaster armhf ports need.
if ! grep -q 'ENABLE_32BIT.*lib32' "${ROOT}/projects/Rediviva/packages/virtual/image/package.mk"; then
  echo "the image package no longer depends on lib32" >&2
  missing=1
fi
# Legacy PortMaster armhf ports look for these base libraries in
# /usr/lib32. virtual/arm is what the arm pass builds, and lib32 copies
# that image. Match the dependency lines, not the comments.
ARM_USERSPACE="${ROOT}/projects/Rediviva/packages/virtual/arm/package.mk"
if ! grep -E '^[[:space:]]*PKG_DEPENDS_TARGET' "${ARM_USERSPACE}" | grep -qE '(^|[[:space:]"])bzip2([[:space:]"]|$)'; then
  echo "virtual/arm no longer lists bzip2" >&2
  missing=1
fi
if ! grep -E '^[[:space:]]*PKG_DEPENDS_TARGET' "${ARM_USERSPACE}" | grep -qE '(^|[[:space:]"])xz([[:space:]"]|$)'; then
  echo "virtual/arm no longer lists xz" >&2
  missing=1
fi
# lib32 copies the arm image. It does not need retroarch as a dependency.
if grep -E '^[[:space:]]*PKG_DEPENDS_TARGET' "${ROOT}/projects/Rediviva/packages/compat/lib32/package.mk" | grep -qE '(^|[[:space:]"])retroarch([[:space:]"]|$)'; then
  echo "lib32 still depends on retroarch" >&2
  missing=1
fi

if [ "${missing}" -ne 0 ]; then
  fail "a system core is not built, or a fresh-install default is wrong"
fi

echo "default core install checks passed"
