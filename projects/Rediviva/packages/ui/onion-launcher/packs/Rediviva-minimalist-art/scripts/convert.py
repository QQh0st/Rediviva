#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Turn Default and Ink art into the Minimalist theme pictures.

System tiles start from the gray Ink extracts in
packs/Rediviva-mono-system-art/large/. Each gray level is mapped onto the
Minimalist monochrome ramp, fitted into 120x130, and composited onto black.

Home pictures start from the Default runtime files at 156x278. The idle
file is the same monochrome composite. The focused file paints white
corner brackets where Default's -f differs from its -n.

Settings icons keep the source alpha and become white when idle and black
when focused, so a focused glyph stays readable on the white selection pill.

  python3 projects/Rediviva/packages/ui/onion-launcher/packs/Rediviva-minimalist-art/scripts/convert.py

Needs Pillow and numpy. The image build does not run this script. It
installs the PNGs this script has already written.
"""

import argparse
from pathlib import Path

import numpy as np
from PIL import Image

PACK = Path(__file__).resolve().parents[1]
LAUNCHER = PACK.parents[1]
MONO_LARGE = LAUNCHER / "packs" / "Rediviva-mono-system-art" / "large"
DEFAULT_ICONS = LAUNCHER / "sources" / "themes" / "default" / "icons"
ICON_SOURCE = LAUNCHER / "packs" / "Rediviva-icon-source" / "settingsicons"
THEME_ICONS = LAUNCHER / "sources" / "themes" / "minimalist" / "icons"

TILE_W = 120
TILE_H = 130
PAD = 4
HOME_W = 156
HOME_H = 278
SKIP_PREFIXES = ("icon-", "ic-", "rating-")
LANCZOS = Image.Resampling.LANCZOS

# Ink gray levels from convert.py: charcoal, orchid, champagne, ivory.
INK_GRAY = np.array([0, 92, 186, 255], dtype=np.uint8)
DEFAULT_PALETTE = np.array(
    [
        [43, 42, 40],
        [232, 160, 204],
        [216, 188, 126],
        [244, 235, 221],
    ],
    dtype=np.float64,
)
# Matching Minimalist ramp: black, dim, mid, white.
MONO = np.array(
    [
        [0x00, 0x00, 0x00],
        [0x6E, 0x6E, 0x6E],
        [0xB0, 0xB0, 0xB0],
        [0xFF, 0xFF, 0xFF],
    ],
    dtype=np.uint8,
)
WHITE = np.array([255, 255, 255], dtype=np.uint8)
IDLE_ICON = (0xEA, 0xEA, 0xEA, 255)
FOCUS_ICON = (0x00, 0x00, 0x00, 255)


def system_ids(icons_dir):
    found = []
    for path in sorted(icons_dir.glob("*.png"), key=lambda item: item.name):
        if path.name.startswith(SKIP_PREFIXES):
            continue
        found.append(path.stem)
    return found


def nearest_ink_index(gray):
    """Index of the closest Ink gray. Lowest index wins a tie."""
    delta = np.abs(gray.astype(np.int16)[:, None] - INK_GRAY[None, :].astype(np.int16))
    return delta.argmin(axis=1)


def recolor_gray(image):
    """Map an Ink gray RGBA picture onto the Minimalist ramp."""
    src = np.asarray(image.convert("RGBA"))
    opaque = src[..., 3] > 128
    out = np.zeros_like(src)
    if opaque.any():
        gray = src[..., 0][opaque]
        out[..., :3][opaque] = MONO[nearest_ink_index(gray)]
    out[..., 3] = np.where(opaque, 255, 0).astype(np.uint8)
    return Image.fromarray(out, "RGBA")


def fit(image, width, height, pad):
    """Premultiplied Lanczos fit, then a transparent canvas."""
    arr = np.asarray(image).astype(np.float64)
    arr[..., :3] *= arr[..., 3:] / 255.0
    scale = min((width - 2 * pad) / image.width, (height - 2 * pad) / image.height)
    resized = Image.fromarray(arr.astype(np.uint8), "RGBA").resize(
        (max(1, round(image.width * scale)), max(1, round(image.height * scale))),
        LANCZOS,
    )
    fitted = np.asarray(resized).astype(np.float64)
    alpha = fitted[..., 3:]
    fitted[..., :3] = np.where(alpha > 0, fitted[..., :3] * 255.0 / np.maximum(alpha, 1.0), 0)
    sprite = Image.fromarray(np.clip(fitted, 0, 255).astype(np.uint8), "RGBA")
    canvas = Image.new("RGBA", (width, height), (0, 0, 0, 0))
    canvas.paste(sprite, ((width - sprite.width) // 2, (height - sprite.height) // 2))
    return canvas


def on_black(image):
    arr = np.asarray(image).astype(np.float64)
    rgb = arr[..., :3] * (arr[..., 3:4] / 255.0)
    return Image.fromarray(np.clip(rgb, 0, 255).astype(np.uint8), "RGB")


def save_png(image, path):
    path.parent.mkdir(parents=True, exist_ok=True)
    image.save(path, format="PNG", optimize=False, compress_level=9)


def convert_tile(stem, icons_dir):
    src = MONO_LARGE / f"{stem}.png"
    if not src.is_file():
        raise FileNotFoundError(f"no mono extract for {stem}")
    painted = recolor_gray(Image.open(src))
    save_png(on_black(fit(painted, TILE_W, TILE_H, PAD)), icons_dir / f"{stem}.png")


def home_stems(icons_dir):
    found = []
    for path in sorted(icons_dir.glob("ic-*-n.png"), key=lambda item: item.name):
        stem = path.name[: -len("-n.png")]
        if not (icons_dir / f"{stem}-f.png").is_file():
            raise FileNotFoundError(f"missing {stem}-f.png")
        found.append(stem)
    return found


def paint_focus(base_rgb, normal, focused):
    """Paint white brackets where Default's focused home picture differs."""
    normal_px = np.asarray(normal.convert("RGBA"))
    focused_px = np.asarray(focused.convert("RGBA"))
    if normal_px.shape != focused_px.shape:
        raise SystemExit("home -n and -f sizes differ")
    base = np.array(base_rgb, copy=True)
    differ = np.any(normal_px != focused_px, axis=2)
    alpha = focused_px[..., 3:4].astype(np.float64) / 255.0
    painted = np.clip(WHITE * alpha, 0, 255).astype(np.uint8)
    base[differ] = painted[differ]
    return Image.fromarray(base, "RGB")


