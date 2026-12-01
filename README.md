# Rediviva
![Art Deco bitterroot](projects/Rediviva/packages/ui/onion-launcher/sources/branding/rediviva-art-deco.jpg)

Rediviva Art Deco bitterroot — Rediviva project (https://github.com/QQh0st/Rediviva), CC BY 4.0. Generated with Grok Imagine as trained algorithmic media, not drawn by hand. Legal text and provenance: `projects/Rediviva/packages/ui/onion-launcher/sources/branding/CC-BY-4.0.txt` and `PROVENANCE.txt`.

Rediviva is a custom Linux firmware for Allwinner H700 handhelds with a 4:3 640×480 display. It is a full system image that can replace the Stock OS in whole. It can be used in the following Anbernic devices:
* RG35XX SP
* RG35XX Plus
* RG35XX H
* RG40XX V
* RG35XX Pro
* RG40XXH
* RG28XX
* RG35XX

The tree is a fork of [ROCKNIX](https://github.com/ROCKNIX/distribution). The interface takes its layout and navigation from [OnionOS](https://github.com/OnionUI/Onion), and the system underneath includes changes made for this H700 hardware.

## Flashing

The supported tool is [Rediviva Flasher](https://github.com/QQh0st/Rediviva-Flasher). Steps, the image file name, and first boot are in [docs/flashing.md](docs/flashing.md).

* Firmware images: https://github.com/QQh0st/Rediviva/releases
* Flasher releases: https://github.com/QQh0st/Rediviva-Flasher/releases

## Name

Rediviva is named for *Lewisia rediviva*, the bitterroot. The plant has an edible root, it grows in rocky ground, and the species name means it comes back after drying out.

## Goal

* A full firmware image for 4:3 640×480 Allwinner H700 handhelds, with ROCKNIX as the base.
* An OnionOS-inspired launcher and game browser, laid out for 640×480.
* H700-specific fixes kept in the system under that interface.
* Performance optimizations and defaults that are made easier by targeting a single SoC.

## Default theme

The built-in theme is **Default**. A fresh image installs it at `/usr/share/onion-launcher/themes/default/` and opens it when no theme has been saved. The palette, Roboto face names, and 42 settings icons are Rediviva's theme. There is no background picture and no font file inside the theme. Colors:

| Role | sRGB | Use |
| --- | --- | --- |
| Charcoal | `#2B2A28` | Page background, and text on a pink or gold fill |
| Ivory | `#F4EBDD` | Main text |
| Orchid pink | `#E8A0CC` | Filled selection |
| Champagne gold | `#D8BC7E` | Secondary labels, fallback icons, and the progress outline |

Ivory, pink, and gold against charcoal are 12.14:1, 7.05:1, and 7.79:1. Text on a pink or gold fill is charcoal. A solid selection is the filled shape plus a bar and an edge, not a color change by itself. Menus clear to solid charcoal. Text is not drawn over artwork.

A folder you add under the theme paths is left alone. Applying a theme writes its directory to `/storage/.config/onion-launcher/current-theme` and does not rewrite the theme files. On an upgrade, that saved path is what opens. Default is used when the file is missing, or when it still points at the retired Builtin or Dusk directories. Choosing Default again, or deleting the saved path, returns to the theme in the image.

## Fonts

Default uses static Roboto: Regular for list, hint, and grid text, Medium for the title and the battery. Bold is installed for themes that ask for it. The files are hinted TrueType with no variable-font axis. This image builds SDL2_ttf 2.20.2, which can open a font but cannot set a weight axis, so the variable `Roboto[wdth,wght].ttf` on google/fonts main is not what gets installed.

| File | Installed path |
| --- | --- |
| `Roboto-Regular.ttf` | `/usr/share/onion-launcher/fonts/Roboto-Regular.ttf` |
| `Roboto-Medium.ttf` | `/usr/share/onion-launcher/fonts/Roboto-Medium.ttf` |
| `Roboto-Bold.ttf` | `/usr/share/onion-launcher/fonts/Roboto-Bold.ttf` |
| `Roboto-OFL.txt` | `/usr/share/onion-launcher/fonts/Roboto-OFL.txt` |
| `Exo2-Bold.ttf` | `/usr/share/onion-launcher/fonts/Exo2-Bold.ttf` |
| `OFL.txt` | `/usr/share/onion-launcher/fonts/OFL.txt` |

The same files live in `projects/Rediviva/packages/ui/onion-launcher/sources/fonts/`. Roboto is version 3.015 (`Version 3.015; 2026` in the name table). The copyright line is `Copyright 2011 The Roboto Project Authors (https://github.com/googlefonts/roboto-classic)`. The binaries are `hinted/static/Roboto-Regular.ttf`, `Roboto-Medium.ttf`, and `Roboto-Bold.ttf` from the v3.015 zip at `https://github.com/googlefonts/roboto-3-classic/releases/download/v3.015/Roboto_v3.015.zip`, source commit `91d5d3e5b81efa04a77925cc609fdcdd7ee663d1` (the commit named in `google/fonts` `ofl/roboto/METADATA.pb`). `Roboto-OFL.txt` is the SIL Open Font License 1.1 from that commit. It matches `https://raw.githubusercontent.com/google/fonts/main/ofl/roboto/OFL.txt`.

## License

The license index for this image is [LICENSE.md](LICENSE.md).

## Credits

This project rests on work from OnionOS, ROCKNIX, JELOS, CoreELEC, LibreELEC, and the other open source projects in this tree.
