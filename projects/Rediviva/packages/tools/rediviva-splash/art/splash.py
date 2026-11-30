#!/usr/bin/env python3
"""Rediviva boot splash v2: parametric Lewisia rediviva on a flat gravel field.

Original artwork, drawn entirely in code (cairo via cairocffi; text outlines via
fontTools from Roboto v2.138, Apache-2.0). Renders the FINAL frame by default.

The gravel follows the style of the repo's art-deco branding piece: angular, faceted
dark stones with a warm-taupe lit top plane, near-black sides, and a thin warm-gold rim
light on the edges that face the light. It is emulated with procedural polygons; no
pixels are taken from that image.

    python3 splash.py                    # final frame + 2x preview
    python3 splash.py --t 0.35 -o f.png  # an intermediate bloom frame (rough)

`t` (0..1) is the bloom progress; frame_params(t) maps it to FlowerParams.
"""
import argparse
import math
import os
import random
from dataclasses import dataclass, replace

import cairocffi as cairo
import numpy as np
from fontTools.pens.basePen import BasePen
from fontTools.ttLib import TTFont

HERE = os.path.dirname(os.path.abspath(__file__))
W, H = 640, 480

# --------------------------------------------------------------------------
# Palette (hex). Background must match the launcher.
# --------------------------------------------------------------------------
PAL = {
    "bg":            "#2B2A28",
    # gravel (art-deco rock style: dark stone, taupe lit plane, gold rim light)
    "ground":        "#22211F",
    "stone_top":     "#5A534C",
    "stone_top2":    "#433E3A",
    "stone_side":    "#1B1C1D",
    "stone_dark":    "#141617",
    "stone_rim":     "#C9AD7F",
    "stone_shadow":  "#151514",
    # flower (built on theme orchid #E8A0CC)
    "petal_center":  "#FBF2E8",
    "petal_pale":    "#F4D3E3",
    "petal":         "#E8A0CC",
    "petal_deep":    "#C76BA4",
    "petal_rim":     "#FFF1F4",
    "filament":      "#D277AE",
    "anther":        "#F1DC9C",
    "anther_dark":   "#C7A85E",
    "style":         "#F7EFE0",
    "receptacle":    "#EFE3C8",
    "sepal":         "#B9799C",
    "sepal_green":   "#8FA36A",
    "sepal_pink":    "#C98A9A",
    "pedicel":       "#C98A9A",
    "pedicel_dark":  "#9A5F72",
    "leaf_base":     "#5E7D4C",
    "leaf_mid":      "#7E9E64",
    "leaf_tip":      "#B3C48A",
    "leaf_olive":    "#8C8A52",
    "leaf_straw":    "#9A845F",
    "leaf_straw_lt": "#B39D72",
    "leaf_dry_tip":  "#7A6446",
    # text
    "wordmark":      "#E8E1D4",
    "status":        "#8E8980",
    "status_dim":    "#6A6660",
}


def rgb(hexstr, a=1.0):
    h = hexstr.lstrip("#")
    return (int(h[0:2], 16) / 255, int(h[2:4], 16) / 255, int(h[4:6], 16) / 255, a)


def mixc(a, b, k):
    """Mix two rgba tuples."""
    return tuple(a[i] + (b[i] - a[i]) * k for i in range(4))


def shade(c, k):
    """k<0 toward black, k>0 toward white (rgba tuple in, rgba out)."""
    r, g, b, a = c
    if k < 0:
        return (r * (1 + k), g * (1 + k), b * (1 + k), a)
    return (r + (1 - r) * k, g + (1 - g) * k, b + (1 - b) * k, a)


# --------------------------------------------------------------------------
# Layout
# --------------------------------------------------------------------------
@dataclass
class Layout:
    cx: float = 320.0
    flower_y: float = 240.0       # screen y of the flower's base (ground contact)
    field_rx: float = 150.0       # gravel field half-extent across (ground units)
    field_front: float = 62.0     # gravel extent toward viewer (ground units)
    field_back: float = 120.0     # gravel extent away from viewer (ground units)
    persp: float = 520.0          # perspective focal length (ground units)
    wordmark_baseline: float = 326.0
    wordmark_size: float = 15.0
    wordmark_tracking: float = 0.42
    band_top: float = 390.0
    band_row_h: float = 18.0
    seed: int = 11


# --------------------------------------------------------------------------
# Flower parameters (everything the bloom animation varies)
# --------------------------------------------------------------------------
@dataclass
class FlowerParams:
    petal_count: int = 17
    petal_len: float = 64.0
    petal_w: float = 10.0          # half-width at widest
    base_r: float = 8.0
    open_deg: float = 13.0         # petal elevation at base (90 = closed bud)
    curl_deg: float = 12.0         # extra upward curl toward tip (cupping)
    cup: float = 0.10              # cross-petal cupping
    scale: float = 1.0
    stamen_reveal: float = 1.0
    sepal_count: int = 7
    view_elev_deg: float = 48.0    # camera elevation (90 = top-down)
    seed: int = 5
    bloom: float = 1.0             # 0..1 bloom progress; drives per-petal opening (stagger)
    sink: float = 0.0              # (unused since v4; kept for compatibility)
    pedicel: float = 9.0           # z height of the flower base above the rosette crown (short pink stem)
    present: bool = True           # False before the bud appears (frame 0 shows only the rosette)
    budness: float = 0.0           # per-petal: 1 = closed bud colouring (outer face deeper pink)


def smoothstep(x):
    x = max(0.0, min(1.0, x))
    return x * x * (3 - 2 * x)


def settle(x):
    """Ease-in-out with a longer, gentler arrival (no overshoot): blend of smoothstep
    and an ease-out cubic. settle(0)=0, settle(1)=1 exactly, monotonic."""
    x = max(0.0, min(1.0, x))
    if x >= 1.0:
        return 1.0
    return 0.45 * x * x * (3 - 2 * x) + 0.55 * (1 - (1 - x) ** 3)


def lerp(a, b, k):
    return a * (1 - k) + b * k          # exact b at k == 1


# Bloom timeline (t = frame / (frames-1), 0..1 over 8 s)
BUD = dict(open_deg=80.0, curl_deg=44.0, cup=0.30, w=0.50)      # closed, pointed bud
OPEN_OUTER = (0.34, 0.92)      # outer-whorl petals open over this t window
OPEN_INNER = (0.42, 1.00)      # inner whorl lags slightly
SEPAL_BUD = dict(len=0.55, open_deg=60.0, curl_deg=12.0)


PEDICEL_FINAL = 9.0
BUD_START = 0.05       # bud first appears (inside the rosette) at t = 0.05 (~frame 5)


def frame_params(t):
    t = max(0.0, min(1.0, t))
    if t < BUD_START:
        return FlowerParams(present=False, scale=0.05, pedicel=0.0, bloom=t, stamen_reveal=0.0)
    k = settle((t - BUD_START) / (0.92 - BUD_START))
    scale = lerp(0.05, 1.0, k)
    ped = lerp(0.0, PEDICEL_FINAL, settle((t - BUD_START) / (0.40 - BUD_START)))
    return FlowerParams(scale=scale, pedicel=ped, bloom=t,
                        stamen_reveal=smoothstep((petal_open_mean(t) - 0.35) / 0.60))


def petal_lag(i, seed):
    """Opening window for petal i: alternate petals form outer/inner whorls."""
    j = random.Random(seed * 1000 + i).uniform(-0.02, 0.02)
    a, b = OPEN_OUTER if i % 2 == 0 else OPEN_INNER
    return a + j, b


def petal_open(i, t, seed=5):
    a, b = petal_lag(i, seed)
    return settle((t - a) / (b - a))


def petal_open_mean(t, n=17, seed=5):
    return sum(petal_open(i, t, seed) for i in range(n)) / n


# --------------------------------------------------------------------------
# Camera: orthographic tilt for the flower; ground also gets mild perspective.
# Axes: X right, Y away from viewer, Z up.
# --------------------------------------------------------------------------
def project(p, elev, ox, oy):
    x, y, z = p
    se, ce = math.sin(elev), math.cos(elev)
    return ox + x, oy - y * se - z * ce, -y * ce + z * se


def project_ground(p, elev, ox, oy, f):
    """Ground-plane projection with gentle perspective (things farther back shrink)."""
    x, y, z = p
    k = f / (f + y)
    se, ce = math.sin(elev), math.cos(elev)
    return ox + x * k, oy - (y * se + z * ce) * k, k


