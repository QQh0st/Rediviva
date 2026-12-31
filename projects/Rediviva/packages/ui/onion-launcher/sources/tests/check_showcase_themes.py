#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Check the shipped Minimalist and Dot Matrix themes without the launcher.

Run from anywhere:

  python3 projects/Rediviva/packages/ui/onion-launcher/sources/tests/check_showcase_themes.py

The script reads theme.json, font files, PNG headers, and icon coverage.
It also reruns each convert.py in a temp directory and compares those
bytes to the committed tiles. That rerun needs Pillow and numpy.
"""

import filecmp
import json
import os
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

from PIL import Image

SOURCES = Path(__file__).resolve().parents[1]
DEFAULT = SOURCES / "themes" / "default"
PACKS = SOURCES.parent / "packs"

SKIP_PREFIXES = ("icon-", "ic-", "rating-")
HOME = ("ic-favorite", "ic-game", "ic-recent", "ic-setting")
SETTINGS = (
    "shutdown", "restart", "upgrade", "language", "brightness", "wifi",
    "menusound", "sleeptimer", "rumble", "clock", "themes", "stickleds",
    "bluetooth", "services", "scummvm",
    "portmaster", "filemanager",
    "removedotfiles", "scanscummvm",
    "device", "system", "about", "audiooutput",
)

THEMES = {
    "minimalist": {
        "name": "Minimalist",
        "colors": {
            "background": "#000000",
            "highlight": "#FFFFFF",
            "gridSelected": "#000000",
            "list": "#EAEAEA",
            "title": "#EAEAEA",
            "grid": "#EAEAEA",
            "hint": "#6E6E6E",
            "page": "#6E6E6E",
            "total": "#6E6E6E",
            "battery": "#6E6E6E",
            "icon": "#6E6E6E",
            "batteryGreen": "#FFFFFF",
            "batteryAmber": "#B0B0B0",
            "batteryRed": "#707070",
            "led": "#404040",
        },
        "osd": {
            "fill": "#141414",
            "track": "#3A3A3A",
            "border": "#2A2A2A",
            "text": "#FFFFFF",
            "icon": "#FFFFFF",
            "opacity": 92,
        },
        "fonts": {
            "title": ("Inter-Bold.ttf", 24),
            "list": ("Inter-Bold.ttf", 24),
            "grid": ("Inter-Medium.ttf", 20),
            "hint": ("Inter-Regular.ttf", 14),
            "battery": ("Inter-Medium.ttf", 14),
        },
        "layout": {
            "listRowH": 48,
            "listTextPadX": 28,
            "homeIconSlots": 4,
            "systemsCols": 4,
            "systemsRows": 2,
            "footerY": 450,
        },
        "hideLabels": {"icons": False, "hints": True},
        "silent": True,
        "pack": PACKS / "Rediviva-minimalist-art",
        "font_files": (
            "Inter-Bold.ttf",
            "Inter-Medium.ttf",
            "Inter-Regular.ttf",
            "OFL.txt",
        ),
    },
    "dot-matrix": {
        "name": "Dot Matrix",
        "colors": {
            "background": "#BACA84",
            "highlight": "#0F380F",
            "gridSelected": "#C8D892",
            "list": "#0F380F",
            "title": "#0F380F",
            "grid": "#0F380F",
            "hint": "#306230",
            "page": "#306230",
            "total": "#306230",
            "battery": "#306230",
            "icon": "#306230",
            "batteryGreen": "#0F380F",
            "batteryAmber": "#306230",
            "batteryRed": "#306230",
            "led": "#6B8E23",
        },
        "osd": {
            "fill": "#BACA84",
            "track": "#8BA556",
            "border": "#0F380F",
            "text": "#0F380F",
            "icon": "#0F380F",
            "opacity": 96,
        },
        "fonts": {
            "title": ("IBMPlexMono-SemiBold.ttf", 22),
            "list": ("IBMPlexMono-SemiBold.ttf", 19),
            "grid": ("IBMPlexMono-Regular.ttf", 16),
            "hint": ("IBMPlexMono-Regular.ttf", 13),
            "battery": ("IBMPlexMono-Regular.ttf", 13),
        },
        "layout": {
            "listRowH": 44,
            "listTextPadX": 24,
            "homeIconSlots": 4,
            "systemsCols": 4,
            "systemsRows": 2,
            "footerY": 450,
        },
        "hideLabels": {"icons": False, "hints": False},
        "silent": False,
        "pack": PACKS / "Rediviva-dot-matrix-art",
        "font_files": (
            "IBMPlexMono-SemiBold.ttf",
            "IBMPlexMono-Regular.ttf",
            "OFL.txt",
        ),
    },
}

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
    return width, height, bit, color


def system_ids(folder):
    found = set()
    for path in folder.glob("*.png"):
        if path.name.startswith(SKIP_PREFIXES):
            continue
        found.add(path.stem)
    return found


def expect_relative_link(path, under):
    if not path.is_symlink():
        fail(f"{path} is not a symlink")
        return
    raw = os.readlink(path)
    if raw.startswith("/") or raw.startswith("~"):
        fail(f"{path.name} link is not relative: {raw}")
        return
    if not path.exists():
        fail(f"{path.name} link does not resolve: {raw}")
        return
    try:
        path.resolve().relative_to(under.resolve())
    except ValueError:
        fail(f"{path.name} does not resolve under {under}")


def check_theme(slug, spec):
    theme_dir = SOURCES / "themes" / slug
    manifest = theme_dir / "theme.json"
    if not manifest.is_file():
        fail(f"{slug}/theme.json is missing")
        return
    theme = json.loads(manifest.read_text())
    if theme.get("name") != spec["name"]:
        fail(f"{slug} name is {theme.get('name')!r}")
    if theme.get("author") != "Dan Tappan":
        fail(f"{slug} author is {theme.get('author')!r}")
    if theme.get("format") != 1:
        fail(f"{slug} format is {theme.get('format')!r}")
    if theme.get("screen") != {"w": 640, "h": 480}:
        fail(f"{slug} screen is {theme.get('screen')!r}")

    colors = theme.get("colors") or {}
    for key, expected in spec["colors"].items():
        if colors.get(key) != expected:
            fail(f"{slug} colors.{key} is {colors.get(key)!r}, expected {expected}")

    osd = theme.get("osd") or {}
    for key, expected in spec["osd"].items():
        if osd.get(key) != expected:
            fail(f"{slug} osd.{key} is {osd.get(key)!r}, expected {expected}")

    fonts = theme.get("fonts") or {}
    for role, (filename, size) in spec["fonts"].items():
        node = fonts.get(role) or {}
        if node.get("file") != filename:
            fail(f"{slug} fonts.{role}.file is {node.get('file')!r}")
        if node.get("size") != size:
            fail(f"{slug} fonts.{role}.size is {node.get('size')!r}")
        if node.get("outline") != 0:
            fail(f"{slug} fonts.{role}.outline is {node.get('outline')!r}")
        shadow = node.get("shadow")
        if shadow:
            fail(f"{slug} fonts.{role} has a shadow")

    layout = theme.get("layout") or {}
    for key, expected in spec["layout"].items():
        if layout.get(key) != expected:
            fail(f"{slug} layout.{key} is {layout.get(key)!r}, expected {expected}")
    if theme.get("hideLabels") != spec["hideLabels"]:
        fail(f"{slug} hideLabels is {theme.get('hideLabels')!r}")

    if (theme_dir / "fonts").exists():
        fail(f"{slug} still ships a theme-private fonts/ directory")
    fonts_dir = SOURCES / "fonts"
    shared_names = {
        "minimalist": (
            "Inter-Bold.ttf",
            "Inter-Medium.ttf",
            "Inter-Regular.ttf",
            "Inter-OFL.txt",
        ),
        "dot-matrix": (
            "IBMPlexMono-SemiBold.ttf",
            "IBMPlexMono-Regular.ttf",
            "IBMPlexMono-OFL.txt",
        ),
    }
    for name in shared_names[slug]:
        path = fonts_dir / name
        if not path.is_file() or path.is_symlink():
            fail(f"shared fonts missing {name} for {slug}")
        elif path.stat().st_size <= 0:
            fail(f"shared font {name} is empty")
    ofl_name = "Inter-OFL.txt" if slug == "minimalist" else "IBMPlexMono-OFL.txt"
    ofl = fonts_dir / ofl_name
    if ofl.is_file() and "SIL OPEN FONT LICENSE" not in ofl.read_text():
        fail(f"{slug} {ofl_name} is not the SIL license")

    default_ids = system_ids(DEFAULT / "icons")
    theme_ids = system_ids(theme_dir / "icons")
    if theme_ids != default_ids:
        missing = sorted(default_ids - theme_ids)
        extra = sorted(theme_ids - default_ids)
        if missing:
            fail(f"{slug} missing system tiles: " + ", ".join(missing))
        if extra:
            fail(f"{slug} extra system tiles: " + ", ".join(extra))
    for stem in sorted(default_ids):
        path = theme_dir / "icons" / f"{stem}.png"
        header = png_ihdr(path) if path.is_file() else None
        if header is None:
            fail(f"{slug} {stem}.png is not a PNG")
            continue
        width, height, bit, color = header
        if (width, height) != (120, 130) or bit != 8 or color != 2:
            fail(f"{slug} {stem}.png is not a 120x130 RGB PNG")
        if path.is_symlink():
            fail(f"{slug} {stem}.png is a symlink")
    # Ports now carries the PortMaster wheel. The SVG source and the
    # Default extract are the pictures convert.py starts from.
    ports_svg = PACKS / "Rediviva-system-art" / "svg" / "ports.svg"
    if not ports_svg.is_file():
        fail("Ports SVG source is missing")
    elif "icon-portmaster" not in ports_svg.read_text() and "M 24 12.5" not in ports_svg.read_text():
        fail("Ports SVG does not include the PortMaster wheel")
    ports_tile = theme_dir / "icons" / "ports.png"
    if not ports_tile.is_file():
        fail(f"{slug} ports.png is missing")

    for stem in HOME:
        for face in ("n", "f"):
            path = theme_dir / "icons" / f"{stem}-{face}.png"
            header = png_ihdr(path) if path.is_file() else None
            if header is None:
                fail(f"{slug} missing {stem}-{face}.png")
                continue
            width, height, bit, color = header
            if (width, height) != (156, 278) or bit != 8 or color != 2:
                fail(f"{slug} {stem}-{face}.png is not a 156x278 RGB PNG")

    for slug_name in SETTINGS:
        for face in ("n", "f"):
            path = theme_dir / "icons" / f"icon-{slug_name}-{face}.png"
            header = png_ihdr(path) if path.is_file() else None
            if header is None:
                fail(f"{slug} missing icon-{slug_name}-{face}.png")
                continue
            width, height, bit, color = header
            if (width, height) != (48, 48) or bit != 8 or color != 6:
                fail(f"{slug} icon-{slug_name}-{face}.png is not a 48x48 RGBA PNG")

    for name in (
        "rating-great.png",
        "rating-good.png",
        "rating-rough.png",
        "rating-experimental.png",
    ):
        expect_relative_link(theme_dir / "icons" / name, DEFAULT / "icons")

    for chrome in (
        "backgrounds/list-row.png",
        "backgrounds/list-row-large.png",
        "backgrounds/preview-frame.png",
        "backgrounds/topbar.png",
        "backgrounds/footer.png",
        "bg-title.png",
        "div-line-h.png",
        "bg-game-item-f.png",
    ):
        path = theme_dir / chrome
        if not path.is_file():
            fail(f"{slug} missing {chrome}")

    if slug == "dot-matrix":
        bg = theme_dir / "background.png"
        header = png_ihdr(bg) if bg.is_file() else None
        if header is None or header[0] != 640 or header[1] != 480:
            fail("dot-matrix background.png is not 640x480")
        topbar = theme_dir / "backgrounds" / "topbar.png"
        if not topbar.is_file():
            fail("dot-matrix topbar.png is missing")
        else:
            image = Image.open(topbar).convert("RGBA")
            opaque = sum(1 for pixel in image.getdata() if pixel[3] > 0)
            if opaque:
                fail(f"dot-matrix topbar.png still has {opaque} opaque pixels")

    sound = theme_dir / "sound"
    if spec["silent"]:
        if sound.exists():
            fail(f"{slug} ships a sound/ directory")
        if (theme_dir / "bgm.mp3").exists():
            fail(f"{slug} ships bgm.mp3")
    else:
        bgm = sound / "bgm.mp3"
        if not bgm.is_file() or bgm.stat().st_size < 1000:
            fail(f"{slug} bgm.mp3 is missing")
        else:
            probe = subprocess.run(
                [
                    "ffprobe", "-v", "error", "-select_streams", "a:0",
                    "-show_entries", "stream=codec_name,sample_rate,channels",
                    "-of", "csv=p=0", str(bgm),
                ],
                capture_output=True,
                text=True,
            )
            if probe.returncode != 0 or "mp3,44100,2" not in probe.stdout.replace(" ", ""):
                fail(f"{slug} bgm.mp3 is not 44.1 kHz stereo MP3: {probe.stdout.strip()}")
            loud = subprocess.run(
                ["ffmpeg", "-i", str(bgm), "-af", "ebur128", "-f", "null", "-"],
                capture_output=True,
                text=True,
            )
            integrated = None
            for line in (loud.stderr or "").splitlines():
                if "I:" in line and "LUFS" in line:
                    parts = line.replace("I:", " ").replace("LUFS", " ").split()
                    for part in parts:
                        try:
                            integrated = float(part)
                        except ValueError:
                            continue
            if integrated is None:
                fail(f"{slug} bgm.mp3 ebur128 integrated loudness was not measured")
            elif abs(integrated - (-20.0)) > 0.5:
                fail(f"{slug} bgm.mp3 is {integrated:.1f} LUFS, expected -20.0 +/- 0.5")
        if not (theme_dir / "LICENSE-BGM.txt").is_file():
            fail(f"{slug} LICENSE-BGM.txt is missing")
        if not (sound / "README-bgm.md").is_file():
            fail(f"{slug} sound/README-bgm.md is missing")

    for name in ("CC-BY-4.0.txt", "CC0-1.0.txt", "LICENSE-EMOJI.txt", "LICENSE-SYSTEM-ART.txt"):
        expect_relative_link(theme_dir / name, DEFAULT)
    for name in ("LICENSE-ART.txt", "LICENSE-FONTS.txt"):
        path = theme_dir / name
        if not path.is_file() or path.is_symlink():
            fail(f"{slug} {name} is missing")

    check_convert(slug, spec)


def check_convert(slug, spec):
    script = spec["pack"] / "scripts" / "convert.py"
    if not script.is_file():
        fail(f"{slug} convert.py is missing")
        return
    theme_icons = SOURCES / "themes" / slug / "icons"
    with tempfile.TemporaryDirectory() as tmp:
        icons = Path(tmp) / "icons"
        proc = subprocess.run(
            [sys.executable, str(script), "--icons-dir", str(icons)],
            capture_output=True,
            text=True,
        )
        if proc.returncode != 0:
            detail = (proc.stderr or proc.stdout).strip().splitlines()
            fail(f"{slug} convert.py failed: " + (detail[-1] if detail else "no output"))
            return
        for stem in sorted(system_ids(DEFAULT / "icons")):
            got = icons / f"{stem}.png"
            committed = theme_icons / f"{stem}.png"
            if not got.is_file() or not filecmp.cmp(got, committed, shallow=False):
                fail(f"{slug} convert.py tile differs for {stem}.png")
        for stem in HOME:
            for face in ("n", "f"):
                name = f"{stem}-{face}.png"
                got = icons / name
                committed = theme_icons / name
                if not got.is_file() or not filecmp.cmp(got, committed, shallow=False):
                    fail(f"{slug} convert.py home picture differs for {name}")
        for slug_name in SETTINGS:
            for face in ("n", "f"):
                name = f"icon-{slug_name}-{face}.png"
                got = icons / name
                committed = theme_icons / name
                if not got.is_file() or not filecmp.cmp(got, committed, shallow=False):
                    fail(f"{slug} convert.py settings icon differs for {name}")


def main():
    audio_pack = PACKS / "Rediviva-audio-source" / "dot-matrix"
    if not (audio_pack / "generate_dot_matrix.py").is_file():
        fail("dot-matrix generator is missing")
    if not (audio_pack / "README.md").is_file():
        fail("dot-matrix audio README is missing")
    if not (audio_pack / "LICENSE-CC-BY-4.0.txt").is_file():
        fail("dot-matrix audio license is missing")
    wav = audio_pack / "dot-matrix_master.wav"
    if wav.exists():
        fail("dot-matrix master WAV should not be committed")

    for slug, spec in THEMES.items():
        check_theme(slug, spec)

    if failures:
        print(f"showcase themes: {len(failures)} failure(s)", file=sys.stderr)
        for item in failures:
            print(f"  {item}", file=sys.stderr)
        return 1
    print("showcase themes: ok")
    return 0


if __name__ == "__main__":
    sys.exit(main())
