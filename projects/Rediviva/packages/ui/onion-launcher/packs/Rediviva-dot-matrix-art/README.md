# Dot Matrix theme art

4-shade DMG olive system tiles, home pictures, settings icons, LCD grid,
and chrome for the Dot Matrix launcher theme.

```
python3 projects/Rediviva/packages/ui/onion-launcher/packs/Rediviva-dot-matrix-art/scripts/convert.py
python3 projects/Rediviva/packages/ui/onion-launcher/packs/Rediviva-dot-matrix-art/scripts/make_chrome.py
```

Needs Pillow and numpy. The image build installs the PNGs already written
under `sources/themes/dot-matrix/`. It does not run these scripts.

`scripts/convert.py` reads `packs/Rediviva-mono-system-art/large/` and
maps the Ink gray ramp onto `#0F380F`, `#306230`, `#8BA556`, and the LCD
fill `#BACA84`.

Attribution: Rediviva system and home-screen artwork, Rediviva project,
https://github.com/QQh0st/Rediviva, CC BY 4.0. Settings icon sources are
CC0. See `sources/themes/dot-matrix/LICENSE-ART.txt`.
