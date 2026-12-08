# Ink system tiles and home pictures

Gray tiles and home pictures for the Ink launcher theme. `scripts/convert.py` makes them from the Default art. See `MANIFEST.md` and `PROVENANCE.txt`.

Attribution: Rediviva system and home-screen artwork, Rediviva project, https://github.com/QQh0st/Rediviva, CC BY 4.0.

```
python3 projects/Rediviva/packages/ui/onion-launcher/packs/Rediviva-mono-system-art/scripts/convert.py
```

Needs Pillow and numpy. The command rewrites `large/*.png`, the 58 system tiles, and the 8 home pictures under `sources/themes/ink/icons/`. The image build does not run it.
