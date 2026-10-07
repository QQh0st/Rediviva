# RG35XX Pro: ROMs, box art, themes, and saves

This is for the Anbernic RG35XX Pro running the ROCKNIX H700 image with the Onion-style launcher. TF1 is the OS card. The screen is 640×480.

The east button (printed A) confirms. The south button (printed B) goes back. Select toggles the icon grid and the text list.

## 1. Copy ROMs onto the card

Windows Explorer only shows the small boot partition labeled **ROCKNIX**. That partition holds the boot files. ROM folders are not there. Putting games on that partition does nothing useful.

The library lives under a `roms` folder. On the device that path is `/storage/roms`. Each system is one folder inside it. A system stays off the home screen until its folder contains at least one game.

| System | Folder | Extensions the list accepts |
| --- | --- | --- |
| Game Boy | `roms/gb` | `.gb` `.gbc` `.zip` `.7z` |
| Game Boy Color | `roms/gbc` | `.gb` `.gbc` `.zip` `.7z` |
| Game Boy Advance | `roms/gba` | `.gba` `.zip` `.7z` |
| NES / Famicom | `roms/nes` or `roms/famicom` | `.nes` `.unif` `.unf` `.zip` `.7z` |
| Super Nintendo | `roms/snes` | `.smc` `.sfc` `.fig` `.swc` `.zip` `.7z` |
| Super Famicom | `roms/sfc` | same as Super Nintendo |

