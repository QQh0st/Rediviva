#!/bin/bash

# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2023 JELOS (https://github.com/JustEnoughLinuxOS)

source /etc/profile

set_kill set "-9 ppsspp"

# Same memstick as start_ppsspp.sh. The tools entry opens the PPSSPP
# menu with no ROM, so this does not pass --pause-menu-exit.
MEMSTICK="/storage/.config/ppsspp"
CONF_DIR="${MEMSTICK}/PSP/SYSTEM"
mkdir -p "${CONF_DIR}"

if [ ! -f "${CONF_DIR}/ppsspp.ini" ]; then
  cp -f /usr/config/ppsspp/ppsspp.ini "${CONF_DIR}/ppsspp.ini"
fi
if [ ! -f "${CONF_DIR}/controls.ini" ]; then
  cp -f /usr/config/ppsspp/controls.ini "${CONF_DIR}/controls.ini"
fi
# Same memstick copy as start_ppsspp.sh. Swap the old Save/Load pair.
/usr/bin/ppsspp-save-load-migrate.sh "${CONF_DIR}/controls.ini"

/usr/bin/ppsspp --memstick="${MEMSTICK}" >/dev/null 2>&1
