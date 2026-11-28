"""Rediviva home-screen icons, v5.

Writes the eight shipped-size PNGs to out/home/:
  ic-recent-n.png  ic-recent-f.png   (Recents, the v4 open book, copied byte-identical)
  ic-favorite-n.png ic-favorite-f.png (Favorites, a revised 8-bit pixel heart)
  ic-game-n.png    ic-game-f.png      (Games, a revised generic Game Boy style cartridge)
  ic-setting-n.png ic-setting-f.png   (Settings, the v2 gear, copied byte-identical)

Recents and Settings are not redrawn. Their -n/-f PNGs and large masters are
copied from reference/v4-home and from the v4 large masters. Do not regenerate them.

Each file is 156x278 RGBA. The -n and -f pictures are the same artwork. The -f
file only adds the four corner brackets from draw_focus_brackets in ui.c
(3 px stroke, 16 px arms, orchid #E8A0CC).

Favorites is a 13x14 cell grid, 8 px cells, 8 px margin on every side of the
120x128 art box, scaled with nearest neighbor so cell edges stay hard. Games is
drawn at 8x and shrunk with Lanczos, like the v4 book and gear.

PowerShell comparison: the heart is a 13x14 color matrix painted with an
8-pixel brush. The cartridge is a function that returns a bitmap, composited
onto a transparent canvas the way Graphics.DrawImage would.
"""
import os, shutil
from PIL import Image, ImageChops, ImageDraw

CHARCOAL = (43, 42, 40, 255)
ORCHID = (232, 160, 204, 255)
CHAMPAGNE = (216, 188, 126, 255)
IVORY = (244, 235, 221, 255)
DARK_ORCHID = (148, 64, 120, 255)     # #944078, Favorites shade only
# Greys mixed from ivory and charcoal, Games body and shade only.
GREY_LIGHT = (224, 218, 208, 255)    # raised surfaces
GREY = (208, 200, 188, 255)          # cartridge body
GREY_MID = (168, 162, 152, 255)      # recesses and frames
GREY_SHADE = (133, 129, 121, 255)    # lower-right shade

S = 8
AW, AH = 120, 128
CANVAS_W, CANVAS_H = 156, 278
ART_X, ART_Y = 18, 18
BR_PAD = 9
BR_THICK, BR_ARM = 3, 16


def new_layer():
    return Image.new("RGBA", (AW * S, AH * S), (0, 0, 0, 0))


def sc(points):
    return [(x * S, y * S) for x, y in points]


def disc(d, cx, cy, r, fill):
    d.ellipse([(cx - r) * S, (cy - r) * S, (cx + r) * S, (cy + r) * S], fill=fill)


def line(d, a, b, width, fill):
    d.line(sc([a, b]), fill=fill, width=round(width * S))
    r = width / 2
    disc(d, a[0], a[1], r, fill)
    disc(d, b[0], b[1], r, fill)


def stroke_closed(d, pts, width, fill, joint="miter"):
    d.line(sc(pts + [pts[0]]), fill=fill, width=round(width * S), joint=joint)


def rounded(d, xy, radius, fill=None, outline=None, width=1.0):
    x0, y0, x1, y1 = xy
    kw = {"radius": radius * S}
    if fill is not None:
        kw["fill"] = fill
    if outline is not None:
        kw["outline"] = outline
        kw["width"] = round(width * S)
    d.rounded_rectangle([x0 * S, y0 * S, x1 * S, y1 * S], **kw)


def mask_of(draw_fn):
    m = Image.new("L", (AW * S, AH * S), 0)
    draw_fn(ImageDraw.Draw(m), 255)
    return m


def shade_lower_right(layer, shape_fn, shift, color):
    base = mask_of(shape_fn)
    moved = mask_of(lambda d, v: shape_fn(d, v, dx=-shift, dy=-shift))
    crescent = ImageChops.subtract(base, moved)
    layer.paste(Image.new("RGBA", layer.size, color), (0, 0), crescent)


