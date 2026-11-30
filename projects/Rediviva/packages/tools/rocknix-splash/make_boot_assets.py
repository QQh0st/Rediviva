#!/usr/bin/env python3
"""Build the boot wordmark paths and the console bitmap from Roboto.

The splash program draws filled SVG paths. It does not load a TTF.
This script reads the Roboto files already shipped for the launcher and
writes:

  wordmark.inc          filled paths for rocknix-splash, fitted to 1284 by 500
  consolefonts/rediviva-roboto.psfu
                        a PSF2 bitmap of Roboto Regular for the 640-wide console

The image build does not run this script. It uses the committed
wordmark.inc and consolefonts outputs. Re-run this file if the Roboto
files change, then rebuild the splash package. Regeneration needs
fontTools, Pillow, and pyclipper.

The letterforms stay under the SIL Open Font License 1.1. See NOTICE.txt
in this directory and the Roboto OFL file next to the launcher fonts.
"""

import struct
from pathlib import Path

import pyclipper
from fontTools.pens.basePen import BasePen
from fontTools.ttLib import TTFont
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parent
FONT_DIR = ROOT.parents[1] / "ui" / "onion-launcher" / "sources" / "fonts"
BOLD = FONT_DIR / "Roboto-Bold.ttf"
REGULAR = FONT_DIR / "Roboto-Regular.ttf"
WORD = "REDIVIVA"
BOX_W = 1284.0
BOX_H = 500.0
ORCHID = "rgb(232,160,204)"
GOLD = "rgb(216,188,126)"
CELL_W = 12
CELL_H = 16
POINT_SIZE = 12


class ContourPen(BasePen):
    def __init__(self, glyph_set):
        super().__init__(glyph_set)
        self.contours = []
        self.current = []

    def _moveTo(self, pt):
        if self.current:
            self.contours.append(self.current)
        self.current = [("M", pt)]

    def _lineTo(self, pt):
        self.current.append(("L", pt))

    def _curveToOne(self, p1, p2, p3):
        self.current.append(("C", p1, p2, p3))

    def _qCurveToOne(self, control, end):
        start = self._getCurrentPoint()
        c1 = (
            start[0] + (2.0 / 3.0) * (control[0] - start[0]),
            start[1] + (2.0 / 3.0) * (control[1] - start[1]),
        )
        c2 = (
            end[0] + (2.0 / 3.0) * (control[0] - end[0]),
            end[1] + (2.0 / 3.0) * (control[1] - end[1]),
        )
        self.current.append(("C", c1, c2, end))

    def _closePath(self):
        if self.current:
            self.current.append(("Z",))
            self.contours.append(self.current)
            self.current = []

    def _endPath(self):
        self._closePath()


def flatten_contour(contour, steps=8):
    points = []
    cx = cy = None
    for item in contour:
        kind = item[0]
        if kind == "M":
            cx, cy = item[1]
            points.append((cx, cy))
        elif kind == "L":
            cx, cy = item[1]
            points.append((cx, cy))
        elif kind == "C":
            x1, y1 = item[1]
            x2, y2 = item[2]
            x3, y3 = item[3]
            for step in range(1, steps + 1):
                unit = step / steps
                remain = 1.0 - unit
                x = (
                    remain ** 3 * cx
                    + 3 * remain * remain * unit * x1
                    + 3 * remain * unit * unit * x2
                    + unit ** 3 * x3
                )
                y = (
                    remain ** 3 * cy
                    + 3 * remain * remain * unit * y1
                    + 3 * remain * unit * unit * y2
                    + unit ** 3 * y3
                )
                points.append((x, y))
            cx, cy = x3, y3
    if len(points) > 1 and points[0] == points[-1]:
        points = points[:-1]
    return points


def union_glyph(contours):
    """Roboto Bold builds counters from overlapping nonzero contours.

    The splash filler is even-odd and treats every subpath after the first
    as a hole. Union the contours first, then emit one outer plus its holes.
    """
    clip_scale = 64
    polygons = []
    for contour in contours:
        polygon = flatten_contour(contour)
        if len(polygon) < 3:
            continue
        polygons.append(
            [(int(round(x * clip_scale)), int(round(y * clip_scale))) for x, y in polygon]
        )
    if not polygons:
        return []
    clipper = pyclipper.Pyclipper()
    clipper.AddPaths(polygons, pyclipper.PT_SUBJECT, True)
    tree = clipper.Execute2(
        pyclipper.CT_UNION, pyclipper.PFT_NONZERO, pyclipper.PFT_NONZERO
    )
    shapes = []

    def walk(node, hole=False):
        if node.Contour and len(node.Contour) >= 3:
            shapes.append(
                (
                    hole,
                    [(point[0] / clip_scale, point[1] / clip_scale) for point in node.Contour],
                )
            )
        for child in node.Childs:
            walk(child, (not hole) if node.Contour else hole)

    walk(tree)
    grouped = []
    current = None
    for hole, polygon in shapes:
        if not hole:
            current = {"outer": polygon, "holes": []}
            grouped.append(current)
        elif current is not None:
            current["holes"].append(polygon)
    return grouped


