"""Actual-size 640x480 mockups of the home screen, drawn the way draw_onion_home()
in ui.c draws it, plus a v4-vs-v5 compare that includes a 2x icon row.

Usage: python3 mockup.py  (reads ../out/home, ../reference/v4-home; writes ../mockups)"""
import os
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..")
FONT = os.path.join(ROOT, "reference", "Roboto-Regular.ttf")
BG, IVORY, CHAMPAGNE, ORCHID = (43, 42, 40), (244, 235, 221), (216, 188, 126), (232, 160, 204)
SLOT_X = [10, 165, 320, 475]
NAMES = [("recent", "Recents"), ("favorite", "Favorites"), ("game", "Games"), ("setting", "Settings")]


def screen(icon_dir, selected, caption_pink=False):
    img = Image.new("RGB", (640, 480), BG)
    d = ImageDraw.Draw(img)
    cap = ImageFont.truetype(FONT, 22)
    hint = ImageFont.truetype(FONT, 16)
    for i, (stem, label) in enumerate(NAMES):
        suffix = "f" if i == selected else "n"
        ic = Image.open(os.path.join(icon_dir, f"ic-{stem}-{suffix}.png")).convert("RGBA")
        img.paste(ic, (SLOT_X[i], 230 - ic.height // 2), ic)
        w = d.textlength(label, font=cap)
        ink = ORCHID if (caption_pink and i == selected) else IVORY
        d.text((SLOT_X[i] + (ic.width - w) / 2, 268), label, font=cap, fill=ink)
    d.text((16, 454), "A Select  |  B Back", font=hint, fill=CHAMPAGNE)
    return img


def icon_row(icon_dir, scale=2):
    """A 2x (or other) row of the four -n icons on the charcoal page, cropped to the art band."""
    w, h = 156 * 4 + 20, 170
    row = Image.new("RGBA", (w, h), (43, 42, 40, 255))
    for i, (stem, _) in enumerate(NAMES):
        im = Image.open(os.path.join(icon_dir, f"ic-{stem}-n.png")).convert("RGBA").crop((0, 0, 156, 170))
        row.alpha_composite(im, (10 + i * 156, 0))
    if scale != 1:
        row = row.resize((w * scale, h * scale), Image.NEAREST)
    return row.convert("RGB")


def replay_selftest(icon_dir, tol=8):
    import numpy as np
    a = np.asarray(screen(icon_dir, 0)).astype(int)
    b = np.asarray(screen(icon_dir, 1)).astype(int)
    ch = (np.abs(a - b) > tol).any(-1)

    def count(y0, y1, x0, x1):
        return int(ch[y0:y1, x0:x1].sum())

    current = (count(100, 160, 20, 120), count(100, 160, 175, 275))
    proposed = (count(100, 246, 10, 166), count(100, 246, 165, 321))
    return current, proposed


def main():
    new_dir = os.path.join(ROOT, "out", "home")
    old_dir = os.path.join(ROOT, "reference", "v4-home")
    out = os.path.join(ROOT, "mockups")
    os.makedirs(out, exist_ok=True)
    for sel, name in ((0, "recents"), (2, "games")):
        s = screen(new_dir, sel)
        s.save(os.path.join(out, f"home-{name}-selected.png"))
        s.resize((1280, 960), Image.NEAREST).save(os.path.join(out, f"home-{name}-selected-2x.png"))
        screen(new_dir, sel, caption_pink=True).save(os.path.join(out, f"home-{name}-selected-pink-caption.png"))
        screen(old_dir, sel).save(os.path.join(out, f"before-{name}-selected.png"))

    # compare-v4-v5: actual-size screens (v4 left, v5 right) plus 2x icon rows
    row_v4 = icon_row(old_dir, 2)
    row_v5 = icon_row(new_dir, 2)
    gap = 10
    width = 640 + gap + 640
    height = 480 + gap + 480 + gap + row_v4.height + gap + row_v5.height
    pairs = Image.new("RGB", (width, height), (20, 20, 20))
    y = 0
    for name in ("recents", "games"):
        pairs.paste(Image.open(os.path.join(out, f"before-{name}-selected.png")), (0, y))
        pairs.paste(Image.open(os.path.join(out, f"home-{name}-selected.png")), (640 + gap, y))
        y += 480 + gap
    x_row = (width - row_v4.width) // 2
    pairs.paste(row_v4, (x_row, y))
    y += row_v4.height + gap
    pairs.paste(row_v5, (x_row, y))
    pairs.save(os.path.join(out, "compare-v4-v5.png"))

    cur, prop = replay_selftest(new_dir)
    print("self-test replay, current bounds (need 200):", cur)
    print("self-test replay, proposed bounds (need 200):", prop)


if __name__ == "__main__":
    main()
