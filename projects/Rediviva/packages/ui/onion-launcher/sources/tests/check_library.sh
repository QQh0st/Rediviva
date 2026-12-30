#!/bin/bash
# Host checks for the empty-library guide, missing cores, and the iDtech
# scan row. dump-nav already checks that every short label fits at 640 px.
set -e
cd "$(dirname "$0")/.."
root="$(mktemp -d)"
trap 'rm -rf "$root"' EXIT
share="$(pwd)"

python3 - "$root" << 'PY'
import sys
from pathlib import Path
root = Path(sys.argv[1])

def write_systems(path, systems, roms):
    parts = ["<?xml version=\"1.0\"?>", "<systemList>"]
    for name, full, ext, core in systems:
        folder = roms / name
        folder.mkdir(parents=True, exist_ok=True)
        emu = ""
        if core:
            emu = (
                "<emulators><emulator name=\"retroarch\"><cores>"
                f"<core default=\"true\">{core}</core>"
                "</cores></emulator></emulators>"
            )
        parts.append(
            "<system>"
            f"<name>{name}</name><fullname>{full}</fullname>"
            f"<path>/storage/roms/{name}</path>"
            f"<extension>{ext}</extension>"
            "<command>/bin/true %ROM%</command>"
            f"<theme>{name}</theme>"
            f"{emu}"
            "</system>"
        )
    parts.append("</systemList>")
    path.write_text("\n".join(parts) + "\n")

empty_roms = root / "empty-roms"
empty_roms.mkdir()
(root / "empty-state").mkdir()
write_systems(root / "empty.cfg", [("gb", "Game Boy", ".gb", "")], empty_roms)
# An empty subdirectory must not count as a game.
(empty_roms / "gb" / "saves").mkdir()

missing_roms = root / "missing-roms"
missing_roms.mkdir()
(missing_roms / "c64").mkdir()
(missing_roms / "c64" / "Game.d64").write_text("rom")
(missing_roms / "gb").mkdir()
(missing_roms / "gb" / "Tetris.gb").write_text("rom")
(root / "missing-state").mkdir()
(root / "missing-cores").mkdir()
(root / "missing-cores" / "gambatte_libretro.so").write_text("core")
write_systems(
    root / "missing.cfg",
    [("gb", "Game Boy", ".gb", "gambatte"), ("c64", "Commodore 64", ".d64", "vice_x64")],
    missing_roms,
)

hack_roms = root / "hack-roms"
hack_roms.mkdir()
(hack_roms / "gb").mkdir()
(hack_roms / "gb" / "Tetris.gb").write_text("rom")
(hack_roms / "gbh").mkdir()
(hack_roms / "gbh" / "Hack.gb").write_text("rom")
(hack_roms / "snesh").mkdir()
(hack_roms / "snesh" / "Hack.sfc").write_text("rom")
(root / "hack-state").mkdir()
write_systems(
    root / "hack.cfg",
    [("gb", "Game Boy", ".gb", ""), ("gbh", "Game Boy (Hacks)", ".gb", ""),
     ("snesh", "Super Nintendo (Hacks)", ".sfc", "")],
    hack_roms,
)

idtech_roms = root / "idtech-roms"
idtech_roms.mkdir()
(idtech_roms / "idtech").mkdir()
(idtech_roms / "idtech" / "doom.wad").write_text("wad")
scripts = root / "idtech-scripts"
scripts.mkdir()
(root / "idtech-state").mkdir()
scan = root / "generate-idtech.sh"
scan.write_text("#!/bin/sh\n# host stub: the launcher refreshes the list itself\n")
scan.chmod(0o755)
parts = [
    "<?xml version=\"1.0\"?>",
    "<systemList>",
    "<system>",
    "<name>idtech</name><fullname>iDtech</fullname>",
    f"<path>{scripts}</path>",
    "<extension>.sh</extension>",
    "<command>/bin/true %ROM%</command>",
    "<theme>idtech</theme>",
    "</system>",
    "</systemList>",
]
(root / "idtech.cfg").write_text("\n".join(parts) + "\n")
print("library fixtures ready")
PY

run_nav() {
  ONION_SHARE="$share" SDL_VIDEODRIVER=offscreen ./onion-launcher --dump-nav "$1"
}

ONION_SYSTEMS="$root/empty.cfg" \
ONION_ROM_PREFIX="$root/empty-roms" \
ONION_STATE_DIR="$root/empty-state" \
ONION_SYSTEM_CFG="$root/empty-state/system.cfg" \
ONION_EXPECT_EMPTY=1 \
  run_nav "$root/empty-out"

ONION_SYSTEMS="$root/missing.cfg" \
ONION_ROM_PREFIX="$root/missing-roms" \
ONION_STATE_DIR="$root/missing-state" \
ONION_SYSTEM_CFG="$root/missing-state/system.cfg" \
ONION_LIBRETRO_DIR="$root/missing-cores" \
ONION_EXPECT_MISSING_CORE=1 \
  run_nav "$root/missing-out"

ONION_SYSTEMS="$root/hack.cfg" \
ONION_ROM_PREFIX="$root/hack-roms" \
ONION_STATE_DIR="$root/hack-state" \
ONION_SYSTEM_CFG="$root/hack-state/system.cfg" \
ONION_EXPECT_NO_HACK=1 \
  run_nav "$root/hack-out"

ONION_SYSTEMS="$root/idtech.cfg" \
ONION_ROM_PREFIX="$root/idtech-roms" \
ONION_STATE_DIR="$root/idtech-state" \
ONION_SYSTEM_CFG="$root/idtech-state/system.cfg" \
ONION_IDTECH_SCAN="$root/generate-idtech.sh" \
ONION_EXPECT_IDTECH=1 \
  run_nav "$root/idtech-out"

echo "library checks passed"