LIGHT = (-0.45, 0.35, 0.82)


def lambert(n):
    l = math.sqrt(sum(c * c for c in LIGHT))
    return max(0.0, sum(n[i] * LIGHT[i] for i in range(3)) / l)


# --------------------------------------------------------------------------
# Drawing primitives
# --------------------------------------------------------------------------
def poly(ctx, pts, close=True):
    ctx.move_to(*pts[0])
    for p in pts[1:]:
        ctx.line_to(*p)
    if close:
        ctx.close_path()


def smooth_poly(ctx, pts, close=True, tension=0.5):
    """Catmull-Rom through points -> cubic beziers."""
    n = len(pts)
    ctx.move_to(*pts[0])
    rng = range(n) if close else range(n - 1)
    for i in rng:
        p0 = pts[(i - 1) % n] if close or i > 0 else pts[i]
        p1 = pts[i]
        p2 = pts[(i + 1) % n]
        p3 = pts[(i + 2) % n] if close or i + 2 < n else p2
        k = tension / 3
        c1 = (p1[0] + (p2[0] - p0[0]) * k, p1[1] + (p2[1] - p0[1]) * k)
        c2 = (p2[0] - (p3[0] - p1[0]) * k, p2[1] - (p3[1] - p1[1]) * k)
        ctx.curve_to(*c1, *c2, *p2)
    if close:
        ctx.close_path()


# --------------------------------------------------------------------------
# Scene elements


# --------------------------------------------------------------------------
# Background
# --------------------------------------------------------------------------
def draw_background(ctx):
    ctx.set_source_rgba(*rgb(PAL["bg"]))
    ctx.paint()


# --------------------------------------------------------------------------
# Rock field (v3): per-pixel shaded height fields with procedural textures.
# Rendered with numpy at SS x supersampling inside ROCK_REGION, then
# box-downsampled and pasted into the cairo surface.
# --------------------------------------------------------------------------
SS = 3
ROCK_REGION = (140, 132, 500, 309)     # x1, y1, x2, y2 (native px, exclusive end)

ROCK_COLORS = {"basalt_grey": "#4F4F4D", "sandstone": "#85735D", "limestone": "#F4EBDD"}
SIZE_CLASSES = {  # ground-plane radius ranges (px at the flower's depth)
    "large": (12.5, 17.0),
    "medium": (7.5, 11.0),
    "small": (3.8, 6.0),
}
N_ROCKS = 200   # 40 large / 100 medium / 60 small ; 180 grey / 10 sandstone / 10 limestone


def field_weight(x, y, lay):
    ry = lay.field_back if y > 0 else lay.field_front
    return max(0.0, 1 - (x / lay.field_rx) ** 2 - (y / ry) ** 2)


def rock_specs(lay):
    """Deterministic rock list with EXACT count distributions.
    Sizes 20/50/30 % (large/medium/small), base albedo 90/5/5 %
    (#4F4F4D / #85735D / #F4EBDD). Type follows colour: #F4EBDD limestone,
    #85735D sandstone, #4F4F4D basalt / shale / gravel (chosen by size)."""
    rnd = random.Random(lay.seed)
    n_l, n_m = round(N_ROCKS * 0.20), round(N_ROCKS * 0.50)
    sizes = ["large"] * n_l + ["medium"] * n_m + ["small"] * (N_ROCKS - n_l - n_m)
    n_s, n_ls = round(N_ROCKS * 0.05), round(N_ROCKS * 0.05)
    colors = ["#85735D"] * n_s + ["#F4EBDD"] * n_ls + ["#4F4F4D"] * (N_ROCKS - n_s - n_ls)
    rnd.shuffle(colors)
    specs = []
    for size, color in zip(sizes, colors):
        r = rnd.uniform(*SIZE_CLASSES[size])
        if color == "#F4EBDD":
            kind = "limestone"
        elif color == "#85735D":
            kind = "sandstone"
        else:
            kind = rnd.choices(["gravel", "basalt", "shale"],
                               {"small": [80, 15, 5], "medium": [40, 35, 25], "large": [5, 55, 40]}[size])[0]
        specs.append(dict(size=size, color=color, kind=kind, r=r))
    # place biggest first (rejection sampling on the ground plane; overlap kept small)
    placed = []
    for sp in specs:
        slack = 0.72
        for attempt in range(6000):
            if attempt and attempt % 1500 == 0:
                slack *= 0.9
            x = rnd.uniform(-lay.field_rx, lay.field_rx)
            y = rnd.uniform(-lay.field_front, lay.field_back)
            w = field_weight(x, y, lay)
            if w < 0.12:
                continue
            if sp["size"] == "large" and w < 0.3:
                continue
            if abs(x) < 14 and -8 < y < 10:          # leave the crown free
                continue
            if sp["color"] != "#4F4F4D" and abs(x) < 80 and -45 < y < 60:
                continue                              # keep pale stones from crowding the flower
            if any((x - q["x"]) ** 2 + (y - q["y"]) ** 2 < ((sp["r"] + q["r"]) * slack) ** 2 for q in placed):
                continue
            break
        sp.update(x=x, y=y, w=w, rot=rnd.uniform(0, math.pi), seed=rnd.randrange(1 << 30))
        placed.append(sp)
    return placed


def distribution_report(specs):
    from collections import Counter
    n = len(specs)
    sz = Counter(s["size"] for s in specs)
    co = Counter(s["color"] for s in specs)
    ki = Counter(s["kind"] for s in specs)
    pct = lambda c: {k: f"{v} ({100 * v / n:.0f}%)" for k, v in c.items()}
    return n, pct(sz), pct(co), dict(ki)


def footprint(sp, rnd):
    """Rock outline in its local ground frame (units = px at r scale)."""
    r, kind = sp["r"], sp["kind"]
    if kind == "gravel":
        n, jit, aspect, smooth = rnd.randint(9, 12), (0.82, 1.0), rnd.uniform(0.7, 0.95), 0.5
    elif kind == "basalt":
        n, jit, aspect, smooth = rnd.randint(5, 7), (0.72, 1.0), rnd.uniform(0.65, 0.95), 0.0
    elif kind == "shale":
        n, jit, aspect, smooth = rnd.randint(4, 6), (0.8, 1.0), rnd.uniform(0.38, 0.55), 0.0
    elif kind == "sandstone":
        n, jit, aspect, smooth = rnd.randint(6, 8), (0.78, 1.0), rnd.uniform(0.6, 0.85), 0.35
    else:  # limestone
        n, jit, aspect, smooth = rnd.randint(7, 10), (0.66, 1.0), rnd.uniform(0.6, 0.9), 0.3
    angs = sorted(rnd.uniform(0, 2 * math.pi) for _ in range(n))
    for _ in range(3):
        angs = [angs[i] * 0.5 + ((angs[i - 1] - (2 * math.pi if i == 0 else 0)) +
                                 (angs[(i + 1) % n] + (2 * math.pi if i == n - 1 else 0))) * 0.25
                for i in range(n)]
    pts = [(math.cos(a) * r * rnd.uniform(*jit), math.sin(a) * r * rnd.uniform(*jit) * aspect) for a in angs]
    return pts, smooth


HEIGHT = {"gravel": 0.62, "basalt": 0.55, "shale": 0.20, "sandstone": 0.50, "limestone": 0.55}


def fbm(shape, rng, octaves=5, base=4, persistence=0.55):
    """Fractal value noise in [-1, 1] (bicubic-upsampled random lattices)."""
    from scipy.ndimage import zoom
    h, w = shape
    out = np.zeros(shape, np.float32)
    amp, tot, cells = 1.0, 0.0, base
    for _ in range(octaves):
        gh, gw = max(2, int(h / max(h, w) * cells) + 3), cells + 3
        g = rng.standard_normal((gh, gw)).astype(np.float32)
        z = zoom(g, (h / (gh - 3), w / (gw - 3)), order=3)[:h, :w]
        pad = np.zeros(shape, np.float32)
        pad[:z.shape[0], :z.shape[1]] = z
        out += amp * pad
        tot += amp
        amp *= persistence
        cells *= 2
    out /= tot
    return np.clip(out / (np.abs(out).max() + 1e-6), -1, 1)


def hex3(h):
    c = rgb(h)
    return np.array(c[:3], np.float32)


