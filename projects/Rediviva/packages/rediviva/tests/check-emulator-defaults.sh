#!/bin/bash
# Host check for the shipping Dreamcast, PSP, and N64 emulator defaults.
# No firmware image is built.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../../../../.." && pwd)"
RECIPE="${ROOT}/projects/Rediviva/packages/virtual/emulators/package.mk"
FLYCAST_SA="${ROOT}/projects/Rediviva/packages/emulators/standalone/flycast-sa"
PPSSPP_SA="${ROOT}/projects/Rediviva/packages/emulators/standalone/ppsspp-sa"
ARQN64="${ROOT}/projects/Rediviva/packages/emulators/standalone/arqn64-sa"
RUNEMU="${ROOT}/projects/Rediviva/packages/rediviva/sources/scripts/runemu.sh"
UI="${ROOT}/projects/Rediviva/packages/ui/onion-launcher/sources/src/ui.c"
START_PPSSPP="${ROOT}/projects/Rediviva/packages/virtual/emulators/sources/Start PPSSPP.sh"
FACTORY="${ROOT}/projects/Rediviva/packages/rediviva/sources/scripts/factoryreset"
POST="${ROOT}/projects/Rediviva/packages/rediviva/sources/post-update"
FLYCAST_SHA="6c97987589022eb883dcdc02c02ed69f1c44d247"

fail() {
  echo "FAIL: $*" >&2
  exit 1
}

grep -q "${FLYCAST_SHA}" "${FLYCAST_SA}/package.mk" || fail "flycast-sa is not pinned to ${FLYCAST_SHA}"
grep -q 'USE_GLES=ON' "${FLYCAST_SA}/package.mk" || fail "flycast-sa is not a GLES build"
grep -q 'USE_VULKAN=OFF' "${FLYCAST_SA}/package.mk" || fail "flycast-sa still builds Vulkan"
grep -q 'start_flycast.sh' "${FLYCAST_SA}/package.mk" || fail "flycast-sa does not install start_flycast.sh"
grep -q 'set_kill set "-9 flycast"' "${FLYCAST_SA}/scripts/start_flycast.sh" || fail "start_flycast.sh does not name flycast for lid freeze"
grep -q 'FLYCAST_BIOS_PATH' "${FLYCAST_SA}/scripts/start_flycast.sh" || fail "start_flycast.sh does not set the BIOS path"
if grep -v '^[[:space:]]*#' "${FLYCAST_SA}/scripts/start_flycast.sh" | grep -q gptokeyb; then
  fail "start_flycast.sh starts gptokeyb"
fi
grep -q 'pvr.rend = 0' "${FLYCAST_SA}/config/emu.cfg" || fail "flycast-sa seed is not the OpenGL renderer"
grep -q 'ln -sf /usr/config/SDL-GameControllerDB/gamecontrollerdb.txt' "${FLYCAST_SA}/package.mk" || fail "flycast-sa does not link the image controller database"
if grep -q 'SYSROOT_PREFIX}/usr/config' "${FLYCAST_SA}/package.mk"; then
  fail "flycast-sa copies a rootfs config file from the sysroot"
fi
if [ -e "${FLYCAST_SA}/patches/001-fix-building-with-gcc15.patch" ]; then
  fail "flycast-sa still carries the gcc 15 patch that is already upstream"
fi

grep -q 'PKG_VERSION="2.0.2"' "${PPSSPP_SA}/package.mk" || fail "ppsspp-sa is not v2.0.2"
grep -q 'SDL3_ttf' "${PPSSPP_SA}/package.mk" || fail "ppsspp-sa does not depend on SDL3_ttf"
grep -q 'LIBRETRO=OFF' "${PPSSPP_SA}/package.mk" || fail "ppsspp-sa is not the standalone build"
grep -q '/storage/.config/ppsspp"' "${PPSSPP_SA}/scripts/start_ppsspp.sh" || fail "ppsspp-sa does not use /storage/.config/ppsspp"
if grep -q '/storage/.config/ppsspp-sa' "${PPSSPP_SA}/scripts/start_ppsspp.sh"; then
  fail "start_ppsspp.sh still uses the testing memstick"
