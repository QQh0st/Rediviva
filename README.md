# Rediviva
![Art Deco poster of a bitterroot flower](projects/Rediviva/packages/ui/onion-launcher/sources/branding/rediviva-art-deco.jpg)

Rediviva is a custom Linux firmware for Allwinner H700 handhelds with a 4:3 640×480 display. It is a full system image that can replace the Stock OS in whole. It can be used in the following Anbernic devices:
* RG35XX SP
* RG35XX Plus
* RG35XX H
* RG40XX V
* RG35XX Pro
* RG40XXH
* RG28XX
* RG35XX

Rediviva was made in collaboration with AI. It uses AI-generated music, artwork, and code, carefully guided and curated by Daniel Tappan, the maintainer.

The tree is a fork of [ROCKNIX](https://github.com/ROCKNIX/distribution). The interface takes its layout and navigation from [OnionOS](https://github.com/OnionUI/Onion), and the system underneath includes changes made for this H700 hardware.

## Flashing

The supported tool is [Rediviva Flasher](https://github.com/QQh0st/Rediviva-Flasher). Follow the [step-by-step flashing guide with pictures](https://github.com/QQh0st/Rediviva-Flasher/blob/main/docs/flashing.md). It covers the downloads, flashing, what to do if it didn't boot, and the first boot.

* Firmware images: https://github.com/QQh0st/Rediviva/releases
* Flasher releases: https://github.com/QQh0st/Rediviva-Flasher/releases

## Samba

Log in as `root` with the root password. Guest access is not supported.

Share names and how to turn Samba on are in the [SSH and Samba](https://github.com/QQh0st/Rediviva-Flasher/blob/main/docs/flashing.md#ssh-and-samba) section of the flashing guide.

## Name

Rediviva is named for *Lewisia rediviva*, the bitterroot. The plant has an edible root, it grows in rocky ground, and the species name means it comes back after drying out.

## Goal

* A full firmware image for 4:3 640×480 Allwinner H700 handhelds, with ROCKNIX as the base.
* An OnionOS-inspired launcher and game browser, laid out for 640×480.
* Fully themeable! Change the colors, fonts, icons, backgrounds, and menu music with a folder on the SD card. See [docs/theming.md](docs/theming.md).
* H700-specific fixes kept in the system under that interface.
* Performance optimizations and defaults that are made easier by targeting a single SoC.

## Theme

Default ships in every image. It uses a warm charcoal background, ivory text, and orchid pink and champagne gold accents. You can switch themes in Settings, Themes.

| Color | Hex | Use |
| --- | --- | --- |
| Charcoal | `#2B2A28` | Page background, and text on a pink or gold fill |
| Ivory | `#F4EBDD` | Main text |
| Orchid pink | `#E8A0CC` | Filled selection |
| Champagne gold | `#D8BC7E` | Secondary labels and fallback icons |

To make your own theme, see [docs/theming.md](docs/theming.md).

### Fonts

Default uses Roboto 3.015, static files, from `projects/Rediviva/packages/ui/onion-launcher/sources/themes/default/theme.json`. Roboto Medium is the title face. Roboto Regular is the list, hint, and system-grid face. The battery role also names Roboto Medium. The clock and the percent are drawn with the hint font, so that line is Roboto Regular on Default.

A theme can name these files without adding a copy. They are the only directories the font resolver searches outside the theme:

* Launcher fonts in `/usr/share/onion-launcher/fonts/`: `Roboto-Regular.ttf`, `Roboto-Medium.ttf`, `Roboto-Bold.ttf`, `Exo2-Bold.ttf`
* Noto Sans CJK Simplified Chinese 2.004: `NotoSansCJKsc-Regular.otf` in `/usr/share/fonts/truetype/noto-cjk/`
* Liberation fonts 2.1.5 in `/usr/share/fonts/liberation/`: `LiberationSans-Regular.ttf`, `LiberationSans-Bold.ttf`, `LiberationSans-Italic.ttf`, `LiberationSans-BoldItalic.ttf`, `LiberationSerif-Regular.ttf`, `LiberationSerif-Bold.ttf`, `LiberationSerif-Italic.ttf`, `LiberationSerif-BoldItalic.ttf`, `LiberationMono-Regular.ttf`, `LiberationMono-Bold.ttf`, `LiberationMono-Italic.ttf`, `LiberationMono-BoldItalic.ttf`

A missing or misspelled file name falls through to `Exo2-Bold.ttf`.

Details and how to add your own fonts: [docs/theming.md](docs/theming.md).

## License

The license index for this image is [LICENSE.md](LICENSE.md).

## Credits

This project rests on work from OnionOS, ROCKNIX, JELOS, CoreELEC, LibreELEC, and the other open source projects in this tree.

Header image: Rediviva Art Deco bitterroot, CC BY 4.0, AI-generated with Grok Imagine. License and provenance are in [LICENSE.md](LICENSE.md#art-deco-poster).
