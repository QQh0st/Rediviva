#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Write Dot Matrix chrome: LCD grid, hard selection bars, and 2 px rules.

background.png is a 640x480 #BACA84 field with 4 px #B0C17A grid lines.
Selection bars are hard-edged #0F380F rectangles. Dividers are 2 px
#0F380F rules. The preview frame is a 2 px #0F380F border.
topbar.png is fully transparent: draw_onion_home() blits it across the
clock and battery, and div-line-h.png already draws the rule at y=60.

  python3 projects/Rediviva/packages/ui/onion-launcher/packs/Rediviva-dot-matrix-art/scripts/make_chrome.py
"""

from pathlib import Path

from PIL import Image, ImageDraw

LAUNCHER = Path(__file__).resolve().parents[3]
THEME = LAUNCHER / "sources" / "themes" / "dot-matrix"
BG = THEME / "backgrounds"

LCD = (0xBA, 0xCA, 0x84, 255)
GRID = (0xB0, 0xC1, 0x7A, 255)
INK = (0x0F, 0x38, 0x0F, 255)
ROW_H = 56
SCREEN_W = 640
SCREEN_H = 480


def save(image, path):
    path.parent.mkdir(parents=True, exist_ok=True)
    image.save(path, format="PNG", optimize=False, compress_level=9)


def lcd_background():
    image = Image.new("RGBA", (SCREEN_W, SCREEN_H), LCD)
    draw = ImageDraw.Draw(image)
    for x in range(0, SCREEN_W, 4):
        draw.line((x, 0, x, SCREEN_H - 1), fill=GRID)
    for y in range(0, SCREEN_H, 4):
        draw.line((0, y, SCREEN_W - 1, y), fill=GRID)
    return image


def bar(width, height):
    return Image.new("RGBA", (width, height), INK)


def rule(width, height=2):
    return Image.new("RGBA", (width, height), INK)


def preview_frame(width, height):
    image = Image.new("RGBA", (width, height), (0, 0, 0, 0))
    draw = ImageDraw.Draw(image)
    draw.rectangle((0, 0, width - 1, height - 1), outline=INK, width=2)
    return image


def title_bar():
    """2 px ink rule along the bottom of the title band."""
    image = Image.new("RGBA", (SCREEN_W, 60), (0, 0, 0, 0))
    draw = ImageDraw.Draw(image)
    draw.rectangle((0, 58, SCREEN_W - 1, 59), fill=INK)
    return image


def footer_bar():
    image = Image.new("RGBA", (SCREEN_W, 60), (0, 0, 0, 0))
    draw = ImageDraw.Draw(image)
    draw.rectangle((0, 0, SCREEN_W - 1, 1), fill=INK)
    return image


def transparent(width, height):
    return Image.new("RGBA", (width, height), (0, 0, 0, 0))


def main():
    BG.mkdir(parents=True, exist_ok=True)
    background = lcd_background()
    save(background, THEME / "background.png")
    save(background, BG / "home.png")
    save(bar(SCREEN_W, ROW_H), BG / "list-row.png")
    save(bar(616, 46), BG / "list-row-large.png")
    save(bar(616, 46), BG / "bg-game-item-f.png")
    save(Image.new("RGBA", (616, 46), (0, 0, 0, 0)), BG / "bg-game-item-n.png")
    save(preview_frame(220, 240), BG / "preview-frame.png")
    save(title_bar(), BG / "bg-title.png")
    save(rule(SCREEN_W, 2), BG / "div-line-h.png")
    # Home blits topbar at y = 30 - bar_h/2, which crosses the clock.
    # Keep the PNG so theme lookup succeeds, but draw no rule there.
    save(transparent(SCREEN_W, 8), BG / "topbar.png")
    save(footer_bar(), BG / "footer.png")
    save(title_bar(), THEME / "bg-title.png")
    save(rule(SCREEN_W, 2), THEME / "div-line-h.png")
    save(bar(616, 46), THEME / "bg-game-item-f.png")
    save(Image.new("RGBA", (616, 46), (0, 0, 0, 0)), THEME / "bg-game-item-n.png")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
