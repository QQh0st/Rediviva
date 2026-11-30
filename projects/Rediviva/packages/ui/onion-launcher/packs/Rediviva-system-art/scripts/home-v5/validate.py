"""Checks the eight PNGs: size and mode, palette use, bracket geometry, that
Recents and Settings are byte-identical to v4, that Favorites is a hard-edged
symmetric pixel heart with a 2-cell-deep dip and a margin inside the art box,
and that each -n icon has an orchid accent."""
import json, os, sys
import numpy as np
from PIL import Image

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build

PAL4 = np.array([[43, 42, 40], [232, 160, 204], [216, 188, 126], [244, 235, 221]])
PAL_HEART = np.array([[43, 42, 40], [232, 160, 204], [244, 235, 221], [148, 64, 120]])
PAL_GAME = np.array([
    [43, 42, 40], [232, 160, 204], [216, 188, 126], [244, 235, 221],
    [224, 218, 208], [208, 200, 188], [168, 162, 152], [133, 129, 121],
])
ORCHID = np.array([232, 160, 204])
STEMS = ["recent", "favorite", "game", "setting"]
PALS = {"recent": PAL4, "favorite": PAL_HEART, "game": PAL_GAME, "setting": PAL4}

res = {}
ok_all = True
for stem in STEMS:
    n_path = f"{ROOT}/out/home/ic-{stem}-n.png"
    f_path = f"{ROOT}/out/home/ic-{stem}-f.png"
    n = np.asarray(Image.open(n_path).convert("RGBA")).astype(int)
    f = np.asarray(Image.open(f_path).convert("RGBA")).astype(int)
    imn = Image.open(n_path)
    r = {"size": imn.size, "mode": imn.mode}
    pal = PALS[stem]
    op = n[..., 3] == 255
    d = np.abs(n[..., :3][op][:, None, :] - pal[None]).sum(-1).min(-1)
    r["opaque_px"] = int(op.sum())
    r["opaque_on_palette_pct_informational"] = round(100 * float((d == 0).mean()), 2)
    m = np.asarray(Image.open(f"{ROOT}/out/large/home-{stem}.png").convert("RGBA")).astype(int)
    mo = m[..., 3] == 255
    md = np.abs(m[..., :3][mo][:, None, :] - pal[None]).sum(-1).min(-1)
    r["master_opaque_on_palette_pct"] = round(100 * float((md == 0).mean()), 2)
    r["master_partial_alpha_px"] = int(((m[..., 3] > 0) & (m[..., 3] < 255)).sum())
    r["partial_alpha_px"] = int(((n[..., 3] > 0) & (n[..., 3] < 255)).sum())
    r["orchid_accent_px"] = int(((np.abs(n[..., :3] - ORCHID).sum(-1) == 0) & (n[..., 3] == 255)).sum())
    diff = np.any(n != f, axis=-1)
    expected = np.zeros(diff.shape, bool)
    x0, y0, x1, y1 = 9, 9, 147, 155
    t, a = 3, 16
    for left in (True, False):
        for top in (True, False):
            xs = x0 if left else x1 - a; ys = y0 if top else y1 - t
            expected[ys:ys + t, xs:xs + a] = True
            xs = x0 if left else x1 - t; ys = y0 if top else y1 - a
            expected[ys:ys + a, xs:xs + t] = True
    r["f_differs_only_in_bracket_cells"] = bool((diff & ~expected).sum() == 0)
    r["bracket_px_orchid"] = bool((f[expected][..., :3] == [232, 160, 204]).all() and (f[expected][..., 3] == 255).all())
    ys, xs = np.where(n[..., 3] > 0)
    r["art_bbox"] = [int(xs.min()), int(ys.min()), int(xs.max()), int(ys.max())]
    r["art_inside_bracket_box"] = bool(xs.min() >= 12 and xs.max() <= 143 and ys.min() >= 12 and ys.max() <= 151)
    r["empty_below_y155"] = bool((f[155:, :, 3] == 0).all())
    v4 = f"{ROOT}/reference/v4-home"
    r["identical_to_v4"] = (
        open(n_path, "rb").read() == open(f"{v4}/ic-{stem}-n.png", "rb").read()
        and open(f_path, "rb").read() == open(f"{v4}/ic-{stem}-f.png", "rb").read()
    )
    if stem == "favorite":
        r["heart_symmetry"] = bool(build.heart_symmetry_ok())
        r["heart_dip_depth"] = int(build.heart_dip_depth())
        r["hard_edges_no_partial_alpha"] = r["partial_alpha_px"] == 0 and r["master_partial_alpha_px"] == 0
        art = n[18:18 + 128, 18:18 + 120]
        uniform = True
        for cy in range(0, 128, 8):
            for cx in range(0, 120, 8):
                cell = art[cy:cy + 8, cx:cx + 8]
                if not np.all(cell == cell[0, 0]):
                    uniform = False
        r["hard_8px_cells"] = bool(uniform)
        # 8 px margin inside the 120x128 art box: content must not touch the box edge
        r["margin_in_art_box"] = bool(xs.min() >= 18 + 8 and xs.max() <= 18 + 119 - 8
                                      and ys.min() >= 18 + 8 and ys.max() <= 18 + 127 - 8)
    r["ok"] = (r["size"] == (156, 278) and r["mode"] == "RGBA"
               and r["master_opaque_on_palette_pct"] == 100.0 and r["master_partial_alpha_px"] == 0
               and r["f_differs_only_in_bracket_cells"] and r["bracket_px_orchid"]
               and r["art_inside_bracket_box"] and r["empty_below_y155"]
               and r["orchid_accent_px"] > 0)
    if stem in ("recent", "setting"):
        r["ok"] = r["ok"] and r["identical_to_v4"]
    else:
        r["ok"] = r["ok"] and (not r["identical_to_v4"])
    if stem == "favorite":
        r["ok"] = (r["ok"] and r["heart_symmetry"] and r["heart_dip_depth"] >= 2
                   and r["hard_edges_no_partial_alpha"] and r["hard_8px_cells"]
                   and r["margin_in_art_box"])
    ok_all &= r["ok"]
    res[stem] = r
    print(stem, r)
json.dump(res, open(f"{ROOT}/validation.json", "w"), indent=1)
print("ALL OK" if ok_all else "FAILED")