def path_from_shape(shape, origin_x, ascent, map_point):
    """One splash path: the first subpath is the outer, later subpaths are holes.

    The splash parser marks every subpath after the first as a hole, so each
    disjoint outer has to be its own path string.
    """
    parts = []

    def emit(polygon):
        mapped = [map_point(origin_x + x, ascent - y) for x, y in polygon]
        sx, sy = mapped[0]
        parts.append(f"M {sx:.2f} {sy:.2f}")
        for x, y in mapped[1:]:
            parts.append(f"L {x:.2f} {y:.2f}")
        parts.append("Z")

    emit(shape["outer"])
    for hole in shape["holes"]:
        emit(hole)
    return " ".join(parts)


def wordmark_paths():
    font = TTFont(str(BOLD))
    glyph_set = font.getGlyphSet()
    cmap = font.getBestCmap()
    ascent = font["hhea"].ascent
    placed = []
    cursor = 0.0
    min_x = min_y = 10**9
    max_x = max_y = -10**9
    for index, char in enumerate(WORD):
        name = cmap[ord(char)]
        pen = ContourPen(glyph_set)
        glyph_set[name].draw(pen)
        shapes = union_glyph(pen.contours)
        advance = font["hmtx"][name][0]
        placed.append((shapes, cursor, index))
        for shape in shapes:
            polygons = [shape["outer"]] + shape["holes"]
            for polygon in polygons:
                for x, y in polygon:
                    gx = cursor + x
                    gy = ascent - y
                    min_x = min(min_x, gx)
                    max_x = max(max_x, gx)
                    min_y = min(min_y, gy)
                    max_y = max(max_y, gy)
        cursor += advance
    width = max_x - min_x
    height = max_y - min_y
    margin = 24.0
    scale = min((BOX_W - margin * 2) / width, (BOX_H - margin * 2) / height)
    offset_x = (BOX_W - width * scale) / 2
    offset_y = (BOX_H - height * scale) / 2

    def map_point(x, y):
        return (x - min_x) * scale + offset_x, (y - min_y) * scale + offset_y

    paths = []
    colors = []
    for shapes, origin, index in placed:
        color = ORCHID if index < 4 else GOLD
        for shape in shapes:
            paths.append(path_from_shape(shape, origin, ascent, map_point))
            colors.append(color)
    return paths, colors


def write_wordmark(paths, colors):
    lines = [
        "/* Generated by make_boot_assets.py from Roboto-Bold.ttf.",
        " * REDI is orchid #E8A0CC. VIVA is champagne #D8BC7E.",
        " * The box is the splash program's 1284 by 500 coordinate space.",
        " */",
        "static const char *svg_paths[] = {",
    ]
    for path in paths:
        escaped = path.replace("\\", "\\\\").replace('"', '\\"')
        lines.append(f'    "{escaped}",')
    lines.append("};")
    lines.append("static const char *svg_colors[] = {")
    for color in colors:
        lines.append(f'    "{color}",')
    lines.append("};")
    lines.append("#define NUM_PATHS (sizeof(svg_paths) / sizeof(svg_paths[0]))")
    lines.append("")
    (ROOT / "wordmark.inc").write_text("\n".join(lines))


def write_console_font():
    face = ImageFont.truetype(str(REGULAR), POINT_SIZE)
    width_bytes = (CELL_W + 7) // 8
    glyphs = bytearray()
    for code in range(256):
        image = Image.new("L", (CELL_W, CELL_H), 0)
        draw = ImageDraw.Draw(image)
        if 32 <= code <= 126:
            text = chr(code)
            try:
                box = draw.textbbox((0, 0), text, font=face)
                x = max(0, (CELL_W - (box[2] - box[0])) // 2 - box[0])
                y = max(0, (CELL_H - (box[3] - box[1])) // 2 - box[1])
                draw.text((x, y), text, fill=255, font=face)
            except Exception:
                pass
        for py in range(CELL_H):
            for byte_index in range(width_bytes):
                value = 0
                for bit in range(8):
                    px = byte_index * 8 + bit
                    if px < CELL_W and image.getpixel((px, py)) > 128:
                        value |= 0x80 >> bit
                glyphs.append(value)
    header = struct.pack(
        "<4sIIIIIII",
        b"\x72\xb5\x4a\x86",
        0,
        32,
        1,
        256,
        width_bytes * CELL_H,
        CELL_H,
        CELL_W,
    )
    table = bytearray()
    for code in range(256):
        table.extend(chr(code).encode("utf-8"))
        table.append(0xFF)
    out = ROOT / "consolefonts"
    out.mkdir(exist_ok=True)
    (out / "rediviva-roboto.psfu").write_bytes(header + glyphs + table)
    ofl = (FONT_DIR / "Roboto-OFL.txt").read_bytes()
    (out / "Roboto-OFL.txt").write_bytes(ofl)


def main():
    paths, colors = wordmark_paths()
    write_wordmark(paths, colors)
    write_console_font()
    print(f"paths {len(paths)}")
    print(f"wordmark {(ROOT / 'wordmark.inc').stat().st_size} bytes")
    print(f"psfu {(ROOT / 'consolefonts' / 'rediviva-roboto.psfu').stat().st_size} bytes")


if __name__ == "__main__":
    main()
