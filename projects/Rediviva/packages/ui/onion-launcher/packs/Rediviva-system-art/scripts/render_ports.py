#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Render the Ports system tile from svg/ports.svg.

The SVG is the handheld body with the PortMaster wheel on the screen.
rsvg-convert draws a 231x361 PNG. Opaque pixels snap to the Default
palette so Ink, Minimalist, and Dot Matrix convert.py can read the
extract the same way they read the other large tiles.

  python3 projects/Rediviva/packages/ui/onion-launcher/packs/Rediviva-system-art/scripts/render_ports.py

Needs rsvg-convert, Pillow, and numpy. The image build does not run this
script. It installs the PNGs this script has already written.

After this script, run the three convert.py scripts so Ink, Minimalist,
and Dot Matrix pick up the new extract:

  python3 packs/Rediviva-mono-system-art/scripts/convert.py
  python3 packs/Rediviva-minimalist-art/scripts/convert.py
  python3 packs/Rediviva-dot-matrix-art/scripts/convert.py
"""

import subprocess
import sys
from pathlib import Path

import numpy as np
from PIL import Image

PACK = Path(__file__).resolve().parents[1]
LAUNCHER = PACK.parents[1]
SVG = PACK / "svg" / "ports.svg"
LARGE = PACK / "large" / "ports.png"
RUNTIME = LAUNCHER / "sources" / "themes" / "default" / "icons" / "ports.png"

TILE_W = 120
TILE_H = 130
PAD = 4
LARGE_W = 231
LARGE_H = 361

# Charcoal, orchid, champagne, ivory. Same order as build.py.
PALETTE = np.array(
    [
        [43, 42, 40],
        [232, 160, 204],
        [216, 188, 126],
        [244, 235, 221],
    ],
    dtype=np.float64,
)


def snap(image):
    """Keep alpha, and snap each opaque pixel to the nearest palette color."""
    src = np.asarray(image.convert("RGBA"))
    out = src.copy()
    opaque = src[..., 3] > 128
    if opaque.any():
        pixels = src[..., :3][opaque].astype(np.float64)
        delta = pixels[:, None, :] - PALETTE[None, :, :]
        index = (delta * delta).sum(axis=2).argmin(axis=1)
        out[..., :3][opaque] = PALETTE[index].astype(np.uint8)
        out[..., 3][opaque] = 255
    out[..., 3][~opaque] = 0
    return Image.fromarray(out, "RGBA")


def fit(image, width, height, pad):
    """Premultiplied Lanczos fit from build.py, then a transparent canvas."""
    arr = np.asarray(image).astype(np.float64)
    arr[..., :3] *= arr[..., 3:] / 255.0
    scale = min((width - 2 * pad) / image.width, (height - 2 * pad) / image.height)
    resized = Image.fromarray(arr.astype(np.uint8), "RGBA").resize(
        (max(1, round(image.width * scale)), max(1, round(image.height * scale))),
        Image.Resampling.LANCZOS,
    )
    fitted = np.asarray(resized).astype(np.float64)
    alpha = fitted[..., 3:]
    fitted[..., :3] = np.where(alpha > 0, fitted[..., :3] * 255.0 / np.maximum(alpha, 1.0), 0)
    sprite = Image.fromarray(np.clip(fitted, 0, 255).astype(np.uint8), "RGBA")
    canvas = Image.new("RGBA", (width, height), (0, 0, 0, 0))
    canvas.paste(sprite, ((width - sprite.width) // 2, (height - sprite.height) // 2))
    return canvas


def main():
    if not SVG.is_file():
        raise SystemExit(f"missing {SVG}")
    raw = PACK / "svg" / "ports-raw.png"
    proc = subprocess.run(
        [
            "rsvg-convert",
            "-w",
            str(LARGE_W),
            "-h",
            str(LARGE_H),
            "-o",
            str(raw),
            str(SVG),
        ],
        capture_output=True,
        text=True,
    )
    if proc.returncode != 0:
        detail = (proc.stderr or proc.stdout).strip()
        raise SystemExit(f"rsvg-convert failed: {detail}")
    large = snap(Image.open(raw))
    raw.unlink()
    LARGE.parent.mkdir(parents=True, exist_ok=True)
    large.save(LARGE, format="PNG", optimize=False, compress_level=9)
    runtime = fit(large, TILE_W, TILE_H, PAD)
    RUNTIME.parent.mkdir(parents=True, exist_ok=True)
    runtime.save(RUNTIME, format="PNG", optimize=False, compress_level=9)
    print(f"wrote {LARGE}")
    print(f"wrote {RUNTIME}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
