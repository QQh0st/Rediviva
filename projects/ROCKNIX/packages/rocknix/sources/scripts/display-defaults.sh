#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Display defaults for a 640x480 screen.
#
# Video keys are applied by setsettings.sh from system.cfg, so a per-ROM
# line such as gb["Tetris.gb"].shaderset=none wins over the system line.
# These lists are not written as RetroArch content-directory overrides.
# A directory override would beat that per-ROM line, and it would also miss
# a ROM stored in a nested folder.
#
# Handhelds keep the core's own aspect (GB 10:9, GBA 3:2, Game Gear 10:9)
# and scale as large as that aspect fits. They are not stretched to 4:3.
# TV consoles use 4:3, which is this panel's own shape.

DISPLAY_SHADER_PROFILE="lcd-crt-v1"
HANDHELD_SHADER="handheld/lcd3x.slangp"
TV_SHADER="crt/zfast-crt-hdmask.slangp"

# Approved LCD3x handhelds, plus the hack/video folders of those same machines.
HANDHELD_SYSTEMS=(
  gb gbh
  gbc gbch
  gba gbah gbav
  gamegear ggh
  ngp ngpc
)

# Home consoles whose picture was meant for a 4:3 television.
# setsettings.sh applies these keys only when the emulator is RetroArch.
# A standalone emulator never reads them. Saturn's default is
# yabasanshiro-sa, so a normal Saturn launch does not show this shader.
# Choosing the RetroArch yabasanshiro core does. The same split applies
# to N64's mupen64plus-sa, Dreamcast's flycast-sa, PlayStation's
# duckstation-sa, and PC-FX's mednafen core: those alternates ignore
# this file. Their RetroArch defaults do not.
#
# Neo Geo (neogeo) is the AES home console in this catalog. It has no
# separate AES folder; the carts are the arcade ROM set played by
# FBNeo. Neo Geo CD (neocd) is a home console. Both are included.
# Naomi, Atomiswave, ST-V, CPS, and the generic MAME/FBNeo folders are
# arcade boards and are not included.
TV_SYSTEMS=(
  nes nesh famicom fds
  snes snesh sfc satellaview sufami snesmsu1
  megadrive megadrive-japan megadriveh genesis genh megacd segacd sega32x
  mastersystem sg-1000
  pcengine pcenginecd tg16 tg16cd supergrafx
  atari2600 atari5200 atari7800 atarijaguar
  colecovision intellivision odyssey2 videopac
  channelf scv
  n64 n64dd
  psx
  saturn
  dreamcast
  3do
  cdi
  pcfx
  neogeo neocd
)

# Not in either list, on purpose:
#   Other handhelds (Lynx, WonderSwan, Pokémon Mini, Game & Watch,
#   Supervision, Mega Duck, Virtual Boy, Arduboy, PSP) were not part of
#   the LCD3x check, and they are not 4:3 televisions.
#   Computers stay out (C64, Amiga, DOS, MSX, X68000, PC-98, Spectrum,
#   Atari 8-bit and ST, Macintosh, and the rest).
#   Arcade-only boards stay out (arcade, mame, fbn, cps1, cps2, cps3,
#   daphne, naomi, atomiswave, st-v).
#   Vectrex is a vector display, not a 4:3 raster television.

display_system_kind() {
  local name="$1"
  local item
  for item in "${HANDHELD_SYSTEMS[@]}"; do
    [ "${item}" = "${name}" ] && echo handheld && return 0
  done
  for item in "${TV_SYSTEMS[@]}"; do
    [ "${item}" = "${name}" ] && echo tv && return 0
  done
  echo other
}

# Lines a fresh system.cfg should contain for one system.
display_fresh_lines() {
  local name="$1"
  local kind
  kind=$(display_system_kind "${name}")
  case "${kind}" in
    handheld)
      printf '%s\n' \
        "${name}.integerscale=0" \
        "${name}.ratio=core" \
        "${name}.smooth=0" \
        "${name}.shaderset=${HANDHELD_SHADER}" \
        "${name}.bezel=none" \
        "${name}.overlayset=none"
      case "${name}" in
        gb|gbh)
          printf '%s\n' \
            "${name}.gambatte.colorization=internal" \
            "${name}.gambatte.palette=Special 1" \
            "${name}.gambatte.colorcorrection=disabled" \
            "${name}.gambatte.colorcorrectionmode=fast" \
            "${name}.gambatte.mixframes=disabled"
          ;;
        gbc|gbch)
          printf '%s\n' \
            "${name}.gambatte.colorization=GBC" \
            "${name}.gambatte.palette=Special 1" \
            "${name}.gambatte.colorcorrection=GBC only" \
            "${name}.gambatte.colorcorrectionmode=fast" \
            "${name}.gambatte.mixframes=disabled"
          ;;
        gba|gbah|gbav)
          printf '%s\n' "${name}.mgba.colorcorrection=GBA"
          ;;
      esac
      ;;
    tv)
      printf '%s\n' \
        "${name}.integerscale=1" \
        "${name}.ratio=4/3" \
        "${name}.smooth=0" \
        "${name}.shaderset=${TV_SHADER}" \
        "${name}.bezel=none" \
        "${name}.overlayset=none"
      ;;
  esac
}

