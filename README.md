# Rediviva

Rediviva is a custom Linux firmware for Allwinner H700 handhelds with a 4:3 640×480 display. It is the system image, not only a launcher.

The tree is a fork of [ROCKNIX](https://github.com/ROCKNIX/distribution). The interface takes its layout and navigation from [OnionOS](https://github.com/OnionUI/Onion), and the system underneath includes changes made for this H700 hardware. The handheld this work is confirmed on is the Anbernic RG35XX Pro. The tree still builds the other 640×480 H700 models ROCKNIX lists, but this README does not claim those have been tested, and it does not call this a release.

## Name

Rediviva is named for *Lewisia rediviva*, the bitterroot. The plant has an edible root, it grows in rocky ground, and the species name means it comes back after drying out. The firmware starts from ROCKNIX and is aimed at that kind of handheld.

## Goal

* A full firmware image for 4:3 640×480 Allwinner H700 handhelds, with ROCKNIX as the base.
* An OnionOS-inspired launcher and game browser, laid out for 640×480.
* H700-specific fixes kept in the system under that interface.
* The confirmed device for this work is the RG35XX Pro.

## Default theme

The built-in theme is **Default** (`theme.json` under `projects/ROCKNIX/packages/ui/onion-launcher/sources/themes/default/`). It installs to `/usr/share/onion-launcher/themes/default/`. Colors:

| Role | sRGB | Use |
| --- | --- | --- |
| Charcoal | `#2B2A28` | Page background, and text on a pink or gold fill |
| Ivory | `#F4EBDD` | Main text |
| Orchid pink | `#E8A0CC` | Filled selection |
| Champagne gold | `#D8BC7E` | Secondary labels, fallback icons, and the progress outline |

Ivory, pink, and gold against charcoal are 12.14:1, 7.05:1, and 7.79:1. Text on a pink or gold fill is charcoal. A solid selection is the filled shape plus a bar and an edge, not a color change by itself. Menus clear to solid charcoal. Text is not drawn over artwork.

A folder you add under the theme paths is left alone. Applying a theme writes its directory to `/storage/.config/onion-launcher/current-theme` and does not rewrite the theme files. A saved path that still points at the retired Builtin or Dusk directories falls back to Default.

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

The same files live in `projects/ROCKNIX/packages/ui/onion-launcher/sources/fonts/`. Roboto is version 3.015 (`Version 3.015; 2026` in the name table). The copyright line is `Copyright 2011 The Roboto Project Authors (https://github.com/googlefonts/roboto-classic)`. The binaries are `hinted/static/Roboto-Regular.ttf`, `Roboto-Medium.ttf`, and `Roboto-Bold.ttf` from the v3.015 zip at `https://github.com/googlefonts/roboto-3-classic/releases/download/v3.015/Roboto_v3.015.zip`, source commit `91d5d3e5b81efa04a77925cc609fdcdd7ee663d1` (the commit named in `google/fonts` `ofl/roboto/METADATA.pb`). `Roboto-OFL.txt` is the SIL Open Font License 1.1 from that commit. It matches `https://raw.githubusercontent.com/google/fonts/main/ofl/roboto/OFL.txt`.

Exo 2 Bold stays installed. It is a font, not a theme. Themes that name `Exo2-Bold.ttf` still resolve, and it is the fallback when a named face is missing.

## Artwork

The approved Art Deco picture of the bitterroot was not in this workspace. The paths checked were `/workspace/rediviva-art-deco-approved.jpg` and `/home/workdir/attachments/image.jpg`. The file was not redrawn, and it is not in the tree or the image. When the original bytes are available they belong at `projects/ROCKNIX/packages/ui/onion-launcher/sources/branding/rediviva-art-deco.jpg` and would install to `/usr/share/onion-launcher/branding/rediviva-art-deco.jpg`. That path is branding only. It is not a menu background and not a boot splash. The picture is an approved original AI-generated image; the file was missing here, so no generator name or embedded metadata could be read from it.

## Licenses

Rediviva is a fork of [ROCKNIX](https://github.com/ROCKNIX/distribution), which is a fork of [JELOS](https://github.com/JustEnoughLinuxOS/distribution/). Upstream licenses still apply.

You are free to:

- Share: copy and redistribute the material in any medium or format
- Adapt: remix, transform, and build upon the material

Under the following terms:

- Attribution: You must give appropriate credit, provide a link to the license, and indicate if changes were made. You may do so in any reasonable manner, but not in any way that suggests the licensor endorses you or your use.
- NonCommercial: You may not use the material for commercial purposes.
- ShareAlike: If you remix, transform, or build upon the material, you must distribute your contributions under the same license as the original.

### Software

Copyright (C) 2024-present [ROCKNIX](https://github.com/ROCKNIX)

Original software and scripts developed by ROCKNIX are licensed under the terms of the [GNU GPL Version 2](https://choosealicense.com/licenses/gpl-2.0/). The full license can be found in this project's licenses folder.

### Bundled Works

All other software is provided under each component's respective license. These licenses can be found in the software sources or in this project's licenses folder. Modifications to bundled software and scripts by the JELOS team are licensed under the terms of the software being modified.

## Credits

This project rests on work from OnionOS, ROCKNIX, JELOS, CoreELEC, LibreELEC, and the other open source projects in this tree.
