#!/usr/bin/env python3
"""Render the Rediviva bloom sequence: 96 frames (8.0 s @ 12 fps), frame 95 == approved final frame.

The rock field is rendered ONCE (static background); each frame only redraws the flower,
its shadow/occlusion, and (frames 78-95) the wordmark fade-in.

    python3 bloom.py            # frames/ + background.png
"""
import os
import sys
from multiprocessing import Pool

import numpy as np
import cairocffi as cairo

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
import splash as S  # noqa: E402

FPS = 12
SECONDS = 8.0
N = int(FPS * SECONDS)            # 96 frames: 0..95
WM_FADE = (77, 95)                # wordmark alpha 0 at frame 77 -> 1 at frame 95 (last 1.5 s)

_BG = None


def wordmark_alpha(f):
    a, b = WM_FADE
    return S.smoothstep((f - a) / (b - a))


def background(lay):
    """Static layer: bg + rock field (what the device would pre-blit once)."""
    surf = cairo.ImageSurface(cairo.FORMAT_RGB24, S.W, S.H)
    S.draw_background(cairo.Context(surf))
    S.composite_rock_field(surf, lay, S.frame_params(1.0))
    surf.flush()
    return np.frombuffer(bytes(surf.get_data()), np.uint8).reshape(S.H, surf.get_stride()).copy()


def surf_from(buf):
    surf = cairo.ImageSurface(cairo.FORMAT_RGB24, S.W, S.H)
    surf.flush()
    dst = np.frombuffer(surf.get_data(), np.uint8).reshape(S.H, surf.get_stride())
    dst[:] = buf
    surf.mark_dirty()
    return surf


def render_frame(f, out_dir, bg, label=True):
    lay = S.Layout()
    t = f / (N - 1)
    fp = S.frame_params(t)
    surf = surf_from(bg)
    S.compose_plant(surf, lay, fp)
    ctx = cairo.Context(surf)
    S.draw_wordmark(ctx, lay, alpha=wordmark_alpha(f))
    S.draw_status_band(ctx, lay, label)
    path = os.path.join(out_dir, f"frame_{f:03d}.png")
    surf.write_to_png(path)
    return path


def _init(bg):
    global _BG
    _BG = bg


def _job(args):
    f, out_dir = args
    return render_frame(f, out_dir, _BG)


if __name__ == "__main__":
    out_dir = os.path.join(HERE, "frames")
    os.makedirs(out_dir, exist_ok=True)
    lay = S.Layout()
    bg = background(lay)
    surf_from(bg).write_to_png(os.path.join(HERE, "background-static.png"))
    frames = [int(a) for a in sys.argv[1:]] or list(range(N))
    with Pool(min(8, os.cpu_count() or 2), initializer=_init, initargs=(bg,)) as pool:
        for p in pool.imap_unordered(_job, [(f, out_dir) for f in frames]):
            pass
    print("rendered", len(frames), "frames")
