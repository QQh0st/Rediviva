#!/bin/bash
# File Manager must confirm with A and go back with B, matching the launcher.
set -e
root="$(cd "$(dirname "$0")/.." && pwd)"
script="$root/sources/commander.sh"
cfg="$root/sources/commander.cfg"

grep -q -- '--config' "$script" || {
  echo "commander.sh does not pass a config file" >&2
  exit 1
}
grep -q 'commander.cfg' "$script" || {
  echo "commander.sh does not name commander.cfg" >&2
  exit 1
}
grep -qx 'gamepad_open=A' "$cfg" || {
  echo "commander.cfg does not open with A" >&2
  exit 1
}
grep -qx 'gamepad_parent=B' "$cfg" || {
  echo "commander.cfg does not go back with B" >&2
  exit 1
}
echo "commander button mapping ok"
