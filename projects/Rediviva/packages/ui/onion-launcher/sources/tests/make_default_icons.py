#!/usr/bin/env python3
"""Draw the Default theme icons. Transparent PNG.

Idle strokes are champagne gold on the charcoal page. Focused strokes are
charcoal so they stay readable on the orchid fill. Gold on that fill does not.
"""

import math
import struct
import zlib
from pathlib import Path

GOLD = (0xD8, 0xBC, 0x7E, 255)
CHARCOAL = (0x2B, 0x2A, 0x28, 255)
SIZE = 128


def chunk(tag, data):
    return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)


def write_png(path, width, height, pixels):
    rows = []
    for y in range(height):
        row = bytearray(b"\x00")
        row.extend(pixels[y * width * 4 : (y + 1) * width * 4])
        rows.append(bytes(row))
    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(b"".join(rows), 9))
    png += chunk(b"IEND", b"")
    path.write_bytes(png)


def dist(x, y, cx, cy):
    return math.hypot(x - cx, y - cy)


def on_segment(x, y, x1, y1, x2, y2, width):
    vx, vy = x2 - x1, y2 - y1
    length = vx * vx + vy * vy
    if length == 0:
        return dist(x, y, x1, y1) <= width / 2
    t = max(0.0, min(1.0, ((x - x1) * vx + (y - y1) * vy) / length))
    return dist(x, y, x1 + t * vx, y1 + t * vy) <= width / 2


def on_ring(x, y, cx, cy, radius, width):
    return abs(dist(x, y, cx, cy) - radius) <= width / 2


def in_disc(x, y, cx, cy, radius):
    return dist(x, y, cx, cy) <= radius


def in_poly(x, y, points):
    inside = False
    j = len(points) - 1
    for i, (xi, yi) in enumerate(points):
        xj, yj = points[j]
        if (yi > y) != (yj > y):
            cross = (xj - xi) * (y - yi) / (yj - yi) + xi
            if x < cross:
                inside = not inside
        j = i
    return inside


def star_points(cx, cy, outer):
    points = []
    inner = outer * 0.42
    for i in range(10):
        ang = -math.pi / 2 + i * math.pi / 5
        rad = outer if i % 2 == 0 else inner
        points.append((cx + math.cos(ang) * rad, cy + math.sin(ang) * rad))
    return points


def clock(x, y, color):
    cx = cy = 64
    if on_ring(x, y, cx, cy, 46, 8):
        return color
    if on_segment(x, y, cx, cy, cx, 28, 7):
        return color
    if on_segment(x, y, cx, cy, 90, cy, 7):
        return color
    return None


def favorite(x, y, color):
    if in_poly(x, y, star_points(64, 68, 48)):
        return color
    return None


def themes(x, y, color):
    cells = ((28, 28, 58, 58), (70, 28, 100, 58), (28, 70, 58, 100), (70, 70, 100, 100))
    for x1, y1, x2, y2 in cells:
        edge = min(x - x1, y - y1, x2 - x, y2 - y)
        if 0 <= edge <= 6:
            return color
    return None


def settings(x, y, color):
    cx = cy = 64
    if on_ring(x, y, cx, cy, 24, 8):
        return color
    for i in range(8):
        ang = i * math.pi / 4
        tx = cx + math.cos(ang) * 40
        ty = cy + math.sin(ang) * 40
        if in_disc(x, y, tx, ty, 7):
            return color
    return None


def shutdown(x, y, color):
    cx = cy = 64
    ang = math.atan2(y - cy, x - cx)
    gap = abs(ang - (-math.pi / 2)) < 0.55
    if on_ring(x, y, cx, cy, 40, 8) and not gap:
        return color
    if on_segment(x, y, cx, 16, cx, 64, 8):
        return color
    return None


def restart(x, y, color):
    cx = cy = 64
    ang = math.atan2(y - cy, x - cx)
    gap = abs(ang - (-math.pi / 5)) < 0.55
    if on_ring(x, y, cx, cy, 40, 8) and not gap:
        return color
    head = ((96, 28), (112, 52), (78, 52))
    if in_poly(x, y, head):
        return color
    return None


def games(x, y, color):
    if 22 <= x <= 106 and 16 <= y <= 112 and min(x - 22, y - 16, 106 - x, 112 - y) <= 6:
        return color
    if 34 <= x <= 94 and 28 <= y <= 66 and min(x - 34, y - 28, 94 - x, 66 - y) <= 5:
        return color
    if on_segment(x, y, 38, 90, 62, 90, 6) or on_segment(x, y, 50, 78, 50, 102, 6):
        return color
    if in_disc(x, y, 82, 84, 5) or in_disc(x, y, 94, 96, 5):
        return color
    return None


def folder(x, y, color):
    if 22 <= x <= 58 and 34 <= y <= 48 and min(x - 22, y - 34, 58 - x, 48 - y) <= 6:
        return color
    if 22 <= x <= 106 and 46 <= y <= 100 and min(x - 22, y - 46, 106 - x, 100 - y) <= 6:
        return color
    return None


def render(shape, color):
    samples = 3
    pixels = bytearray(SIZE * SIZE * 4)
    for y in range(SIZE):
        for x in range(SIZE):
            acc = [0, 0, 0, 0]
            for sy in range(samples):
                for sx in range(samples):
                    hit = shape(x + (sx + 0.5) / samples, y + (sy + 0.5) / samples, color)
                    if hit:
                        for channel in range(4):
                            acc[channel] += hit[channel]
            offset = (y * SIZE + x) * 4
            count = samples * samples
            for channel in range(4):
                pixels[offset + channel] = acc[channel] // count
    return pixels


def main():
    icons = Path(__file__).resolve().parents[1] / "themes" / "default" / "icons"
    icons.mkdir(parents=True, exist_ok=True)
    files = {
        icons / "ic-recent-n.png": (clock, GOLD),
        icons / "ic-recent-f.png": (clock, CHARCOAL),
        icons / "ic-favorite-n.png": (favorite, GOLD),
        icons / "ic-favorite-f.png": (favorite, CHARCOAL),
        icons / "icon-folder.png": (folder, GOLD),
        icons / "icon-folder-f.png": (folder, CHARCOAL),
        icons / "games.png": (games, GOLD),
        icons / "games-f.png": (games, CHARCOAL),
        icons / "themes.png": (themes, GOLD),
        icons / "themes-f.png": (themes, CHARCOAL),
        icons / "settings.png": (settings, GOLD),
        icons / "settings-f.png": (settings, CHARCOAL),
        icons / "shutdown.png": (shutdown, GOLD),
        icons / "shutdown-f.png": (shutdown, CHARCOAL),
        icons / "restart.png": (restart, GOLD),
        icons / "restart-f.png": (restart, CHARCOAL),
    }
    for path, (shape, color) in files.items():
        write_png(path, SIZE, SIZE, render(shape, color))
        print(path)


if __name__ == "__main__":
    main()
