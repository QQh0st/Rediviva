#!/usr/bin/env python3
"""Redraw-rect and storage estimates for the on-device animator."""
import io, zlib, json
import numpy as np, lz4.frame
from PIL import Image
N = 96
bg = np.asarray(Image.open("background-static.png").convert("RGB")).astype(np.int16)
fr = [np.asarray(Image.open(f"frames/frame_{i:03d}.png").convert("RGB")).astype(np.int16) for i in range(N)]
ART_MAX_Y = 310                         # wordmark starts at y~315; status band at y>=390
def bbox(m):
    ys, xs = np.nonzero(m)
    return None if len(xs) == 0 else (int(xs.min()), int(ys.min()), int(xs.max()), int(ys.max()))
def area(b): return 0 if b is None else (b[2] - b[0] + 1) * (b[3] - b[1] + 1)
vs_bg, vs_prev = [], []
for i in range(N):
    d = np.abs(fr[i] - bg).max(2) > 0
    d[ART_MAX_Y:] = False
    vs_bg.append(bbox(d))
    if i:
        p = np.abs(fr[i] - fr[i - 1]).max(2) > 0
        p[ART_MAX_Y:] = False
        vs_prev.append(bbox(p))
U = [min(b[0] for b in vs_bg if b), min(b[1] for b in vs_bg if b), max(b[2] for b in vs_bg if b), max(b[3] for b in vs_bg if b)]
# text area outside art: status band must be identical in every frame; wordmark rows change only in fade
band_same = all((np.abs(fr[i][330:] - fr[0][330:]).max() == 0) for i in range(N))
wm_rows = [bbox(np.abs(fr[i][ART_MAX_Y:330] - fr[0][ART_MAX_Y:330]).max(2) > 0) for i in range(N)]
wm_first = next(i for i, b in enumerate(wm_rows) if b)
w, h = U[2] - U[0] + 1, U[3] - U[1] + 1
crop = lambda a: a[U[1]:U[3] + 1, U[0]:U[2] + 1].astype(np.uint8)
raw_xrgb = w * h * 4 * N
raw_565 = w * h * 2 * N
z = l4 = png = zd = l4d = sparse = 0
bgc = crop(bg)
for i in range(N):
    c = crop(fr[i])
    x = np.dstack([c[..., 2], c[..., 1], c[..., 0], np.zeros_like(c[..., 0])]).tobytes()  # XRGB LE
    z += len(zlib.compress(x, 9)); l4 += len(lz4.frame.compress(x, compression_level=9))
    b = io.BytesIO(); Image.fromarray(c).save(b, "PNG", optimize=True); png += len(b.getvalue())
    # delta vs static background: unchanged pixels -> 0 (decoder copies bg there)
    m = (np.abs(c.astype(int) - bgc.astype(int)).max(2) > 0)
    dlt = np.where(m[..., None], c, 0).astype(np.uint8)
    xd = np.dstack([dlt[..., 2], dlt[..., 1], dlt[..., 0], m.astype(np.uint8) * 255]).tobytes()
    zd += len(zlib.compress(xd, 9)); l4d += len(lz4.frame.compress(xd, compression_level=9))
    sparse += int(m.sum()) * 3 + (w * h + 7) // 8
res = dict(redraw_rect_union_x1y1x2y2=U, size=[w, h],
           max_bbox_vs_background=max(area(b) for b in vs_bg), final_bbox_vs_background=vs_bg[-1],
           first_bbox=vs_bg[0], max_bbox_vs_previous=max(area(b) for b in vs_prev if b),
           frames_changed_vs_prev=sum(1 for b in vs_prev if b),
           status_band_identical_all_frames=band_same, wordmark_first_changed_frame=wm_first,
           storage_bytes=dict(raw_xrgb8888=raw_xrgb, raw_rgb565=raw_565, zlib9_xrgb=z, lz4hc_xrgb=l4,
                              png_rgb=png, zlib9_delta_vs_bg_rgba=zd, lz4hc_delta_vs_bg_rgba=l4d,
                              sparse_mask_plus_rgb888=sparse))
print(json.dumps(res, indent=1))
json.dump(dict(res, per_frame_bbox_vs_background=vs_bg, per_frame_bbox_vs_previous=vs_prev),
          open("metrics.json", "w"), indent=1)
