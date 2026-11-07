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

The built-in theme is **Default**. A fresh image installs it at `/usr/share/onion-launcher/themes/default/` and opens it when no theme has been saved. The palette, Roboto face names, and 42 settings icons are the Rediviva set Daniel checked on hardware. Home and console screens use the launcher's drawn glyphs. There is no background picture and no font file inside the theme. Colors:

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

The same files live in `projects/ROCKNIX/packages/ui/onion-launcher/sources/fonts/`. Roboto is version 3.015 (`Version 3.015; 2026` in the name table). The copyright line is `Copyright 2011 The Roboto Project Authors (https://github.com/googlefonts/roboto-classic)`. The binaries are `hinted/static/Roboto-Regular.ttf`, `Roboto-Medium.ttf`, and `Roboto-Bold.ttf` from the v3.015 zip at `https://github.com/googlefonts/roboto-3-classic/releases/download/v3.015/Roboto_v3.015.zip`, source commit `91d5d3e5b81efa04a77925cc609fdcdd7ee663d1` (the commit named in `google/fonts` `ofl/roboto/METADATA.pb`). `Roboto-OFL.txt` is the SIL Open Font License 1.1 from that commit. It matches `https://raw.githubusercontent.com/google/fonts/main/ofl/roboto/OFL.txt`.

Exo 2 Bold stays installed. It is a font, not a theme. Themes that name `Exo2-Bold.ttf` still resolve, and it is the fallback when a named face is missing.

## Artwork

![Art Deco bitterroot](projects/ROCKNIX/packages/ui/onion-launcher/sources/branding/rediviva-art-deco.jpg)

The picture is the approved original JPEG of an Art Deco bitterroot (*Lewisia rediviva*). The file in the tree is that JPEG, copied byte for byte: 1152×864, 275754 bytes, SHA256 `5e2554ecfeecd3e81059e3fb05ba29d02a43066bb42409fa14bc3cc2ec7912f2`. It was not redrawn or recompressed.

The JPEG embeds a C2PA manifest. That manifest records the image as created by Grok Imagine, with digital source type trained algorithmic media (`http://cv.iptc.org/newscodes/digitalsourcetype/trainedAlgorithmicMedia`). The author organization in the manifest is SpaceXAI. The claim generator is Grok Imagine 0.0.0 with c2pa_rs 0.76.2. The signature certificate subject is xAI Grok Imagine, and the certificate is a self-signed ephemeral certificate marked for local use, not a public certificate authority. The same notes are in `projects/ROCKNIX/packages/ui/onion-launcher/sources/branding/PROVENANCE.txt`.

Repository path: `projects/ROCKNIX/packages/ui/onion-launcher/sources/branding/rediviva-art-deco.jpg`. Installed path: `/usr/share/onion-launcher/branding/rediviva-art-deco.jpg`. It is branding only. Menus still clear to solid charcoal, and text is not drawn over this picture. It is not a boot splash.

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
