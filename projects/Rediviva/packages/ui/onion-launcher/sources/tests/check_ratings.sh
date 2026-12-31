#!/bin/bash
# Render a system grid with badges and check the pixels.
# Page 1 holds a Great tile, a Good tile, a Rough tile, Saturn's new art,
# an unrated tile, and a tile with no art. A second theme with no badge
# files must fall back to the Default pills. A third theme that ships its
# own great pill must use that file and still fall back for the others.
set -euo pipefail
cd "$(dirname "$0")/.."
root="$(mktemp -d)"
trap 'rm -rf "$root"' EXIT

python3 - "$root" << 'PY'
import sys
from pathlib import Path
root = Path(sys.argv[1])
# Slot order is the grid order. Saturn is slot 3 so the fourth-cell frame
# focuses it. notile has no picture, so its corner stays empty of a badge.
systems = [
    ("gb", "gb", "Game Boy", ".gb"),
    ("gbc", "gbc", "Game Boy Color", ".gbc"),
    ("n64", "n64", "Nintendo 64", ".z64"),
    ("saturn", "saturn", "Saturn", ".chd"),
    ("psp", "psp", "PlayStation Portable", ".iso"),
    ("nds", "nds", "Nintendo DS", ".nds"),
    ("virtualboy", "virtualboy", "Virtual Boy", ".vb"),
    ("notile", "notile", "No Tile", ".bin"),
]
parts = ['<?xml version="1.0"?>', "<systemList>"]
for name, _theme, full, ext in systems:
    folder = root / "roms" / name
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
(root / "es_systems.cfg").write_text("\n".join(parts) + "\n")
(root / "state").mkdir()
PY

share="$(pwd)"
frames="$root/frames"
mkdir -p "$frames"
ONION_SYSTEMS="$root/es_systems.cfg" \
ONION_ROM_PREFIX="$root/roms" \
ONION_STATE_DIR="$root/state" \
ONION_SHARE="$share" \
SDL_VIDEODRIVER=offscreen \
  ./onion-launcher --dump-nav "$frames"

