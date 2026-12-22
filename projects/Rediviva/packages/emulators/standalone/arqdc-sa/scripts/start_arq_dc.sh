#!/bin/bash

# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026-present Rediviva

# runemu.sh turns core arq_dc into this script:
#   /usr/bin/start_arq_dc.sh ROM PLATFORM
# The core name has no hyphen, so nothing is stripped from it.

. /etc/profile

# The launcher rewrites this file while a game runs. Naming the binary
# here covers a shell launch, and the short gap before that rewrite.
# Lid close freezes the names in the file. L+Select+Start killalls them.
set_kill set "-9 arq_dc"

# The app reads $XDG_CONFIG_HOME/arq_dc, or $HOME/.config/arq_dc.
# On this image HOME is /storage and XDG_CONFIG_HOME is unset, so the
# directory is /storage/.config/arq_dc.
if [ -n "${XDG_CONFIG_HOME:-}" ]; then
	CONF_DIR="${XDG_CONFIG_HOME}/arq_dc"
else
	CONF_DIR="${HOME:-/storage}/.config/arq_dc"
fi
mkdir -p "${CONF_DIR}"

# First run only. A file the player has already changed is left alone.
if [ ! -f "${CONF_DIR}/frontend.cfg" ]; then
	cp -f /usr/config/arq_dc/frontend.cfg "${CONF_DIR}/frontend.cfg"
fi
if [ ! -f "${CONF_DIR}/arq_dc.cfg" ]; then
	cp -f /usr/config/arq_dc/arq_dc.cfg "${CONF_DIR}/arq_dc.cfg"
fi

# Dreamcast BIOS: dc_boot.bin in bios/dc, or dc_boot.bin in bios.
mkdir -p /storage/roms/bios/dc

# No extra arguments. --fullscreen would force full screen on every
# launch and undo a later change in the menu.
exec /usr/bin/arq_dc "${1}"
