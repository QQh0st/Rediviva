#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Turn Default system extracts into the Ink gray tiles.

One path for every system id. Read the color extract, snap each opaque
pixel to the nearest of the four Default colors, map those colors to
gray, fit the picture into 120x130 with a 4 px margin, then composite
onto black.

  python3 projects/Rediviva/packages/ui/onion-launcher/packs/Rediviva-mono-system-art/scripts/convert.py

Needs Pillow and numpy. The image build does not run this script. It
installs the PNGs this script has already written.

The fit matches packs/Rediviva-system-art/scripts/build.py: premultiply,
Lanczos scale, un-premultiply, then the green-fringe snap. Gray pixels
do not trip that snap. Running the script again writes the same bytes.
"""

import argparse
from pathlib import Path

import numpy as np
from PIL import Image

PACK = Path(__file__).resolve().parents[1]
LAUNCHER = PACK.parents[1]
SYSTEM_LARGE = LAUNCHER / "packs" / "Rediviva-system-art" / "large"
DEFAULT_ICONS = LAUNCHER / "sources" / "themes" / "default" / "icons"
INK_ICONS = LAUNCHER / "sources" / "themes" / "ink" / "icons"

TILE_W = 120
TILE_H = 130
PAD = 4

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
# Ivory 255, champagne 186, orchid 92, charcoal 0.
GRAY = np.array([0, 92, 186, 255], dtype=np.uint8)

SKIP_PREFIXES = ("icon-", "ic-", "rating-")
LANCZOS = Image.Resampling.LANCZOS


def system_ids(icons_dir):
    """System tile ids in a theme icons directory, in filename order."""
    found = []
    for path in sorted(icons_dir.glob("*.png"), key=lambda item: item.name):
        if path.name.startswith(SKIP_PREFIXES):
            continue
        found.append(path.stem)
    return found


def extract_path(stem):
    """High-resolution extract, or the runtime tile when large/ has none.

    large/gb.png is not in the Default pack. The runtime file is that
    picture, and it goes through the same steps as every other id.
    """
    large = SYSTEM_LARGE / f"{stem}.png"
    if large.is_file():
        return large
    runtime = DEFAULT_ICONS / f"{stem}.png"
    if runtime.is_file():
        return runtime
    raise FileNotFoundError(f"no Default source for {stem}")


def nearest_index(pixels):
    """Index of the closest palette color. Lowest index wins a tie."""
    delta = pixels[:, None, :] - PALETTE[None, :, :]
    return (delta * delta).sum(axis=2).argmin(axis=1)


def to_gray(image):
    """Snap opaque pixels and replace them with the gray level."""
    src = np.asarray(image.convert("RGBA"))
    opaque = src[..., 3] > 128
    gray = np.zeros(src.shape[:2], dtype=np.uint8)
    if opaque.any():
        colors = src[..., :3][opaque].astype(np.float64)
        gray[opaque] = GRAY[nearest_index(colors)]
    out = np.zeros_like(src)
    out[..., 0] = gray
    out[..., 1] = gray
    out[..., 2] = gray
    out[..., 3] = np.where(opaque, 255, 0).astype(np.uint8)
    return Image.fromarray(out, "RGBA")


def snap_fringe(pixels):
    """build.py's palette snap, including its pink bias. Used only on fringe."""
    index = nearest_index(pixels)
    pink = (pixels[:, 0] > 150) & (pixels[:, 2] > pixels[:, 1]) & (pixels[:, 0] > pixels[:, 1])
    index = index.copy()
    index[pink] = 1
    return PALETTE[index]


def fit(image, width, height, pad):
    """Premultiplied Lanczos fit from build.py, then a transparent canvas."""
    arr = np.asarray(image).astype(np.float64)
    arr[..., :3] *= arr[..., 3:] / 255.0
    scale = min((width - 2 * pad) / image.width, (height - 2 * pad) / image.height)
    resized = (
        Image.fromarray(arr.astype(np.uint8), "RGBA").resize(
            (max(1, round(image.width * scale)), max(1, round(image.height * scale))),
            LANCZOS,
        )
    )
    fitted = np.asarray(resized).astype(np.float64)
    alpha = fitted[..., 3:]
    fitted[..., :3] = np.where(alpha > 0, fitted[..., :3] * 255.0 / np.maximum(alpha, 1.0), 0)
    green = (fitted[..., 1] > fitted[..., 0] + 20) & (fitted[..., 1] > fitted[..., 2] + 20) & (fitted[..., 3] > 0)
    if green.any():
        fitted[..., :3][green] = snap_fringe(fitted[..., :3][green])
    sprite = Image.fromarray(np.clip(fitted, 0, 255).astype(np.uint8), "RGBA")
    canvas = Image.new("RGBA", (width, height), (0, 0, 0, 0))
    canvas.paste(sprite, ((width - sprite.width) // 2, (height - sprite.height) // 2))
    return canvas


def on_black(image):
    """Straight RGBA over solid black, as an opaque RGB image."""
    arr = np.asarray(image).astype(np.float64)
    rgb = arr[..., :3] * (arr[..., 3:4] / 255.0)
    return Image.fromarray(np.clip(rgb, 0, 255).astype(np.uint8), "RGB")


def save_png(image, path):
    path.parent.mkdir(parents=True, exist_ok=True)
    image.save(path, format="PNG", optimize=False, compress_level=9)


def convert_one(stem, icons_dir, large_dir):
    gray = to_gray(Image.open(extract_path(stem)))
    save_png(gray, large_dir / f"{stem}.png")
    save_png(on_black(fit(gray, TILE_W, TILE_H, PAD)), icons_dir / f"{stem}.png")


def main(argv=None):
    parser = argparse.ArgumentParser(description="Convert Default system tiles to Ink gray tiles.")
    parser.add_argument("--icons-dir", type=Path, default=INK_ICONS)
    parser.add_argument("--large-dir", type=Path, default=PACK / "large")
    args = parser.parse_args(argv)

    ids = system_ids(DEFAULT_ICONS)
    if len(ids) != 58:
        raise SystemExit(f"expected 58 Default system tiles, found {len(ids)}")
    for stem in ids:
        convert_one(stem, args.icons_dir, args.large_dir)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
