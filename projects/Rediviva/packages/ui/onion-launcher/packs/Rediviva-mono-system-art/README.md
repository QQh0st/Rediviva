# Rediviva monochrome system tiles

Original white-on-black system tiles for the Ink launcher theme.
Rediviva monochrome system tiles - Dan Tappan, CC BY 4.0.
See NOTICE.txt and CC-BY-4.0.txt in this directory.

The tiles are generic machine silhouettes. They have no logos, no
wordmarks, and no lettering. CC BY 4.0 does not license hardware
trademarks. See the notice.

## Layout

```
render.py     drawing source and PNG writer
svg/          one SVG per tile, rewritten by render.py
png/          120x130 RGBA PNGs, rewritten by render.py
NOTICE.txt
CC-BY-4.0.txt
```

The Ink theme copies the PNGs to
`sources/themes/ink/icons/<id>.png`. Home icons, settings icons,
rating badges, and the menu track are not in this pack. Ink links
those files from the Default theme.

## Render

From the repository root:

```
python3 projects/Rediviva/packages/ui/onion-launcher/packs/Rediviva-mono-system-art/render.py
```

Edit a tile function in `render.py`, then run that command. The script
overwrites `svg/`, `png/`, and the Ink theme PNG copies together.

Needs `skia-python` and `numpy`, and a libEGL the skia wheel can load.
Each SVG is drawn at 4x and box-downsampled to 120x130. The firmware
image build does not run this script.

`--sheet /tmp/ink-sheet.png` also writes a contact sheet for review.
That sheet is not installed.
