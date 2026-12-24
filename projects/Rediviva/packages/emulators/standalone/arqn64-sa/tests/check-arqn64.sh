#!/bin/bash
# Host check for the standalone arqN64 package. No firmware image is built.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../../../../../../.." && pwd)"
PKG="${ROOT}/projects/Rediviva/packages/emulators/standalone/arqn64-sa"
RECIPE="${ROOT}/projects/Rediviva/packages/virtual/emulators/package.mk"
UI="${ROOT}/projects/Rediviva/packages/ui/onion-launcher/sources/src/ui.c"
FRONT="${PKG}/config/frontend.cfg"
CORE="${PKG}/config/arq_n64.cfg"
START="${PKG}/scripts/start_arq_n64.sh"

fail() {
  echo "FAIL: $*" >&2
  exit 1
}

need() {
  local file="$1"
  local key="$2"
  local value="$3"
  if ! grep -E -q "^${key} = ${value}$" "${file}"; then
    fail "${file##*/} missing ${key} = ${value}"
  fi
}

need "${FRONT}" "video_driver" "2"
need "${FRONT}" "fullscreen" "true"
need "${FRONT}" "integer_scale" "false"
need "${FRONT}" "stretch" "false"
need "${FRONT}" "vsync" "true"
need "${FRONT}" "filter" "0"
need "${FRONT}" "rewind" "false"
need "${FRONT}" "quit_twice" "true"
need "${FRONT}" "quit_hold" "0"
need "${FRONT}" "hotkeypad" "5"
need "${FRONT}" "hotkeypad_0" "3"
need "${FRONT}" "hotkeypad_8" "1"
need "${FRONT}" "hotkeypad_12" "6"
need "${FRONT}" "hotkeypad_13" "2"
need "${FRONT}" "swap_face_buttons" "false"
need "${FRONT}" "pad_layout" "2"
need "${FRONT}" "pad_0" "1"
need "${FRONT}" "pad_1" "0"
need "${FRONT}" "show_fps" "false"

need "${CORE}" "arq_n64_accuracy" '"fle"'
need "${CORE}" "arq_n64_frameskip" '"auto"'
need "${CORE}" "arq_n64_expansion" '"auto"'
need "${CORE}" "arq_n64_renderer" '"gl"'
need "${CORE}" "arq_n64_resolution" '"1"'
need "${CORE}" "arq_n64_gl_scaling" '"fixed"'
need "${CORE}" "arq_n64_widescreen" '"disabled"'
need "${CORE}" "arq_n64_vi_filters" '"auto"'
need "${CORE}" "arq_n64_gl_filter" '"console"'
need "${CORE}" "arq_n64_gl_msaa" '"off"'
need "${CORE}" "arq_n64_gl_seal" '"disabled"'
need "${CORE}" "arq_n64_gl_shaders" '"fast"'
need "${CORE}" "arq_n64_gl_fb_effects" '"fast"'
need "${CORE}" "arq_n64_gl_precompile" '"enabled"'
need "${CORE}" "arq_n64_gl_coverage" '"disabled"'
need "${CORE}" "arq_n64_rsp_thread" '"enabled"'
need "${CORE}" "arq_n64_stick_deadzone" '"15"'
need "${CORE}" "arq_n64_swap_hotkeys" '"disabled"'
need "${CORE}" "arq_n64_pak2" '"none"'
need "${CORE}" "arq_n64_pak3" '"none"'
need "${CORE}" "arq_n64_pak4" '"none"'

grep -q '88239f407d94553fd067ec7e863e2712631d5125' "${PKG}/package.mk" || fail "arqN64 commit is not pinned"
grep -q '759487aefd092e8451ccda057ad2dd98f5639a37' "${PKG}/package.mk" || fail "arqulators commit is not pinned"
grep -q '669cfd0c2067ad6ef12d45dee5e723d3e371c5e0e19a5d67ed3a21e29b8d654e' "${PKG}/package.mk" || fail "arqN64 archive hash is not pinned"
grep -q '87c53578512ec281c339fd686e4114a9dcbd53dd55ecbc3577a994c14cc2dea5' "${PKG}/package.mk" || fail "arqulators archive hash is not pinned"
grep -q 'ARQ_N64_APP=ON' "${PKG}/package.mk" || fail "the standalone app is not selected"
grep -q 'arq_n64-app' "${PKG}/package.mk" || fail "the app target is not the build target"
grep -q '64DD_IPL' "${PKG}/package.mk" "${START}" "${FRONT}" "${CORE}" && fail "a 64DD IPL is referenced" || true
if find "${PKG}" -iname '*ipl*' -o -iname '*bios*' | grep -q .; then
  fail "the package tree contains a BIOS or IPL file"
fi

# Seed only a missing file. Do not pass a flag that overrides a later edit.
grep -q 'if \[ ! -f "${CONF_DIR}/frontend.cfg" \]' "${START}" || fail "frontend.cfg is not seeded only when missing"
grep -q 'if \[ ! -f "${CONF_DIR}/arq_n64.cfg" \]' "${START}" || fail "arq_n64.cfg is not seeded only when missing"
if grep -v '^[[:space:]]*#' "${START}" | grep -q -- '--fullscreen'; then
  fail "the launch script forces fullscreen"
fi
grep -q 'set_kill set "-9 arq_n64"' "${START}" || fail "the launch script does not name arq_n64 for lid freeze"
grep -q 'export SDL_GAMECONTROLLERCONFIG_FILE=""' "${START}" || fail "the launch script does not clear the shared controller database"
grep -q 'a:b0,b:b1,x:b2,y:b3' "${START}" || fail "the launch script does not map H700 face buttons by position"

grep -q 'arq_n64' "${UI}" || fail "the launcher kill list does not name arq_n64"

eval "$(bash -c '
  set +u
  ARCH=aarch64
  ENABLE_32BIT=true
  . "$1"
  printf "LIBRETRO_CORES=%q\n" "${LIBRETRO_CORES}"
  printf "PKG_EMUS=%q\n" "${PKG_EMUS}"
' _ "${RECIPE}")"

case " ${PKG_EMUS} " in
  *" arqn64-sa "*) ;;
  *) fail "arqn64-sa is not in the aarch64 image list" ;;
esac
case " ${LIBRETRO_CORES} " in
  *" mupen64plus-nx-lr "*) fail "mupen64plus-nx-lr is still in the image list" ;;
esac

awk '
  $1 == "add_emu_core" && ($2 == "n64" || $2 == "n64dd") {
    if ($3 != "arqn64-sa" || $4 != "arq_n64" || $5 != "true") {
      printf "%s launches %s %s %s\n", $2, $3, $4, $5 > "/dev/stderr"
      exit 1
    }
    seen[$2] = 1
  }
  END {
    if (!seen["n64"] || !seen["n64dd"]) exit 1
  }
' "${RECIPE}" || fail "n64 or n64dd does not launch arqn64-sa arq_n64"

if awk '$1 == "add_emu_core" && ($2 == "n64" || $2 == "n64dd") && $4 == "mupen64plus_next"' "${RECIPE}" | grep -q .; then
  fail "mupen64plus_next is still assigned"
fi

echo "arqn64 host check ok"