# -------------------------------------------------------------- Favorites
# 13x14 grid including a 1-cell ivory outline. 8 px cells, 8 px margin on
# every side of the 120x128 art box, so nothing touches the box edge.
# Center dip is 3 cells deep (rows 0-2) and 3 cells wide at the top, so it
# stays visible against the charcoal page. Codes: . empty, O ivory outline,
# B orchid body, S darker-orchid shade, H ivory highlight (upper-left only).
HEART_GRID = [
    "..OOO...OOO..",
    ".OOHH...BBOO.",
    ".OHBBB.BBBBO.",
    "OOBBBBBBBBBOO",
    "OBBBBBBBBBBBO",
    "OBBBBBBBBBBBO",
    "OBBBBBBBBBBBO",
    "OBBBBBBBBBBBO",
    ".OBBBBBBBBBO.",
    "..OSBBBBBSO..",
    "...OSBBBSO...",
    "....OSBSO....",
    ".....OSO.....",
    "......O......",
]
HEART_CELL = 8
HEART_COLORS = {"O": IVORY, "B": ORCHID, "S": DARK_ORCHID, "H": IVORY}


def heart_symmetry_ok(rows=HEART_GRID):
    w = len(rows[0])
    for row in rows:
        if len(row) != w:
            return False
        for i, ch in enumerate(row):
            mir = row[w - 1 - i]
            if (ch != ".") != (mir != "."):
                return False
            if (ch == "S") != (mir == "S"):
                return False
    return True


def heart_dip_depth(rows=HEART_GRID):
    """How many leading rows have an empty cell at the center column."""
    mid = len(rows[0]) // 2
    n = 0
    for row in rows:
        if row[mid] == ".":
            n += 1
        else:
            break
    return n


def draw_favorite_art():
    """120x128 RGBA, hard cell edges, no anti-aliasing, margin on all sides."""
    if not heart_symmetry_ok():
        raise RuntimeError("Favorites heart silhouette or shade is not symmetric")
    if heart_dip_depth() < 2:
        raise RuntimeError("Favorites heart center dip is shallower than 2 cells")
    art = Image.new("RGBA", (AW, AH), (0, 0, 0, 0))
    d = ImageDraw.Draw(art)
    rows = HEART_GRID
    h, w = len(rows), len(rows[0])
    ox = (AW - w * HEART_CELL) // 2
    oy = (AH - h * HEART_CELL) // 2
    if min(ox, oy, AW - ox - w * HEART_CELL, AH - oy - h * HEART_CELL) < 8:
        raise RuntimeError("Favorites heart does not have an 8 px margin in the art box")
    for y, row in enumerate(rows):
        for x, ch in enumerate(row):
            if ch == ".":
                continue
            x0 = ox + x * HEART_CELL
            y0 = oy + y * HEART_CELL
            d.rectangle([x0, y0, x0 + HEART_CELL - 1, y0 + HEART_CELL - 1], fill=HEART_COLORS[ch])
    return art


# ------------------------------------------------------------------ Games
# Original interpretation of a front-facing original Game Boy cartridge:
# tall grey body, rectangular step cut at the top-right, raised capsule
# band at the top with three ridge lines on each side, recessed blank
# orchid label with a stepped frame, downward arrow under the label,
# narrow lower side channels, short grip ticks at the bottom. No logo,
# no text, no copied marks, no traced pixels.
def cart_body(dx=0, dy=0, notch_w=16, notch_h=13):
    return [
        (10 + dx, 6 + dy),
        (110 - notch_w + dx, 6 + dy),
        (110 - notch_w + dx, 6 + notch_h + dy),
        (110 + dx, 6 + notch_h + dy),
        (110 + dx, 122 + dy),
        (10 + dx, 122 + dy),
    ]


