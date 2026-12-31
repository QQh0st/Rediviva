#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Render the ten SVG system tiles into the pack extracts and theme icons.

Follows packs/Rediviva-system-art/scripts/render_ports.py: rasterize the
SVG, snap opaque pixels to the four Default colors, save the large
extract, then fit it into the 120x130 Default runtime tile with a 4 px
margin. The Ink, Minimalist, and Dot Matrix tiles follow the three
convert.py scripts: the color extract becomes the gray mono extract,
Ink composites that onto black, Minimalist maps the grays to its
black/gray/white ramp, and Dot Matrix inverts them onto the DMG ramp.

rsvg-convert draws each SVG at its native width and height, the same
rasterizer render_ports.py uses. If rsvg-convert is not on PATH, resvg
(resvg_py) is the fallback.

  python3 projects/Rediviva/packages/ui/onion-launcher/packs/Rediviva-system-art/scripts/render_systems.py

Needs rsvg-convert (or resvg_py), Pillow, and numpy. The image build
does not run this script. It installs the PNGs this script has already
written.

CHIP-8 is stored as svg/chip8.svg. The output stem is chip-8, matching
SYSTEM_THEME in config/emulators/chip-8.conf.
"""
import io
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

import numpy as np
from PIL import Image

PACK = Path(__file__).resolve().parents[1]
LAUNCHER = PACK.parents[1]
SVG = PACK / "svg"
COLOR_LARGE = PACK / "large"
MONO_LARGE = LAUNCHER / "packs" / "Rediviva-mono-system-art" / "large"
DEFAULT_ICONS = LAUNCHER / "sources" / "themes" / "default" / "icons"
INK_ICONS = LAUNCHER / "sources" / "themes" / "ink" / "icons"
MINIMALIST_ICONS = LAUNCHER / "sources" / "themes" / "minimalist" / "icons"
DOT_MATRIX_ICONS = LAUNCHER / "sources" / "themes" / "dot-matrix" / "icons"

TILE_W, TILE_H, PAD = 120, 130, 4
LANCZOS = Image.Resampling.LANCZOS

PALETTE = np.array([[43, 42, 40], [232, 160, 204], [216, 188, 126], [244, 235, 221]], dtype=np.float64)
GRAY = np.array([0, 92, 186, 255], dtype=np.uint8)
INK_GRAY = np.array([0, 92, 186, 255], dtype=np.uint8)
MINI = np.array([[0, 0, 0], [0x6E, 0x6E, 0x6E], [0xB0, 0xB0, 0xB0], [255, 255, 255]], dtype=np.uint8)
DMG = np.array([[0xBA, 0xCA, 0x84], [0x8B, 0xA5, 0x56], [0x30, 0x62, 0x30], [0x0F, 0x38, 0x0F]], dtype=np.uint8)
LCD = np.array([0xBA, 0xCA, 0x84], dtype=np.float64)

# svg filename -> runtime stem. chip8.svg writes chip-8.png.
SYSTEMS = (
    ("arduboy.svg", "arduboy"),
    ("chip8.svg", "chip-8"),
    ("scv.svg", "scv"),
    ("doom.svg", "doom"),
    ("daphne.svg", "daphne"),
    ("easyrpg.svg", "easyrpg"),
    ("uzebox.svg", "uzebox"),
    ("wasm4.svg", "wasm4"),
    ("idtech.svg", "idtech"),
    ("vircon32.svg", "vircon32"),
)


def save(image, path):
    path.parent.mkdir(parents=True, exist_ok=True)
    image.save(path, format="PNG", optimize=False, compress_level=9)


def nearest(pixels):
    delta = pixels[:, None, :] - PALETTE[None, :, :]
    return (delta * delta).sum(axis=2).argmin(axis=1)


def snap(image):
    src = np.asarray(image.convert("RGBA"))
    out = src.copy()
    opaque = src[..., 3] > 128
    if opaque.any():
        out[..., :3][opaque] = PALETTE[nearest(src[..., :3][opaque].astype(np.float64))].astype(np.uint8)
        out[..., 3][opaque] = 255
    out[..., 3][~opaque] = 0
    return Image.fromarray(out, "RGBA")


def snap_fringe(pixels):
    index = nearest(pixels)
    pink = (pixels[:, 0] > 150) & (pixels[:, 2] > pixels[:, 1]) & (pixels[:, 0] > pixels[:, 1])
    index = index.copy()
    index[pink] = 1
    return PALETTE[index]


def lanczos_resize(image, size):
    dest_w, dest_h = size
    src_w, src_h = image.size
    mode = image.mode
    if mode in ("LA", "RGBA"):
        image = image.convert({"LA": "La", "RGBA": "RGBa"}[mode])
    if (src_h - dest_h) > 0 and (src_h - dest_h) > 2 * (src_w - dest_w):
        image = image.resize((src_w, dest_h), LANCZOS).resize((dest_w, dest_h), LANCZOS)
    else:
        image = image.resize((dest_w, dest_h), LANCZOS)
    if mode in ("LA", "RGBA"):
        image = image.convert(mode)
    return image


def fit(image, width, height, pad, fringe):
    arr = np.asarray(image).astype(np.float64)
    arr[..., :3] *= arr[..., 3:] / 255.0
    scale = min((width - 2 * pad) / image.width, (height - 2 * pad) / image.height)
    size = (max(1, round(image.width * scale)), max(1, round(image.height * scale)))
    pre = Image.fromarray(arr.astype(np.uint8), "RGBA")
    resized = lanczos_resize(pre, size) if fringe else pre.resize(size, LANCZOS)
    fitted = np.asarray(resized).astype(np.float64)
    alpha = fitted[..., 3:]
    fitted[..., :3] = np.where(alpha > 0, fitted[..., :3] * 255.0 / np.maximum(alpha, 1.0), 0)
    if fringe:
        green = (fitted[..., 1] > fitted[..., 0] + 20) & (fitted[..., 1] > fitted[..., 2] + 20) & (fitted[..., 3] > 0)
        if green.any():
            fitted[..., :3][green] = snap_fringe(fitted[..., :3][green])
    sprite = Image.fromarray(np.clip(fitted, 0, 255).astype(np.uint8), "RGBA")
    canvas = Image.new("RGBA", (width, height), (0, 0, 0, 0))
    canvas.paste(sprite, ((width - sprite.width) // 2, (height - sprite.height) // 2))
    return canvas


def over(image, bg):
    arr = np.asarray(image).astype(np.float64)
    a = arr[..., 3:4] / 255.0
    return Image.fromarray(np.clip(arr[..., :3] * a + np.array(bg, dtype=np.float64) * (1 - a), 0, 255).astype(np.uint8), "RGB")


def to_gray(image):
    src = np.asarray(image.convert("RGBA"))
    opaque = src[..., 3] > 128
    gray = np.zeros(src.shape[:2], dtype=np.uint8)
    if opaque.any():
        gray[opaque] = GRAY[nearest(src[..., :3][opaque].astype(np.float64))]
    out = np.zeros_like(src)
    for c in range(3):
        out[..., c] = gray
    out[..., 3] = np.where(opaque, 255, 0).astype(np.uint8)
    return Image.fromarray(out, "RGBA")


def recolor(gray_image, ramp):
    src = np.asarray(gray_image.convert("RGBA"))
    opaque = src[..., 3] > 128
    out = np.zeros_like(src)
    if opaque.any():
        g = src[..., 0][opaque].astype(np.int16)
        idx = np.abs(g[:, None] - INK_GRAY[None, :].astype(np.int16)).argmin(axis=1)
        out[..., :3][opaque] = ramp[idx]
    out[..., 3] = np.where(opaque, 255, 0).astype(np.uint8)
    return Image.fromarray(out, "RGBA")


def render_svg_rsvg(path):
    """Draw the SVG at its native size with rsvg-convert."""
    with tempfile.TemporaryDirectory() as tmp:
        raw = Path(tmp) / (path.stem + "-raw.png")
        proc = subprocess.run(
            ["rsvg-convert", "-o", str(raw), str(path)],
            capture_output=True,
            text=True,
        )
        if proc.returncode != 0:
            detail = (proc.stderr or proc.stdout).strip()
            raise SystemExit(f"rsvg-convert failed for {path.name}: {detail}")
        return Image.open(raw).convert("RGBA")


def render_svg_resvg(path):
    """Fallback rasterizer when rsvg-convert is not installed."""
    try:
        import resvg_py
    except ImportError as exc:
        raise SystemExit(
            "rsvg-convert is not on PATH and resvg_py is not installed"
        ) from exc
    text = path.read_text()
    data = resvg_py.svg_to_bytes(svg_string=text)
    return Image.open(io.BytesIO(bytes(data))).convert("RGBA")


def render_svg(path):
    if shutil.which("rsvg-convert"):
        return render_svg_rsvg(path)
    return render_svg_resvg(path)


def build(svg_name, stem):
    svg_path = SVG / svg_name
    if not svg_path.is_file():
        raise SystemExit(f"missing {svg_path}")
    large = snap(render_svg(svg_path))
    save(large, COLOR_LARGE / f"{stem}.png")
    save(fit(large, TILE_W, TILE_H, PAD, False), DEFAULT_ICONS / f"{stem}.png")
    gray = to_gray(large)
    save(gray, MONO_LARGE / f"{stem}.png")
    save(over(fit(gray, TILE_W, TILE_H, PAD, True), (0, 0, 0)), INK_ICONS / f"{stem}.png")
    save(over(fit(recolor(gray, MINI), TILE_W, TILE_H, PAD, False), (0, 0, 0)), MINIMALIST_ICONS / f"{stem}.png")
    save(over(fit(recolor(gray, DMG), TILE_W, TILE_H, PAD, False), LCD), DOT_MATRIX_ICONS / f"{stem}.png")


def main():
    rasterizer = "rsvg-convert" if shutil.which("rsvg-convert") else "resvg"
    print(f"rasterizer: {rasterizer}")
    for svg_name, stem in SYSTEMS:
        build(svg_name, stem)
        print("rendered", stem)
    return 0


if __name__ == "__main__":
    sys.exit(main())