def to_ink_gray(image):
    """Snap Default colors to the Ink gray ramp, keeping alpha."""
    src = np.asarray(image.convert("RGBA"))
    opaque = src[..., 3] > 128
    gray = np.zeros(src.shape[:2], dtype=np.uint8)
    if opaque.any():
        colors = src[..., :3][opaque].astype(np.float64)
        delta = colors[:, None, :] - DEFAULT_PALETTE[None, :, :]
        index = (delta * delta).sum(axis=2).argmin(axis=1)
        gray[opaque] = INK_GRAY[index]
    out = np.zeros_like(src)
    out[..., 0] = gray
    out[..., 1] = gray
    out[..., 2] = gray
    out[..., 3] = np.where(opaque, 255, 0).astype(np.uint8)
    return Image.fromarray(out, "RGBA")


def convert_home(stem, icons_dir):
    normal = Image.open(DEFAULT_ICONS / f"{stem}-n.png")
    focused = Image.open(DEFAULT_ICONS / f"{stem}-f.png")
    if normal.size != (HOME_W, HOME_H) or focused.size != (HOME_W, HOME_H):
        raise SystemExit(f"{stem} is not {HOME_W}x{HOME_H}")
    idle = on_black(recolor_gray(to_ink_gray(normal)))
    save_png(idle, icons_dir / f"{stem}-n.png")
    save_png(paint_focus(idle, normal, focused), icons_dir / f"{stem}-f.png")


def recolor_icon(src_path, rgb, dest_path):
    src = Image.open(src_path).convert("RGBA")
    arr = np.asarray(src).copy()
    opaque = arr[..., 3] > 0
    arr[..., 0][opaque] = rgb[0]
    arr[..., 1][opaque] = rgb[1]
    arr[..., 2][opaque] = rgb[2]
    save_png(Image.fromarray(arr, "RGBA"), dest_path)


def convert_settings(icons_dir):
    files = sorted(ICON_SOURCE.glob("icon-*-n.png"))
    if len(files) != 23:
        raise SystemExit(f"expected 23 settings icon pairs, found {len(files)}")
    for normal in files:
        stem = normal.name[: -len("-n.png")]
        focused = ICON_SOURCE / f"{stem}-f.png"
        if not focused.is_file():
            raise FileNotFoundError(focused.name)
        recolor_icon(normal, IDLE_ICON[:3], icons_dir / f"{stem}-n.png")
        recolor_icon(focused, FOCUS_ICON[:3], icons_dir / f"{stem}-f.png")


def link_ratings(icons_dir):
    """Rating badges stay the Default emoji pills."""
    for name in (
        "rating-great.png",
        "rating-good.png",
        "rating-rough.png",
        "rating-experimental.png",
    ):
        dest = icons_dir / name
        if dest.exists() or dest.is_symlink():
            dest.unlink()
        dest.symlink_to(Path("..") / ".." / "default" / "icons" / name)


def main(argv=None):
    parser = argparse.ArgumentParser(description="Convert art to Minimalist pictures.")
    parser.add_argument("--icons-dir", type=Path, default=THEME_ICONS)
    args = parser.parse_args(argv)

    ids = system_ids(DEFAULT_ICONS)
    if len(ids) != 58:
        raise SystemExit(f"expected 58 Default system tiles, found {len(ids)}")
    homes = home_stems(DEFAULT_ICONS)
    if len(homes) != 4:
        raise SystemExit(f"expected 4 Default home pictures, found {len(homes)}")
    args.icons_dir.mkdir(parents=True, exist_ok=True)
    for stem in ids:
        convert_tile(stem, args.icons_dir)
    for stem in homes:
        convert_home(stem, args.icons_dir)
    convert_settings(args.icons_dir)
    link_ratings(args.icons_dir)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
