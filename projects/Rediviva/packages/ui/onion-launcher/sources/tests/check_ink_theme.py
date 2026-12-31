#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Check the shipped Ink theme without starting the launcher.

Run from anywhere:

  python3 projects/Rediviva/packages/ui/onion-launcher/sources/tests/check_ink_theme.py

The script reads theme.json and PNG headers, then runs convert.py in a
temp directory and compares those bytes to the committed tiles. That
rerun needs Pillow and numpy. The image build does not. convert.py
pins the Lanczos pass order, so this byte compare does not depend on
whether the host Pillow is older than 13.
"""

import filecmp
import hashlib
import json
import os
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

from PIL import Image

SOURCES = Path(__file__).resolve().parents[1]
THEME = SOURCES / "themes" / "ink"
DEFAULT = SOURCES / "themes" / "default"
PACK = SOURCES.parent / "packs" / "Rediviva-mono-system-art"

# theme.json for Default when this check was last aligned.
DEFAULT_THEME_SHA256 = "c790d289959a93d90eda6f3915b7ef49b9aa47b161b40b98efcb14ef079e94e3"

FIXED_COLORS = {
    "background": "#000000",
    "highlight": "#8878C3",
    "list": "#F4EBDD",
    "title": "#F4EBDD",
    "hint": "#D8BC7E",
    "page": "#D8BC7E",
    "total": "#D8BC7E",
    "battery": "#D8BC7E",
    "batteryGreen": "#8BC34A",
    "batteryAmber": "#F2C14E",
    "batteryRed": "#E5604D",
    "grid": "#F4EBDD",
    "gridSelected": "#000000",
    "icon": "#D8BC7E",
    "led": "#7333FF",
}

REQUIRED_COLOR_KEYS = (
    "background", "highlight", "list", "title", "hint", "page", "total",
    "battery", "batteryGreen", "batteryAmber", "batteryRed", "grid",
    "gridSelected", "icon", "led",
)

CREDIT = (
    "Rediviva system and home-screen artwork, Rediviva project, "
    "https://github.com/QQh0st/Rediviva"
)
SKIP_PREFIXES = ("icon-", "ic-", "rating-")
HOME = ("ic-favorite", "ic-game", "ic-recent", "ic-setting")
INK_PURPLE = (0x88, 0x78, 0xC3)
SYSTEM_LARGE = PACK.parent / "Rediviva-system-art" / "large"

failures = []


def fail(text):
    failures.append(text)


def png_ihdr(path):
    data = path.read_bytes()
    if data[:8] != b"\x89PNG\r\n\x1a\n" or data[12:16] != b"IHDR":
        return None
    if struct.unpack(">I", data[8:12])[0] < 13 or len(data) < 26:
        return None
    width, height, bit, color = struct.unpack(">IIBB", data[16:26])
    return width, height, bit, color, has_trns(data)


def has_trns(data):
    pos = 8
    while pos + 8 <= len(data):
        length = struct.unpack(">I", data[pos:pos + 4])[0]
        kind = data[pos + 4:pos + 8]
        if kind == b"tRNS":
            return True
        if kind == b"IEND":
            return False
        pos += 12 + length
        if length < 0 or pos > len(data):
            return False
    return False


def system_ids(folder):
    found = set()
    for path in folder.glob("*.png"):
        if path.name.startswith(SKIP_PREFIXES):
            continue
        found.add(path.stem)
    return found


def linked_names(folder):
    return sorted(
        path.name
        for path in folder.glob("*.png")
        if path.name.startswith(("icon-", "rating-"))
    )


def valid_color(value):
    if not isinstance(value, str) or not value.startswith("#"):
        return False
    hexes = value[1:]
    if len(hexes) not in (3, 6):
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


def check_tiles():
    default_ids = system_ids(DEFAULT / "icons")
    ink_ids = system_ids(THEME / "icons")
    if len(default_ids) != 68:
        fail(f"Default has {len(default_ids)} system tiles, expected 68")
    if ink_ids != default_ids:
        missing = sorted(default_ids - ink_ids)
        extra = sorted(ink_ids - default_ids)
        if missing:
            fail("Ink is missing system tiles: " + ", ".join(missing))
        if extra:
            fail("Ink has extra system tiles: " + ", ".join(extra))
    if linked_names(THEME / "icons") != linked_names(DEFAULT / "icons"):
        fail("Ink settings and rating icons do not match Default")
    for stem in sorted(default_ids):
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
        width, height, bit, color, trns = header
        if (width, height) != (120, 130) or bit != 8 or color != 2 or trns:
            fail(f"{stem}.png is not a 120x130 opaque RGB PNG")
    for name in linked_names(DEFAULT / "icons"):
        expect_relative_link(THEME / "icons" / name, DEFAULT / "icons")
    check_home()
    check_gb_copies()


def check_convert():
    script = PACK / "scripts" / "convert.py"
    if not script.is_file():
        fail("scripts/convert.py is missing")
        return
    with tempfile.TemporaryDirectory() as tmp:
        icons = Path(tmp) / "icons"
        large = Path(tmp) / "large"
        proc = subprocess.run(
            [sys.executable, str(script), "--icons-dir", str(icons), "--large-dir", str(large)],
            capture_output=True,
            text=True,
        )
        if proc.returncode != 0:
            detail = (proc.stderr or proc.stdout).strip().splitlines()
            fail("convert.py failed: " + (detail[-1] if detail else "no output"))
            return
        for stem in sorted(system_ids(DEFAULT / "icons")):
            got = icons / f"{stem}.png"
            committed = THEME / "icons" / f"{stem}.png"
            if not got.is_file() or not committed.is_file() or not filecmp.cmp(got, committed, shallow=False):
                fail(f"convert.py tile differs for {stem}.png")
            got_large = large / f"{stem}.png"
            committed_large = PACK / "large" / f"{stem}.png"
            if not got_large.is_file() or not committed_large.is_file() or not filecmp.cmp(got_large, committed_large, shallow=False):
                fail(f"convert.py large file differs for {stem}.png")
        for stem in HOME:
            for face in ("n", "f"):
                name = f"{stem}-{face}.png"
                got = icons / name
                committed = THEME / "icons" / name
                if not got.is_file() or not committed.is_file() or not filecmp.cmp(got, committed, shallow=False):
                    fail(f"convert.py home picture differs for {name}")


def same_file(left, right, label):
    if left.is_symlink() or right.is_symlink():
        fail(f"{label} is a symlink")
        return
    if not left.is_file() or not right.is_file() or left.read_bytes() != right.read_bytes():
        fail(f"{label} differ")


def check_gb_copies():
    same_file(DEFAULT / "icons" / "gb.png", DEFAULT / "icons" / "gbc.png", "Default icons gb and gbc")
    same_file(SYSTEM_LARGE / "gb.png", SYSTEM_LARGE / "gbc.png", "Default large gb and gbc")
    same_file(THEME / "icons" / "gb.png", THEME / "icons" / "gbc.png", "Ink icons gb and gbc")


def check_home():
    purple = INK_PURPLE
    for stem in HOME:
        for face in ("n", "f"):
            path = THEME / "icons" / f"{stem}-{face}.png"
            if not path.is_file():
                fail(f"missing {path.name}")
                continue
            if path.is_symlink():
                fail(f"{path.name} is a symlink")
                continue
            header = png_ihdr(path)
            if header is None:
                fail(f"{path.name} is not a PNG")
                continue
            width, height, bit, color, trns = header
            if (width, height) != (156, 278) or bit != 8 or color != 2 or trns:
                fail(f"{path.name} is not a 156x278 opaque RGB PNG")
                continue
            raw = Image.open(path).tobytes()
            if face == "n":
                if any(raw[i] != raw[i + 1] or raw[i + 1] != raw[i + 2] for i in range(0, len(raw), 3)):
                    fail(f"{path.name} is not gray")
            elif not any(raw[i:i + 3] == bytes(purple) for i in range(0, len(raw), 3)):
                fail(f"{path.name} has no #8878C3 pixels")


def main():
    if (PACK / "render.py").exists():
        fail("render.py is still in the mono pack")
    if (PACK / "svg").exists():
        fail("svg/ is still in the mono pack")
    if (PACK / "png").exists():
        fail("png/ is still in the mono pack")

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
    elif name.strip().lower() in {"default", "builtin", "dusk"}:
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
        if "hand-script" in text or "render.py" in text:
            fail("Ink tile license notice still describes the old drawings")
    pack_notice = PACK / "NOTICE.txt"
    if not pack_notice.is_file():
        fail("pack NOTICE.txt is missing")
    elif notice.is_file() and notice.read_bytes() != pack_notice.read_bytes():
        fail("Ink tile license notice does not match the pack notice")
    for doc_name in ("MANIFEST.md", "PROVENANCE.txt"):
        doc = PACK / doc_name
        if not doc.is_file():
            fail(f"pack {doc_name} is missing")
            continue
        doc_text = doc.read_text()
        if CREDIT not in doc_text or "convert.py" not in doc_text:
            fail(f"pack {doc_name} does not describe the conversion")
        if "hand-script" in doc_text or "render.py" in doc_text:
            fail(f"pack {doc_name} still describes the old drawings")
    cc_pack = PACK / "CC-BY-4.0.txt"
    if not cc_pack.is_file() or not cc_pack.read_text().startswith("Attribution 4.0 International"):
        fail("pack CC-BY-4.0.txt is missing")
    expect_relative_link(THEME / "CC-BY-4.0.txt", DEFAULT)

    check_tiles()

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

    check_convert()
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
