#!/usr/bin/env python3
"""Build a tiny Onion-themed library so the launcher can render without a device."""

import struct
import sys
import zlib
from pathlib import Path


def chunk(tag, data):
    return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)


def write_png(path, width, height, pixel):
    rows = []
    for y in range(height):
        row = bytearray(b"\x00")
        for x in range(width):
            row.extend(pixel(x, y))
        rows.append(bytes(row))
    raw = b"".join(rows)
    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(raw, 9))
    png += chunk(b"IEND", b"")
    path.write_bytes(png)


def main():
    root = Path(sys.argv[1] if len(sys.argv) > 1 else "demo")
    theme = root / "theme"
    skin = theme / "skin"
    icons = theme / "icons"
    gb = root / "gb"
    images = gb / "images"
    state = root / "state"
    for path in (skin, icons, images, root / "snes", state):
        path.mkdir(parents=True, exist_ok=True)

    def background(x, y):
        shade = 18 + (y * 24) // 480
        return bytes((shade, shade + 8, shade + 28))

    def icon(r, g, b):
        def pixel(x, y):
            border = x < 4 or y < 4 or x >= 60 or y >= 60
            return bytes((220, 210, 255) if border else (r, g, b))
        return pixel

    write_png(skin / "background.png", 640, 480, background)
    write_png(icons / "gb.png", 64, 64, icon(72, 160, 96))
    write_png(icons / "sfc.png", 64, 64, icon(176, 64, 72))
    write_png(images / "Tetris.png", 160, 220, icon(64, 120, 200))
    write_png(skin / "ic-recent-n.png", 64, 64, icon(90, 140, 210))
    write_png(skin / "ic-favorite-n.png", 64, 64, icon(210, 120, 70))
    write_png(icons / "themes.png", 64, 64, icon(122, 78, 214))
    write_png(icons / "settings.png", 64, 64, icon(90, 96, 140))

    font = Path(__file__).resolve().parents[1] / "fonts" / "Exo2-Bold.ttf"
    (theme / "config.json").write_text(
        "{\n"
        '  "name": "Demo",\n'
        '  "highlight": "#7A4ED6",\n'
        '  "background": "#12141C",\n'
        '  "batteryPercentage": { "visible": true, "size": 14, "color": "#FFFFFF" },\n'
        f'  "title": {{ "font": "{font}", "size": 28, "color": "#FFFFFF" }},\n'
        f'  "hint": {{ "font": "{font}", "size": 16, "color": "#E6E8EE" }},\n'
        '  "currentpage": { "color": "#FFFFFF" },\n'
        '  "total": { "color": "#C5CAD3" },\n'
        f'  "grid": {{ "font": "{font}", "grid1x4": 22, "grid3x4": 16, "color": "#FFFFFF", "selectedcolor": "#FFFFFF" }},\n'
        f'  "list": {{ "font": "{font}", "size": 24, "color": "#FFFFFF" }}\n'
        "}\n"
    )
    (gb / "Tetris.gb").write_text("rom")
    (gb / "Dr. Mario.gb").write_text("rom")
    (root / "snes" / "Chrono Trigger.sfc").write_text("rom")
    (gb / "gamelist.xml").write_text(
        "<gameList><game><path>./Tetris.gb</path><name>Tetris DX</name>"
        "<image>./images/Tetris.png</image></game></gameList>\n"
    )
    (root / "es_systems.cfg").write_text(
        """<?xml version="1.0"?>
<systemList>
<system>
<name>gb</name><fullname>Game Boy</fullname>
<path>/storage/roms/gb</path>
<extension>.gb .gbc .zip</extension>
<command>/usr/bin/runemu.sh %ROM% -P%SYSTEM% --core=%CORE% --emulator=%EMULATOR% --controllers="%CONTROLLERSCONFIG%"</command>
<theme>gb</theme>
<emulators><emulator name="retroarch"><cores><core default="true">gambatte</core></cores></emulator></emulators>
</system>
<system>
<name>snes</name><fullname>Super Nintendo</fullname>
<path>/storage/roms/snes</path>
<extension>.sfc .zip</extension>
<command>/usr/bin/runemu.sh %ROM% -P%SYSTEM% --core=%CORE% --emulator=%EMULATOR%</command>
<theme>snes</theme>
<emulators><emulator name="retroarch"><cores><core>snes9x</core></cores></emulator></emulators>
</system>
</systemList>
"""
    )
    (state / "current-theme").write_text(str(theme.resolve()) + "\n")
    print(root.resolve())


if __name__ == "__main__":
    main()
