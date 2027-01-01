#!/bin/bash

# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026-present Rediviva

# runemu.sh turns core flycast-sa into this script:
#   /usr/bin/start_flycast.sh ROM PLATFORM
# The suffix after the hyphen is stripped, so the script name is flycast.

. /etc/profile

# The launcher rewrites this file while a game runs. Naming the binary
# here covers a shell launch, and the short gap before that rewrite.
# Lid close freezes the names in the file. Menu+Select+Start killalls them.
set_kill set "-9 flycast"

# Flycast reads $HOME/.config/flycast. On this image HOME is /storage.
if [ -n "${XDG_CONFIG_HOME:-}" ]; then
	CONF_DIR="${XDG_CONFIG_HOME}/flycast"
else
	CONF_DIR="${HOME:-/storage}/.config/flycast"
fi
mkdir -p "${CONF_DIR}"
mkdir -p "${CONF_DIR}/mappings"

# First run only. A file the player has already changed is left alone.
if [ ! -f "${CONF_DIR}/emu.cfg" ]; then
	cp -f /usr/config/flycast/emu.cfg "${CONF_DIR}/emu.cfg"
fi
if [ ! -f "${CONF_DIR}/mappings/SDL_H700 Gamepad.cfg" ]; then
	cp -f "/usr/config/flycast/mappings/SDL_H700 Gamepad.cfg" \
		"${CONF_DIR}/mappings/SDL_H700 Gamepad.cfg"
fi

# BIOS files: Flycast also searches FLYCAST_BIOS_PATH. Dreamcast BIOS
# files on this image live in bios/dc, with bios as the fallback.
mkdir -p /storage/roms/bios/dc
export FLYCAST_BIOS_PATH="/storage/roms/bios/dc:/storage/roms/bios"

# SDL2 reads the image controller database when this is set. The H700
# Gamepad mapping is in that file. No gptokeyb helper is started.
if [ -f /usr/config/SDL-GameControllerDB/gamecontrollerdb.txt ]; then
	export SDL_GAMECONTROLLERCONFIG_FILE="/usr/config/SDL-GameControllerDB/gamecontrollerdb.txt"
fi

exec /usr/bin/flycast "${1}"
