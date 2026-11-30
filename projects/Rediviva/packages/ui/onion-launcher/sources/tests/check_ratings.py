#!/usr/bin/env python3
"""Check ratings.cfg against the generated es_systems list and the tiles.

Every id must be an EmulationStation system name from add_es_system plus
the matching config/emulators file. Every rated system must resolve through
catalog.c's ICON_MAP to a real PNG. A system with no tile is reported.
This script does not invent a picture for it.

megacd is the known gap: it is rated, and there is no megacd.png and no
map entry. segacd.png is a different file. It is reported, not created.
"""

import re
import struct
import sys
import zlib
from pathlib import Path


KNOWN_NO_ART = {"megacd"}
PILL_SIZE = (27, 17)
TILE_SIZE = (120, 130)
NEW_TILES = ("n64.png", "dreamcast.png", "saturn.png", "psp.png")
PILLS = {
    "rating-great.png": (0xE8, 0xA0, 0xCC),
    "rating-good.png": (0x8B, 0xC3, 0x4A),
    "rating-rough.png": (0xF2, 0xC1, 0x4E),
    "rating-experimental.png": (0xE5, 0x60, 0x4D),
}
REQUIRED_MAP = {
    "saturn": "saturn",
    "satellaview": "satella",
    "megadrivejp": "md",
    "genh": "md",
    "megadriveh": "md",
    "nesh": "fc",
    "snesh": "sfc",
    "snes-msu1": "sfc",
    "gbh": "gb",
    "gbch": "gbc",
    "ggh": "gg",
    "gbah": "gba",
    "gbav": "gba",
}


def repo_root():
    cur = Path(__file__).resolve().parent
    for _ in range(10):
        conf = cur / "config" / "emulators"
        mk = cur / "projects/Rediviva/packages/virtual/emulators/package.mk"
        if conf.is_dir() and mk.is_file():
            return cur
        cur = cur.parent
    raise SystemExit("could not find the repo root from check_ratings.py")


