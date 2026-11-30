#!/bin/bash
# Host checks for the 640x480 display defaults. No firmware image is built.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DEFAULTS="${ROOT}/sources/scripts/display-defaults.sh"
SETSETTINGS="${ROOT}/sources/scripts/setsettings.sh"
TEMPLATE="${ROOT}/config/system/configs/system.cfg"
FUNCTIONS="${ROOT}/profile.d/001-functions"
WORK="$(mktemp -d)"
trap 'rm -rf "${WORK}"' EXIT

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

bash -n "${DEFAULTS}"
bash -n "${SETSETTINGS}"

# Fresh template already carries the profile, so a second apply changes nothing.
cp "${TEMPLATE}" "${WORK}/fresh.cfg"
before=$(cksum "${WORK}/fresh.cfg")
bash "${DEFAULTS}" "${WORK}/fresh.cfg"
after=$(cksum "${WORK}/fresh.cfg")
assert_eq "${after}" "${before}" "fresh template is already migrated"

value_of() {
  awk -v key="$1" 'index($0, key "=") == 1 { print substr($0, length(key) + 2); exit }' "$2"
}

assert_eq "$(value_of gb.shaderset "${TEMPLATE}")" "handheld/lcd3x.slangp" "gb shader"
assert_eq "$(value_of gbc.shaderset "${TEMPLATE}")" "handheld/lcd3x.slangp" "gbc shader"
assert_eq "$(value_of gba.shaderset "${TEMPLATE}")" "handheld/lcd3x.slangp" "gba shader"
assert_eq "$(value_of gamegear.shaderset "${TEMPLATE}")" "handheld/lcd3x.slangp" "gg shader"
assert_eq "$(value_of ngp.shaderset "${TEMPLATE}")" "handheld/lcd3x.slangp" "ngp shader"
assert_eq "$(value_of ngpc.shaderset "${TEMPLATE}")" "handheld/lcd3x.slangp" "ngpc shader"
assert_eq "$(value_of mastersystem.shaderset "${TEMPLATE}")" "crt/zfast-crt-hdmask.slangp" "sms shader"
assert_eq "$(value_of nes.shaderset "${TEMPLATE}")" "crt/zfast-crt-hdmask.slangp" "nes shader"
assert_eq "$(value_of snes.shaderset "${TEMPLATE}")" "crt/zfast-crt-hdmask.slangp" "snes shader"
assert_eq "$(value_of megadrive.shaderset "${TEMPLATE}")" "crt/zfast-crt-hdmask.slangp" "md shader"
assert_eq "$(value_of pcengine.shaderset "${TEMPLATE}")" "crt/zfast-crt-hdmask.slangp" "pce shader"
assert_eq "$(value_of pcenginecd.shaderset "${TEMPLATE}")" "crt/zfast-crt-hdmask.slangp" "pcecd shader"
assert_eq "$(value_of gb.integerscale "${TEMPLATE}")" "0" "gb integer off"
assert_eq "$(value_of nes.integerscale "${TEMPLATE}")" "1" "nes integer on"
for tv in n64 n64dd psx saturn dreamcast 3do cdi pcfx atarijaguar neogeo neocd; do
  assert_eq "$(value_of "${tv}.integerscale" "${TEMPLATE}")" "1" "${tv} integer on"
  assert_eq "$(value_of "${tv}.ratio" "${TEMPLATE}")" "4/3" "${tv} 4:3"
  assert_eq "$(value_of "${tv}.shaderset" "${TEMPLATE}")" "crt/zfast-crt-hdmask.slangp" "${tv} shader"
  assert_eq "$(value_of "${tv}.smooth" "${TEMPLATE}")" "0" "${tv} bilinear off"
  assert_eq "$(value_of "${tv}.overlayset" "${TEMPLATE}")" "none" "${tv} overlay off"
done
if grep -q '^mame.shaderset=' "${TEMPLATE}" || grep -q '^cps1.shaderset=' "${TEMPLATE}" || grep -q '^naomi.shaderset=' "${TEMPLATE}"; then
  fail "an arcade system was given the television shader"
