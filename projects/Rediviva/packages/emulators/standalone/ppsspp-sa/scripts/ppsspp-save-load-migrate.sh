#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026-present Rediviva

# Older images shipped Save State on M+L1 and Load State on M+R1.
# Swap those two lines when a memstick copy still has that pair.
# Any other binding in the file is left alone.

CFG="${1:-}"
[ -n "${CFG}" ] && [ -f "${CFG}" ] || exit 0

if grep -qx 'Save State = 10-110:10-193' "${CFG}" \
   && grep -qx 'Load State = 10-110:10-192' "${CFG}"; then
  sed -i \
    -e 's/^Save State = 10-110:10-193$/Save State = 10-110:10-192/' \
    -e 's/^Load State = 10-110:10-192$/Load State = 10-110:10-193/' \
    "${CFG}"
fi
