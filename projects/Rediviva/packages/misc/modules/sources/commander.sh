#!/bin/bash

# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2025 ROCKNIX (https://github.com/ROCKNIX)

. /etc/profile
set_kill set "commander"

sway_fullscreen "commander" &

# Commander's built-in defaults open with B and go up a directory with A.
# That matches an Xbox pad. On H700 the printed A is east and confirms in
# the launcher, so this config is passed only to File Manager.
commander_cfg="$(dirname "$0")/commander.cfg"
/usr/bin/commander --config "$commander_cfg"
