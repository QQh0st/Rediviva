# Rediviva
![Art Deco poster of a bitterroot flower](projects/Rediviva/packages/ui/onion-launcher/sources/branding/rediviva-art-deco.jpg)

Rediviva is a custom Linux firmware for Allwinner H700 handhelds with a 4:3 640×480 display. It is a full system image that can replace the Stock OS in whole.

* True sleep with instant wake, including RG35XX SP lid close and open. Before sleep, a running RetroArch game is saved to a save state. The next launch of that game resumes from it when autosave is on, which is the default.
* OnionOS-style launcher with Recents and save-state previews.
* Uses your existing `gamelist.xml`, with no re-scraping.
* Theme Creator: build your own theme right on the handheld.
* System Upgrade on the device, under Settings, System.
* Hotkeys: [docs/hotkeys.md](docs/hotkeys.md).
* User guide: [docs/user-guide.md](docs/user-guide.md).

The tree is a fork of [ROCKNIX](https://github.com/ROCKNIX/distribution). The interface takes its layout and navigation from [OnionOS](https://github.com/OnionUI/Onion), and the system underneath includes changes made for this H700 hardware.

## Demo

Watch the [Rediviva v0.1.0 Demo: OnionOS-Style CFW for Anbernic RG35XX & RG40XX (H700)](https://youtu.be/jaALbLwtB9A) on YouTube.

## Supported devices

| Device | Status |
| --- | --- |
| RG35XX Pro | Tested (DDR4) |
| RG35XX SP | Tested (LPDDR3) |
| RG40XX V | Tested (DDR3) |
| RG35XX Plus | Targeted, not yet confirmed |
| RG35XX H | Targeted, not yet confirmed |
| RG35XX (2024) | Targeted, not yet confirmed |
| RG40XX H | Targeted, not yet confirmed |
| RG28XX | Targeted, not yet confirmed |

The three tested models cover all three RAM variants and hardware features in this family. The other five models are built into the same image and expected to work, though they have not been confirmed on hardware yet.

## Before you flash

* Use Rediviva Flasher (Windows x64, or the Linux x64 AppImage) to make your card. It writes the device tree and, on LPDDR3/DDR3 models, the right bootloader, so plain image writers like balenaEtcher or Raspberry Pi Imager won't make a bootable card. Advanced users can follow the [manual flashing guide](https://github.com/QQh0st/Rediviva-Flasher/blob/main/docs/manual-flashing.md) instead.
* The Windows build isn't code signed yet, so SmartScreen may warn the first time. Choose More info, then Run anyway.
* Choose the model printed on the case for the pairs software can't tell apart (RG35XX Pro / RG35XX H, RG40XX V / RG40XX H, RG28XX / RG35XX Plus).
* No in-place upgrade from ROCKNIX. Reflash and copy your files back.
* Flash a spare microSD card. Your stock card is untouched, so you can switch back by swapping cards.
* Known issues for each version are in the [release notes](https://github.com/QQh0st/Rediviva/releases).

## Flashing

The supported tool is [Rediviva Flasher](https://github.com/QQh0st/Rediviva-Flasher). Follow the [step-by-step flashing guide with pictures](https://github.com/QQh0st/Rediviva-Flasher/blob/main/docs/flashing.md). It covers the downloads, flashing, what to do if it didn't boot, and the first boot.

* Firmware images: https://github.com/QQh0st/Rediviva/releases
* Flasher releases: https://github.com/QQh0st/Rediviva-Flasher/releases

### Updating

To update without reflashing, open Settings, System, System Upgrade. Check for upgrade, then Download & stage upgrade. The handheld reboots to install.

You can also copy the update `.tar` from the releases page into `/storage/.update/` and reboot. The file name starts with `Rediviva`.

## Your games

Rediviva uses the same ROM folder layout as EmulationStation: a `roms` folder with one folder per system. If your card came from another EmulationStation-based firmware, such as ROCKNIX or Batocera, put it in the TF2 slot and your games show up as they are. Games lists a system only when that folder contains a game. If nothing is copied yet, Games shows how to copy files over USB, Samba, SSH, or a card reader.

* Box art, names, ratings, and descriptions come from your existing `gamelist.xml`. There is no need to scrape again.
* Onion-style `miyoogamelist.xml` files are read too, when there is no `gamelist.xml`.
* Rediviva only reads these lists. It never rewrites them or adds its own tags, so you can move the card back to your other device at any time.

Details on which fields are used: [gamelist.md](projects/Rediviva/packages/ui/onion-launcher/docs/gamelist.md).

## Hotkeys

A is the east button. B is the south button. Hold M, then press the other button.

| Buttons | Action |
| --- | --- |
| M + X | Open the in-game menu |
| M + Start, twice within 3 seconds | Exit a game |
| M + R1 | Save state |
| M + L1 | Load state |
| M + Volume + / Volume - | Brightness |
| Menu + Select + Start | Force-quit the running game or tool |

The full list is in [docs/hotkeys.md](docs/hotkeys.md).

## Theme

Open Settings, Create Theme, directly below Themes. Pick a background, accent colors, font, and text size. Hide the battery, clock, or Wi-Fi indicators. Preview live, then save it as your own theme. Colors are filtered for readable contrast, and custom hex colors are allowed.

Artists who want full control of icons, backgrounds, menu music, and layout can use [docs/theming.md](docs/theming.md).

Default ships in every image. It uses a warm charcoal background, ivory text, and orchid pink and champagne gold accents. You can switch themes in Settings, Themes.

| Color | Hex | Use |
| --- | --- | --- |
| Charcoal | `#2B2A28` | Page background, and text on a pink or gold fill |
| Ivory | `#F4EBDD` | Main text |
| Orchid pink | `#E8A0CC` | Filled selection |
| Champagne gold | `#D8BC7E` | Secondary labels and fallback icons |

## Samba

Log in as `root` with the root password. Guest access is not supported.

Share names and how to turn Samba on are in the [SSH and Samba](https://github.com/QQh0st/Rediviva-Flasher/blob/main/docs/flashing.md#ssh-and-samba) section of the flashing guide.

## Getting help

Open an issue at https://github.com/QQh0st/Rediviva/issues and include your model and Rediviva version. The version is shown in Settings, System, About.

## Goal

* A full firmware image for 4:3 640×480 Allwinner H700 handhelds, with ROCKNIX as the base.
* An OnionOS-inspired launcher and game browser, laid out for 640×480.
* Bring your own card. Rediviva uses EmulationStation-style ROM folders and reads your existing `gamelist.xml`, so a card set up on another EmulationStation-based firmware works in TF2 as is, with no re-scraping or renaming.
* Fully themeable! Use Theme Creator on the device, or change the colors, fonts, icons, backgrounds, and menu music with a folder on the SD card. See [docs/theming.md](docs/theming.md).
* H700-specific fixes kept in the system under that interface.
* Performance optimizations and defaults that are made easier by targeting a single SoC.

## Name

Rediviva is named for *Lewisia rediviva*, the bitterroot. The plant has an edible root, it grows in rocky ground, and the species name means it comes back after drying out.

## License

The license index for this image is [LICENSE.md](LICENSE.md).

## Credits

This project rests on work from OnionOS, ROCKNIX, JELOS, CoreELEC, LibreELEC, and the other open source projects in this tree.

Rediviva was made in collaboration with AI. It uses AI-generated music, artwork, and code, carefully guided and curated by the maintainer.

Header image: Rediviva Art Deco bitterroot, CC BY 4.0, AI-generated with Grok Imagine. License and provenance are in [LICENSE.md](LICENSE.md#art-deco-poster).
