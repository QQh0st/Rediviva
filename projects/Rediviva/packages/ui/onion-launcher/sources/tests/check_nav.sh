#!/bin/bash
# Render the home screen and both system-grid pages, and check the selection.
# The game-list footer is "A Select | B Back | Y Favorite | X Info | Left/Right Page Up/Down".
# The About footer is "B Back | Left/Right Page Up/Down".
# dump-nav also checks text-list paging (first page, middle row, last
# partial page, a short list), About paging with Left/Right, that both
# footers fit at 640 px on Default, Ink, Minimalist, and Dot Matrix,
# and that "131/408" is not clipped.
set -e
cd "$(dirname "$0")/.."
root="$(mktemp -d)"
trap 'rm -rf "$root"' EXIT

python3 - "$root" << 'PY'
import sys
from pathlib import Path
root = Path(sys.argv[1])
systems = [
    ("atari7800", "Atari 7800", ".a78"),
    ("gamegear", "Game Gear", ".gg"),
    ("gb", "GB", ".gb"),
    ("gbc", "GBC", ".gbc"),
    ("mastersystem", "Master System", ".sms"),
    ("genesis", "Genesis", ".md"),
    ("nes", "NES", ".nes"),
    ("ngp", "NG Pocket", ".ngp"),
    ("pcengine", "PC Engine", ".pce"),
    ("pcenginecd", "PC Engine CD", ".chd"),
    ("pico-8", "PICO-8", ".p8"),
    ("ports", "Ports", ".sh"),
    ("scummvm", "ScummVM", ".scummvm"),
    ("sega32x", "Sega 32X", ".32x"),
    ("segacd", "Sega CD", ".chd"),
    ("snes", "SNES", ".sfc"),
]
parts = ["<?xml version=\"1.0\"?>", "<systemList>"]
for name, full, ext in systems:
    folder = root / "roms" / name
    folder.mkdir(parents=True)
    (folder / ("Game" + ext)).write_text("rom")
    if name == "ports":
        (folder / "PortMaster").mkdir()
        (folder / "PortMaster.sh").write_text("#!/bin/sh\n")
    parts.append(
        "<system>"
        f"<name>{name}</name><fullname>{full}</fullname>"
        f"<path>/storage/roms/{name}</path>"
        f"<extension>{ext}</extension>"
        "<command>/bin/true %ROM%</command>"
        f"<theme>{'pico8' if name == 'pico-8' else name}</theme>"
        "</system>"
    )
parts.append("</systemList>")
(root / "es_systems.cfg").write_text("\n".join(parts) + "\n")
(root / "state").mkdir()
print("library", len(systems))
PY

share="$(pwd)"
out="$root/frames"
mkdir -p "$out"
ONION_SYSTEMS="$root/es_systems.cfg" \
ONION_ROM_PREFIX="$root/roms" \
ONION_STATE_DIR="$root/state" \
ONION_SYSTEM_CFG="$root/state/system.cfg" \
ONION_SHARE="$share" \
SDL_VIDEODRIVER=offscreen \
  ./onion-launcher --dump-nav "$out"

# A custom highlight must drive the brackets, including a system with no picture.
custom="$root/custom-theme"
mkdir -p "$custom/icons"
ln -s "$share/themes/default/icons/"*.png "$custom/icons/"
rm -f "$custom/icons/gb.png"
cat > "$custom/theme.json" << 'EOF'
{
  "format": 1,
  "name": "Pocket Custom",
  "colors": {
    "background": "#101820",
    "highlight": "#33CC66",
    "list": "#F4EBDD",
    "title": "#F4EBDD",
    "hint": "#D8BC7E",
    "page": "#D8BC7E",
    "grid": "#F4EBDD",
    "gridSelected": "#101820"
  }
}
EOF
printf '%s\n' "$custom" > "$root/state/current-theme"
python3 - "$root" << 'PY'
import sys
from pathlib import Path
root = Path(sys.argv[1])
parts = ["<?xml version=\"1.0\"?>", "<systemList>"]
for name, full, ext in (("gb", "GB", ".gb"), ("fc", "NES", ".nes")):
    folder = root / "missing" / name
    folder.mkdir(parents=True)
    (folder / ("Game" + ext)).write_text("rom")
    parts.append(
        "<system>"
        f"<name>{name}</name><fullname>{full}</fullname>"
        f"<path>/storage/roms/{name}</path>"
        f"<extension>{ext}</extension>"
        "<command>/bin/true %ROM%</command>"
        f"<theme>{name}</theme>"
        "</system>"
    )
parts.append("</systemList>")
(root / "missing.cfg").write_text("\n".join(parts) + "\n")
PY
custom_out="$root/custom-frames"
mkdir -p "$custom_out"
ONION_SYSTEMS="$root/missing.cfg" \
ONION_ROM_PREFIX="$root/missing" \
ONION_STATE_DIR="$root/state" \
ONION_SYSTEM_CFG="$root/state/system.cfg" \
ONION_SHARE="$share" \
SDL_VIDEODRIVER=offscreen \
  ./onion-launcher --dump-nav "$custom_out"

