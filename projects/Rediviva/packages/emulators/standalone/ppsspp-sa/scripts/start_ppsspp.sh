#!/bin/bash

# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026-present Rediviva

# runemu.sh turns core ppsspp-sa into this script:
#   /usr/bin/start_ppsspp.sh ROM PLATFORM
# The suffix after the hyphen is stripped, so the script name is ppsspp.

. /etc/profile

# The launcher rewrites this file while a game runs. Naming the binary
# here covers a shell launch, and the short gap before that rewrite.
# Lid close freezes the names in the file. L+Select+Start killalls them.
set_kill set "-9 ppsspp"

# Standalone PPSSPP keeps its memstick, saves, and ppsspp.ini here.
# The libretro core uses RetroArch's save and system folders, so the
# two builds do not share a config directory.
MEMSTICK="/storage/.config/ppsspp-sa"
CONF_DIR="${MEMSTICK}/PSP/SYSTEM"
mkdir -p "${CONF_DIR}"

# First run only. A file the player has already changed is left alone.
if [ ! -f "${CONF_DIR}/ppsspp.ini" ]; then
	cp -f /usr/config/ppsspp-sa/ppsspp.ini "${CONF_DIR}/ppsspp.ini"
fi

# --memstick keeps this process off the default $HOME/.config/ppsspp
# path. --pause-menu-exit leaves the app when the game ends, so the
# launcher comes back. Full screen is seeded in ppsspp.ini, not forced
# on every launch.
exec /usr/bin/ppsspp --pause-menu-exit --memstick="${MEMSTICK}" "${1}"