def png_rgba(path):
    """Decode an 8-bit RGB or RGBA PNG. No interlacing."""
    data = Path(path).read_bytes()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise SystemExit("%s is not a PNG" % path)
    pos = 8
    width = height = depth = color = interlace = None
    idat = b""
    while pos + 8 <= len(data):
        length = struct.unpack(">I", data[pos:pos + 4])[0]
        kind = data[pos + 4:pos + 8]
        chunk = data[pos + 8:pos + 8 + length]
        pos += 12 + length
        if kind == b"IHDR":
            width, height, depth, color, _comp, _filt, interlace = struct.unpack(">IIBBBBB", chunk)
        elif kind == b"IDAT":
            idat += chunk
        elif kind == b"IEND":
            break
    if interlace != 0 or depth != 8 or color not in (2, 6):
        raise SystemExit("%s is not an 8-bit RGB or RGBA PNG" % path)
    channels = 3 if color == 2 else 4
    stride = width * channels
    raw = zlib.decompress(idat)
    rows = []
    index = 0
    prev = bytearray(stride)

    def paeth(left, up, up_left):
        estimate = left + up - up_left
        dist_left = abs(estimate - left)
        dist_up = abs(estimate - up)
        dist_ul = abs(estimate - up_left)
        if dist_left <= dist_up and dist_left <= dist_ul:
            return left
        if dist_up <= dist_ul:
            return up
        return up_left

    for _y in range(height):
        filt = raw[index]
        index += 1
        row = bytearray(raw[index:index + stride])
        index += stride
        if filt == 1:
            for x in range(stride):
                left = row[x - channels] if x >= channels else 0
                row[x] = (row[x] + left) & 255
        elif filt == 2:
            for x in range(stride):
                row[x] = (row[x] + prev[x]) & 255
        elif filt == 3:
            for x in range(stride):
                left = row[x - channels] if x >= channels else 0
                row[x] = (row[x] + (left + prev[x]) // 2) & 255
        elif filt == 4:
            for x in range(stride):
                left = row[x - channels] if x >= channels else 0
                up = prev[x]
                up_left = prev[x - channels] if x >= channels else 0
                row[x] = (row[x] + paeth(left, up, up_left)) & 255
        elif filt != 0:
            raise SystemExit("%s uses PNG filter %s" % (path, filt))
        prev = row
        if color == 2:
            rgba = bytearray()
            for x in range(width):
                rgba += row[x * 3:x * 3 + 3] + b"\xff"
            rows.append(bytes(rgba))
        else:
            rows.append(bytes(row))
    return width, height, b"".join(rows)


def png_size(path):
    data = Path(path).read_bytes()
    if data[12:16] != b"IHDR":
        raise SystemExit("%s has no IHDR" % path)
    return struct.unpack(">II", data[16:24])


def conf_value(text, key):
    match = re.search(r'^%s="(.*)"\s*$' % key, text, re.M)
    return match.group(1) if match else ""


def load_es_systems(root):
    mk = (root / "projects/Rediviva/packages/virtual/emulators/package.mk").read_text()
    added = re.findall(r"^\s*add_es_system\s+(\S+)", mk, re.M)
    systems = {}
    missing = []
    for name in added:
        path = root / "config" / "emulators" / ("%s.conf" % name)
        if not path.is_file():
            missing.append(name)
            continue
        text = path.read_text(errors="replace")
        es_name = conf_value(text, "SYSTEM_NAME") or name
        theme = conf_value(text, "SYSTEM_THEME") or es_name
        systems[es_name] = theme
    return added, systems, missing


def load_icon_map(catalog_text):
    start = catalog_text.index("static const IconMap ICON_MAP[]")
    end = catalog_text.index("void catalog_onion_icon", start)
    pairs = re.findall(r'\{\s*"([^"]+)"\s*,\s*"([^"]+)"\s*\}', catalog_text[start:end])
    return dict(pairs)


def load_ratings(path):
    rows = []
    for line_no, raw in enumerate(path.read_text().splitlines(), 1):
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        if line.count("=") != 1:
            raise SystemExit("%s:%d is not system_id=level" % (path, line_no))
        system_id, level = (part.strip() for part in line.split("=", 1))
        rows.append((line_no, system_id, level))
    return rows


def art_stem(theme, icon_map):
    key = theme.lower()
    return icon_map.get(key, key)


def main():
    root = repo_root()
    launcher = root / "projects/Rediviva/packages/ui/onion-launcher"
    icons = launcher / "sources/themes/default/icons"
    ratings_path = launcher / "sources/data/ratings.cfg"
    catalog_text = (launcher / "sources/src/catalog.c").read_text()
    failures = []

    def fail(message):
        failures.append(message)
        print("FAIL", message)

    added, systems, missing_conf = load_es_systems(root)
    if missing_conf:
        fail("add_es_system entries with no conf: %s" % ", ".join(missing_conf))
    if len(added) != 120:
        fail("expected 120 add_es_system entries, found %d" % len(added))
    icon_map = load_icon_map(catalog_text)
    if "genesis-h" in icon_map:
        fail("genesis-h is still in ICON_MAP, but the shipped theme id is genh")
    for source, dest in REQUIRED_MAP.items():
        got = icon_map.get(source)
        if got != dest:
            fail("ICON_MAP %s -> %s, wanted %s" % (source, got, dest))
    if '"psp", "PSP"' not in catalog_text:
        fail("catalog_onion_label has no PSP caption")

    rows = load_ratings(ratings_path)
    seen = {}
    for line_no, system_id, level in rows:
        if level not in ("great", "good", "rough", "experimental"):
            fail("%s:%d has unknown level %s" % (ratings_path.name, line_no, level))
        if system_id in seen:
            fail("duplicate rating for %s" % system_id)
        seen[system_id] = level
        if system_id not in systems:
            fail("rating id %s is not an es_systems name" % system_id)
    for banned in ("gamecube", "virtualboy", "gameandwatch", "tools"):
        if banned in seen:
            fail("%s must not be rated" % banned)
    if len(seen) != 52:
        fail("expected 52 ratings, found %d" % len(seen))

    missing_art = []
    for system_id, level in sorted(seen.items()):
        theme = systems.get(system_id, "")
        stem = art_stem(theme, icon_map)
        png = icons / ("%s.png" % stem)
        if not png.is_file():
            missing_art.append((system_id, theme, stem))
            print("REPORT %s (theme %s) has no icons/%s.png" % (system_id, theme, stem))
    unexpected = [item for item in missing_art if item[0] not in KNOWN_NO_ART]
    if unexpected:
        fail("rated systems with no tile: %s" % ", ".join(item[0] for item in unexpected))
    for known in sorted(KNOWN_NO_ART):
        if known not in {item[0] for item in missing_art}:
            print("NOTE %s now has a tile; the known-gap list can drop it" % known)
        else:
            print("REPORT %s stays unpainted. No tile was invented for it." % known)

    for name in NEW_TILES:
        path = icons / name
        if not path.is_file():
            fail("missing %s" % name)
            continue
        if png_size(path) != TILE_SIZE:
            fail("%s is %s, wanted 120x130" % (name, png_size(path)))
    for name, fill in PILLS.items():
        path = icons / name
        if not path.is_file():
            fail("missing %s" % name)
            continue
        width, height, pixels = png_rgba(path)
        if (width, height) != PILL_SIZE:
            fail("%s is %dx%d, wanted 27x17" % (name, width, height))
            continue
        # Middle of the left fill, inside the capsule and outside the emoji.
        offset = (8 * width + 4) * 4
        got = tuple(pixels[offset:offset + 3])
        if got != fill:
            fail("%s fill pixel is %s, wanted %s" % (name, got, fill))
        if pixels[0:4] != b"\x00\x00\x00\x00":
            fail("%s corner is not transparent" % name)

    if failures:
        print("%d ratings check(s) failed" % len(failures))
        return 1
    print("ratings.cfg: %d ids, all present in es_systems" % len(seen))
    print("tiles: %d rated systems resolve to a PNG, %d reported with no art" % (
        len(seen) - len(missing_art), len(missing_art)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