def srgb_to_lin(c):
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)


def lin_to_srgb(c):
    c = np.clip(c, 0, 1)
    return np.where(c <= 0.0031308, c * 12.92, 1.055 * np.power(c, 1 / 2.4) - 0.055)


def render_rock_field(lay, fp):
    """Returns (rgb float32 HxWx3 in sRGB, alpha HxW) for ROCK_REGION at native res,
    plus the per-pixel ground-height map (native) for later flower shadowing."""
    from scipy.ndimage import distance_transform_edt, gaussian_filter, shift as ndshift
    x1, y1, x2, y2 = ROCK_REGION
    Wd, Hd = (x2 - x1) * SS, (y2 - y1) * SS
    rng = np.random.default_rng(lay.seed)
    elev = math.radians(fp.view_elev_deg)
    se = math.sin(elev)
    ox, oy = (lay.cx - x1) * SS, (lay.flower_y - y1) * SS

    # ---------------- ground (soil + grit) ----------------
    yy, xx = np.mgrid[0:Hd, 0:Wd].astype(np.float32)
    # ground-plane coordinates of each pixel (orthographic inverse, ignoring perspective)
    gx = (xx - ox) / SS
    gy = (oy - yy) / SS / se
    ry = np.where(gy > 0, lay.field_back, lay.field_front)
    d = (gx / lay.field_rx) ** 2 + (gy / ry) ** 2
    edge_noise = fbm((Hd, Wd), rng, 4, 3) * 0.18
    ground_a = np.clip((1.0 - d + edge_noise) / 0.35, 0, 1) ** 1.5
    soil = srgb_to_lin(hex3("#2A2622"))
    n1 = fbm((Hd, Wd), rng, 6, 10)
    n2 = rng.random((Hd, Wd)).astype(np.float32)
    grit_l = (n2 > 0.985).astype(np.float32)
    grit_d = (n2 < 0.03).astype(np.float32)
    col = soil[None, None, :] * (1 + 0.16 * n1[..., None])
    col = col * (1 - 0.35 * grit_d[..., None]) + grit_l[..., None] * (srgb_to_lin(hex3("#6B6359")) - col) * 0.7
    # fine sand speckle in mid tones
    col *= (1 + 0.08 * (rng.random((Hd, Wd)).astype(np.float32) - 0.5))[..., None]

    height = np.zeros((Hd, Wd), np.float32)     # world height (SS px)
    rock_mask = np.zeros((Hd, Wd), np.float32)
    rgb_acc = col.copy()

    # shared texture fields
    fine = rng.standard_normal((Hd, Wd)).astype(np.float32)
    fine_s = gaussian_filter(fine, 0.6)
    mid = fbm((Hd, Wd), rng, 5, 24)
    coarse = fbm((Hd, Wd), rng, 4, 8)

    L = np.array([-0.55, -0.62, 0.56], np.float32)
    L /= np.linalg.norm(L)
    Hv = L + np.array([0, 0, 1], np.float32)
    Hv /= np.linalg.norm(Hv)

    specs = sorted(rock_specs(lay), key=lambda s: -s["y"])   # back to front
    for sp in specs:
        rnd = random.Random(sp["seed"])
        pts, smooth = footprint(sp, rnd)
        k = lay.persp / (lay.persp + sp["y"])
        ca, sa = math.cos(sp["rot"]), math.sin(sp["rot"])
        cxs = ox + sp["x"] * k * SS
        cys = oy - sp["y"] * se * k * SS
        # silhouette in screen space: footprint squashed by the view, rocks stand up so use ~0.8
        squash = 0.80 if sp["kind"] != "shale" else 0.70
        spts = [(cxs + (px * ca - py * sa) * k * SS, cys + (px * sa + py * ca) * k * SS * squash) for px, py in pts]
        bx1 = int(max(0, min(p[0] for p in spts) - 3)); bx2 = int(min(Wd, max(p[0] for p in spts) + 4))
        by1 = int(max(0, min(p[1] for p in spts) - 3)); by2 = int(min(Hd, max(p[1] for p in spts) + 4))
        if bx2 <= bx1 or by2 <= by1:
            continue
        bw, bh = bx2 - bx1, by2 - by1
        ms = cairo.ImageSurface(cairo.FORMAT_A8, bw, bh)
        mc = cairo.Context(ms)
        lp = [(p[0] - bx1, p[1] - by1) for p in spts]
        if smooth > 0:
            smooth_poly(mc, lp, close=True, tension=smooth)
        else:
            poly(mc, lp)
        mc.fill()
        ms.flush()
        st = ms.get_stride()
        m = np.frombuffer(bytes(ms.get_data()), np.uint8).reshape(bh, st)[:, :bw].astype(np.float32) / 255
        inside = m > 0.5
        if not inside.any():
            continue
        dist = distance_transform_edt(inside)
        dn = dist / (dist.max() + 1e-6)
        kind = sp["kind"]
        Hmax = HEIGHT[kind] * sp["r"] * k * SS
        sl = (slice(by1, by2), slice(bx1, bx2))
        if kind == "gravel":
            prof = np.sqrt(np.clip(1 - (1 - dn) ** 2, 0, 1))
            prof = gaussian_filter(prof, 1.0)
        elif kind == "basalt":
            prof = np.clip(dn / 0.75, 0, 1) ** 0.85          # faceted (EDT ridges)
        elif kind == "shale":
            prof = np.clip(dn / 0.18, 0, 1)                  # flat plate, steep thin edge
        elif kind == "sandstone":
            prof = gaussian_filter(np.clip(dn / 0.6, 0, 1) ** 0.7, 1.2)
        else:
            prof = gaussian_filter(np.clip(dn / 0.65, 0, 1) ** 0.75, 1.0)
        h = prof * Hmax
        # bump / micro relief by type
        bump = {"gravel": 0.25 * fine_s[sl] + 0.6 * mid[sl],
                "basalt": 0.35 * fine_s[sl] + 0.4 * mid[sl],
                "shale": 0.25 * fine_s[sl],
                "sandstone": 0.6 * fine_s[sl] + 0.3 * mid[sl],
                "limestone": 0.3 * fine_s[sl] + 0.8 * mid[sl]}[kind]
        h = h + bump * SS * 0.5 * inside
        # layered bands (shale, sandstone): coordinate across the bedding plane
        u = ((xx[sl] - cxs) * -sa + (yy[sl] - cys) * ca) / (sp["r"] * k * SS)
        # albedo
        base = srgb_to_lin(hex3(sp["color"]))
        tex = 0.10 * coarse[sl] + 0.06 * mid[sl]
        if kind == "basalt":
            tex += 0.10 * fine_s[sl]
            pits = (rng.random((bh, bw)) > 0.992) & (dn > 0.2)
            pits = gaussian_filter(pits.astype(np.float32), 0.8 * SS / 3) * 6
            tex -= 0.6 * np.clip(pits, 0, 1)
            h -= np.clip(pits, 0, 1) * SS * 0.8
        elif kind == "gravel":
            tex += 0.12 * fine_s[sl] + 0.10 * mid[sl] * rnd.uniform(0.5, 1.5)
        elif kind == "shale":
            bands = np.sin(u * 9 + 1.5 * mid[sl])
            tex += 0.06 * bands + 0.06 * fine_s[sl]
            # thin layered edge: bright/dark lamination where the plate drops off
            edge = (dn < 0.2)
            lam = np.sin(h / (SS * 0.55) * math.pi * 2)
            tex += edge * 0.18 * lam
        elif kind == "sandstone":
            bands = np.sin(u * 5.5 + 2.0 * coarse[sl])
            tex += 0.10 * bands + 0.20 * fine_s[sl]
        else:  # limestone: porous / pitted, slightly mottled
            pores = gaussian_filter((rng.random((bh, bw)) > 0.975).astype(np.float32), 0.7) * 5
            tex += 0.06 * fine_s[sl] - 0.35 * np.clip(pores, 0, 1) + 0.05 * coarse[sl]
            h -= np.clip(pores, 0, 1) * SS * 0.6
        alb = base[None, None, :] * np.clip(1 + tex, 0.2, 2.0)[..., None]
        # normals from height
        gy_, gx_ = np.gradient(h)
        nrm = np.dstack([-gx_, -gy_, np.full_like(h, 1.0)])
        nrm /= np.linalg.norm(nrm, axis=2, keepdims=True)
        diff = np.clip(nrm @ L, 0, 1)
        spec = np.clip(nrm @ Hv, 0, 1) ** {"basalt": 30, "shale": 24, "gravel": 18}.get(kind, 12)
        spec_k = {"basalt": 0.10, "shale": 0.10, "gravel": 0.06, "sandstone": 0.02, "limestone": 0.03}[kind]
        shaded = alb * (0.44 + 0.95 * diff[..., None]) + spec_k * spec[..., None]
        a = m
        rgb_acc[sl] = rgb_acc[sl] * (1 - a[..., None]) + shaded * a[..., None]
        height[sl] = np.where(inside, np.maximum(h, 0), height[sl] * (1 - a))
        rock_mask[sl] = np.maximum(rock_mask[sl], a * (0.45 + 0.55 * min(1.0, sp["w"] * 3.5)))

    # ---------------- cast shadows (light from upper-left) ----------------
    shadow = np.zeros_like(height)
    step = 1.0 * SS
    tan_l = 0.9
    for i in range(1, int(16 * SS / step)):
        dx, dy = 0.66 * step * i, 0.75 * step * i
        sh = ndshift(height, (dy, dx), order=1, mode="constant", cval=0)
        shadow = np.maximum(shadow, np.clip((sh - tan_l * step * i * 1.0) - height, 0, None))
    shadow = gaussian_filter(np.clip(shadow / (2.0 * SS), 0, 1), 0.9 * SS)
    # ---------------- ambient occlusion ----------------
    blur = gaussian_filter(height, 3.0 * SS)
    ao = np.clip((blur - height) / (5.0 * SS), 0, 1)
    ao_wide = np.clip((gaussian_filter(height, 7.0 * SS) - height) / (8.0 * SS), 0, 1)
    occl = (1 - 0.55 * shadow) * (1 - 0.55 * ao) * (1 - 0.25 * ao_wide)
    lin = rgb_acc * occl[..., None]

    # alpha: ground fades into the background; rocks fade with their field weight
    alpha = np.clip(np.maximum(ground_a, rock_mask), 0, 1)
    # downsample (box) in linear light
    def down(a):
        if a.ndim == 3:
            return a.reshape(Hd // SS, SS, Wd // SS, SS, a.shape[2]).mean(axis=(1, 3))
        return a.reshape(Hd // SS, SS, Wd // SS, SS).mean(axis=(1, 3))
    lin_d = down(lin * alpha[..., None])
    a_d = down(alpha)
    h_d = down(height) / SS
    return lin_d, a_d, h_d


def composite_rock_field(surf, lay, fp):
    """Paste the rock field into an RGB24 cairo surface (pre-multiplied over bg)."""
    lin, a, h = render_rock_field(lay, fp)
    x1, y1, x2, y2 = ROCK_REGION
    surf.flush()
    buf = np.frombuffer(surf.get_data(), np.uint8).reshape(H, surf.get_stride() // 4, 4)
    reg = buf[y1:y2, x1:x2, :3][..., ::-1].astype(np.float32) / 255   # BGRX -> RGB
    bgl = srgb_to_lin(reg)
    out = lin + bgl * (1 - a[..., None])
    s8 = (lin_to_srgb(out) * 255 + 0.5).astype(np.uint8)
    buf[y1:y2, x1:x2, :3] = s8[..., ::-1]
    surf.mark_dirty()
    return a, h


def _darken(surf, dark):
    surf.flush()
    buf = np.frombuffer(surf.get_data(), np.uint8).reshape(H, surf.get_stride() // 4, 4)
    rgbf = srgb_to_lin(buf[..., :3].astype(np.float32) / 255) * dark[..., None]
    buf[..., :3] = (lin_to_srgb(rgbf) * 255 + 0.5).astype(np.uint8)
    surf.mark_dirty()


def apply_flower_shadow(surf, lay, fp):
    """Soft cast shadow of the whole plant (leaves + flower) and contact occlusion at the
    crown, onto the rocks/soil."""
    from scipy.ndimage import gaussian_filter, shift as ndshift
    m = np.maximum(_mask(lambda c: draw_flower(c, lay, fp)),
                   _mask(lambda c: draw_leaves(c, lay, fp, mask_only=True)) * 0.75)
    sh = gaussian_filter(ndshift(m, (3.0, 2.4), order=1), 1.8)
    cx, cy = crown_xy(lay, fp)
    yy, xx = np.mgrid[0:H, 0:W]
    contact = np.exp(-(((xx - cx) / 24) ** 2 + ((yy - cy - 1) / 10) ** 2)) * 0.8
    if fp.present:
        ox, oy = flower_origin(lay, fp)
        contact = np.maximum(contact, np.exp(-(((xx - ox) / (26 * fp.scale)) ** 2 +
                                               ((yy - oy - 2) / (11 * fp.scale)) ** 2)))
    _darken(surf, 1 - np.clip(0.48 * sh + 0.42 * contact, 0, 0.75))


def apply_flower_shadow_on_leaves(surf, lay, fp):
    """The flower's soft shadow falling on the (back-tier) leaves under it."""
    from scipy.ndimage import gaussian_filter, shift as ndshift
    if not fp.present:
        return
    leaves = _mask(lambda c: draw_leaves(c, lay, fp, tier="back", mask_only=True))
    fl = _mask(lambda c: draw_flower(c, lay, fp))
    sh = gaussian_filter(ndshift(fl, (3.0, 2.2), order=1), 1.6)
    _darken(surf, 1 - np.clip(0.55 * sh * leaves, 0, 0.6))


def compose_plant(surf, lay, fp):
    """Everything that changes per frame, drawn over the static rock field."""
    apply_flower_shadow(surf, lay, fp)
    draw_leaves(cairo.Context(surf), lay, fp, tier="back")
    apply_flower_shadow_on_leaves(surf, lay, fp)
    draw_flower(cairo.Context(surf), lay, fp)
    if fp.present:
        apply_flower_shading(surf, lay, fp)
    draw_leaves(cairo.Context(surf), lay, fp, tier="front")
    apply_leaf_grain(surf, lay, fp)


def apply_leaf_grain(surf, lay, fp, seed=8):
    from scipy.ndimage import gaussian_filter
    m = _mask(lambda c: draw_leaves(c, lay, fp, mask_only=True))
    rng = np.random.default_rng(seed)
    g = gaussian_filter(rng.standard_normal((H, W)).astype(np.float32), 0.5)
    k = 1 + 0.04 * g * m
    surf.flush()
    buf = np.frombuffer(surf.get_data(), np.uint8).reshape(H, surf.get_stride() // 4, 4)
    buf[..., :3] = np.clip(buf[..., :3].astype(np.float32) * k[..., None] + 0.5, 0, 255).astype(np.uint8)
    surf.mark_dirty()


def _mask(draw):
    ms = cairo.ImageSurface(cairo.FORMAT_A8, W, H)
    draw(cairo.Context(ms))
    ms.flush()
    return np.frombuffer(bytes(ms.get_data()), np.uint8).reshape(H, ms.get_stride())[:, :W].astype(np.float32) / 255


def apply_flower_shading(surf, lay, fp, seed=3):
    """Petal-overlap occlusion (each petal softly shadows the ones beneath it, offset
    away from the upper-left light), a touch of crown occlusion, and very light grain,
    so the vector flower sits in the same photographic space as the textured rocks."""
    from scipy.ndimage import gaussian_filter, shift as ndshift
    els = flower_elements(lay, fp)
    above = np.zeros((H, W), np.float32)
    whole = np.zeros((H, W), np.float32)
    dark = np.zeros((H, W), np.float32)
    for i in reversed(range(len(els))):               # top-most part first
        kind = els[i][0]
        mi = _mask(lambda c, i=i: draw_flower(c, lay, fp, only=i))
        if kind == "petal":
            cast = gaussian_filter(ndshift(above, (1.6, 1.2), order=1), 1.4)
            dark += np.clip(cast - above, 0, 1) * mi * (1 - above) * 0.30
        if kind != "sepal" or els[i][3] < 1.0:
            whole = np.maximum(whole, mi)
        above = np.maximum(above, mi)
    ox, oy = flower_origin(lay, fp)
    yy, xx = np.mgrid[0:H, 0:W]
    crown = np.exp(-(((xx - ox) / (13 * fp.scale)) ** 2 + ((yy - oy) / (8 * fp.scale)) ** 2)) * 0.10
    rng = np.random.default_rng(seed)
    g = gaussian_filter(rng.standard_normal((H, W)).astype(np.float32), 0.5)
    k = (1 - np.clip(dark, 0, 0.35) - crown * whole) * (1 + 0.03 * g * whole)
    surf.flush()
    buf = np.frombuffer(surf.get_data(), np.uint8).reshape(H, surf.get_stride() // 4, 4)
    lin = srgb_to_lin(buf[..., :3].astype(np.float32) / 255) * k[..., None]
    buf[..., :3] = (lin_to_srgb(lin) * 255 + 0.5).astype(np.uint8)
    surf.mark_dirty()


# --------------------------------------------------------------------------
# Flower
# --------------------------------------------------------------------------
def petal_outline_local(n=24):
    """Pointed-oblong petal: narrow claw, long gently convex sides, tapering to a point.
    (u along length 0..1, v across in half-width units)."""
    def hw(u):
        claw = 0.30 + 0.70 * min(1.0, u / 0.34) ** 0.75
        taper = 1.0 if u < 0.58 else max(0.0, 1 - ((u - 0.58) / 0.42) ** 1.6)
        return claw * taper ** 0.75
    us = [i / n for i in range(n + 1)]
    right = [(u, hw(u)) for u in us]
    left = [(u, -hw(u)) for u in reversed(us)]
    return right + left[1:]


def petal_point(u, v, phi, fp, s):
    L = fp.petal_len * s
    r0 = fp.base_r * s
    steps = 12
    x, z = r0, 0.0
    du = u / steps
    for i in range(steps):
        uu = (i + 0.5) * du
        th = math.radians(fp.open_deg + fp.curl_deg * uu * uu)
        x += math.cos(th) * L * du
        z += math.sin(th) * L * du
    th_u = math.radians(fp.open_deg + fp.curl_deg * u * u)
    off = v * fp.petal_w * s
    lift = fp.cup * off * off / max(1e-6, fp.petal_w * s) * 2
    nx, nz = -math.sin(th_u), math.cos(th_u)
    rx, rz = x + nx * lift, z + nz * lift
    c, sn = math.cos(phi), math.sin(phi)
    return (rx * c - off * sn, rx * sn + off * c, rz)


def petal_normal(phi, fp, u=0.5):
    th = math.radians(fp.open_deg + fp.curl_deg * u * u)
    nx, nz = -math.sin(th), math.cos(th)
    return (nx * math.cos(phi), nx * math.sin(phi), nz)


def draw_sepals(ctx, ox, oy, fp, s, elev):
    rnd = random.Random(fp.seed + 99)
    for i in range(fp.sepal_count):
        phi = 2 * math.pi * (i + 0.3) / fp.sepal_count + rnd.uniform(-0.1, 0.1)
        sfp = replace(fp, petal_len=fp.petal_len * 0.28, petal_w=fp.petal_w * 0.9,
                      open_deg=max(4.0, fp.open_deg - 10), curl_deg=0, cup=0, base_r=fp.base_r * 0.9)
        if project(petal_point(0.5, 0, phi, sfp, s), elev, ox, oy)[2] > 0:
            continue
        pts = [project(petal_point(u, v, phi, sfp, s), elev, ox, oy) for u, v in petal_outline_local(10)]
        poly(ctx, [(p[0], p[1]) for p in pts])
        ctx.set_source_rgba(*rgb(PAL["sepal"]))
        ctx.fill()


def draw_petal(ctx, phi, fp, s, elev, ox, oy, tint):
    pts = [project(petal_point(u, v, phi, fp, s), elev, ox, oy) for u, v in petal_outline_local()]
    base = project(petal_point(0.0, 0, phi, fp, s), elev, ox, oy)
    tip = project(petal_point(1.0, 0, phi, fp, s), elev, ox, oy)
    lit = lambert(petal_normal(phi, fp))
    k = -0.12 * (1 - lit) + tint
    smooth_poly(ctx, [(p[0], p[1]) for p in pts], close=True, tension=0.3)
    g = cairo.LinearGradient(base[0], base[1], tip[0], tip[1])
    b = fp.budness
    c0, c1, c2 = rgb(PAL["petal_center"]), rgb(PAL["petal_pale"]), rgb(PAL["petal"])
    c3 = mixc(rgb(PAL["petal"]), rgb(PAL["petal_deep"]), 0.12)
    if b > 0:   # closed bud: the outer face shows deeper, more even pink
        c0, c1 = mixc(c0, c2, 0.55 * b), mixc(c1, c2, 0.65 * b)
        c3 = mixc(c3, rgb(PAL["petal_deep"]), 0.30 * b)
    g.add_color_stop_rgba(0.00, *shade(c0, min(0, k) * 0.5))
    g.add_color_stop_rgba(0.24, *shade(c1, k))
    g.add_color_stop_rgba(0.55, *shade(c2, k))
    g.add_color_stop_rgba(1.00, *shade(c3, k))
    ctx.set_source(g)
    ctx.fill_preserve()
    ctx.set_line_width(0.7)
    ctx.set_source_rgba(*rgb(PAL["petal_deep"], 0.75))
    ctx.stroke()
    # pale rim light along the edge facing the light (art-deco style highlight)
    side = 1 if math.sin(phi + 0.6) > 0 else -1
    rim = [project(petal_point(u, side * 0.92 * (min(1, 0.3 + u / 0.34 * 0.7)) *
                               (1.0 if u < 0.58 else max(0, 1 - ((u - 0.58) / 0.42) ** 1.6) ** 0.75),
                               phi, fp, s), elev, ox, oy) for u in [0.25 + i * 0.065 for i in range(11)]]
    poly(ctx, [(p[0], p[1]) for p in rim], close=False)
    ctx.set_line_width(0.6)
    ctx.set_source_rgba(*rgb(PAL["petal_rim"], 0.35 + 0.35 * lit))
    ctx.stroke()
    # midrib and two lateral veins in the deeper orchid
    ctx.set_line_width(0.6)
    for v, a, u1 in [(0.0, 0.55, 0.80), (-0.40, 0.25, 0.62), (0.40, 0.25, 0.62)]:
        vs = [project(petal_point(u, v * min(1, u / 0.34 + 0.3), phi, fp, s), elev, ox, oy)
              for u in [0.18 + i * (u1 - 0.18) / 6 for i in range(7)]]
        poly(ctx, [(p[0], p[1]) for p in vs], close=False)
        ctx.set_source_rgba(*rgb(PAL["petal_deep"], a))
        ctx.stroke()


def draw_center(ctx, ox, oy, fp, s, elev):
    """Pale receptacle, a ring of slender pink filaments with small cream anthers, pale styles."""
    r = fp.stamen_reveal
    if r <= 0.01:
        return
    se = math.sin(elev)
    rnd = random.Random(fp.seed + 3)
    R = fp.base_r * s * 1.25
    ctx.save(); ctx.translate(ox, oy); ctx.scale(R, R * se)
    ctx.arc(0, 0, 1, 0, 2 * math.pi); ctx.restore()
    ctx.set_source_rgba(*rgb(PAL["receptacle"]))   # always opaque: no hole while opening
    ctx.fill()
    stamens = []
    n = 30
    for i in range(n):
        phi = 2 * math.pi * i / n + rnd.uniform(-0.07, 0.07)
        rb = R * rnd.uniform(0.4, 0.8)
        reach = rnd.uniform(9.0, 14.0) * s * (0.5 + 0.5 * r)
        up = rnd.uniform(6.0, 10.0) * s * r
        b3 = (rb * math.cos(phi), rb * math.sin(phi), 0.5)
        t3 = ((rb + reach) * math.cos(phi), (rb + reach) * math.sin(phi), up)
        m3 = ((rb + reach * 0.45) * math.cos(phi), (rb + reach * 0.45) * math.sin(phi), up * 0.85)
        b, m, t = (project(q, elev, ox, oy) for q in (b3, m3, t3))
        stamens.append((t[2], b, m, t))
    stamens.sort(key=lambda q: q[0])
    for d, b, m, t in stamens:
        ctx.move_to(b[0], b[1]); ctx.curve_to(m[0], m[1], m[0], m[1], t[0], t[1])
        ctx.set_line_width(0.7)
        ctx.set_source_rgba(*rgb(PAL["filament"], r))
        ctx.stroke()
        ctx.save(); ctx.translate(t[0], t[1]); ctx.scale(1.5 * s, 1.0 * s)
        ctx.arc(0, 0, 1, 0, 2 * math.pi); ctx.restore()
        ctx.set_source_rgba(*rgb(PAL["anther"], r))
        ctx.fill_preserve()
        ctx.set_line_width(0.35)
        ctx.set_source_rgba(*rgb(PAL["anther_dark"], 0.8 * r))
        ctx.stroke()
    for i in range(6):
        phi = 2 * math.pi * i / 6 + 0.3
        tip = project((3.2 * s * math.cos(phi), 3.2 * s * math.sin(phi), 9.0 * s * r), elev, ox, oy)
        base = project((0, 0, 0), elev, ox, oy)
        ctx.move_to(base[0], base[1]); ctx.line_to(tip[0], tip[1])
        ctx.set_line_width(0.9)
        ctx.set_source_rgba(*rgb(PAL["style"], r))
        ctx.stroke()
        ctx.arc(tip[0], tip[1], 0.9 * s, 0, 2 * math.pi)
        ctx.fill()


def flower_origin(lay, fp):
    """Crown position on screen; a sunk bud is shifted down (orthographic z offset)."""
    cx, cy = crown_xy(lay, fp)
    return cx, cy - fp.pedicel * math.cos(math.radians(fp.view_elev_deg))


def crown_xy(lay, fp):
    """Rosette crown at ground level. The open flower (pedicel = PEDICEL_FINAL) sits exactly
    where the approved v3 flower sat (flower_y - 2)."""
    return lay.cx, lay.flower_y - 2 + PEDICEL_FINAL * math.cos(math.radians(fp.view_elev_deg))


VIEW_CACHE = {}


def view_dot(n, elev):
    """Normal . direction-to-camera. <0 means we see the element's outer (back) face."""
    v = (0.0, -math.cos(elev), math.sin(elev))
    return n[0] * v[0] + n[1] * v[1] + n[2] * v[2]


def flower_elements(lay, fp):
    """All flower parts in paint order. Each item: (kind, phi, params, tint).
    Order rules (fixes bud-stage overlap):
      sepals seen from inside -> petals seen from inside (depth-sorted) -> stamen boss
      -> petals seen from outside (depth-sorted) -> sepals seen from outside.
    A part flips group only when it is edge-on to the camera, so there is no visible pop."""
    ox, oy = flower_origin(lay, fp)
    s = fp.scale
    elev = math.radians(fp.view_elev_deg)
    rnd = random.Random(fp.seed)
    petals = []
    for i in range(fp.petal_count):
        phi = 2 * math.pi * i / fp.petal_count + rnd.uniform(-0.06, 0.06) + 0.09
        lf = rnd.uniform(0.92, 1.06)
        jit = rnd.uniform(-3, 4)
        o = petal_open(i, fp.bloom, fp.seed)
        pf = replace(fp, petal_len=fp.petal_len * lf,
                     open_deg=lerp(BUD["open_deg"], fp.open_deg + jit, o),
                     curl_deg=lerp(BUD["curl_deg"], fp.curl_deg, o),
                     cup=lerp(BUD["cup"], fp.cup, o),
                     petal_w=fp.petal_w * lerp(BUD["w"], 1.0, o),
                     budness=1.0 - o)
        if o >= 1.0:
            pf = replace(fp, petal_len=fp.petal_len * lf, open_deg=fp.open_deg + jit)
        depth = project(petal_point(0.55, 0, phi, pf, s), elev, ox, oy)[2]
        petals.append((depth, phi, pf, rnd.uniform(-0.04, 0.05)))
    # sepals open with the outer whorl
    o_s = sum(petal_open(i, fp.bloom, fp.seed) for i in range(0, fp.petal_count, 2)) / len(range(0, fp.petal_count, 2))
    srnd = random.Random(fp.seed + 99)
    sepals = []
    for i in range(fp.sepal_count):
        phi = 2 * math.pi * (i + 0.3) / fp.sepal_count + srnd.uniform(-0.1, 0.1)
        sfp = replace(fp, petal_len=fp.petal_len * lerp(SEPAL_BUD["len"], 0.28, o_s),
                      petal_w=fp.petal_w * lerp(1.35, 0.9, o_s),
                      open_deg=lerp(SEPAL_BUD["open_deg"], max(4.0, fp.open_deg - 10), o_s),
                      curl_deg=lerp(SEPAL_BUD["curl_deg"], 0.0, o_s), cup=0, base_r=fp.base_r * 0.9)
        depth = project(petal_point(0.5, 0, phi, sfp, s), elev, ox, oy)[2]
        sepals.append((depth, phi, sfp, o_s))
    inner = lambda pf, phi: view_dot(petal_normal(phi, pf), elev) >= 0
    sep_in = sorted([e for e in sepals if inner(e[2], e[1])], key=lambda e: e[0])
    sep_out = sorted([e for e in sepals if not inner(e[2], e[1])], key=lambda e: e[0])
    pet_in = sorted([e for e in petals if inner(e[2], e[1])], key=lambda e: e[0])
    pet_out = sorted([e for e in petals if not inner(e[2], e[1])], key=lambda e: e[0])
    out = [("sepal", phi, pf, o) for d, phi, pf, o in sep_in]
    out += [("petal", phi, pf, tint) for d, phi, pf, tint in pet_in]
    out += [("center", 0.0, fp, 0.0)]
    out += [("petal", phi, pf, tint) for d, phi, pf, tint in pet_out]
    out += [("sepal", phi, pf, o) for d, phi, pf, o in sep_out]
    return out


def draw_sepal(ctx, phi, sfp, s, elev, ox, oy, o_s):
    """Broad papery sepal: green at the base, flushed pink toward the tip."""
    pts = [project(petal_point(u, v, phi, sfp, s), elev, ox, oy) for u, v in petal_outline_local(12)]
    base = project(petal_point(0.0, 0, phi, sfp, s), elev, ox, oy)
    tip = project(petal_point(1.0, 0, phi, sfp, s), elev, ox, oy)
    lit = lambert(petal_normal(phi, sfp))
    k = -0.22 * (1 - lit)
    smooth_poly(ctx, [(p[0], p[1]) for p in pts], close=True, tension=0.3)
    g = cairo.LinearGradient(base[0], base[1], tip[0], tip[1])
    g.add_color_stop_rgba(0.0, *shade(rgb(PAL["sepal_green"]), k - 0.10))
    g.add_color_stop_rgba(0.55, *shade(rgb(PAL["sepal_green"]), k))
    g.add_color_stop_rgba(1.0, *shade(rgb(PAL["sepal_pink"]), k))
    ctx.set_source(g)
    ctx.fill_preserve()
    ctx.set_line_width(0.6)
    ctx.set_source_rgba(*rgb("#5E6B45", 0.55))
    ctx.stroke()


def draw_pedicel(ctx, lay, fp, elev):
    """Short pinkish stem from the crown to the bud/flower base."""
    if fp.pedicel < 0.3:
        return
    cx, cy = crown_xy(lay, fp)
    ox, oy = flower_origin(lay, fp)
    w = 1.2 + 1.3 * fp.scale
    ctx.move_to(cx, cy + 1.0)
    ctx.curve_to(cx + 0.6, cy - (cy - oy) * 0.4, ox - 0.4, oy + (cy - oy) * 0.3, ox, oy)
    ctx.set_line_cap(cairo.LINE_CAP_ROUND)
    ctx.set_line_width(w)
    ctx.set_source_rgba(*rgb(PAL["pedicel_dark"]))
    ctx.stroke_preserve()
    ctx.set_line_width(w * 0.55)
    ctx.set_source_rgba(*rgb(PAL["pedicel"]))
    ctx.stroke()


def draw_flower(ctx, lay, fp, only=None):
    """Draw stem + flower (or only element index `only`, used for occlusion masks)."""
    if not fp.present:
        return
    ox, oy = flower_origin(lay, fp)
    s = fp.scale
    elev = math.radians(fp.view_elev_deg)
    if only is None or only == "stem":
        draw_pedicel(ctx, lay, fp, elev)
    for i, (kind, phi, pf, extra) in enumerate(flower_elements(lay, fp)):
        if only is not None and only != i:
            continue
        if kind == "petal":
            draw_petal(ctx, phi, pf, s, elev, ox, oy, extra)
        elif kind == "sepal":
            draw_sepal(ctx, phi, pf, s, elev, ox, oy, extra)
        else:
            draw_center(ctx, ox, oy, fp, s, elev)


# --------------------------------------------------------------------------
# Basal rosette of succulent linear leaves (withers as the flower opens)
# --------------------------------------------------------------------------
N_LEAVES = 64
GOLDEN = math.pi * (3 - math.sqrt(5))


def leaf_wither(k, t, seed=21):
    """(droop, dry) for leaf k at time t. Outer leaves go first. Leaves wilt/flatten
    early (done by t = 0.50, before the petals spread over them) and keep drying from
    green -> olive -> straw until t = 0.98; both are exactly 1.0 at the end."""
    rf = k / (N_LEAVES - 1)
    j = random.Random(seed * 977 + k).uniform(-0.02, 0.02)
    start = 0.04 + 0.16 * (1 - rf) + j
    return settle((t - start) / (0.50 - start)), settle((t - start) / (0.98 - start))


def leaf_specs(seed=21):
    rnd = random.Random(seed)
    out = []
    for k in range(N_LEAVES):
        rf = k / (N_LEAVES - 1)                       # 0 = innermost, 1 = outermost
        out.append(dict(
            k=k, rf=rf,
            az=k * GOLDEN + rnd.uniform(-0.12, 0.12),
            r0=1.0 + 4.0 * rf,
            L=lerp(26, 70, rf ** 0.8) * rnd.uniform(0.9, 1.1),
            th0=lerp(82, 52, rf) + rnd.uniform(-6, 6),
            arch=lerp(55, 105, rf) + rnd.uniform(-10, 10),
            hw=lerp(1.6, 2.2, rf) * rnd.uniform(0.9, 1.1),
            lat=rnd.choice([-1, 1]) * rnd.uniform(0.15, 0.45),
            droop_th=rnd.uniform(6, 14),
            shrink=rnd.uniform(0.80, 0.90),
            tone=rnd.uniform(-0.06, 0.06)))
    # a few long outer leaves whose dry tips peek out between the petals at the end
    # a few long outer leaves at the sides: their dry tips peek out between the petals at the end
    side = [e for e in out if e["rf"] > 0.6 and abs(math.cos(e["az"])) > 0.75]
    for e in side[::2][:6]:
        e["L"] *= 1.22
    return out


def leaf_spine(sp, w, n=18, wd=None):
    """3D spine (ground units, crown origin). Fresh: arches up and out like a thick pine
    needle. Withered: lies down on the gravel, shorter, curling sideways."""
    wd = w if wd is None else wd
    th0 = math.radians(lerp(sp["th0"], sp["droop_th"], wd))
    arch = math.radians(lerp(sp["arch"], sp["droop_th"] + 14, wd))
    # dry leaves shrink/curl; the ones pointing at the viewer would otherwise poke far out
    # below the flower (foreshortening), so they shrivel back more
    front = max(0.0, -math.sin(sp["az"]))
    L = sp["L"] * lerp(1.0, sp["shrink"] * (1 - 0.22 * front ** 1.5), w)
    lat = sp["lat"] * w
    x = sp["r0"]; z = 0.6; pts = []
    for i in range(n + 1):
        u = i / n
        az = sp["az"] + lat * u * u
        pts.append((x * math.cos(az), x * math.sin(az), z, u))
        th = th0 - arch * u
        x += math.cos(th) * L / n
        z = max(0.5, z + math.sin(th) * L / n)       # lies on the gravel once it reaches it
    return pts


def leaf_color(w_u, u):
    """Fresh green (lighter tip) -> olive -> straw; dried tip a little browner."""
    fresh = mixc(mixc(rgb(PAL["leaf_base"]), rgb(PAL["leaf_mid"]), min(1, u / 0.6)),
                 rgb(PAL["leaf_tip"]), max(0, (u - 0.6) / 0.4))
    olive = rgb(PAL["leaf_olive"])
    straw = mixc(rgb(PAL["leaf_straw"]), rgb(PAL["leaf_straw_lt"]), 0.35 * (1 - u))
    straw = mixc(straw, rgb(PAL["leaf_dry_tip"]), max(0, (u - 0.8) / 0.2) * 0.6)
    if w_u < 0.5:
        return mixc(fresh, olive, w_u * 2)
    return mixc(olive, straw, w_u * 2 - 1)


def leaf_elements(lay, fp):
    """Leaves with screen geometry, depth, and whether they occlude the bud (front tier)."""
    elev = math.radians(fp.view_elev_deg)
    cx, cy = crown_xy(lay, fp)
    els = []
    for sp in leaf_specs():
        wd, w = leaf_wither(sp["k"], fp.bloom)
        sp3 = leaf_spine(sp, w, wd=wd)
        scr = [project((x, y, z), elev, cx, cy) for x, y, z, u in sp3]
        mid = scr[len(scr) // 2]
        zmax = max(p[2] for p in sp3)
        front = math.sin(sp["az"]) < -0.15
        tier = "front" if (fp.present and front and zmax > fp.pedicel + 1.0) else "back"
        els.append(dict(sp=sp, w=w, scr=scr, u=[p[3] for p in sp3], depth=mid[2], tier=tier))
    els.sort(key=lambda e: e["depth"])
    return els


def draw_leaf3d(ctx, e, mask_only=False):
    sp, w, scr = e["sp"], e["w"], e["scr"]
    n = len(scr) - 1
    hw0 = sp["hw"] * lerp(1.0, 0.62, w)
    def hw(u):
        base = 0.78 + 0.22 * min(1, u / 0.25)
        tip = math.sqrt(max(0.0, 1 - ((u - 0.84) / 0.16) ** 2)) if u > 0.84 else 1.0
        wav = 1 + 0.10 * w * math.sin(u * 23 + sp["k"])        # shrivelled when dry
        return hw0 * base * max(tip, 0.18 if u < 1 else 0) * wav
    left, right = [], []
    for i in range(n + 1):
        j, k = min(i + 1, n), max(i - 1, 0)
        tx, ty = scr[j][0] - scr[k][0], scr[j][1] - scr[k][1]
        l = math.hypot(tx, ty) or 1
        px, py = -ty / l, tx / l
        h = hw(i / n)
        left.append((scr[i][0] + px * h, scr[i][1] + py * h))
        right.append((scr[i][0] - px * h, scr[i][1] - py * h))
    outline = left + list(reversed(right))
    smooth_poly(ctx, outline, close=True, tension=0.25)
    if mask_only:
        ctx.fill()
        return
    b, t = scr[0], scr[-1]
    g = cairo.LinearGradient(b[0], b[1], t[0], t[1])
    for u in (0.0, 0.3, 0.6, 0.85, 1.0):
        w_u = min(1.0, w + w * (1 - w) * 0.9 * u)              # tips dry first
        c = shade(leaf_color(w_u, u), sp["tone"] - 0.18 * (1 - min(1, u / 0.3)))  # crown AO
        g.add_color_stop_rgba(u, *c)
    ctx.set_source(g)
    ctx.fill_preserve()
    # cylindrical shading across the leaf: lit edge toward the upper-left light
    m = n // 2
    a1, a2 = left[m], right[m]
    lit_left = (a1[0] - a2[0]) * -0.6 + (a1[1] - a2[1]) * -0.8 > 0
    p1, p2 = (a1, a2) if lit_left else (a2, a1)
    g2 = cairo.LinearGradient(p1[0], p1[1], p2[0], p2[1])
    g2.add_color_stop_rgba(0.0, 1, 1, 1, 0.16)
    g2.add_color_stop_rgba(0.45, 1, 1, 1, 0.0)
    g2.add_color_stop_rgba(1.0, 0, 0, 0, 0.34)
    ctx.set_source(g2)
    ctx.fill_preserve()
    ctx.set_line_width(0.45)
    ctx.set_source_rgba(0.08, 0.09, 0.06, 0.45)
    ctx.stroke()
    # succulent sheen while fresh
    if w < 0.85:
        side = left if lit_left else right
        hl = [((side[i][0] * 0.55 + scr[i][0] * 0.45), (side[i][1] * 0.55 + scr[i][1] * 0.45))
              for i in range(int(n * 0.15), int(n * 0.8))]
        poly(ctx, hl, close=False)
        ctx.set_line_width(0.5)
        ctx.set_source_rgba(1, 1, 0.92, 0.28 * (1 - w / 0.85))
        ctx.stroke()


def draw_leaves(ctx, lay, fp, tier=None, mask_only=False):
    for e in leaf_elements(lay, fp):
        if tier is None or e["tier"] == tier:
            draw_leaf3d(ctx, e, mask_only)


# --------------------------------------------------------------------------
# Text (glyph outlines from Roboto via fontTools, so no font engine is needed)
# --------------------------------------------------------------------------
class CairoPen(BasePen):
    def __init__(self, glyphset, ctx, x, y, k):
        super().__init__(glyphset)
        self.ctx, self.x, self.y, self.k = ctx, x, y, k
        self._cur = (0, 0)

    def _t(self, p):
        return (self.x + p[0] * self.k, self.y - p[1] * self.k)

    def _moveTo(self, p):
        self.ctx.move_to(*self._t(p)); self._cur = p

    def _lineTo(self, p):
        self.ctx.line_to(*self._t(p)); self._cur = p

    def _curveToOne(self, p1, p2, p3):
        self.ctx.curve_to(*self._t(p1), *self._t(p2), *self._t(p3)); self._cur = p3

    def _qCurveToOne(self, p1, p2):
        p0 = self._cur
        c1 = (p0[0] + 2 / 3 * (p1[0] - p0[0]), p0[1] + 2 / 3 * (p1[1] - p0[1]))
        c2 = (p2[0] + 2 / 3 * (p1[0] - p2[0]), p2[1] + 2 / 3 * (p1[1] - p2[1]))
        self._curveToOne(c1, c2, p2)

    def _closePath(self):
        self.ctx.close_path()


_FONTS = {}


def font(name):
    if name not in _FONTS:
        f = TTFont(os.path.join(HERE, "fonts", name))
        _FONTS[name] = (f, f.getGlyphSet(), f.getBestCmap(), f["hmtx"], f["head"].unitsPerEm)
    return _FONTS[name]


def text_width(text, fontname, size, tracking=0.0, mono=None):
    f, gs, cmap, hmtx, upm = font(fontname)
    k = size / upm
    if mono:
        return mono * len(text)
    w = sum(hmtx[cmap[ord(c)]][0] * k for c in text)
    return w + tracking * size * (len(text) - 1)


def draw_text(ctx, text, x, y, fontname, size, color, tracking=0.0, mono=None):
    f, gs, cmap, hmtx, upm = font(fontname)
    k = size / upm
    for c in text:
        gname = cmap.get(ord(c))
        adv = hmtx[gname][0] * k
        gx = x + (mono - adv) / 2 if mono else x
        if c != " ":
            gs[gname].draw(CairoPen(gs, ctx, round(gx * 2) / 2, y, k))
        x += (mono if mono else adv + tracking * size)
    ctx.set_source_rgba(*color)
    ctx.fill()


def draw_wordmark(ctx, lay, alpha=1.0):
    t = "REDIVIVA"
    w = text_width(t, "Roboto-Regular.ttf", lay.wordmark_size, lay.wordmark_tracking)
    draw_text(ctx, t, round(lay.cx - w / 2), lay.wordmark_baseline, "Roboto-Regular.ttf",
              lay.wordmark_size, rgb(PAL["wordmark"], alpha), lay.wordmark_tracking)
    return (round(lay.cx - w / 2), lay.wordmark_baseline - lay.wordmark_size * 0.72, w, lay.wordmark_size * 0.72)


def draw_status_band(ctx, lay, label_sample=True):
    """SAMPLE fbcon text in the bottom band (drawn by fbcon on device, not by the animator)."""
    cell = 7.6
    rows = [
        ("Rediviva 2026.11 (H700)", PAL["status"]),
        ("Build 20261117 aarch64", PAL["status_dim"]),
        ("", None),
        ("", None),
        ("==> Starting user interface...", PAL["status"]),
    ]
    x0 = 8
    for i, (txt, col) in enumerate(rows):
        if txt:
            draw_text(ctx, txt, x0, lay.band_top + (i + 1) * lay.band_row_h - 5,
                      "Roboto-Regular.ttf", 12.5, rgb(col), mono=cell)
    if label_sample:
        t = "sample status text"
        w = text_width(t, "Roboto-Regular.ttf", 9.5, 0.04)
        draw_text(ctx, t, W - 8 - w, lay.band_top + lay.band_row_h - 5, "Roboto-Regular.ttf", 9.5,
                  rgb(PAL["status_dim"], 0.7), 0.04)

# --------------------------------------------------------------------------
# Frame assembly
# --------------------------------------------------------------------------
def ink_rect(draw_fn):
    """Bounding rect (x1, y1, x2, y2, inclusive) of whatever draw_fn paints."""
    surf = cairo.ImageSurface(cairo.FORMAT_A8, W, H)
    draw_fn(cairo.Context(surf))
    surf.flush()
    data, stride = surf.get_data(), surf.get_stride()
    xs, ys = [], []
    for y in range(H):
        row = bytes(data[y * stride:y * stride + W])
        if row.strip(b"\x00"):
            xs += [len(row) - len(row.lstrip(b"\x00")), len(row.rstrip(b"\x00")) - 1]
            ys.append(y)
    return (min(xs), min(ys), max(xs), max(ys)) if xs else None


def render(t=1.0, out="final-frame-640x480.png", preview=None, label_sample=True):
    lay = Layout()
    fp = frame_params(t)
    surf = cairo.ImageSurface(cairo.FORMAT_RGB24, W, H)   # XRGB8888, same as fb0
    ctx = cairo.Context(surf)
    draw_background(ctx)
    composite_rock_field(surf, lay, fp)          # static layer (draw once on device)
    compose_plant(surf, lay, fp)
    ctx = cairo.Context(surf)
    wm = draw_wordmark(ctx, lay, alpha=1.0 if t >= 1 else max(0, (t - 0.85) / 0.15))
    draw_status_band(ctx, lay, label_sample)
    surf.write_to_png(out)
    if preview:
        from PIL import Image
        Image.open(out).resize((W * 2, H * 2), Image.NEAREST).save(preview)
    return lay, fp, wm


def report(lay):
    from PIL import Image
    fl = None
    for i in range(41):
        fp = frame_params(i / 40)
        r = ink_rect(lambda c: draw_flower(c, lay, fp))
        fl = r if fl is None else (min(fl[0], r[0]), min(fl[1], r[1]), max(fl[2], r[2]), max(fl[3], r[3]))
    fp = frame_params(1.0)
    surf = cairo.ImageSurface(cairo.FORMAT_RGB24, W, H)
    draw_background(cairo.Context(surf))
    composite_rock_field(surf, lay, fp)
    surf.flush()
    buf = np.frombuffer(bytes(surf.get_data()), np.uint8).reshape(H, surf.get_stride() // 4, 4)[..., :3]
    bg = np.array([int(PAL["bg"][i:i + 2], 16) for i in (5, 3, 1)])   # BGR
    diff = np.abs(buf.astype(int) - bg).max(axis=2) > 2
    ys, xs = np.nonzero(diff)
    field = (xs.min(), ys.min(), xs.max(), ys.max())
    print("rock field (static, |diff vs bg| > 2)  (x1,y1,x2,y2):", tuple(int(v) for v in field))
    print("flower, union t=0..1                   (x1,y1,x2,y2):", fl)
    n, sz, co, ki = distribution_report(rock_specs(lay))
    print("rocks:", n, "| sizes:", sz, "| colours:", co, "| types:", ki)


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--t", type=float, default=1.0)
    ap.add_argument("-o", "--out", default=os.path.join(HERE, "final-frame-640x480.png"))
    ap.add_argument("--preview", default=None)
    ap.add_argument("--no-sample-label", action="store_true")
    ap.add_argument("--report", action="store_true", help="print bounding rects")
    a = ap.parse_args()
    if a.t >= 1 and a.preview is None and a.out.endswith("final-frame-640x480.png"):
        a.preview = os.path.join(HERE, "final-frame-preview-2x.png")
    lay, fp, wm = render(a.t, a.out, a.preview, not a.no_sample_label)
    print("wordmark rect approx (x, y, w, h):", tuple(round(v, 1) for v in wm))
    if a.report:
        report(lay)
