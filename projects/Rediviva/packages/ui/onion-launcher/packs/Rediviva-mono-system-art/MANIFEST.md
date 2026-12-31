# Ink system tiles and home pictures

Tonal conversions of the Rediviva Default system and home art, made by `scripts/convert.py`. The same attribution as that art:

Rediviva system and home-screen artwork, Rediviva project, https://github.com/QQh0st/Rediviva, CC BY 4.0.

The legal text is `CC-BY-4.0.txt`. The installed note is `sources/themes/ink/LICENSE-MONO-TILES.txt`.

## System tiles

For every system id in `sources/themes/default/icons/` (68 files; names that start with `icon-`, `ic-`, or `rating-` are not system tiles):

1. Read the color extract `packs/Rediviva-system-art/large/<id>.png`.
2. Snap each pixel to the nearest of the four Default colors, by squared RGB distance. The lowest index wins a tie.
3. Map those colors to gray: ivory 255, champagne 186, orchid 92, charcoal 0.
4. Pixels with alpha above 128 stay opaque. Every other pixel is background.
5. Fit to 120x130 with a 4 px margin, using the same premultiplied Lanczos fit as `packs/Rediviva-system-art/scripts/build.py`. When height shrinks more than twice as much as width, `convert.py` resamples vertically first and then horizontally, which is the order Pillow 13 uses. That keeps arcade, cps1, cps2, and cps3 byte-identical on older Pillow.
6. Composite onto solid black and write an opaque RGB PNG to `sources/themes/ink/icons/<id>.png`.
7. Write the full-size gray image, before the fit, to `large/<id>.png` in this pack.

`large/gb.png` in the Default pack is a byte copy of `large/gbc.png`, so Game Boy and Game Boy Color take the same conversion as every other id.

## Home pictures

The eight Default runtime files `icons/ic-*-n.png` and `icons/ic-*-f.png` are the sources. They stay 156x278. Nothing is resized.

- `-n`: the same snap and gray map as the system tiles, composited onto solid black as an opaque RGB PNG.
- `-f`: start from that gray `-n`. Pixels where Default's `-f` differs from Default's `-n` are the corner brackets. Those pixels are `#8878C3`, blended by the `-f` pixel's alpha onto black. The rest of the picture stays the gray `-n`.

## Palette

| name | RGB | gray |
| --- | --- | --- |
| charcoal | 43, 42, 40 | 0 |
| orchid | 232, 160, 204 | 92 |
| champagne | 216, 188, 126 | 186 |
| ivory | 244, 235, 221 | 255 |

Ink purple `#8878C3` is the focused home brackets only. It is not one of the four gray steps.

## Rerun

```
python3 projects/Rediviva/packages/ui/onion-launcher/packs/Rediviva-mono-system-art/scripts/convert.py
```

Needs Pillow and numpy. The image build does not run the script. Commit the PNGs it writes.
