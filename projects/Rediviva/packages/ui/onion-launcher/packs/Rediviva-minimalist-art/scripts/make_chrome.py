#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Write Minimalist chrome PNGs: selection pills, frames, and blank bars.

The launcher draws list rows at 56 px (ONION_LIST_ROW), even when
theme.json records a preferred listRowH. The pill PNG is therefore 640x56
so the selected row sits inside a white capsule.

Transparent overrides for bg-title, div-line-h, topbar, and footer stop
Default chrome from showing if a later launcher build falls back to it.

  python3 projects/Rediviva/packages/ui/onion-launcher/packs/Rediviva-minimalist-art/scripts/make_chrome.py
"""

from pathlib import Path

from PIL import Image, ImageDraw

LAUNCHER = Path(__file__).resolve().parents[3]
THEME = LAUNCHER / "sources" / "themes" / "minimalist"
BG = THEME / "backgrounds"

ROW_H = 56
SCREEN_W = 640


def save(image, path):
    path.parent.mkdir(parents=True, exist_ok=True)
    image.save(path, format="PNG", optimize=False, compress_level=9)


def pill(width, height, inset_x, inset_y, radius):
    image = Image.new("RGBA", (width, height), (0, 0, 0, 0))
    draw = ImageDraw.Draw(image)
    box = (inset_x, inset_y, width - 1 - inset_x, height - 1 - inset_y)
    draw.rounded_rectangle(box, radius=radius, fill=(255, 255, 255, 255))
    return image


def transparent(width, height):
    return Image.new("RGBA", (width, height), (0, 0, 0, 0))


def preview_frame(width, height):
    image = Image.new("RGBA", (width, height), (0, 0, 0, 0))
    draw = ImageDraw.Draw(image)
    draw.rounded_rectangle((0, 0, width - 1, height - 1), radius=6, outline=(0x2A, 0x2A, 0x2A, 255), width=1)
    return image


def main():
    BG.mkdir(parents=True, exist_ok=True)
    save(pill(SCREEN_W, ROW_H, 12, 4, 24), BG / "list-row.png")
    save(pill(616, 46, 0, 0, 20), BG / "list-row-large.png")
    save(pill(616, 46, 0, 0, 20), BG / "bg-game-item-f.png")
    save(transparent(616, 46), BG / "bg-game-item-n.png")
    save(preview_frame(220, 240), BG / "preview-frame.png")
    save(transparent(SCREEN_W, 60), BG / "bg-title.png")
    save(transparent(SCREEN_W, 2), BG / "div-line-h.png")
    save(transparent(SCREEN_W, 8), BG / "topbar.png")
    save(transparent(SCREEN_W, 60), BG / "footer.png")
    # Also drop the names the launcher looks up at the theme root.
    save(transparent(SCREEN_W, 60), THEME / "bg-title.png")
    save(transparent(SCREEN_W, 2), THEME / "div-line-h.png")
    save(pill(616, 46, 0, 0, 20), THEME / "bg-game-item-f.png")
    save(transparent(616, 46), THEME / "bg-game-item-n.png")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