The full list, including BIOS files, is the [ROCKNIX systems wiki](https://rocknix.org/systems/). BIOS files go in `roms/bios` (for example `gb_bios.bin`, `gbc_bios.bin`, `gba_bios.bin`).

A Game Boy folder looks like this:

```text
roms/gb/Tetris.gb
roms/gb/Dr. Mario.gb
roms/bios/gb_bios.bin
```

Subfolders are fine. The launcher will enter them. Leave `images`, `Imgs`, and `media` for artwork. Those names are skipped as game folders.

Power the handheld off before you pull a card. In Windows, use Eject before you unplug the reader.

### Windows, using the second slot (TF2)

This is the path that needs no extra software. TF2 is the right-hand slot.

1. Format a second card as **exFAT**. FAT32 also works, and it refuses files larger than 4 GB.
2. Power the handheld off, put that card in TF2, and boot once. ROCKNIX creates a `roms` folder and one folder per system.
3. Shut down, move the card to the PC, and open `roms`.
4. Copy each game into the matching folder (`gb`, `snes`, and so on).
5. Eject the card, put it back in TF2, and boot.

With TF2 in use, new files written by the device (saves included) land on that card.

### The OS card (TF1) on a Linux PC

The second partition is ext4 and the label is **STORAGE**. KDE Neon reads it directly. Open the STORAGE volume, then `games-internal/roms`, and copy games into the system folders. That directory is what the handheld shows as `/storage/roms` when TF2 is empty.

### The OS card from Windows 11

Windows cannot mount that ext4 partition by itself. Two ways around it:

**Copy over the network.** This image is a community build, so SSH and Windows file sharing start on their own. The login is `root` / `rocknix` unless you changed the root password.

Find the handheld's address in your router's client list. In File Explorer's address bar type:

```text
\\192.168.x.x\games-roms
```

That share is `/storage/roms`. Copy games into the system folders, then reboot the handheld so the home screen picks them up.

The same login works in WinSCP or with `scp` (port 22), which Windows 11 already includes.

**Mount STORAGE from WSL.** In an Administrator PowerShell window, `GET-CimInstance Win32_DiskDrive` shows the card's `\\.\PHYSICALDRIVE` number. Partition 2 is the one labeled STORAGE. Mount it, copy, then unmount:

```powershell
wsl --mount \\.\PHYSICALDRIVE2 --partition 2 --type ext4
```

```powershell
wsl --unmount \\.\PHYSICALDRIVE2
```

Replace the drive number with the one from your machine. Inside Ubuntu the card appears under `/mnt/wsl`. Copy into `games-internal/roms`. Unmount before you pull the card.

## 2. Box art

Art shows in the game list, on the right, while the list is in text mode. If a system opens as an icon grid, press Select once. The cover for the highlighted game appears beside the names.

The picture file is a `.png`, `.jpg`, or `.jpeg`. The name before the extension matches the ROM name. `Tetris.gb` pairs with `Tetris.png`.

Put the pictures in any of these folders inside the system folder. The launcher checks them in this order:

1. `images`
2. `Imgs` (the folder Onion uses)
3. `media/box2d`
4. `media/screenshot`
5. `media/boxart`

```text
roms/gb/Tetris.gb
roms/gb/images/Tetris.png
```

A `gamelist.xml` (or Onion's `miyoogamelist.xml`) in the same folder can supply a display name and a picture path. The launcher uses that when the file is present, and falls back to the folders above when it is not.

```xml
<gameList>
  <game>
    <path>./Tetris.gb</path>
    <name>Tetris DX</name>
    <image>./images/Tetris.png</image>
  </game>
</gameList>
```

A scraper that writes EmulationStation `gamelist.xml` files, such as [Skraper](https://www.skraper.net/), already matches this layout. An Onion card's `Imgs` folders and `miyoogamelist.xml` files can be copied across as they are.

Reboot after you add pictures so the list reads them.

## 3. Themes

A theme is a **folder**, not a zip left as a zip. Onion's own Theme Switcher unpacks a zip when you apply it. This launcher does not. Unzip on the computer first.

The folder has to contain `config.json`. Art lives in `skin/` and `icons/` next to it:

```text
roms/Themes/Super Pocket/config.json
roms/Themes/Super Pocket/skin/background.png
roms/Themes/Super Pocket/icons/gb.png
```

Copy that folder to either of these places:

- `roms/Themes/<name>` on the games card (the usual place)
- `/storage/.config/onion-launcher/themes/<name>` on the STORAGE partition

Boot, open **Themes**, highlight the name from `config.json`, and press the east button. Builtin and Dusk are already installed, so the list is never empty. Builtin is the purple list. Dusk is the same layout with a blue bar.

Themes drawn for 640×480 fit this panel. That is the Miyoo Mini / Mini Plus size used by the [Onion theme repository](https://github.com/OnionUI/Themes). Download a theme from that repo, unzip it, and copy the inner folder (the one that holds `config.json`) into `roms/Themes`.

Two details that change how a theme looks here:

- Home icons for a few systems use Onion's names. Super Nintendo art is `icons/sfc.png`, NES is `icons/fc.png`, Mega Drive is `icons/md.png`, and PlayStation is `icons/ps.png`.
- Many themes point their fonts at `/mnt/SDCARD/miyoo/app/`, which does not exist on this handheld. The text then uses the built-in Exo 2 font. Backgrounds, icons, and the highlight color still come from the theme.

## 4. Back up saves

Shut the game down from its own menu before you pull the card or copy files, so the save has been written.

RetroArch keeps two different kinds of progress:

| What | Where | Typical names |
| --- | --- | --- |
| In-game save (the cartridge battery) | Next to the ROM | `Tetris.srm`, sometimes `.sav`, `.rtc`, or `.eep` |
| Save state | `roms/savestates/<system>/` | `Tetris.state`, `Tetris.state1`, … |

A Game Boy save sitting beside the ROM:

```text
roms/gb/Tetris.gb
roms/gb/Tetris.srm
roms/savestates/gb/Tetris.state
```

PSP is the exception worth knowing. Its memory-stick saves are under `roms/psp/PSP/SAVEDATA`, and PPSSPP states are under `roms/savestates/psp/ppsspp-sa`.

Use the same access as for ROMs:

- TF2 exFAT card: copy in Windows Explorer.
- Network: open `\\<ip>\games-roms` and copy `savestates` plus the `.srm` files next to the games.
- STORAGE partition on Linux or WSL: the same folders under `games-internal/roms`.

Copy them into a dated folder on the computer, for example `rg35xx-saves-2026-10-07`. The `.srm` files are the ones that matter most. States are larger and tied to the emulator core that wrote them.

These are not game saves, but they are worth keeping with the backup:

- `roms/bios` if you added BIOS files
- `/storage/.config/onion-launcher/recentlist.json` and `favourite.json` (recents and favorites)

Eject the card, or finish the network copy, before you boot again.
