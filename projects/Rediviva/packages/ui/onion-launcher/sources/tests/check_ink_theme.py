#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Check the shipped Ink theme without starting the launcher.

Run from anywhere:

  python3 projects/Rediviva/packages/ui/onion-launcher/sources/tests/check_ink_theme.py

The script uses the Python standard library. It reads theme.json and PNG
headers. It does not decode pixels and it does not import skia.
"""

import hashlib
import json
import os
import struct
import sys
from pathlib import Path

SOURCES = Path(__file__).resolve().parents[1]
THEME = SOURCES / "themes" / "ink"
DEFAULT = SOURCES / "themes" / "default"
PACK = SOURCES.parent / "packs" / "Rediviva-mono-system-art"

# theme.json for Default at the time Ink was added. Any edit should fail
# this check until the hash is updated on purpose.
DEFAULT_THEME_SHA256 = "9826bd039149a398124da805f7c1a22502b2639fae2ac68d5c4d2ceb22fd5132"

TILES = (
    "32X", "5200", "7800", "amiga", "arcade", "atari", "atarist", "c64",
    "col", "cpc", "cps1", "cps2", "cps3", "dos", "dreamcast", "fairchild",
    "fc", "fds", "gb", "gba", "gbc", "gg", "gw", "itv", "lynx", "md",
    "megaduck", "ms", "msx", "n64", "nds", "neocd", "neogeo", "ngp", "ody",
    "pce", "pcecd", "pico", "poke", "ports", "ps", "psp", "satella",
    "saturn", "scummvm", "segacd", "segasgone", "sfc", "sgb", "sgfx",
    "sufami", "supervision", "tic", "vb", "vdp", "vectrex", "ws", "zxs",
)

FIXED_COLORS = {
    "background": "#000000",
    "highlight": "#0C7FA0",
    "list": "#F4EBDD",
    "title": "#F4EBDD",
    "grid": "#F4EBDD",
    "batteryGreen": "#8BC34A",
    "batteryAmber": "#F2C14E",
    "batteryRed": "#E5604D",
    "led": "#0C7FA0",
}

REQUIRED_COLOR_KEYS = (
    "background", "highlight", "list", "title", "hint", "page", "total",
    "battery", "batteryGreen", "batteryAmber", "batteryRed", "grid",
    "gridSelected", "icon", "led",
)

HOME = ("ic-game", "ic-recent", "ic-favorite", "ic-setting")
SETTINGS = (
    "shutdown", "restart", "language", "brightness", "wifi", "menusound",
    "sleeptimer", "clock", "themes", "bluetooth", "services", "retroarch32",
    "retroarch64", "scummvm", "portmaster", "filemanager", "rclonebackup",
    "rclonerestore", "mountnfs", "removedotfiles", "scanidtech", "scanscummvm",
)
RATINGS = ("great", "good", "rough", "experimental")
CREDIT = "Rediviva monochrome system tiles - Dan Tappan, CC BY 4.0"

failures = []


def fail(text):
    failures.append(text)


def png_ihdr(path):
    data = path.read_bytes()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        return None
    if data[12:16] != b"IHDR":
        return None
    if struct.unpack(">I", data[8:12])[0] < 13 or len(data) < 26:
        return None
    width, height, bit, color = struct.unpack(">IIBB", data[16:26])
    return width, height, bit, color


def valid_color(value):
    if not isinstance(value, str):
        return False
    if len(value) == 7 and value[0] == "#":
        hexes = value[1:]
    elif len(value) == 4 and value[0] == "#":
        hexes = value[1:]
    else:
        return False
    return all(ch in "0123456789abcdefABCDEF" for ch in hexes)


def expect_relative_link(path, under):
    if not path.is_symlink():
        fail(f"{path.name} is not a symlink")
        return
    raw = os.readlink(path)
    if raw.startswith("/") or raw.startswith("~"):
        fail(f"{path.name} link is not relative: {raw}")
        return
    if not path.exists():
        fail(f"{path.name} link does not resolve: {raw}")
        return
    resolved = path.resolve()
    try:
        resolved.relative_to(under.resolve())
    except ValueError:
        fail(f"{path.name} does not resolve under {under.name}")
        return
    if path.is_file() and path.stat().st_size <= 0:
        fail(f"{path.name} is empty")


def main():
    if len(TILES) != 58 or len(set(TILES)) != 58:
        fail("tile list is not 58 unique names")

    manifest = THEME / "theme.json"
    if not manifest.is_file():
        fail("themes/ink/theme.json is missing")
        report()
        return 1
    try:
        theme = json.loads(manifest.read_text())
    except json.JSONDecodeError as exc:
        fail(f"theme.json is not JSON: {exc}")
        report()
        return 1

    name = theme.get("name")
    if not isinstance(name, str) or not name.strip():
        fail("name is empty")
    elif name.strip() == "Default" or name.strip().lower() in {"default", "builtin", "dusk"}:
        fail(f"name is {name!r}")

    for key in ("colors", "fonts", "battery", "layout", "hideLabels"):
        if key not in theme:
            fail(f"missing {key}")

    colors = theme.get("colors")
    if not isinstance(colors, dict):
        fail("colors is missing")
        colors = {}
    for key in REQUIRED_COLOR_KEYS:
        if key not in colors:
            fail(f"missing colors.{key}")
    if "listSelected" in colors:
        fail("colors.listSelected is set")
    if "led" not in colors:
        fail("colors.led is missing")
    for key, value in colors.items():
        if not valid_color(value):
            fail(f"colors.{key} is not a #RRGGBB or #RGB color")
    for key, expected in FIXED_COLORS.items():
        if colors.get(key) != expected:
            fail(f"colors.{key} is {colors.get(key)!r}, expected {expected}")

    default_manifest = DEFAULT / "theme.json"
    if not default_manifest.is_file():
        fail("themes/default/theme.json is missing")
    else:
        digest = hashlib.sha256(default_manifest.read_bytes()).hexdigest()
        if digest != DEFAULT_THEME_SHA256:
            fail("themes/default/theme.json changed")
        else:
            default = json.loads(default_manifest.read_text())
            for key in ("fonts", "battery", "layout", "hideLabels"):
                if theme.get(key) != default.get(key):
                    fail(f"{key} does not match Default")

    if (THEME / "backgrounds").exists() or (THEME / "fonts").exists():
        fail("Ink ships backgrounds/ or fonts/")

    notice = THEME / "LICENSE-MONO-TILES.txt"
    if not notice.is_file() or notice.is_symlink():
        fail("Ink tile license notice is missing")
    else:
        text = notice.read_text()
        if CREDIT not in text:
            fail("Ink tile license notice is missing the credit line")
        if "trade dress" not in text:
            fail("Ink tile license notice is missing the trademark warning")
    pack_notice = PACK / "NOTICE.txt"
    if not pack_notice.is_file():
        fail("pack NOTICE.txt is missing")
    elif notice.is_file() and notice.read_bytes() != pack_notice.read_bytes():
        fail("Ink tile license notice does not match the pack notice")
    cc_pack = PACK / "CC-BY-4.0.txt"
    if not cc_pack.is_file() or not cc_pack.read_text().startswith("Attribution 4.0 International"):
        fail("pack CC-BY-4.0.txt is missing")
    expect_relative_link(THEME / "CC-BY-4.0.txt", DEFAULT)

    for stem in TILES:
        path = THEME / "icons" / f"{stem}.png"
        if not path.is_file():
            fail(f"missing {stem}.png")
            continue
        if path.is_symlink():
            fail(f"{stem}.png is a symlink")
            continue
        header = png_ihdr(path)
        if header is None:
            fail(f"{stem}.png is not a PNG")
            continue
        width, height, bit, color = header
        if (width, height) != (120, 130):
            fail(f"{stem}.png is {width}x{height}")
        if bit != 8 or color != 6:
            fail(f"{stem}.png is not 8-bit RGBA")
        default_tile = DEFAULT / "icons" / f"{stem}.png"
        if default_tile.is_file() and path.read_bytes() == default_tile.read_bytes():
            fail(f"{stem}.png matches the Default tile")
        pack_png = PACK / "png" / f"{stem}.png"
        pack_svg = PACK / "svg" / f"{stem}.svg"
        if not pack_png.is_file() or pack_png.read_bytes() != path.read_bytes():
            fail(f"{stem}.png does not match the pack PNG")
        if not pack_svg.is_file():
            fail(f"{stem}.svg is missing")
        else:
            svg = pack_svg.read_text()
            if '<rect width="120" height="130" fill="#000000"/>' not in svg:
                fail(f"{stem}.svg has no solid black background")

    for stem in HOME:
        for face in ("n", "f"):
            expect_relative_link(THEME / "icons" / f"{stem}-{face}.png", DEFAULT / "icons")
    for slug in SETTINGS:
        for face in ("n", "f"):
            expect_relative_link(THEME / "icons" / f"icon-{slug}-{face}.png", DEFAULT / "icons")
    for pill in RATINGS:
        expect_relative_link(THEME / "icons" / f"rating-{pill}.png", DEFAULT / "icons")

    sound = THEME / "sound"
    if not sound.is_symlink():
        fail("sound is not a symlink")
    else:
        raw = os.readlink(sound)
        if raw.startswith("/") or not (sound / "bgm.mp3").is_file():
            fail("sound/bgm.mp3 does not resolve")
        else:
            try:
                (sound / "bgm.mp3").resolve().relative_to((DEFAULT / "sound").resolve())
            except ValueError:
                fail("sound/bgm.mp3 is not Default's track")

    for name in (
        "CC0-1.0.txt",
        "LICENSE-ICONS.txt",
        "LICENSE-EMOJI.txt",
        "LICENSE-BGM.txt",
        "LICENSE-SYSTEM-ART.txt",
    ):
        expect_relative_link(THEME / name, DEFAULT)

    report()
    return 1 if failures else 0


def report():
    if failures:
        print(f"ink theme: {len(failures)} failure(s)", file=sys.stderr)
        for item in failures:
            print(f"  {item}", file=sys.stderr)
    else:
        print("ink theme: ok")


if __name__ == "__main__":
    sys.exit(main())
