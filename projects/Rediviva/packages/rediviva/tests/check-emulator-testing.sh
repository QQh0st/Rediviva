#!/bin/bash
# Host check for the emulator-testing image list. No firmware image is built.
# Defaults stay flycast-lr, ppsspp-lr, and arqn64-sa. The comparison
# packages are installed beside them.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../../../../.." && pwd)"
RECIPE="${ROOT}/projects/Rediviva/packages/virtual/emulators/package.mk"
FLYCAST_LR="${ROOT}/projects/Rediviva/packages/emulators/libretro/flycast-lr/package.mk"
FLYCAST_SA="${ROOT}/projects/Rediviva/packages/emulators/standalone/flycast-sa"
ARQDC="${ROOT}/projects/Rediviva/packages/emulators/standalone/arqdc-sa"
PPSSPP_LR="${ROOT}/projects/Rediviva/packages/emulators/libretro/ppsspp-lr/package.mk"
PPSSPP202="${ROOT}/projects/Rediviva/packages/emulators/libretro/ppsspp202-lr/package.mk"
PPSSPP_SA="${ROOT}/projects/Rediviva/packages/emulators/standalone/ppsspp-sa"
RUNEMU="${ROOT}/projects/Rediviva/packages/rediviva/sources/scripts/runemu.sh"
UI="${ROOT}/projects/Rediviva/packages/ui/onion-launcher/sources/src/ui.c"

fail() {
  echo "FAIL: $*" >&2
  exit 1
}

grep -q 'c3763d8fc4208dd6f8f0bc456383543b8406a8a0' "${FLYCAST_LR}" || fail "flycast-lr commit changed"
grep -q 'c3763d8fc4208dd6f8f0bc456383543b8406a8a0' "${FLYCAST_SA}/package.mk" || fail "flycast-sa is not the flycast-lr commit"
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

grep -q 'ff305640d4de2cf052f5efa151a98eb18319f84d' "${ARQDC}/package.mk" || fail "arqDC commit is not pinned"
grep -q '759487aefd092e8451ccda057ad2dd98f5639a37' "${ARQDC}/package.mk" || fail "arqDC arqulators commit is not pinned"
grep -q 'ARQ_DC_APP=ON' "${ARQDC}/package.mk" || fail "arqDC standalone app is not selected"
grep -q 'arq_dc-app' "${ARQDC}/package.mk" || fail "arqDC app target is not the build target"
grep -q 'GPL-2.0-or-later' "${ARQDC}/package.mk" || fail "arqDC license metadata is missing"
grep -q 'video_driver = 2' "${ARQDC}/config/frontend.cfg" || fail "arqDC frontend is not seeded to OpenGL"
grep -q 'bios_folder = "/storage/roms/bios"' "${ARQDC}/config/frontend.cfg" || fail "arqDC BIOS folder is not seeded"
grep -q 'dc/dc_boot.bin' "${ARQDC}/scripts/start_arq_dc.sh" "${ARQDC}/config/frontend.cfg" || fail "arqDC BIOS lookup is not documented"
grep -q 'set_kill set "-9 arq_dc"' "${ARQDC}/scripts/start_arq_dc.sh" || fail "start_arq_dc.sh does not name arq_dc for lid freeze"
grep -q 'if \[ ! -f "${CONF_DIR}/frontend.cfg" \]' "${ARQDC}/scripts/start_arq_dc.sh" || fail "arqDC frontend.cfg is not seeded only when missing"

grep -q 'v1.20.4' "${PPSSPP_LR}" || fail "ppsspp-lr is no longer v1.20.4"
grep -q 'ppsspp_libretro.so' "${PPSSPP_LR}" || fail "ppsspp-lr no longer installs ppsspp_libretro.so"
grep -q 'PKG_VERSION="2.0.2"' "${PPSSPP202}" || fail "ppsspp202-lr is not v2.0.2"
grep -q 'e3d26045861453796908c3319fef7e2ffd55ebe8af269b8dfc903f1206849462' "${PPSSPP202}" || fail "ppsspp202-lr tarball hash is not pinned"
grep -q 'ppsspp202_libretro.so' "${PPSSPP202}" || fail "ppsspp202-lr does not install ppsspp202_libretro.so"
if grep -q 'usr/lib/libretro/ppsspp_libretro.so' "${PPSSPP202}"; then
  fail "ppsspp202-lr overwrites ppsspp_libretro.so"
fi