fi
assert_eq "$(value_of gb.ratio "${TEMPLATE}")" "core" "gb native aspect"
assert_eq "$(value_of gba.ratio "${TEMPLATE}")" "core" "gba native aspect"
assert_eq "$(value_of nes.ratio "${TEMPLATE}")" "4/3" "nes 4:3"
assert_eq "$(value_of gb.smooth "${TEMPLATE}")" "0" "gb bilinear off"
assert_eq "$(value_of nes.smooth "${TEMPLATE}")" "0" "nes bilinear off"
assert_eq "$(value_of gb.overlayset "${TEMPLATE}")" "none" "gb overlay off"
assert_eq "$(value_of nes.bezel "${TEMPLATE}")" "none" "nes bezel off"
assert_eq "$(value_of gb.gambatte.colorization "${TEMPLATE}")" "internal" "gb colorization"
assert_eq "$(value_of gb.gambatte.palette "${TEMPLATE}")" "Special 1" "gb palette"
assert_eq "$(value_of gb.gambatte.colorcorrection "${TEMPLATE}")" "disabled" "gb correction"
assert_eq "$(value_of gb.gambatte.mixframes "${TEMPLATE}")" "disabled" "gb blend off"
assert_eq "$(value_of gbc.gambatte.colorization "${TEMPLATE}")" "GBC" "gbc colorization"
assert_eq "$(value_of gbc.gambatte.colorcorrection "${TEMPLATE}")" "GBC only" "gbc correction"
assert_eq "$(value_of gbc.gambatte.colorcorrectionmode "${TEMPLATE}")" "fast" "gbc mode"
assert_eq "$(value_of gbc.gambatte.mixframes "${TEMPLATE}")" "disabled" "gbc blend off"
assert_eq "$(value_of gba.mgba.colorcorrection "${TEMPLATE}")" "GBA" "gba correction"
if grep -q '^gba.mgba.interframe=' "${TEMPLATE}"; then
  fail "gba interframe was given a value; the choice is still unresolved"
fi

# Upgrade only fills keys that are absent. integerscale=0 is kept on the
# first run, because it may have been saved on purpose. A later rerun
# still keeps it. The launch below uses that same file.
cat > "${WORK}/upgrade.cfg" << 'EOF'
nes.integerscale=0
nes.ratio=16/9
gba.ratio=3/2
gba.integerscale=1
mastersystem.integerscale=0
gamegear.integerscale=0
n64.integerscale=0
n64.ratio=4/3
global.bezel=thebezelproject
global.ratio=core
EOF
bash "${DEFAULTS}" "${WORK}/upgrade.cfg"
assert_eq "$(value_of nes.integerscale "${WORK}/upgrade.cfg")" "0" "first upgrade keeps a saved integer off"
assert_eq "$(value_of nes.ratio "${WORK}/upgrade.cfg")" "16/9" "upgrade keeps a chosen aspect"
assert_eq "$(value_of gba.ratio "${WORK}/upgrade.cfg")" "3/2" "upgrade keeps a saved handheld aspect"
assert_eq "$(value_of gba.integerscale "${WORK}/upgrade.cfg")" "1" "upgrade keeps a chosen handheld integer"
assert_eq "$(value_of n64.integerscale "${WORK}/upgrade.cfg")" "0" "first upgrade keeps n64 integer off"
assert_eq "$(value_of mastersystem.shaderset "${WORK}/upgrade.cfg")" "crt/zfast-crt-hdmask.slangp" "upgrade adds the tv shader"
assert_eq "$(value_of n64.shaderset "${WORK}/upgrade.cfg")" "crt/zfast-crt-hdmask.slangp" "upgrade adds the n64 shader"
assert_eq "$(value_of gamegear.shaderset "${WORK}/upgrade.cfg")" "handheld/lcd3x.slangp" "upgrade adds the gg shader"
bash "${DEFAULTS}" "${WORK}/upgrade.cfg"
assert_eq "$(value_of nes.integerscale "${WORK}/upgrade.cfg")" "0" "second apply keeps the saved integer off"
assert_eq "$(value_of n64.integerscale "${WORK}/upgrade.cfg")" "0" "second apply keeps n64 integer off"

# Per-ROM lines are not rewritten.
printf '%s\n' 'gb["Tetris.gb"].shaderset=none' >> "${WORK}/upgrade.cfg"
bash "${DEFAULTS}" "${WORK}/upgrade.cfg"
grep -q '^gb\["Tetris.gb"\].shaderset=none$' "${WORK}/upgrade.cfg" || fail "per-ROM shader line was rewritten"

# Launch path. get_setting is the real one, pointed at this cfg.
cat > "${WORK}/profile.sh" << EOF
. "${FUNCTIONS}"
J_CONF="\${J_CONF_PATH}"
EOF