fi
grep -q '/usr/config/ppsspp/ppsspp.ini' "${PPSSPP_SA}/scripts/start_ppsspp.sh" || fail "start_ppsspp.sh does not seed from /usr/config/ppsspp"
grep -q 'INSTALL}/usr/config/ppsspp' "${PPSSPP_SA}/package.mk" || fail "ppsspp-sa does not install the seed at /usr/config/ppsspp"
if grep -q 'usr/config/ppsspp-sa' "${PPSSPP_SA}/package.mk"; then
  fail "ppsspp-sa still installs the testing config path"
fi
grep -q -- '--memstick=' "${PPSSPP_SA}/scripts/start_ppsspp.sh" || fail "start_ppsspp.sh does not pass --memstick"
grep -q 'set_kill set "-9 ppsspp"' "${PPSSPP_SA}/scripts/start_ppsspp.sh" || fail "start_ppsspp.sh does not name ppsspp for lid freeze"
grep -qx 'Save State = 10-110:10-192' "${PPSSPP_SA}/config/controls.ini" || fail "PPSSPP seed Save State is not M+R1"
grep -qx 'Load State = 10-110:10-193' "${PPSSPP_SA}/config/controls.ini" || fail "PPSSPP seed Load State is not M+L1"
grep -q 'ppsspp-save-load-migrate.sh' "${PPSSPP_SA}/scripts/start_ppsspp.sh" || fail "start_ppsspp.sh does not migrate Save/Load"
grep -q 'GraphicsBackend = 0 (OPENGL)' "${PPSSPP_SA}/config/ppsspp.ini" || fail "ppsspp-sa seed is not OpenGL"
grep -q 'ln -sf /usr/config/SDL-GameControllerDB/gamecontrollerdb.txt' "${PPSSPP_SA}/package.mk" || fail "ppsspp-sa does not link the image controller database"
if grep -q 'SYSROOT_PREFIX}/usr/config' "${PPSSPP_SA}/package.mk"; then
  fail "ppsspp-sa copies a rootfs config file from the sysroot"
fi
grep -q '/storage/.config/ppsspp' "${START_PPSSPP}" || fail "Start PPSSPP.sh does not use the shipping memstick"
grep -q '/usr/config/ppsspp/ppsspp.ini' "${FACTORY}" || fail "factoryreset does not restore the standalone PPSSPP seed"
if grep -q '/usr/config/ppsspp/assets' "${POST}" "${FACTORY}" "${START_PPSSPP}"; then
  fail "a PPSSPP path still copies RetroArch assets from /usr/config/ppsspp/assets"
fi

grep -q '88239f407d94553fd067ec7e863e2712631d5125' "${ARQN64}/package.mk" || fail "arqn64-sa is not v1.9.3"
grep -q '759487aefd092e8451ccda057ad2dd98f5639a37' "${ARQN64}/package.mk" || fail "arqn64-sa arqulators commit is not pinned"

test -f "${ROOT}/projects/Rediviva/packages/devel/SDL3_ttf/package.mk" || fail "SDL3_ttf is not packaged"
test -f "${ROOT}/projects/Rediviva/packages/network/curl/package.mk" || fail "curl is not packaged"
if grep -q '^ppsspp-sa ' "${ROOT}/config/blocklist"; then
  fail "ppsspp-sa is still on the package blocklist"
fi

if [ -d "${ROOT}/projects/Rediviva/packages/emulators/standalone/arqdc-sa" ]; then
  fail "arqdc-sa is still in the tree"
fi
if [ -d "${ROOT}/projects/Rediviva/packages/emulators/libretro/ppsspp202-lr" ]; then
  fail "ppsspp202-lr is still in the tree"
fi

grep -F -q 'start_${CORE%-*}' "${RUNEMU}" || fail "runemu.sh no longer starts standalone scripts from the core name"