grep -q 'PKG_VERSION="2.0.2"' "${PPSSPP_SA}/package.mk" || fail "ppsspp-sa is not v2.0.2"
grep -q 'SDL3_ttf' "${PPSSPP_SA}/package.mk" || fail "ppsspp-sa does not depend on SDL3_ttf"
grep -q 'LIBRETRO=OFF' "${PPSSPP_SA}/package.mk" || fail "ppsspp-sa is not the standalone build"
grep -q '/storage/.config/ppsspp-sa' "${PPSSPP_SA}/scripts/start_ppsspp.sh" || fail "ppsspp-sa does not use its own memstick"
grep -q -- '--memstick=' "${PPSSPP_SA}/scripts/start_ppsspp.sh" || fail "start_ppsspp.sh does not pass --memstick"
grep -q 'set_kill set "-9 ppsspp"' "${PPSSPP_SA}/scripts/start_ppsspp.sh" || fail "start_ppsspp.sh does not name ppsspp for lid freeze"
grep -q 'GraphicsBackend = OPENGL' "${PPSSPP_SA}/config/ppsspp.ini" || fail "ppsspp-sa seed is not OpenGL"
grep -q 'ln -sf /usr/config/SDL-GameControllerDB/gamecontrollerdb.txt' "${PPSSPP_SA}/package.mk" || fail "ppsspp-sa does not link the image controller database"
if grep -q 'SYSROOT_PREFIX}/usr/config' "${PPSSPP_SA}/package.mk"; then
  fail "ppsspp-sa copies a rootfs config file from the sysroot"
fi

test -f "${ROOT}/projects/Rediviva/packages/devel/SDL3_ttf/package.mk" || fail "SDL3_ttf is not packaged"
test -f "${ROOT}/projects/Rediviva/packages/network/curl/package.mk" || fail "curl is not packaged"
if grep -q '^ppsspp-sa ' "${ROOT}/config/blocklist"; then
  fail "ppsspp-sa is still on the package blocklist"
fi

grep -F -q 'start_${CORE%-*}' "${RUNEMU}" || fail "runemu.sh no longer starts standalone scripts from the core name"

grep -q 'flycast' "${UI}" || fail "the launcher kill list does not name flycast"
grep -q 'arq_dc' "${UI}" || fail "the launcher kill list does not name arq_dc"
grep -q 'arq_n64' "${UI}" || fail "the launcher kill list does not name arq_n64"

eval "$(bash -c '
  set +u
  ARCH=aarch64
  ENABLE_32BIT=true
  . "$1"
  printf "LIBRETRO_CORES=%q\n" "${LIBRETRO_CORES}"
  printf "PKG_EMUS=%q\n" "${PKG_EMUS}"
' _ "${RECIPE}")"

for pkg in ppsspp-lr ppsspp202-lr; do
  case " ${LIBRETRO_CORES} " in
    *" ${pkg} "*) ;;
    *) fail "${pkg} is not in the aarch64 core list" ;;
  esac
done
for pkg in arqn64-sa flycast-sa arqdc-sa ppsspp-sa; do
  case " ${PKG_EMUS} " in
    *" ${pkg} "*) ;;
    *) fail "${pkg} is not in the aarch64 image list" ;;
  esac
done

awk '
  $1 == "add_emu_core" && ($2 == "dreamcast" || $2 == "naomi" || $2 == "atomiswave") && $5 == "true" {
    if ($3 != "retroarch" || $4 != "flycast") {
      printf "%s default is %s %s\n", $2, $3, $4 > "/dev/stderr"
      exit 1
    }
    seen[$2] = 1
  }
  $1 == "add_emu_core" && ($2 == "psp" || $2 == "pspminis") && $5 == "true" {
    if ($3 != "retroarch" || $4 != "ppsspp") {
      printf "%s default is %s %s\n", $2, $3, $4 > "/dev/stderr"
      exit 1
    }
    seen[$2] = 1
  }
  $1 == "add_emu_core" && ($2 == "n64" || $2 == "n64dd") && $5 == "true" {
    if ($3 != "arqn64-sa" || $4 != "arq_n64") {
      printf "%s default is %s %s\n", $2, $3, $4 > "/dev/stderr"
      exit 1
    }
    seen[$2] = 1
  }
  END {
    split("dreamcast naomi atomiswave psp pspminis n64 n64dd", names, " ")
    for (i in names) {
      if (!seen[names[i]]) exit 1
    }
  }
' "${RECIPE}" || fail "a system default changed"

# runemu.sh dispatch, checked against the script rather than launched.
# retroarch loads /tmp/cores/${CORE}_libretro.so
# any other emulator runs /usr/bin/start_${CORE%-*}.sh
core_script() {
  local core="$1"
  printf '%s\n' "${core%-*}"
}
[ "$(core_script flycast-sa)" = "flycast" ] || fail "flycast-sa does not map to start_flycast.sh"
[ "$(core_script arq_dc)" = "arq_dc" ] || fail "arq_dc does not map to start_arq_dc.sh"
[ "$(core_script ppsspp-sa)" = "ppsspp" ] || fail "ppsspp-sa does not map to start_ppsspp.sh"
[ "$(core_script arq_n64)" = "arq_n64" ] || fail "arq_n64 does not map to start_arq_n64.sh"

echo "emulator testing host check ok"
