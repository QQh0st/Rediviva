#!/bin/bash

# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026-present Rediviva

# runemu.sh turns core arq_n64 into this script:
#   /usr/bin/start_arq_n64.sh ROM PLATFORM
# The core name has no hyphen, so nothing is stripped from it.

. /etc/profile

# The launcher rewrites this file while a game runs. Naming the binary
# here covers a shell launch, and the short gap before that rewrite.
# Lid close freezes the names in the file. Menu+Select+Start killalls them.
set_kill set "-9 arq_n64"

# The app reads $XDG_CONFIG_HOME/arq_n64, or $HOME/.config/arq_n64.
# On this image HOME is /storage and XDG_CONFIG_HOME is unset, so the
# directory is /storage/.config/arq_n64.
if [ -n "${XDG_CONFIG_HOME:-}" ]; then
	CONF_DIR="${XDG_CONFIG_HOME}/arq_n64"
else
	CONF_DIR="${HOME:-/storage}/.config/arq_n64"
fi
mkdir -p "${CONF_DIR}"

# First run only. A file the player has already changed is left alone.
# The app itself rewrites both files when it quits, and that rewrite
# keeps the values from the session.
if [ ! -f "${CONF_DIR}/frontend.cfg" ]; then
	cp -f /usr/config/arq_n64/frontend.cfg "${CONF_DIR}/frontend.cfg"
fi
if [ ! -f "${CONF_DIR}/arq_n64.cfg" ]; then
	cp -f /usr/config/arq_n64/arq_n64.cfg "${CONF_DIR}/arq_n64.cfg"
fi

# No extra arguments. --fullscreen would force full screen on every
# launch and undo a later change in the menu.
# The shared gamecontrollerdb.txt maps H700 Gamepad by Nintendo letters
# (x:b3,a:b1,b:b0,y:b2). arq_n64 reads SDL GameController positions, so
# this process overrides that mapping. Other apps keep the shared file.
export SDL_GAMECONTROLLERCONFIG_FILE=""
export SDL_GAMECONTROLLERCONFIG="1900f6a24b480000df14000000010000,H700 Gamepad,platform:Linux,a:b0,b:b1,x:b2,y:b3,back:b8,guide:b10,start:b9,dpleft:b15,dpdown:b14,dpright:b16,dpup:b13,leftshoulder:b4,lefttrigger:b6,rightshoulder:b5,righttrigger:b7,leftstick:b11,rightstick:b12,leftx:a0,lefty:a1,rightx:a2,righty:a3,"
exec /usr/bin/arq_n64 "${1}"
