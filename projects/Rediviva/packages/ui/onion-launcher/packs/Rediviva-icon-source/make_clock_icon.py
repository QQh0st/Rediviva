#!/usr/bin/env python3
"""Render icon-clock.svg the way the existing settings PNGs were made.

The shipped settings PNGs match an unfiltered render of their SVGs (the glow
filter is not in the pixels), so this renders without the filter at 4x and
box-downsamples to 48x48 for the alpha. Then it writes the source pair
(-n #A703F8, -f #FFFFFF) and the Default theme pair (-n #D8BC7E, -f #2B2A28)
with the same PNG writer as tests/recolor_settings_icons.py.
Needs skia-python and numpy.
"""
import struct, zlib, sys
from pathlib import Path
import numpy as np
import skia

HERE = Path(__file__).resolve().parent

def alpha_from_svg(path, scale=4):
    text = path.read_text().replace(' filter="url(#glow)"', '')
    dom = skia.SVGDOM.MakeFromStream(skia.MemoryStream(text.encode()))
    surf = skia.Surface(48 * scale, 48 * scale)
    canvas = surf.getCanvas()
    canvas.clear(0)
    canvas.scale(scale, scale)
    dom.setContainerSize(skia.Size(48, 48))
    dom.render(canvas)
    a = np.array(surf.makeImageSnapshot().toarray())[..., 3].astype(float)
    a = a.reshape(48, scale, 48, scale).mean(axis=(1, 3))
    return np.clip(a.round(), 0, 255).astype(np.uint8)

def write_png(path, alpha, rgb):
    h, w = alpha.shape
    raw = bytearray()
    for y in range(h):
        raw.append(0)
        for x in range(w):
            raw.extend((rgb[0], rgb[1], rgb[2], int(alpha[y, x])))
    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)
    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(bytes(raw), 9))
    png += chunk(b"IEND", b"")
    path.write_bytes(png)

def main():
    # Repo layout: svg/ and settingsicons/ sit next to this script.
    # The Default theme copies live under the launcher sources tree.
    alpha = alpha_from_svg(HERE / "svg" / "icon-clock.svg")
    source = HERE / "settingsicons"
    theme = HERE.parent.parent / "sources" / "themes" / "default" / "icons"
    write_png(source / "icon-clock-n.png", alpha, (0xA7, 0x03, 0xF8))
    write_png(source / "icon-clock-f.png", alpha, (0xFF, 0xFF, 0xFF))
    write_png(theme / "icon-clock-n.png", alpha, (0xD8, 0xBC, 0x7E))
    write_png(theme / "icon-clock-f.png", alpha, (0x2B, 0x2A, 0x28))
    print("alpha coverage", int(alpha.sum()) // 255)

if __name__ == "__main__":
    main()
