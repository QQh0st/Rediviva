#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Draw the Ink theme system tiles and write the SVG and PNG files.

The tile functions below are the drawing source. Each one builds a generic
machine silhouette from rectangles, circles, and a few polygons. There are
no logos, no wordmarks, and no lettering. A run rewrites three copies together
so they cannot drift:

  svg/<id>.svg
  png/<id>.png
  sources/themes/ink/icons/<id>.png

Run from anywhere:

  python3 projects/Rediviva/packages/ui/onion-launcher/packs/Rediviva-mono-system-art/render.py

Add --sheet /tmp/ink-sheet.png to also write a contact sheet. That sheet is
for review and is not part of the theme.

Needs skia-python and numpy, plus a libEGL the skia wheel can load. The
script renders each SVG at 4x and box-downsamples to 120x130. The firmware
image build does not run it.

The pictures are CC BY 4.0. See NOTICE.txt in this directory. This script
is code and stays under GPL-2.0-or-later.
"""

import struct
import sys
import zlib
from pathlib import Path

import numpy as np
import skia

HERE = Path(__file__).resolve().parent
THEME_ICONS = HERE.parent.parent / "sources" / "themes" / "ink" / "icons"
TILE_W = 120
TILE_H = 130
SCALE = 4

# Same names, in the same order, as the host theme test.
REQUIRED = (
    "32X", "5200", "7800", "amiga", "arcade", "atari", "atarist", "c64",
    "col", "cpc", "cps1", "cps2", "cps3", "dos", "dreamcast", "fairchild",
    "fc", "fds", "gb", "gba", "gbc", "gg", "gw", "itv", "lynx", "md",
    "megaduck", "ms", "msx", "n64", "nds", "neocd", "neogeo", "ngp", "ody",
    "pce", "pcecd", "pico", "poke", "ports", "ps", "psp", "satella",
    "saturn", "scummvm", "segacd", "segasgone", "sfc", "sgb", "sgfx",
    "sufami", "supervision", "tic", "vb", "vdp", "vectrex", "ws", "zxs",
)

DRAW = {}


def tile(name):
    def wrap(fn):
        if name in DRAW:
            raise SystemExit(f"duplicate tile {name}")
        DRAW[name] = fn
        return fn
    return wrap


class Drawing:
    """SVG elements in paint order, plus a canvas-bounds check."""

    def __init__(self, name):
        self.name = name
        self.els = []
        self.problems = []

    def _bad(self, text):
        self.problems.append(f"{self.name}: {text}")

    def _inside(self, x0, y0, x1, y1, what):
        if x0 < -0.1 or y0 < -0.1 or x1 > TILE_W + 0.1 or y1 > TILE_H + 0.1:
            self._bad(f"{what} outside ({x0:.1f},{y0:.1f})-({x1:.1f},{y1:.1f})")
        if x1 - x0 < 1 or y1 - y0 < 1:
            self._bad(f"{what} is empty")

    def rect(self, x, y, w, h, rx, fill):
        self._inside(x, y, x + w, y + h, "rect")
        rx_attr = f' rx="{rx}"' if rx else ""
        self.els.append(
            f'<rect x="{x}" y="{y}" width="{w}" height="{h}"{rx_attr} fill="{fill}"/>'
        )

    def w(self, x, y, w, h, rx=0):
        self.rect(x, y, w, h, rx, "#FFFFFF")

    def k(self, x, y, w, h, rx=0):
        self.rect(x, y, w, h, rx, "#000000")

    def circle(self, cx, cy, r, fill):
        self._inside(cx - r, cy - r, cx + r, cy + r, "circle")
        self.els.append(f'<circle cx="{cx}" cy="{cy}" r="{r}" fill="{fill}"/>')

    def wc(self, cx, cy, r):
        self.circle(cx, cy, r, "#FFFFFF")

    def kc(self, cx, cy, r):
        self.circle(cx, cy, r, "#000000")

    def poly(self, points, fill):
        xs = [p[0] for p in points]
        ys = [p[1] for p in points]
        self._inside(min(xs), min(ys), max(xs), max(ys), "polygon")
        pts = " ".join(f"{x},{y}" for x, y in points)
        self.els.append(f'<polygon points="{pts}" fill="{fill}"/>')

    def wp(self, points):
        self.poly(points, "#FFFFFF")

    def plus(self, cx, cy, arm=7, thick=4):
        self.k(cx - arm, cy - thick // 2, arm * 2, thick, 1)
        self.k(cx - thick // 2, cy - arm, thick, arm * 2, 1)

    def ring(self, cx, cy, outer, inner):
        self.kc(cx, cy, outer)
        self.wc(cx, cy, inner)

    def keys(self, x, y, cols, rows, kw, kh, gap):
        for row in range(rows):
            for col in range(cols):
                self.k(
                    x + col * (kw + gap),
                    y + row * (kh + gap),
                    kw,
                    kh,
                    1,
                )

    def pins(self, x, y, count, w, h, gap):
        for i in range(count):
            self.k(x + i * (w + gap), y, w, h)

# --- add-on and home consoles -------------------------------------------------

@tile("32X")
def draw_32x(t):
    """Tall block standing on a wider base, with three vents."""
    t.w(12, 78, 96, 30, 3)
    t.w(32, 22, 56, 62, 3)
    t.k(44, 34, 6, 30)
    t.k(56, 34, 6, 30)
    t.k(68, 34, 6, 30)


@tile("5200")
def draw_5200(t):
    """Console beside a separate 12-key pad."""
    t.w(22, 16, 28, 16, 2)
    t.w(8, 28, 58, 76, 2)
    t.w(74, 36, 36, 60, 3)
    t.k(16, 46, 42, 22, 2)
    col_x = (82, 92, 102)
    row_y = (48, 60, 72, 84)
    for y in row_y:
        for x in col_x:
            t.kc(x, y, 2)


@tile("7800")
def draw_7800(t):
    """Wide console, short cartridge, two square controller ports."""
    t.w(40, 30, 40, 28, 2)
    t.w(8, 52, 104, 54, 2)
    t.k(24, 76, 16, 16, 2)
    t.k(80, 76, 16, 16, 2)


@tile("atari")
def draw_atari(t):
    """Low box with a tall cartridge. No joystick."""
    t.w(46, 12, 28, 66, 2)
    t.w(12, 72, 96, 38, 2)
    t.k(54, 24, 12, 8)


@tile("fc")
def draw_fc(t):
    """Low top-loader. The cartridge is narrower than the box."""
    t.w(44, 30, 32, 36, 2)
    t.w(14, 60, 92, 44, 3)
    t.kc(80, 82, 3)
    t.kc(92, 82, 3)


@tile("sfc")
def draw_sfc(t):
    """Flat rounded slab. The slot is a bar on the top face, not a tall cartridge."""
    t.w(8, 60, 104, 44, 14)
    t.k(34, 70, 52, 8, 2)
    t.kc(96, 86, 3)


@tile("md")
def draw_md(t):
    """Box with the slot cut into the right edge."""
    t.w(16, 42, 80, 60, 4)
    t.k(84, 56, 14, 30, 2)
    t.kc(34, 78, 4)


@tile("ms")
def draw_ms(t):
    """Box with a thin top slot and one large dial."""
    t.w(16, 44, 88, 56, 4)
    t.k(32, 44, 46, 8, 2)
    t.ring(42, 80, 12, 5)


@tile("segacd")
def draw_segacd(t):
    """Wide, short console with a centered round well."""
    t.w(8, 40, 104, 56, 4)
    t.ring(60, 68, 20, 5)


@tile("ps")
def draw_ps(t):
    """Square front-loader. A slot across the middle, no round lid."""
    t.w(28, 22, 64, 86, 3)
    t.kc(60, 40, 5)
    t.k(36, 60, 48, 8, 1)
    t.kc(46, 90, 3)
    t.kc(74, 90, 3)


@tile("saturn")
def draw_saturn(t):
    """Taller box with a round lid and a lip under it. The body stays rectangular."""
    t.w(24, 20, 72, 90, 4)
    t.ring(60, 56, 22, 6)
    t.k(36, 96, 48, 6, 1)


@tile("dreamcast")
def draw_dreamcast(t):
    """Narrow upright box with a plain round window. Not a spiral."""
    t.w(36, 14, 48, 102, 8)
    t.ring(60, 46, 14, 6)
    t.k(48, 96, 24, 6, 1)


@tile("n64")
def draw_n64(t):
    """Rounded console with the cartridge on the left. No prongs."""
    t.w(18, 16, 34, 56, 3)
    t.w(12, 60, 96, 52, 12)
    t.k(52, 74, 32, 18, 8)
    t.kc(92, 90, 4)


@tile("pce")
def draw_pce(t):
    """Small cube and a short cartridge, with a wide black margin."""
    t.w(46, 26, 28, 20, 2)
    t.w(32, 40, 56, 52, 4)
    t.kc(60, 74, 4)


@tile("sgfx")
def draw_sgfx(t):
    """Wider than the small cube, with a hump on top instead of a cartridge."""
    t.w(28, 30, 64, 20, 3)
    t.w(14, 44, 92, 52, 3)
    t.k(26, 56, 40, 26, 2)
    t.kc(86, 70, 4)


@tile("pcecd")
def draw_pcecd(t):
    """Small cube sitting on a wider disc base."""
    t.w(46, 14, 26, 16, 2)
    t.w(36, 26, 46, 52, 3)
    t.w(8, 72, 104, 40, 4)
    t.ring(28, 92, 10, 3)


@tile("neogeo")
def draw_neogeo(t):
    """The cartridge is almost as wide as the console. The label area is blank."""
    t.w(14, 10, 92, 50, 2)
    t.k(24, 20, 72, 28, 2)
    t.w(8, 54, 104, 54, 3)
    t.kc(28, 84, 3)
    t.kc(40, 84, 3)


@tile("neocd")
def draw_neocd(t):
    """Wide front-loader. Buttons on the left, round tray on the right."""
    t.w(8, 36, 104, 62, 6)
    t.kc(24, 52, 4)
    t.kc(24, 68, 4)
    t.kc(24, 84, 4)
    t.ring(82, 68, 16, 5)


@tile("fds")
def draw_fds(t):
    """Flat drive with a thick horizontal mouth."""
    t.w(14, 42, 92, 52, 4)
    t.k(28, 60, 64, 12, 2)
    t.kc(26, 82, 4)
    t.kc(94, 54, 3)


@tile("satella")
def draw_satella(t):
    """Receiver box, a boom, and a bowl-shaped dish."""
    t.wc(96, 52, 20)
    t.kc(96, 38, 14)
    t.w(64, 62, 28, 6, 1)
    t.wc(96, 60, 3)
    t.w(8, 66, 60, 42, 3)
    t.kc(22, 82, 3)


@tile("segasgone")
def draw_segasgone(t):
    """Small console and a separate round-base stick."""
    t.w(30, 22, 24, 18, 2)
    t.w(14, 36, 52, 52, 3)
    t.k(24, 48, 32, 22, 2)
    t.w(86, 46, 8, 36)
    t.wc(90, 42, 7)
    t.wc(90, 86, 14)
    t.kc(90, 86, 5)


@tile("col")
def draw_col(t):
    """Wide console with a large dark bay and a button cluster."""
    t.w(8, 32, 104, 70, 3)
    t.k(18, 50, 48, 34, 2)
    for y in (52, 68, 84):
        t.kc(78, y, 3)
        t.kc(92, y, 3)


@tile("itv")
def draw_itv(t):
    """Narrow console and a separate pad. The pad is a rounded rectangle, not a disc."""
    t.w(26, 18, 30, 18, 2)
    t.w(10, 32, 62, 74, 3)
    t.k(20, 48, 42, 24, 2)
    t.w(80, 46, 30, 44, 8)
    t.plus(95, 68, 6, 4)


@tile("fairchild")
def draw_fairchild(t):
    """Wider cap on a narrower body, with one large square button."""
    t.w(30, 10, 60, 24, 3)
    t.w(38, 28, 44, 88, 3)
    t.k(46, 40, 28, 20, 2)
    t.k(46, 70, 28, 28, 2)


@tile("ody")
def draw_ody(t):
    """Wide box with three knobs and a card slot."""
    t.w(8, 42, 104, 58, 4)
    t.ring(30, 64, 8, 3)
    t.ring(60, 64, 8, 3)
    t.ring(90, 64, 8, 3)
    t.k(22, 84, 76, 6, 1)


@tile("vectrex")
def draw_vectrex(t):
    """All-in-one screen: a trapezoid bezel on a base, with one knob."""
    t.wp(((28, 16), (92, 16), (104, 74), (16, 74)))
    t.k(36, 26, 48, 34, 2)
    t.w(12, 72, 96, 30, 2)
    t.kc(32, 88, 6)


# --- arcade boards and cabinet ------------------------------------------------

@tile("arcade")
def draw_arcade(t):
    """Upright cabinet. The marquee is a blank block."""
    t.w(36, 8, 48, 18, 2)
    t.wp(((32, 26), (88, 26), (92, 70), (28, 70)))
    t.k(40, 34, 40, 26, 2)
    t.wp(((22, 70), (98, 70), (106, 90), (14, 90)))
    t.w(12, 86, 96, 28, 2)
    t.kc(40, 76, 4)
    t.k(38, 78, 4, 8, 1)
    t.kc(64, 80, 3)
    t.kc(76, 80, 3)


@tile("cps1")
def draw_cps1(t):
    """Horizontal board. Contacts stick out of the left edge."""
    for i in range(8):
        t.w(6, 40 + i * 7, 16, 4)
    t.w(16, 32, 92, 70, 2)
    t.k(32, 44, 22, 14, 2)
    t.k(62, 42, 32, 16, 2)
    t.k(36, 68, 44, 18, 2)


@tile("cps2")
def draw_cps2(t):
    """Board with a smaller board stacked on it and contacts along the bottom."""
    for i in range(7):
        t.w(22 + i * 12, 100, 6, 16)
    t.w(12, 40, 96, 66, 2)
    t.k(36, 16, 56, 40, 2)
    t.w(40, 20, 48, 32, 2)
    t.k(48, 28, 32, 14, 2)
    t.k(24, 64, 28, 16, 2)


@tile("cps3")
def draw_cps3(t):
    """Vertical board beside a disc. The disc is white with a dark hole."""
    t.w(8, 18, 58, 96, 2)
    t.k(16, 30, 40, 14, 2)
    t.k(16, 52, 22, 12, 2)
    t.k(16, 74, 40, 14, 2)
    t.wc(94, 78, 18)
    t.kc(94, 78, 6)


# --- computers ----------------------------------------------------------------

@tile("c64")
def draw_c64(t):
    """Keyboard unit with a raised rear edge and a slot on that edge."""
    t.w(8, 44, 104, 16, 2)
    t.k(36, 44, 48, 6)
    t.w(8, 56, 104, 58, 4)
    t.keys(18, 72, 9, 3, 7, 5, 3)


@tile("cpc")
def draw_cpc(t):
    """Monitor standing on a keyboard."""
    t.w(28, 10, 64, 52, 3)
    t.k(36, 18, 48, 32, 2)
    t.w(52, 62, 16, 12)
    t.w(10, 74, 100, 40, 2)
    t.keys(22, 84, 8, 2, 8, 6, 3)


@tile("msx")
def draw_msx(t):
    """Flat keyboard with a ridge along the top. Not a wedge."""
    t.w(32, 32, 56, 18, 2)
    t.w(10, 46, 100, 66, 2)
    t.keys(20, 70, 8, 2, 8, 6, 3)


@tile("atarist")
def draw_atarist(t):
    """Keyboard with a square bay on the right."""
    t.w(8, 48, 104, 58, 2)
    t.k(78, 60, 26, 32, 2)
    t.w(82, 72, 18, 4)
    t.keys(16, 64, 6, 3, 7, 5, 3)


@tile("amiga")
def draw_amiga(t):
    """Low rounded keyboard, one row of keys, small side block. No badge."""
    t.w(8, 60, 94, 38, 14)
    t.w(96, 70, 16, 18, 2)
    t.keys(20, 74, 8, 1, 6, 6, 3)


@tile("dos")
def draw_dos(t):
    """Monitor beside a separate tower."""
    t.w(8, 16, 60, 54, 3)
    t.k(16, 24, 44, 34, 2)
    t.w(28, 70, 18, 14)
    t.w(16, 84, 44, 12, 2)
    t.w(80, 20, 28, 90, 2)
    t.k(86, 32, 16, 6)
    t.k(86, 44, 16, 6)
    t.kc(94, 92, 3)


@tile("zxs")
def draw_zxs(t):
    """Small flat key mat. No stripe."""
    t.w(18, 44, 84, 44, 2)
    t.keys(26, 52, 8, 4, 6, 4, 2)


@tile("vdp")
def draw_vdp(t):
    """Compact keyboard, cartridge on top, dot grille on the right."""
    t.w(42, 18, 32, 30, 2)
    t.w(12, 42, 96, 70, 3)
    t.keys(22, 58, 5, 2, 7, 5, 3)
    for y in (64, 76, 88):
        t.kc(86, y, 2)
        t.kc(96, y, 2)


@tile("tic")
def draw_tic(t):
    """Rounded terminal. The screen has three bars, not letters."""
    t.w(18, 12, 84, 80, 12)
    t.k(28, 22, 64, 52, 4)
    t.w(38, 34, 36, 4)
    t.w(38, 44, 24, 4)
    t.w(38, 54, 16, 4)
    t.w(26, 86, 68, 28, 4)
    t.keys(34, 96, 6, 1, 6, 5, 3)


@tile("scummvm")
def draw_scummvm(t):
    """Monitor on a stand. A pointer sits on the screen."""
    t.w(16, 12, 88, 72, 3)
    t.k(26, 22, 68, 50, 2)
    t.wp(((34, 30), (34, 52), (40, 46), (48, 56), (54, 52), (46, 42), (54, 40)))
    t.w(52, 84, 16, 14)
    t.w(30, 98, 60, 14, 2)


@tile("ports")
def draw_ports(t):
    """Box with a horizontal opening and three cases standing in it."""
    t.w(16, 58, 88, 54, 4)
    t.w(20, 46, 80, 20, 8)
    t.k(32, 50, 56, 12, 4)
    t.w(36, 16, 12, 52, 1)
    t.w(54, 8, 12, 60, 1)
    t.w(72, 18, 12, 50, 1)


@tile("pico")
def draw_pico(t):
    """Small rounded console. The screen shows a ball and a bar, not a logo."""
    t.w(24, 14, 72, 102, 12)
    t.k(34, 24, 52, 46, 4)
    t.wc(52, 40, 6)
    t.w(44, 54, 32, 4)
    t.plus(46, 88, 6, 4)
    t.kc(70, 84, 4)
    t.kc(82, 96, 4)


# --- handhelds ----------------------------------------------------------------

@tile("gb")
def draw_gb(t):
    """Portrait brick. Empty screen, direction pad, two buttons."""
    t.w(36, 14, 48, 102, 6)
    t.k(44, 24, 32, 28, 2)
    t.plus(52, 76, 7, 4)
    t.kc(72, 70, 4)
    t.kc(72, 88, 4)


@tile("gbc")
def draw_gbc(t):
    """Pill-shaped handheld. Three buttons, no direction pad."""
    t.w(32, 12, 56, 106, 22)
    t.k(42, 28, 36, 32, 6)
    t.kc(46, 84, 4)
    t.kc(60, 84, 4)
    t.kc(74, 84, 4)


@tile("megaduck")
def draw_megaduck(t):
    """Portrait brick with a cartridge tab on top."""
    t.w(44, 8, 32, 22, 2)
    t.w(32, 22, 56, 96, 4)
    t.k(42, 34, 36, 26, 2)
    t.plus(50, 82, 7, 4)
    t.kc(74, 88, 5)


@tile("poke")
def draw_poke(t):
    """Small rounded unit, one button, extra black margin."""
    t.w(40, 30, 40, 70, 12)
    t.k(48, 40, 24, 20, 2)
    t.kc(60, 74, 6)
    t.k(50, 88, 20, 4, 1)


@tile("gba")
def draw_gba(t):
    """Landscape bar. Screen on the left, pad and two buttons on the right."""
    t.w(8, 44, 104, 42, 6)
    t.k(16, 52, 40, 26, 2)
    t.plus(68, 65, 6, 4)
    t.kc(92, 58, 3)
    t.kc(92, 74, 3)


@tile("gg")
def draw_gg(t):
    """Chunky landscape body. Screen above a row of four buttons."""
    t.w(12, 28, 96, 74, 10)
    t.k(22, 38, 76, 32, 2)
    for x in (32, 50, 68, 86):
        t.kc(x, 86, 4)


@tile("lynx")
def draw_lynx(t):
    """Very flat bar. The screen is long and the buttons are at the right end."""
    t.w(6, 52, 108, 26, 3)
    t.k(12, 56, 76, 18, 2)
    t.kc(100, 61, 3)
    t.kc(100, 71, 3)


@tile("ws")
def draw_ws(t):
    """Landscape body. Screen on the left, one ring on the right."""
    t.w(10, 40, 100, 50, 6)
    t.k(18, 48, 46, 34, 2)
    t.ring(84, 65, 12, 5)


@tile("ngp")
def draw_ngp(t):
    """Small pill. Short screen and a single button."""
    t.w(22, 50, 76, 30, 14)
    t.k(32, 56, 30, 18, 2)
    t.kc(78, 65, 5)


@tile("supervision")
def draw_supervision(t):
    """Screen in the middle, one button at each end."""
    t.w(6, 44, 108, 42, 4)
    t.k(36, 52, 48, 26, 2)
    t.kc(20, 65, 5)
    t.kc(100, 65, 5)


@tile("psp")
def draw_psp(t):
    """Thin capsule. Screen on the left, one ring on the right."""
    t.w(6, 48, 108, 34, 16)
    t.k(24, 54, 36, 22, 3)
    t.ring(82, 65, 10, 4)


@tile("gw")
def draw_gw(t):
    """Small case with a wide short display and two buttons under it."""
    t.w(24, 30, 72, 70, 6)
    t.k(32, 40, 56, 26, 2)
    t.kc(46, 84, 4)
    t.kc(74, 84, 4)


@tile("nds")
def draw_nds(t):
    """Two stacked slabs with a gap between them."""
    t.w(26, 10, 68, 52, 8)
    t.k(34, 18, 52, 32, 2)
    t.w(26, 68, 68, 52, 8)
    t.k(34, 76, 52, 22, 2)
    t.kc(60, 108, 4)


@tile("vb")
def draw_vb(t):
    """Visor on two legs and a foot."""
    t.w(16, 26, 88, 38, 16)
    t.k(28, 34, 64, 22, 8)
    t.w(34, 60, 8, 38)
    t.w(78, 60, 8, 38)
    t.w(24, 96, 72, 16, 3)


@tile("sgb")
def draw_sgb(t):
    """Adapter cartridge with one smaller cartridge in the top. Blank label."""
    t.w(40, 10, 40, 36, 2)
    t.w(24, 38, 72, 78, 3)
    t.k(34, 50, 52, 30, 2)
    t.pins(34, 100, 7, 4, 8, 4)


@tile("sufami")
def draw_sufami(t):
    """Adapter with two cartridges side by side. Blank label."""
    t.w(28, 12, 26, 40, 2)
    t.w(66, 12, 26, 40, 2)
    t.w(20, 44, 80, 72, 3)
    t.k(30, 54, 60, 28, 2)
    t.pins(32, 100, 8, 4, 8, 4)


def svg_text(name, elements):
    body = "\n".join(f"  {el}" for el in elements)
    return (
        '<?xml version="1.0" encoding="UTF-8"?>\n'
        '<svg xmlns="http://www.w3.org/2000/svg" width="120" height="130" viewBox="0 0 120 130">\n'
        f'  <!-- {name}. Dan Tappan, CC BY 4.0. Generic silhouette, no logo and no lettering. -->\n'
        '  <rect width="120" height="130" fill="#000000"/>\n'
        f"{body}\n"
        "</svg>\n"
    )


def write_png(path, rgba):
    height, width, channels = rgba.shape
    if channels != 4:
        raise SystemExit(f"{path}: expected RGBA")
    raw = bytearray()
    for y in range(height):
        raw.append(0)
        raw.extend(rgba[y].tobytes())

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


def render_rgba(svg):
    # Keep the bytes and the stream alive until render returns. The skia
    # wrapper reads the buffer during MakeFromStream and again while drawing.
    data = svg.encode()
    stream = skia.MemoryStream(data)
    dom = skia.SVGDOM.MakeFromStream(stream)
    if dom is None:
        raise SystemExit("skia could not parse an SVG")
    surface = skia.Surface(TILE_W * SCALE, TILE_H * SCALE)
    canvas = surface.getCanvas()
    canvas.scale(SCALE, SCALE)
    dom.setContainerSize(skia.Size(TILE_W, TILE_H))
    dom.render(canvas)
    image = surface.makeImageSnapshot().toarray()
    small = image.reshape(TILE_H, SCALE, TILE_W, SCALE, 4).mean(axis=(1, 3))
    small = np.clip(np.rint(small), 0, 255).astype(np.uint8)
    small[:, :, 3] = 255
    return small


def write_sheet(png_dir, dest):
    cols = 6
    cell_w = 150
    cell_h = 168
    rows = (len(REQUIRED) + cols - 1) // cols
    surface = skia.Surface(cols * cell_w, rows * cell_h)
    canvas = surface.getCanvas()
    canvas.clear(skia.Color(28, 28, 28, 255))
    paint = skia.Paint(AntiAlias=True)
    font = skia.Font(skia.Typeface.MakeDefault(), 14)
    label_paint = skia.Paint(AntiAlias=True, Color=skia.ColorWHITE)
    for index, name in enumerate(REQUIRED):
        col = index % cols
        row = index // cols
        x = col * cell_w + 12
        y = row * cell_h + 8
        frame = skia.Rect.MakeXYWH(x - 2, y - 2, TILE_W + 4, TILE_H + 4)
        paint.setColor(skia.Color(12, 127, 160, 255))
        canvas.drawRect(frame, paint)
        data = (png_dir / f"{name}.png").read_bytes()
        image = skia.Image.MakeFromEncoded(data)
        canvas.drawImage(image, x, y)
        canvas.drawString(name, x, y + TILE_H + 16, font, label_paint)
    image = surface.makeImageSnapshot()
    image.save(str(dest), skia.kPNG)
    print(f"sheet {dest}")


def main(argv):
    missing = [name for name in REQUIRED if name not in DRAW]
    extra = sorted(set(DRAW) - set(REQUIRED))
    if missing or extra or len(REQUIRED) != 58 or len(set(REQUIRED)) != 58:
        raise SystemExit(f"tile list mismatch missing={missing} extra={extra}")

    svg_dir = HERE / "svg"
    png_dir = HERE / "png"
    svg_dir.mkdir(parents=True, exist_ok=True)
    png_dir.mkdir(parents=True, exist_ok=True)
    THEME_ICONS.mkdir(parents=True, exist_ok=True)

    problems = []
    for name in REQUIRED:
        drawing = Drawing(name)
        DRAW[name](drawing)
        problems.extend(drawing.problems)
        svg = svg_text(name, drawing.els)
        (svg_dir / f"{name}.svg").write_text(svg)
        rgba = render_rgba(svg)
        if rgba.shape != (TILE_H, TILE_W, 4):
            problems.append(f"{name}: rendered {rgba.shape}")
        white = float(np.mean(rgba[:, :, 0] > 200))
        if white < 0.05 or white > 0.72:
            problems.append(f"{name}: white coverage {white:.2f}")
        write_png(png_dir / f"{name}.png", rgba)
        (THEME_ICONS / f"{name}.png").write_bytes((png_dir / f"{name}.png").read_bytes())

    if problems:
        print("\n".join(problems), file=sys.stderr)
        return 1

    sheet = None
    if "--sheet" in argv:
        sheet = Path(argv[argv.index("--sheet") + 1])
        write_sheet(png_dir, sheet)
    print(f"wrote {len(REQUIRED)} tiles")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
