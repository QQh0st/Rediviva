#!/usr/bin/env python3
"""Draw icon-upgrade the way the clock and stick LED icons were made.

The picture is a down arrow into an open tray: the same 2.8 px round
strokes as svg/icon-upgrade.svg. The glow filter in that SVG is not
painted, matching the other settings icons. Coverage is sampled at 4x
and box-downsampled to 48x48. Needs numpy. Does not need skia.

Writes the source pair (normal #A703F8, focused #FFFFFF) and the
Default theme pair (normal #D8BC7E, focused #2B2A28).
"""

import struct
import zlib
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
STROKE = 2.8

# Same segments as svg/icon-upgrade.svg.
SEGMENTS = (
    ((24.0, 10.0), (24.0, 28.0)),
    ((17.0, 21.0), (24.0, 28.0)),
    ((24.0, 28.0), (31.0, 21.0)),
    ((15.0, 26.0), (15.0, 36.0)),
    ((15.0, 36.0), (33.0, 36.0)),
    ((33.0, 36.0), (33.0, 26.0)),
)


def on_segment(x, y, x1, y1, x2, y2, width):
    vx, vy = x2 - x1, y2 - y1
    length = vx * vx + vy * vy
    if length == 0:
        return (x - x1) * (x - x1) + (y - y1) * (y - y1) <= (width / 2) ** 2
    t = ((x - x1) * vx + (y - y1) * vy) / length
    if t < 0:
        t = 0.0
    elif t > 1:
        t = 1.0
    dx = x - (x1 + t * vx)
    dy = y - (y1 + t * vy)
    return dx * dx + dy * dy <= (width / 2) ** 2


def covered(x, y):
    for (x1, y1), (x2, y2) in SEGMENTS:
        if on_segment(x, y, x1, y1, x2, y2, STROKE):
            return True
    return False


def alpha_mask(size=48, scale=4):
    alpha = np.zeros((size, size), dtype=np.float64)
    samples = scale * scale
    for y in range(size):
        for x in range(size):
            hit = 0
            for sy in range(scale):
                py = y + (sy + 0.5) / scale
                for sx in range(scale):
                    px = x + (sx + 0.5) / scale
                    if covered(px, py):
                        hit += 1
            alpha[y, x] = hit * 255.0 / samples
    return np.clip(np.rint(alpha), 0, 255).astype(np.uint8)


def write_png(path, alpha, rgb):
    height, width = alpha.shape
    raw = bytearray()
    for y in range(height):
        raw.append(0)
        for x in range(width):
            raw.extend((rgb[0], rgb[1], rgb[2], int(alpha[y, x])))

    def chunk(tag, data):
        return (
            struct.pack(">I", len(data))
            + tag
            + data
            + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)
        )

    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(bytes(raw), 9))
    png += chunk(b"IEND", b"")
    path.write_bytes(png)


def main():
    alpha = alpha_mask()
    source = HERE / "settingsicons"
    theme = HERE.parent.parent / "sources" / "themes" / "default" / "icons"
    write_png(source / "icon-upgrade-n.png", alpha, (0xA7, 0x03, 0xF8))
    write_png(source / "icon-upgrade-f.png", alpha, (0xFF, 0xFF, 0xFF))
    write_png(theme / "icon-upgrade-n.png", alpha, (0xD8, 0xBC, 0x7E))
    write_png(theme / "icon-upgrade-f.png", alpha, (0x2B, 0x2A, 0x28))
    print("alpha coverage", int(alpha.sum()) // 255)


if __name__ == "__main__":
    main()