launch() {
  local platform="$1"
  local rom="$2"
  local core="$3"
  local dir="${WORK}/ra-${platform}-${rom//\//_}-${core}"
  mkdir -p "${dir}" "${WORK}/roms/savestates"
  : > "${dir}/retroarch.cfg"
  local out="${dir}/append.cfg"
  J_CONF_PATH="${WORK}/launch.cfg" \
    REDIVIVA_PROFILE="${WORK}/profile.sh" \
    RETROARCH_PATH="${dir}" \
    TMP_CONFIG="${out}" \
    SYSTEM_CONFIG="${WORK}/launch.cfg" \
    ROMS_DIR="${WORK}/roms" \
    BEZEL_DIR="${WORK}/bezels" \
    bash "${SETSETTINGS}" "${platform}" "${rom}" "${core}" > "${dir}/stdout.txt"
  echo "${dir}"
}

opt_value() {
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

cp "${TEMPLATE}" "${WORK}/launch.cfg"
# Explicit per-ROM choices.
printf '%s\n' \
  'gb["Tetris.gb"].gambatte.palette=GB - DMG' \
  'gb["Tetris.gb"].integerscale=1' \
  'gamegear["Nested.gg"].shaderset=none' \
  >> "${WORK}/launch.cfg"

gb1=$(launch gb "folder/deep/Tetris.gb" gambatte)
assert_eq "$(opt_value gambatte_gb_colorization "${gb1}/config/Gambatte/Gambatte.opt")" "internal" "nested gb colorization"
assert_eq "$(opt_value gambatte_gb_internal_palette "${gb1}/config/Gambatte/Gambatte.opt")" "GB - DMG" "per-ROM palette"
assert_eq "$(opt_value gambatte_gbc_color_correction "${gb1}/config/Gambatte/Gambatte.opt")" "disabled" "gb correction"
assert_eq "$(opt_value gambatte_mix_frames "${gb1}/config/Gambatte/Gambatte.opt")" "disabled" "gb mix off"
assert_eq "$(append_value video_scale_integer "${gb1}/append.cfg")" "1" "per-ROM integer"
assert_eq "$(append_value aspect_ratio_index "${gb1}/append.cfg")" "22" "gb aspect is core"
assert_eq "$(append_value video_smooth "${gb1}/append.cfg")" "0" "gb bilinear"
assert_eq "$(append_value video_shader "${gb1}/append.cfg")" "handheld/lcd3x.slangp" "gb shader path"
assert_eq "$(append_value input_overlay_enable "${gb1}/append.cfg")" "false" "gb overlay off"
grep -q -- '--set-shader /tmp/shaders/handheld/lcd3x.slangp' "${gb1}/stdout.txt" || fail "gb shader command"
if find "${gb1}/config" -name '*.cfg' | grep -q .; then
  fail "a folder or game cfg override was seeded"
fi

# Repeated GB launch keeps the same options.
cp -a "${gb1}/config/Gambatte/Gambatte.opt" "${WORK}/gb-once.opt"
gb2=$(launch gb "folder/deep/Tetris.gb" gambatte)
cmp "${WORK}/gb-once.opt" "${gb2}/config/Gambatte/Gambatte.opt" || fail "second gb launch rewrote the palette"

# GBC is a different machine on the same core.
gbc=$(launch gbc "Other.gbc" gambatte)
assert_eq "$(opt_value gambatte_gb_colorization "${gbc}/config/Gambatte/Gambatte.opt")" "GBC" "gbc colorization"
assert_eq "$(opt_value gambatte_gbc_color_correction "${gbc}/config/Gambatte/Gambatte.opt")" "GBC only" "gbc correction"
assert_eq "$(opt_value gambatte_gbc_color_correction_mode "${gbc}/config/Gambatte/Gambatte.opt")" "fast" "gbc mode"
assert_eq "$(opt_value gambatte_mix_frames "${gbc}/config/Gambatte/Gambatte.opt")" "disabled" "gbc mix off"
assert_eq "$(append_value video_shader "${gbc}/append.cfg")" "handheld/lcd3x.slangp" "gbc shader"
assert_eq "$(append_value video_scale_integer "${gbc}/append.cfg")" "0" "gbc integer off"

# Back to a GB game that has no per-ROM override.
gb3=$(launch gb "Plain.gb" gambatte)
assert_eq "$(opt_value gambatte_gb_internal_palette "${gb3}/config/Gambatte/Gambatte.opt")" "Special 1" "gb palette returns"
assert_eq "$(opt_value gambatte_gb_colorization "${gb3}/config/Gambatte/Gambatte.opt")" "internal" "gb colorization returns"
# The shared file is rewritten from system.cfg. An edit of a managed key
# that was not saved as a per-game opt, and was not put in system.cfg,
# does not survive the next launch.
awk 'index($0, "gambatte_gb_internal_palette") == 1 { print "gambatte_gb_internal_palette = \"GB - Pocket\""; next } { print }' \
  "${gb3}/config/Gambatte/Gambatte.opt" > "${gb3}/config/Gambatte/Gambatte.opt.new"
mv "${gb3}/config/Gambatte/Gambatte.opt.new" "${gb3}/config/Gambatte/Gambatte.opt"
J_CONF_PATH="${WORK}/launch.cfg" \
  REDIVIVA_PROFILE="${WORK}/profile.sh" \
  RETROARCH_PATH="${gb3}" \
  TMP_CONFIG="${gb3}/append-again.cfg" \
  SYSTEM_CONFIG="${WORK}/launch.cfg" \
  ROMS_DIR="${WORK}/roms" \
  BEZEL_DIR="${WORK}/bezels" \
  bash "${SETSETTINGS}" gb "Plain.gb" gambatte > "${gb3}/stdout-again.txt"
assert_eq "$(opt_value gambatte_gb_internal_palette "${gb3}/config/Gambatte/Gambatte.opt")" "Special 1" "shared opt edit is replaced from system.cfg"

# A saved per-game options file is not rewritten.
saved=$(launch gb "Kept.gb" gambatte)
mkdir -p "${saved}/config/Gambatte"
printf '%s\n' 'gambatte_gb_colorization = "custom"' > "${saved}/config/Gambatte/Kept.gb.opt"
# Reuse the same retroarch directory by calling the script directly.
J_CONF_PATH="${WORK}/launch.cfg" \
  REDIVIVA_PROFILE="${WORK}/profile.sh" \
  RETROARCH_PATH="${saved}" \
  TMP_CONFIG="${saved}/append-kept.cfg" \
  SYSTEM_CONFIG="${WORK}/launch.cfg" \
  ROMS_DIR="${WORK}/roms" \
  BEZEL_DIR="${WORK}/bezels" \
  bash "${SETSETTINGS}" gb "Kept.gb" gambatte > "${saved}/stdout-kept.txt"
assert_eq "$(cat "${saved}/config/Gambatte/Kept.gb.opt")" 'gambatte_gb_colorization = "custom"' "saved game opt"

# Game Gear and Master System share Genesis Plus GX, and do not share a shader.
gg=$(launch gamegear "sets/usa/Nested.gg" genesis_plus_gx)
sms=$(launch mastersystem "sets/usa/Nested.sms" genesis_plus_gx)
assert_eq "$(append_value video_shader_enable "${gg}/append.cfg")" "false" "per-ROM gg shader off"
if grep -q 'lcd3x.slangp' "${gg}/stdout.txt"; then
  fail "per-ROM gg shader was still requested"
fi
assert_eq "$(append_value video_shader "${sms}/append.cfg")" "crt/zfast-crt-hdmask.slangp" "sms shader"
assert_eq "$(append_value aspect_ratio_index "${sms}/append.cfg")" "0" "sms 4:3 index"
assert_eq "$(append_value video_scale_integer "${sms}/append.cfg")" "1" "sms integer"
assert_eq "$(append_value aspect_ratio_index "${gg}/append.cfg")" "22" "gg native aspect"
if find "${gg}/config" "${sms}/config" -name '*.cfg' 2>/dev/null | grep -q .; then
  fail "genesis plus gx seeded a cfg override"
fi

gba=$(launch gba "folder/deep/Game.gba" mgba)
assert_eq "$(opt_value mgba_color_correction "${gba}/config/mGBA/mGBA.opt")" "GBA" "gba correction mode"
if grep -q 'mgba_interframe_blending' "${gba}/config/mGBA/mGBA.opt"; then
  fail "gba interframe blending was written"
fi
assert_eq "$(append_value video_shader "${gba}/append.cfg")" "handheld/lcd3x.slangp" "gba shader"
assert_eq "$(append_value input_overlay_enable "${gba}/append.cfg")" "false" "gba overlay off"
assert_eq "$(append_value aspect_ratio_index "${gba}/append.cfg")" "22" "gba native aspect"

# Fresh N64 through RetroArch gets the television shader. The saved
# integer-off on the upgrade cfg still launches as integer off.
n64=$(launch n64 "folder/deep/Game.z64" mupen64plus_next)
assert_eq "$(append_value video_shader "${n64}/append.cfg")" "crt/zfast-crt-hdmask.slangp" "n64 shader"
assert_eq "$(append_value video_scale_integer "${n64}/append.cfg")" "1" "fresh n64 integer"
assert_eq "$(append_value aspect_ratio_index "${n64}/append.cfg")" "0" "n64 4:3 index"
assert_eq "$(append_value input_overlay_enable "${n64}/append.cfg")" "false" "n64 overlay off"
mkdir -p "${WORK}/n64-kept" "${WORK}/roms/savestates"
: > "${WORK}/n64-kept/retroarch.cfg"
J_CONF_PATH="${WORK}/upgrade.cfg" \
  REDIVIVA_PROFILE="${WORK}/profile.sh" \
  RETROARCH_PATH="${WORK}/n64-kept" \
  TMP_CONFIG="${WORK}/n64-kept/append.cfg" \
  SYSTEM_CONFIG="${WORK}/upgrade.cfg" \
  ROMS_DIR="${WORK}/roms" \
  BEZEL_DIR="${WORK}/bezels" \
  bash "${SETSETTINGS}" n64 "Game.z64" mupen64plus_next > "${WORK}/n64-kept-out.txt"
assert_eq "$(append_value video_scale_integer "${WORK}/n64-kept/append.cfg")" "0" "saved n64 integer off reaches the launch"
assert_eq "$(append_value video_shader "${WORK}/n64-kept/append.cfg")" "crt/zfast-crt-hdmask.slangp" "saved n64 integer off still gets the new shader"
mkdir -p "${WORK}/nes-kept"
: > "${WORK}/nes-kept/retroarch.cfg"
J_CONF_PATH="${WORK}/upgrade.cfg" \
  REDIVIVA_PROFILE="${WORK}/profile.sh" \
  RETROARCH_PATH="${WORK}/nes-kept" \
  TMP_CONFIG="${WORK}/nes-kept/append.cfg" \
  SYSTEM_CONFIG="${WORK}/upgrade.cfg" \
  ROMS_DIR="${WORK}/roms" \
  BEZEL_DIR="${WORK}/bezels" \
  bash "${SETSETTINGS}" nes "Game.nes" nestopia > "${WORK}/nes-kept-out.txt"
assert_eq "$(append_value video_scale_integer "${WORK}/nes-kept/append.cfg")" "0" "saved nes integer off reaches the launch"
bash "${DEFAULTS}" "${WORK}/upgrade.cfg"
assert_eq "$(value_of nes.integerscale "${WORK}/upgrade.cfg")" "0" "rerun after launch still keeps nes integer off"

# The pinned slang pack actually contains both presets and the files they include.
SHA="4812a82f6c9a11cc8b5a7447040a98c9fc80c00e"
fetch() {
  curl -fsSL "https://raw.githubusercontent.com/libretro/slang-shaders/${SHA}/$1"
}
fetch crt/zfast-crt-hdmask.slangp > "${WORK}/zfast.slangp"
grep -q 'shaders/zfast_crt/zfast_crt_coarsemask.slang' "${WORK}/zfast.slangp" || fail "zfast preset reference"
fetch crt/shaders/zfast_crt/zfast_crt_coarsemask.slang > "${WORK}/mask.slang"
grep -q 'zfast_crt_impl.inc' "${WORK}/mask.slang" || fail "zfast mask include"
fetch crt/shaders/zfast_crt/zfast_crt_impl.inc > "${WORK}/impl.inc"
grep -q 'GNU General Public License' "${WORK}/impl.inc" || fail "zfast GPL header"
fetch handheld/lcd3x.slangp > "${WORK}/lcd.slangp"
grep -q 'shaders/lcd3x.slang' "${WORK}/lcd.slangp" || fail "lcd3x reference"
fetch handheld/shaders/lcd3x.slang > "${WORK}/lcd.slang"
grep -q 'Public domain' "${WORK}/lcd.slang" || fail "lcd3x license header"

echo "display default checks passed"
