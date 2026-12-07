#!/usr/bin/env python3
"""Render svg/icon-stickleds.svg into the settings icon pairs.

The picture is a stick (knob, shaft, base) and three LED dots. It is
original line art, CC0, same stroke weight as the rest of the set.

This draws the SVG's circle, ellipse, and line elements. The glow filter
on the other settings SVGs is not in their pixels, so it is ignored here
too. Coverage is sampled at 4x and box-downsampled to 48x48, then tinted
the same way as make_clock_icon.py:

  settingsicons  normal #A703F8, focused #FFFFFF
  Default theme  normal #D8BC7E, focused #2B2A28
"""

import math
import re
import struct
import zlib
from pathlib import Path

HERE = Path(__file__).resolve().parent
SCALE = 4
SIZE = 48


def attrs(tag):
    found = {}
    for match in re.finditer(r'([A-Za-z:-]+)\s*=\s*"([^"]*)"', tag):
        found[match.group(1)] = match.group(2)
    return found


def number(values, key, default=0.0):
    if key not in values:
        return default
    return float(values[key])


def inherited(element, group, key, default):
    if key in element:
        return element[key]
    if key in group:
        return group[key]
    return default


def ink(value):
    return bool(value) and value != "none"


class StrokeCircle:
    def __init__(self, cx, cy, radius, width):
        self.cx = cx
        self.cy = cy
        self.radius = radius
        self.width = width

    def hit(self, x, y):
        distance = math.hypot(x - self.cx, y - self.cy)
        return abs(distance - self.radius) <= self.width / 2.0


class FillCircle:
    def __init__(self, cx, cy, radius):
        self.cx = cx
        self.cy = cy
        self.radius = radius

    def hit(self, x, y):
        return math.hypot(x - self.cx, y - self.cy) <= self.radius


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


class StrokeEllipse:
    """Ellipse outline as short segments, so the stroke stays a constant width."""

    def __init__(self, cx, cy, rx, ry, width):
        self.width = width
        self.points = []
        steps = 96
        for i in range(steps):
            angle = (2.0 * math.pi * i) / steps
            self.points.append((cx + rx * math.cos(angle), cy + ry * math.sin(angle)))

    def hit(self, x, y):
        count = len(self.points)
        for i in range(count):
            x1, y1 = self.points[i]
            x2, y2 = self.points[(i + 1) % count]
            if StrokeLine(x1, y1, x2, y2, self.width).hit(x, y):
                return True
        return False


def shapes_from_svg(path):
    text = path.read_text()
    group = {}
    shapes = []
    for match in re.finditer(r"<(/?)\s*([A-Za-z]+)([^>]*)/?>", text):
        closing, name, body = match.group(1), match.group(2), match.group(3)
        if name == "g":
            group = {} if closing else attrs(body)
            continue
        if closing or name not in ("circle", "ellipse", "line"):
            continue
        element = attrs(body)
        stroke = inherited(element, group, "stroke", "")
        fill = inherited(element, group, "fill", "")
        width = number(element, "stroke-width", number(group, "stroke-width", 2.8))
        if name == "line":
            if ink(stroke):
                shapes.append(StrokeLine(
                    number(element, "x1"), number(element, "y1"),
                    number(element, "x2"), number(element, "y2"), width))
            continue
        if name == "circle":
            cx = number(element, "cx")
            cy = number(element, "cy")
            radius = number(element, "r")
            if ink(stroke):
                shapes.append(StrokeCircle(cx, cy, radius, width))
            if ink(fill):
                shapes.append(FillCircle(cx, cy, radius))
            continue
        if ink(stroke):
            shapes.append(StrokeEllipse(
                number(element, "cx"), number(element, "cy"),
                number(element, "rx"), number(element, "ry"), width))
    return shapes


def alpha_from_shapes(shapes):
    samples = SIZE * SCALE
    grid = []
    for y in range(samples):
        row = []
        sy = (y + 0.5) / SCALE
        for x in range(samples):
            sx = (x + 0.5) / SCALE
            covered = 255 if any(shape.hit(sx, sy) for shape in shapes) else 0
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
    shapes = shapes_from_svg(HERE / "svg" / "icon-stickleds.svg")
    if len(shapes) < 4:
        raise SystemExit("icon-stickleds.svg did not produce the stick and the dots")
    alpha = alpha_from_shapes(shapes)
    covered = sum(sum(1 for value in row if value > 0) for row in alpha)
    if covered < 40:
        raise SystemExit("icon render is nearly empty")
    source = HERE / "settingsicons"
    theme = HERE.parent.parent / "sources" / "themes" / "default" / "icons"
    write_png(source / "icon-stickleds-n.png", alpha, (0xA7, 0x03, 0xF8))
    write_png(source / "icon-stickleds-f.png", alpha, (0xFF, 0xFF, 0xFF))
    write_png(theme / "icon-stickleds-n.png", alpha, (0xD8, 0xBC, 0x7E))
    write_png(theme / "icon-stickleds-f.png", alpha, (0x2B, 0x2A, 0x28))
    print("wrote stick LED icons, opaque pixels", covered)


if __name__ == "__main__":
    main()
