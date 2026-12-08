# Ink system tiles

Tonal conversions of the Rediviva Default system art, made by `scripts/convert.py`. The same attribution as that art:

Rediviva system and home-screen artwork, Rediviva project, https://github.com/QQh0st/Rediviva, CC BY 4.0.

The legal text is `CC-BY-4.0.txt`. The installed note is `sources/themes/ink/LICENSE-MONO-TILES.txt`.

## What the script does

For every system id in `sources/themes/default/icons/` (58 files; names that start with `icon-`, `ic-`, or `rating-` are not system tiles):

1. Read the color extract `packs/Rediviva-system-art/large/<id>.png`.
2. Snap each pixel to the nearest of the four Default colors, by squared RGB distance. The lowest index wins a tie.
3. Map those colors to gray: ivory 255, champagne 186, orchid 92, charcoal 0.
4. Pixels with alpha above 128 stay opaque. Every other pixel is background.
5. Fit to 120x130 with a 4 px margin, using the same premultiplied Lanczos fit as `packs/Rediviva-system-art/scripts/build.py`.
6. Composite onto solid black and write an opaque RGB PNG to `sources/themes/ink/icons/<id>.png`.
7. Write the full-size gray image, before the fit, to `large/<id>.png` in this pack.

There is no per-tile drawing. `large/gb.png` is not in the Default pack, so that id reads the runtime Default tile and then runs the same steps.

## Palette

| name | RGB | gray |
| --- | --- | --- |
| charcoal | 43, 42, 40 | 0 |
| orchid | 232, 160, 204 | 92 |
| champagne | 216, 188, 126 | 186 |
| ivory | 244, 235, 221 | 255 |

## Rerun

```
python3 projects/Rediviva/packages/ui/onion-launcher/packs/Rediviva-mono-system-art/scripts/convert.py
```

Needs Pillow and numpy. The image build does not run the script. Commit the PNGs it writes.