cfg_value() {
  local file="$1"
  local key="$2"
  awk -v key="${key}" '
    index($0, key "=") == 1 { print substr($0, length(key) + 2); found=1; exit }
    END { if (!found) exit 1 }
  ' "${file}"
}

cfg_set() {
  local file="$1"
  local key="$2"
  local value="$3"
  local tmp
  tmp=$(mktemp)
  awk -v key="${key}" -v value="${value}" '
    BEGIN { found=0 }
    index($0, key "=") == 1 { print key "=" value; found=1; next }
    { print }
    END { if (!found) print key "=" value }
  ' "${file}" > "${tmp}"
  mv "${tmp}" "${file}"
}

# Add keys that are not in the file yet. A key that is already present is
# kept, even when its value is the old factory default. That value may have
# been saved on purpose, and this script cannot tell the two apart.
# The image template is written with the new defaults already filled in.
apply_display_defaults() {
  local file="$1"
  local name key value
  [ -f "${file}" ] || return 1
  for name in "${HANDHELD_SYSTEMS[@]}" "${TV_SYSTEMS[@]}"; do
    while IFS= read -r line; do
      [ -n "${line}" ] || continue
      key=${line%%=*}
      value=${line#*=}
      if ! cfg_value "${file}" "${key}" >/dev/null 2>&1; then
        cfg_set "${file}" "${key}" "${value}"
      fi
    done < <(display_fresh_lines "${name}")
  done
  if ! cfg_value "${file}" "display.shaderprofile" >/dev/null 2>&1; then
    cfg_set "${file}" "display.shaderprofile" "${DISPLAY_SHADER_PROFILE}"
  fi
}

upsert_opt_key() {
  local file="$1"
  local key="$2"
  local value="$3"
  local tmp
  mkdir -p "$(dirname "${file}")"
  touch "${file}"
  tmp=$(mktemp)
  awk -v key="${key}" -v value="${value}" '
    BEGIN { found=0 }
    $0 ~ "^" key "[[:space:]]*=" { print key " = \"" value "\""; found=1; next }
    { print }
    END { if (!found) print key " = \"" value "\"" }
  ' "${file}" > "${tmp}"
  mv "${tmp}" "${file}"
}

# Gambatte stores the menu label and the value separately.
#   colorization "internal" is the menu's Internal, "GBC" is GBC.
#   palette "Special 1" is Special 1.
#   color correction "GBC only" is GBC Only, "disabled" leaves it off.
#   mode "fast" is Fast.
#   mixframes "disabled" is interframe blending off. "mix" would be Simple.
write_gambatte_opt() {
  local file="$1"
  local platform="$2"
  local colorization="$3"
  local palette="$4"
  local correction="$5"
  local mode="$6"
  local mix="$7"
  case "${platform}" in
    gb|gbh)
      [ -n "${colorization}" ] || colorization="internal"
      [ -n "${palette}" ] || palette="Special 1"
      [ -n "${correction}" ] || correction="disabled"
      [ -n "${mode}" ] || mode="fast"
      [ -n "${mix}" ] || mix="disabled"
      ;;
    gbc|gbch)
      [ -n "${colorization}" ] || colorization="GBC"
      [ -n "${palette}" ] || palette="Special 1"
      [ -n "${correction}" ] || correction="GBC only"
      [ -n "${mode}" ] || mode="fast"
      [ -n "${mix}" ] || mix="disabled"
      ;;
    *)
      return 0
      ;;
  esac
  upsert_opt_key "${file}" "gambatte_gb_colorization" "${colorization}"
  upsert_opt_key "${file}" "gambatte_gb_internal_palette" "${palette}"
  upsert_opt_key "${file}" "gambatte_gbc_color_correction" "${correction}"
  upsert_opt_key "${file}" "gambatte_gbc_color_correction_mode" "${mode}"
  upsert_opt_key "${file}" "gambatte_mix_frames" "${mix}"
}

write_mgba_color() {
  local file="$1"
  local value="$2"
  [ -n "${value}" ] || value="GBA"
  # Interframe blending is left untouched. The pinned core's default is OFF,
  # and "on" is not one of mix, mix_smart, lcd_ghosting, or lcd_ghosting_fast.
  upsert_opt_key "${file}" "mgba_color_correction" "${value}"
}

if [ "${BASH_SOURCE[0]}" = "$0" ]; then
  apply_display_defaults "${1:-/storage/.config/system/configs/system.cfg}"
fi
