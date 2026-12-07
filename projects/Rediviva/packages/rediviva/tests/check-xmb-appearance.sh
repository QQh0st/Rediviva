#!/bin/bash
# Host check: the H700 RetroArch template ships these four XMB defaults.
# No firmware image is built.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../../../../.." && pwd)"
RACFG="${ROOT}/projects/Rediviva/packages/emulators/libretro/retroarch/sources/H700/retroarch.cfg"

fail() {
  echo "FAIL: $*" >&2
  exit 1
}

if [ ! -f "${RACFG}" ]; then
  fail "missing H700 retroarch.cfg"
fi

# RetroArch keeps the first assignment of a key. Exactly one is required.
require_one() {
  local key="$1"
  local count
  count="$(awk -v key="${key}" '$1 == key && $2 == "=" { n++ } END { print n + 0 }' "${RACFG}")"
  if [ "${count}" != "1" ]; then
    fail "${key} appears ${count} times in the H700 retroarch.cfg"
  fi
}

ra_value() {
  local key="$1"
  awk -v key="${key}" '
    $1 == key && $2 == "=" { gsub(/"/, "", $3); print $3; exit }
  ' "${RACFG}"
}

assert_eq() {
  local got="$1"
  local want="$2"
  local label="$3"
  if [ "${got}" != "${want}" ]; then
    fail "${label}: got [${got}] want [${want}]"
  fi
}

require_one menu_scale_factor
require_one menu_shader_pipeline
require_one xmb_menu_color_theme
require_one xmb_shadows_enable

assert_eq "$(ra_value menu_scale_factor)" "1.40" "scale factor"
assert_eq "$(ra_value menu_shader_pipeline)" "0" "shader pipeline off"
assert_eq "$(ra_value xmb_menu_color_theme)" "20" "color theme gray dark"
assert_eq "$(ra_value xmb_shadows_enable)" "false" "shadow effects off"

echo "xmb appearance default checks passed"
