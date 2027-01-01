#!/bin/bash

# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026-present Rediviva

# runemu.sh turns core ppsspp-sa into this script:
#   /usr/bin/start_ppsspp.sh ROM PLATFORM
# The suffix after the hyphen is stripped, so the script name is ppsspp.

. /etc/profile

# The launcher rewrites this file while a game runs. Naming the binary
# here covers a shell launch, and the short gap before that rewrite.
# Lid close freezes the names in the file. Menu+Select+Start killalls them.
set_kill set "-9 ppsspp"

# Standalone PPSSPP keeps its memstick, saves, and ppsspp.ini here.
# HOME is /storage, so this is also the default $HOME/.config/ppsspp path.
MEMSTICK="/storage/.config/ppsspp"
CONF_DIR="${MEMSTICK}/PSP/SYSTEM"
mkdir -p "${CONF_DIR}"

# First run only. A file the player has already changed is left alone.
if [ ! -f "${CONF_DIR}/ppsspp.ini" ]; then
	cp -f /usr/config/ppsspp/ppsspp.ini "${CONF_DIR}/ppsspp.ini"
fi
if [ ! -f "${CONF_DIR}/controls.ini" ]; then
	cp -f /usr/config/ppsspp/controls.ini "${CONF_DIR}/controls.ini"
fi
# System Upgrade replaces the seed, not this memstick copy. Swap the
# old Save/Load pair when it is still the shipped mismatch.
/usr/bin/ppsspp-save-load-migrate.sh "${CONF_DIR}/controls.ini"

# --memstick keeps this process on the memstick above. --pause-menu-exit
# leaves the app when the game ends, so the launcher comes back. Full
# screen is seeded in ppsspp.ini, not forced on every launch.
exec /usr/bin/ppsspp --pause-menu-exit --memstick="${MEMSTICK}" "${1}"