def draw_game():
    L = new_layer()
    d = ImageDraw.Draw(L)
    d.polygon(sc(cart_body()), fill=GREY)

    def body(dd, v, dx=0, dy=0):
        dd.polygon(sc(cart_body(dx, dy)), fill=v)
    shade_lower_right(L, body, 5, GREY_SHADE)
    d = ImageDraw.Draw(L)

    for x0, x1 in ((13, 20), (100, 107)):
        d.rectangle([x0 * S, 97 * S, x1 * S, 119 * S], fill=GREY_MID)
        stroke_closed(d, [(x0, 97), (x1, 97), (x1, 119), (x0, 119)], 1.2, CHARCOAL)

    rounded(d, (27, 16, 93, 36), radius=10, fill=GREY_LIGHT)
    rounded(d, (27, 16, 93, 36), radius=10, outline=CHARCOAL, width=1.7)

    for x0, x1 in ((13, 25), (95, 107)):
        for y in (20, 26, 32):
            line(d, (x0, y), (x1, y), 2.0, CHARCOAL)

    rounded(d, (18, 42, 102, 94), radius=6, fill=GREY_MID)
    rounded(d, (18, 42, 102, 94), radius=6, outline=CHARCOAL, width=1.8)
    rounded(d, (24, 48, 96, 88), radius=4.5, fill=ORCHID)
    rounded(d, (24, 48, 96, 88), radius=4.5, outline=CHARCOAL, width=1.6)

    arrow = [(48, 99), (72, 99), (60, 116)]
    d.polygon(sc(arrow), fill=ORCHID)
    stroke_closed(d, arrow, 1.6, CHARCOAL)

    for xs in ((16, 22, 28, 34), (86, 92, 98, 104)):
        for x in xs[:-1]:
            line(d, (x, 118.5), (x + 4, 118.5), 1.5, CHARCOAL)

    stroke_closed(d, cart_body(), 1.8, CHARCOAL)
    return L


# ---------------------------------------------------------------- compose
def shrink(layer):
    return layer.resize((AW, AH), Image.LANCZOS)


def brackets(canvas):
    x0, y0 = ART_X - BR_PAD, ART_Y - BR_PAD
    x1, y1 = ART_X + AW + BR_PAD, ART_Y + AH + BR_PAD
    d = ImageDraw.Draw(canvas)
    t, a = BR_THICK, BR_ARM
    for left in (True, False):
        for top in (True, False):
            xs = x0 if left else x1 - a
            ys = y0 if top else y1 - t
            d.rectangle([xs, ys, xs + a - 1, ys + t - 1], fill=ORCHID)
            xs = x0 if left else x1 - t
            ys = y0 if top else y1 - a
            d.rectangle([xs, ys, xs + t - 1, ys + a - 1], fill=ORCHID)
    return canvas


def compose(art, focused):
    c = Image.new("RGBA", (CANVAS_W, CANVAS_H), (0, 0, 0, 0))
    c.alpha_composite(art, (ART_X, ART_Y))
    return brackets(c) if focused else c


def copy_unchanged(here, out, large):
    """Copy Recents and Settings from the v4 reference. Do not redraw them."""
    ref = os.path.join(here, "..", "reference", "v4-home")
    v4_large = os.path.join(here, "..", "..", "rediviva-home-art-v4", "out", "large")
    for name in ("recent", "setting"):
        for suffix in ("n", "f"):
            src = os.path.join(ref, f"ic-{name}-{suffix}.png")
            dst = os.path.join(out, f"ic-{name}-{suffix}.png")
            shutil.copyfile(src, dst)
        # large masters live beside this tree, already copied by the setup step
        # if they are missing, copy them from v4
        dst_large = os.path.join(large, f"home-{name}.png")
        if not os.path.exists(dst_large):
            shutil.copyfile(os.path.join(v4_large, f"home-{name}.png"), dst_large)


if __name__ == "__main__":
    here = os.path.dirname(os.path.abspath(__file__))
    out = os.path.join(here, "..", "out", "home")
    large = os.path.join(here, "..", "out", "large")
    os.makedirs(out, exist_ok=True)
    os.makedirs(large, exist_ok=True)
    copy_unchanged(here, out, large)

    art = draw_favorite_art()
    art.resize((AW * S, AH * S), Image.NEAREST).save(os.path.join(large, "home-favorite.png"))
    for suffix, focused in (("n", False), ("f", True)):
        compose(art, focused).save(os.path.join(out, f"ic-favorite-{suffix}.png"), optimize=True)

    layer = draw_game()
    layer.save(os.path.join(large, "home-game.png"))
    game_art = shrink(layer)
    for suffix, focused in (("n", False), ("f", True)):
        compose(game_art, focused).save(os.path.join(out, f"ic-game-{suffix}.png"), optimize=True)

    print(sorted(os.listdir(out)))