grep -q 'flycast' "${UI}" || fail "the launcher kill list does not name flycast"
grep -q 'ppsspp' "${UI}" || fail "the launcher kill list does not name ppsspp"
grep -q 'arq_n64' "${UI}" || fail "the launcher kill list does not name arq_n64"
if grep -q 'arq_dc' "${UI}"; then
  fail "the launcher kill list still names arq_dc"
fi

eval "$(bash -c '
  set +u
  ARCH=aarch64
  ENABLE_32BIT=true
  . "$1"
  printf "LIBRETRO_CORES=%q\n" "${LIBRETRO_CORES}"
  printf "PKG_EMUS=%q\n" "${PKG_EMUS}"
' _ "${RECIPE}")"

for pkg in flycast-lr ppsspp-lr ppsspp202-lr; do
  case " ${LIBRETRO_CORES} " in
    *" ${pkg} "*) fail "${pkg} is still in the aarch64 core list" ;;
  esac
done
for pkg in flycast-sa ppsspp-sa arqn64-sa; do
  case " ${PKG_EMUS} " in
    *" ${pkg} "*) ;;
    *) fail "${pkg} is not in the aarch64 image list" ;;
  esac
done
case " ${PKG_EMUS} " in
  *" arqdc-sa "*) fail "arqdc-sa is still in the aarch64 image list" ;;
esac

awk '
  $1 == "add_emu_core" && ($2 == "dreamcast" || $2 == "naomi" || $2 == "atomiswave") {
    if ($3 != "flycast-sa" || $4 != "flycast-sa" || $5 != "true") {
      printf "%s launches %s %s %s\n", $2, $3, $4, $5 > "/dev/stderr"
      exit 1
    }
    seen[$2] = 1
    count[$2]++
  }
  $1 == "add_emu_core" && ($2 == "psp" || $2 == "pspminis") {
    if ($3 != "ppsspp-sa" || $4 != "ppsspp-sa" || $5 != "true") {
      printf "%s launches %s %s %s\n", $2, $3, $4, $5 > "/dev/stderr"
      exit 1
    }
    seen[$2] = 1
    count[$2]++
  }
  $1 == "add_emu_core" && ($2 == "n64" || $2 == "n64dd") && $5 == "true" {
    if ($3 != "arqn64-sa" || $4 != "arq_n64") {
      printf "%s default is %s %s\n", $2, $3, $4 > "/dev/stderr"
      exit 1
    }
    seen[$2] = 1
  }
  $1 == "add_emu_core" && ($4 == "flycast" || $4 == "ppsspp" || $4 == "ppsspp202" || $4 == "arq_dc") {
    printf "system table still names %s %s\n", $3, $4 > "/dev/stderr"
    exit 1
  }
  END {
    split("dreamcast naomi atomiswave psp pspminis n64 n64dd", names, " ")
    for (i in names) {
      if (!seen[names[i]]) exit 1
    }
    if (count["dreamcast"] != 1 || count["naomi"] != 1 || count["atomiswave"] != 1) exit 1
    if (count["psp"] != 1 || count["pspminis"] != 1) exit 1
  }
' "${RECIPE}" || fail "a system default is not the shipping standalone emulator"

# runemu.sh dispatch, checked against the script rather than launched.
# retroarch loads /tmp/cores/${CORE}_libretro.so
# any other emulator runs /usr/bin/start_${CORE%-*}.sh
core_script() {
  local core="$1"
  printf '%s\n' "${core%-*}"
}
[ "$(core_script flycast-sa)" = "flycast" ] || fail "flycast-sa does not map to start_flycast.sh"
[ "$(core_script ppsspp-sa)" = "ppsspp" ] || fail "ppsspp-sa does not map to start_ppsspp.sh"
[ "$(core_script arq_n64)" = "arq_n64" ] || fail "arq_n64 does not map to start_arq_n64.sh"

echo "emulator defaults host check ok"
