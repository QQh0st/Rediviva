#!/usr/bin/env python3
"""Draw the Rumble settings icon and write both color pairs.

The picture is a handheld body with two vibration arcs. It is original
line art, CC0, same 48x48 size as the rest of the settings set.

  settingsicons  normal #A703F8, focused #FFFFFF
  Default theme  normal #D8BC7E, focused #2B2A28
"""

import math
import struct
import zlib
from pathlib import Path

HERE = Path(__file__).resolve().parent
SCALE = 4
SIZE = 48
STROKE = 2.8


class StrokeLine:
    def __init__(self, x1, y1, x2, y2, width):
        self.x1 = x1
        self.y1 = y1
        self.x2 = x2
        self.y2 = y2
        self.width = width

    def hit(self, x, y):
        dx = self.x2 - self.x1
        dy = self.y2 - self.y1
        length_sq = dx * dx + dy * dy
        if length_sq <= 0.0:
            return math.hypot(x - self.x1, y - self.y1) <= self.width / 2.0
        t = ((x - self.x1) * dx + (y - self.y1) * dy) / length_sq
        if t < 0.0:
            t = 0.0
        elif t > 1.0:
            t = 1.0
        px = self.x1 + t * dx
        py = self.y1 + t * dy
        return math.hypot(x - px, y - py) <= self.width / 2.0


class FillCircle:
    def __init__(self, cx, cy, radius):
        self.cx = cx
        self.cy = cy
        self.radius = radius

    def hit(self, x, y):
        return math.hypot(x - self.cx, y - self.cy) <= self.radius


class StrokeRoundRect:
    def __init__(self, x, y, w, h, radius, width):
        self.x = x
        self.y = y
        self.w = w
        self.h = h
        self.radius = radius
        self.width = width

    def hit(self, x, y):
        # Distance to the rounded-rect outline, then a stroke of width.
        cx = min(max(x, self.x + self.radius), self.x + self.w - self.radius)
        cy = min(max(y, self.y + self.radius), self.y + self.h - self.radius)
        dx = abs(x - cx)
        dy = abs(y - cy)
        if x < self.x + self.radius or x > self.x + self.w - self.radius:
            if y < self.y + self.radius or y > self.y + self.h - self.radius:
                dist = math.hypot(dx, dy)
            else:
                dist = abs(x - (self.x if x < self.x + self.w / 2 else self.x + self.w))
        elif y < self.y + self.radius or y > self.y + self.h - self.radius:
            dist = abs(y - (self.y if y < self.y + self.h / 2 else self.y + self.h))
        else:
            inner_x = min(x - self.x, self.x + self.w - x)
            inner_y = min(y - self.y, self.y + self.h - y)
            dist = min(inner_x, inner_y)
        return abs(dist - 0.0) <= self.width / 2.0 or (
            self._inside(x, y) is False and self._near_edge(x, y)
        )

    def _inside(self, x, y):
        if x < self.x or x > self.x + self.w or y < self.y or y > self.y + self.h:
            return False
        cx = min(max(x, self.x + self.radius), self.x + self.w - self.radius)
        cy = min(max(y, self.y + self.radius), self.y + self.h - self.radius)
        if (x < self.x + self.radius or x > self.x + self.w - self.radius) and (
            y < self.y + self.radius or y > self.y + self.h - self.radius
        ):
            return math.hypot(x - cx, y - cy) <= self.radius
        return True

    def _near_edge(self, x, y):
        # Sample a few nearby points: outline if inside-ness changes.
        step = 0.35
        here = self._inside(x, y)
        for ox, oy in ((step, 0), (-step, 0), (0, step), (0, -step)):
            if self._inside(x + ox, y + oy) != here:
                return True
        return False


class StrokeArc:
    def __init__(self, cx, cy, radius, start, end, width):
        self.points = []
        steps = 24
        for i in range(steps + 1):
            t = start + (end - start) * i / steps
            self.points.append((cx + radius * math.cos(t), cy + radius * math.sin(t)))
        self.width = width

    def hit(self, x, y):
        for i in range(len(self.points) - 1):
            x1, y1 = self.points[i]
            x2, y2 = self.points[i + 1]
            if StrokeLine(x1, y1, x2, y2, self.width).hit(x, y):
                return True
        return False


def shapes():
    return [
        StrokeRoundRect(14, 16, 20, 16, 4, STROKE),
        FillCircle(20, 24, 1.6),
        FillCircle(28, 24, 1.6),
        StrokeArc(14, 24, 6.5, math.radians(120), math.radians(240), STROKE),
        StrokeArc(34, 24, 6.5, math.radians(-60), math.radians(60), STROKE),
    ]


def alpha_from_shapes(drawn):
    samples = SIZE * SCALE
    grid = []
    for y in range(samples):
        row = []
        sy = (y + 0.5) / SCALE
        for x in range(samples):
            sx = (x + 0.5) / SCALE
            covered = 255 if any(shape.hit(sx, sy) for shape in drawn) else 0
            row.append(covered)
        grid.append(row)
    alpha = []
    for y in range(SIZE):
        row = []
        for x in range(SIZE):
            total = 0
            for dy in range(SCALE):
                for dx in range(SCALE):
                    total += grid[y * SCALE + dy][x * SCALE + dx]
            row.append(int(round(total / float(SCALE * SCALE))))
        alpha.append(row)
    return alpha


def write_png(path, alpha, rgb):
    raw = bytearray()
    for row in alpha:
        raw.append(0)
        for value in row:
            raw.extend((rgb[0], rgb[1], rgb[2], value))

    def chunk(tag, data):
        return (struct.pack(">I", len(data)) + tag + data +
                struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF))

    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", struct.pack(">IIBBBBB", SIZE, SIZE, 8, 6, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(bytes(raw), 9))
    png += chunk(b"IEND", b"")
    path.write_bytes(png)


def main():
    drawn = shapes()
    alpha = alpha_from_shapes(drawn)
    covered = sum(sum(1 for value in row if value > 0) for row in alpha)
    if covered < 40:
        raise SystemExit("icon render is nearly empty")
    source = HERE / "settingsicons"
    theme = HERE.parent.parent / "sources" / "themes" / "default" / "icons"
    write_png(source / "icon-rumble-n.png", alpha, (0xA7, 0x03, 0xF8))
    write_png(source / "icon-rumble-f.png", alpha, (0xFF, 0xFF, 0xFF))
    write_png(theme / "icon-rumble-n.png", alpha, (0xD8, 0xBC, 0x7E))
    write_png(theme / "icon-rumble-f.png", alpha, (0x2B, 0x2A, 0x28))
    print("wrote rumble icons, opaque pixels", covered)


if __name__ == "__main__":
    main()