# Custom theme: every system picture, none of the badge files.
plain="$root/plain-theme"
mkdir -p "$plain/icons"
for icon in themes/default/icons/*.png; do
  base="$(basename "$icon")"
  case "$base" in
    rating-*) continue ;;
  esac
  ln -s "$share/$icon" "$plain/icons/$base"
done
cat > "$plain/theme.json" << 'EOF'
{
  "format": 1,
  "name": "Plain",
  "colors": { "background": "#2B2A28", "highlight": "#E8A0CC" }
}
EOF
printf '%s\n' "$plain" > "$root/state/current-theme"
plain_ppm="$root/plain-systems.ppm"
ONION_SYSTEMS="$root/es_systems.cfg" \
ONION_ROM_PREFIX="$root/roms" \
ONION_STATE_DIR="$root/state" \
ONION_SHARE="$share" \
SDL_VIDEODRIVER=offscreen \
  ./onion-launcher --dump-systems "$plain_ppm"

# Same theme, plus a solid blue great badge. Good must still fall back.
own="$root/own-theme"
mkdir -p "$own/icons"
for icon in themes/default/icons/*.png; do
  base="$(basename "$icon")"
  case "$base" in
    rating-*) continue ;;
  esac
  ln -s "$share/$icon" "$own/icons/$base"
done
python3 - "$own/icons/rating-great.png" << 'PY'
import struct, sys, zlib
from pathlib import Path
path, = sys.argv[1:]
w, h = 25, 15
rgb = bytes((0x22, 0x44, 0xFF))

def chunk(tag, data):
    return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)

raw = b"".join(b"\x00" + rgb * w for _ in range(h))
png = b"\x89PNG\r\n\x1a\n"
png += chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
png += chunk(b"IDAT", zlib.compress(raw, 9))
png += chunk(b"IEND", b"")
Path(path).write_bytes(png)
PY
cat > "$own/theme.json" << 'EOF'
{
  "format": 1,
  "name": "Own Badges",
  "colors": { "background": "#2B2A28", "highlight": "#E8A0CC" }
}
EOF
mkdir -p "$root/own-state"
printf '%s\n' "$own" > "$root/own-state/current-theme"
own_ppm="$root/own-systems.ppm"
ONION_SYSTEMS="$root/es_systems.cfg" \
ONION_ROM_PREFIX="$root/roms" \
ONION_STATE_DIR="$root/own-state" \
ONION_SHARE="$share" \
SDL_VIDEODRIVER=offscreen \
  ./onion-launcher --dump-systems "$own_ppm"

python3 - "$frames" "$plain_ppm" "$own_ppm" << 'PY'
import sys
from pathlib import Path

sys.path.insert(0, str(Path("tests").resolve()))
from check_ratings import png_rgba

GREAT = (0xE8, 0xA0, 0xCC)
GOOD = (0x8B, 0xC3, 0x4A)
ROUGH = (0xF2, 0xC1, 0x4E)
CHARCOAL = (0x2B, 0x2A, 0x28)
BLUE = (0x22, 0x44, 0xFF)
BG = (0x2B, 0x2A, 0x28)


def ppm(path):
    data = Path(path).read_bytes()
    header, _, rest = data.partition(b"\n")
    if header != b"P6":
        raise SystemExit("%s is not a PPM" % path)
    dims, _, rest = rest.partition(b"\n")
    width, height = (int(part) for part in dims.split())
    depth, _, pixels = rest.partition(b"\n")
    if width != 640 or height != 480 or depth != b"255" or len(pixels) != width * height * 3:
        raise SystemExit("%s is %sx%s" % (path, width, height))
    return pixels


def px(pixels, x, y):
    i = (y * 640 + x) * 3
    return tuple(pixels[i:i + 3])


def near(got, want, tol=8):
    return all(abs(a - b) <= tol for a, b in zip(got, want))


def art_origin(slot):
    col = slot % 4
    row = slot // 4
    return col * 160 + 20, 52 if row == 0 else 224


def badge_sample(slot):
    """Exact fill pixel of a Default 27x17 badge: image + (4, 8)."""
    ax, ay = art_origin(slot)
    return ax + 96, ay + 10


def require(cond, message):
    if not cond:
        raise SystemExit(message)


frames = Path(sys.argv[1])
first = ppm(frames / "grid-page1-first.ppm")
fourth = ppm(frames / "grid-page1-fourth.ppm")

# Slot 0 Great, focused on the first frame and idle on the fourth.
gx, gy = badge_sample(0)
require(px(first, gx, gy) == GREAT, "focused GB badge is %s" % (px(first, gx, gy),))
require(px(fourth, gx, gy) == GREAT, "idle GB badge is %s" % (px(fourth, gx, gy),))
require(px(first, gx - 4, gy) == CHARCOAL, "badge ring is %s" % (px(first, gx - 4, gy),))

# The badge itself does not change when the cursor moves.
ax, ay = art_origin(0)
for y in range(ay + 2, ay + 19):
    for x in range(ax + 92, ax + 119):
        if px(first, x, y) != px(fourth, x, y):
            raise SystemExit("GB badge changed with focus at %d,%d" % (x, y))

nx, ny = badge_sample(2)
require(px(first, nx, ny) == GOOD, "N64 badge is %s" % (px(first, nx, ny),))
sx, sy = badge_sample(3)
require(px(fourth, sx, sy) == ROUGH, "focused Saturn badge is %s" % (px(fourth, sx, sy),))
require(px(first, sx, sy) == ROUGH, "idle Saturn badge is %s" % (px(first, sx, sy),))
px_, py = badge_sample(4)
require(px(first, px_, py) == ROUGH, "PSP badge is %s" % (px(first, px_, py),))

# Saturn's picture is saturn.png, not the Satellaview drawing.
def composite(path):
    w, h, raw = png_rgba(path)
    out = bytearray()
    for i in range(0, len(raw), 4):
        r, g, b, a = raw[i:i + 4]
        if a == 255:
            out += bytes((r, g, b))
        else:
            out += bytes((
                (r * a + BG[0] * (255 - a)) // 255,
                (g * a + BG[1] * (255 - a)) // 255,
                (b * a + BG[2] * (255 - a)) // 255,
            ))
    return w, h, bytes(out)


def screen_at(frame, origin, x, y):
    ax, ay = origin
    return px(frame, ax + x, ay + y)


sat_w, sat_h, saturn = composite("themes/default/icons/saturn.png")
_old_w, _old_h, satella = composite("themes/default/icons/satella.png")
origin = art_origin(3)
differing = None
for y in range(sat_h):
    if 2 <= y <= 18:
        continue  # the badge covers this band on the right
    for x in range(70):
        i = (y * sat_w + x) * 3
        if saturn[i:i + 3] != satella[i:i + 3] and saturn[i:i + 3] != bytes(BG):
            differing = (x, y, tuple(saturn[i:i + 3]), tuple(satella[i:i + 3]))
            break
    if differing:
        break
require(differing is not None, "saturn.png and satella.png did not differ")
dx, dy, want, other = differing
got = screen_at(fourth, origin, dx, dy)
require(got == want, "Saturn tile pixel %s is %s, saturn.png is %s" % ((dx, dy), got, want))
require(got != other, "Saturn tile still shows the Satellaview picture")

# Virtual Boy is unrated, so the art under the badge anchor matches vb.png.
vb_w, vb_h, vb = composite("themes/default/icons/vb.png")
vb_origin = art_origin(6)
for y in range(2, 19):
    for x in range(92, 119):
        i = (y * vb_w + x) * 3
        got = screen_at(first, vb_origin, x, y)
        want = tuple(vb[i:i + 3])
        if not near(got, want, 2):
            raise SystemExit("unrated Virtual Boy gained a badge at %d,%d (%s vs %s)" % (x, y, got, want))

# notile has no picture. The badge sample stays off the pill colors.
ex, ey = badge_sample(7)
empty = px(first, ex, ey)
for color, name in ((GREAT, "great"), (GOOD, "good"), (ROUGH, "rough")):
    require(not near(empty, color, 24), "unpainted no-tile sample looks %s: %s" % (name, empty))

plain = ppm(sys.argv[2])
require(px(plain, gx, gy) == GREAT, "theme without pills did not fall back: %s" % (px(plain, gx, gy),))
require(px(plain, nx, ny) == GOOD, "theme without pills lost the good badge: %s" % (px(plain, nx, ny),))

own = ppm(sys.argv[3])
require(px(own, gx, gy) == BLUE, "custom great pill is %s" % (px(own, gx, gy),))
require(px(own, nx, ny) == GOOD, "custom theme did not fall back for good: %s" % (px(own, nx, ny),))
print("rating frames ok")
PY

echo "rating render checks passed"
