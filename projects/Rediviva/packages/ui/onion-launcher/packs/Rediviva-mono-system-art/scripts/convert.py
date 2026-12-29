#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Turn Default system and home art into the Ink pictures.

System tiles use one path. Read the color extract, snap each opaque
pixel to the nearest of the four Default colors, map those colors to
gray, fit the picture into 120x130 with a 4 px margin, then composite
onto black.

Home pictures use the Default runtime files, at their own 156x278 size.
The -n file is the same gray composite with no resize. The -f file
starts from that gray picture and paints the corner brackets Ink purple.

  python3 projects/Rediviva/packages/ui/onion-launcher/packs/Rediviva-mono-system-art/scripts/convert.py

Needs Pillow and numpy. The image build does not run this script. It
installs the PNGs this script has already written.

The fit matches packs/Rediviva-system-art/scripts/build.py: premultiply,
Lanczos scale, un-premultiply, then the green-fringe snap. Gray pixels
do not trip that snap. Running the script again writes the same bytes.

Pillow 13 resamples vertically first when height shrinks more than twice
as much as width. Older Pillow always resamples horizontally first. The
cabinet extracts are 526x1100, so arcade, cps1, cps2, and cps3 hit that
case. lanczos_resize() uses the Pillow 13 order on every version, which
is the order that wrote the committed tiles.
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
HOME_W = 156
HOME_H = 278
# Ink highlight. Focused home brackets use this, not a gray.
INK_PURPLE = np.array([0x88, 0x78, 0xC3], dtype=np.float64)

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
    """High-resolution extract. Every system id, including gb, has one."""
    large = SYSTEM_LARGE / f"{stem}.png"
    if not large.is_file():
        raise FileNotFoundError(f"no extract for {stem}")
    return large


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


def lanczos_resize(image, size):
    """Lanczos resize with the pass order Pillow 13 uses for tall shrinks.

    Image.resize() on RGBA converts to premultiplied RGBa, resamples, then
    converts back. Pillow 13 does that resample vertically first when
    (src_h - dest_h) > 0 and (src_h - dest_h) > 2 * (src_w - dest_w).
    Older Pillow always does horizontal first. The two orders round the
    intermediate 8-bit image differently.

    Stay in RGBa between the two passes. Converting back to RGBA between
    them would round a second time and would not match the committed tiles.
    """
    dest_w, dest_h = size
    src_w, src_h = image.size
    mode = image.mode
    if mode in ("LA", "RGBA"):
        image = image.convert({"LA": "La", "RGBA": "RGBa"}[mode])
    height_drop = src_h - dest_h
    width_drop = src_w - dest_w
    if height_drop > 0 and height_drop > width_drop * 2:
        # Vertical pass keeps the source width. Horizontal pass then
        # lands on the destination size.
        image = image.resize((src_w, dest_h), LANCZOS)
        image = image.resize((dest_w, dest_h), LANCZOS)
    else:
        image = image.resize((dest_w, dest_h), LANCZOS)
    if mode in ("LA", "RGBA"):
        image = image.convert(mode)
    return image


def fit(image, width, height, pad):
    """Premultiplied Lanczos fit from build.py, then a transparent canvas."""
    arr = np.asarray(image).astype(np.float64)
    arr[..., :3] *= arr[..., 3:] / 255.0
    scale = min((width - 2 * pad) / image.width, (height - 2 * pad) / image.height)
    resized = lanczos_resize(
        Image.fromarray(arr.astype(np.uint8), "RGBA"),
        (max(1, round(image.width * scale)), max(1, round(image.height * scale))),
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


def home_stems(icons_dir):
    """Stems that have both ic-<stem>-n.png and ic-<stem>-f.png."""
    found = []
    for path in sorted(icons_dir.glob("ic-*-n.png"), key=lambda item: item.name):
        stem = path.name[: -len("-n.png")]
        if not (icons_dir / f"{stem}-f.png").is_file():
            raise FileNotFoundError(f"missing {stem}-f.png")
        found.append(stem)
    return found


def paint_focus(gray_rgb, normal, focused):
    """Replace bracket pixels with Ink purple blended onto black.

    The brackets are the pixels where Default's -f differs from its -n.
    Coverage is that -f pixel's alpha. The rest of the picture stays the
    converted -n.
    """
    normal_px = np.asarray(normal.convert("RGBA"))
    focused_px = np.asarray(focused.convert("RGBA"))
    if normal_px.shape != focused_px.shape:
        raise SystemExit("home -n and -f sizes differ")
    base = np.array(gray_rgb, copy=True)
    differ = np.any(normal_px != focused_px, axis=2)
    alpha = focused_px[..., 3:4].astype(np.float64) / 255.0
    painted = np.clip(INK_PURPLE * alpha, 0, 255).astype(np.uint8)
    base[differ] = painted[differ]
    return Image.fromarray(base, "RGB")


def convert_home(stem, icons_dir):
    normal = Image.open(DEFAULT_ICONS / f"{stem}-n.png")
    focused = Image.open(DEFAULT_ICONS / f"{stem}-f.png")
    if normal.size != (HOME_W, HOME_H) or focused.size != (HOME_W, HOME_H):
        raise SystemExit(f"{stem} is not {HOME_W}x{HOME_H}")
    gray = on_black(to_gray(normal))
    save_png(gray, icons_dir / f"{stem}-n.png")
    save_png(paint_focus(gray, normal, focused), icons_dir / f"{stem}-f.png")


def main(argv=None):
    parser = argparse.ArgumentParser(description="Convert Default art to Ink pictures.")
    parser.add_argument("--icons-dir", type=Path, default=INK_ICONS)
    parser.add_argument("--large-dir", type=Path, default=PACK / "large")
    args = parser.parse_args(argv)

    ids = system_ids(DEFAULT_ICONS)
    if len(ids) != 58:
        raise SystemExit(f"expected 58 Default system tiles, found {len(ids)}")
    homes = home_stems(DEFAULT_ICONS)
    if len(homes) != 4:
        raise SystemExit(f"expected 4 Default home pictures, found {len(homes)}")
    for stem in ids:
        convert_one(stem, args.icons_dir, args.large_dir)
    for stem in homes:
        convert_home(stem, args.icons_dir)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