python3 - "$out" "$custom_out" << 'PY'
import hashlib, sys
from pathlib import Path
out = Path(sys.argv[1])
custom = Path(sys.argv[2])
gb = Path("themes/default/icons/gb.png")
digest = hashlib.sha256(gb.read_bytes()).hexdigest()
# gb.png is a byte copy of gbc.png.
expect = "ad08e5bafaa30377f3232451776582d0c45dba47c0688c7ab086eae5b84a49cc"
if digest != expect:
    raise SystemExit(f"gb.png changed: {digest}")

def ppm(path):
    data = path.read_bytes()
    header, rest = data.split(b"\n", 1)
    if header != b"P6":
        raise SystemExit(path)
    size, rest = rest.split(b"\n", 1)
    w, h = (int(n) for n in size.split())
    depth, pixels = rest.split(b"\n", 1)
    if w != 640 or h != 480 or depth != b"255" or len(pixels) != w * h * 3:
        raise SystemExit(f"{path} is {w}x{h} {len(pixels)} bytes")
    return w, h, pixels

def px(pixels, x, y):
    i = (y * 640 + x) * 3
    return pixels[i:i+3]

for name in ("home-recents.ppm", "home-favorites.ppm", "grid-page1-first.ppm",
             "grid-page1-fourth.ppm", "grid-page2-first.ppm", "grid-page2-last.ppm",
             "grid-return.ppm", "gamelist.ppm",
             "recents-empty.ppm", "recents-one.ppm", "recents-two-left.ppm",
             "recents-two-right.ppm", "recents-page2.ppm",
             "recents-five-left.ppm", "recents-five-right.ppm",
             "chrome-home.ppm", "chrome-systems.ppm", "chrome-recents.ppm",
             "chrome-settings.ppm", "chrome-games.ppm", "chrome-favorites.ppm",
             "chrome-themes.ppm", "chrome-clock.ppm", "chrome-wifi.ppm",
             "chrome-long.ppm", "themes-back.ppm"):
    ppm(out / name)
# 16 systems fill both pages. The last console is slot 7 on page 2.
_, _, last = ppm(out / "grid-page2-last.ppm")
# Slot 7 bracket point for a 120x130 icon: art (500, 224), sample (498, 222).
focus = px(last, 498, 222)
if focus != bytes((0xE8, 0xA0, 0xCC)):
    raise SystemExit(f"page 2 focus is {focus.hex()}")
# Slot 6 stays unfocused: art (340, 224), sample (338, 222).
idle = px(last, 338, 222)
if idle == bytes((0xE8, 0xA0, 0xCC)):
    raise SystemExit("page 2 focus stayed on slot 6")
# Custom theme's first console has no gb.png. Its bracket is the custom green.
_, _, custom_grid = ppm(custom / "grid-page1-first.ppm")
custom_focus = px(custom_grid, 18, 50)
if custom_focus != bytes((0x33, 0xCC, 0x66)):
    raise SystemExit(f"custom focus is {custom_focus.hex()}, not the theme highlight")
print("nav frames ok")
PY

# Onion text lists (Minimalist, Dot Matrix) used to draw 2-letter glyphs
# on Wi-Fi, Bluetooth, and Services, and hid Root Password off the page.
# dump-nav may have written current-theme, so pin Default first.
printf '%s\n' "$share/themes/default" > "$root/state/current-theme"
lists="$root/lists"
mkdir -p "$lists"
ONION_SYSTEMS="$root/es_systems.cfg" \
ONION_ROM_PREFIX="$root/roms" \
ONION_STATE_DIR="$root/state" \
ONION_SHARE="$share" \
SDL_VIDEODRIVER=offscreen \
  ./onion-launcher --dump-lists "$lists"

for theme in minimalist dot-matrix; do
  printf '%s\n' "$share/themes/$theme" > "$root/state/current-theme"
  theme_lists="$root/lists-$theme"
  mkdir -p "$theme_lists"
  ONION_SYSTEMS="$root/es_systems.cfg" \
  ONION_ROM_PREFIX="$root/roms" \
  ONION_STATE_DIR="$root/state" \
  ONION_SHARE="$share" \
  SDL_VIDEODRIVER=offscreen \
    ./onion-launcher --dump-lists "$theme_lists"
done

# Hardware follow-up: Bluetooth scan stays a modal wait, list caches drop
# after a mutation, and a single tap does not blank box art.
python3 - << 'PY'
from pathlib import Path
text = Path("src/ui.c").read_text()
needles = [
    'run_progress(app, scan, NULL, buf, sizeof(buf), BT_MS_SCAN, "Scanning")',
    'wait_dismiss(app, "No Devices Found"',
    'bt_finish(app, 0, "Devices Found"',
    "app->bt_list_valid = 0;",
    "app->wifi_list_valid = 0;",
    "cached_texture_hit(app, item->image)",
    "note_selection_move(app)",
]
for needle in needles:
    if needle not in text:
        raise SystemExit(f"ui.c is missing {needle}")
if "JOB_BT_SCAN" in text:
    raise SystemExit("Bluetooth scan should use the modal progress screen")
reset = text.split("static void reset_selection(App *app)", 1)[1].split("static void note_selection_move", 1)[0]
if "arm_art_hold" in reset:
    raise SystemExit("opening a list should not blank box art")
print("launcher follow-up source checks ok")
PY

echo "navigation checks passed"
