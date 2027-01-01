# Rediviva user guide

This is for the supported 640x480 Allwinner H700 handhelds running the Rediviva image with the Onion-style launcher. The model list is in the README. TF1 is the OS card. The screen is 640x480.

Writing the image onto the card is covered in the [step-by-step flashing guide](https://github.com/QQh0st/Rediviva-Flasher/blob/main/docs/flashing.md). This page starts after the image is on the card.

The east button (printed A) confirms. The south button (printed B) goes back. On the home screen the d-pad moves across Recents, Favorites, Games, and Settings. Game lists stay in the text layout.

## 1. Copy ROMs onto the card

Windows Explorer only shows the small boot partition labeled **REDIVIVA**. That partition holds the boot files. ROM folders are not there. Putting games on that partition does nothing useful.

The library lives under a `roms` folder. On the device that path is `/storage/roms`. Each system is one folder inside it. The home screen is four icons: Recents, Favorites, Games, and Settings. Systems such as Game Boy Color are inside Games.

A system stays out of that list until its folder contains at least one game. An empty subdirectory does not count. Games rescans each time it opens.

If no system has games, Games shows a short guide instead of tiles:

- Copy games into the system folders under roms (for example roms/gb or roms/snes).
- Use USB (MTP) from Settings, Device, Services.
- Turn on Samba or SSH there.
- Copy files with a microSD card reader.

If any systems are hidden, the guide also points to Settings, System, Hidden Systems.

| System | Folder | Extensions the list accepts |
| --- | --- | --- |
| Game Boy | `roms/gb` | `.gb` `.gbc` `.zip` `.7z` |
| Game Boy Color | `roms/gbc` | `.gb` `.gbc` `.zip` `.7z` |
| Game Boy Advance | `roms/gba` | `.gba` `.zip` `.7z` |
| NES / Famicom | `roms/nes` or `roms/famicom` | `.nes` `.unif` `.unf` `.zip` `.7z` |
| Super Nintendo | `roms/snes` | `.smc` `.sfc` `.fig` `.swc` `.zip` `.7z` |
| Super Famicom | `roms/sfc` | same as Super Nintendo |

BIOS files go in `roms/bios` (for example `gb_bios.bin`, `gbc_bios.bin`, `gba_bios.bin`).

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
2. Power the handheld off, put that card in TF2, and boot once. Rediviva creates a `roms` folder and one folder per remaining system. Dropped systems and hack folders are not created. Folders already on the card are left in place.
3. Shut down, move the card to the PC, and open `roms`.
4. Copy each game into the matching folder (`gb`, `snes`, and so on).
5. Eject the card, put it back in TF2, and boot.

With TF2 in use, new files written by the device (saves included) land on that card.

### The OS card (TF1) on a Linux PC

The second partition is ext4 and the label is **STORAGE**. KDE Neon reads it directly. Open the STORAGE volume, then `games-internal/roms`, and copy games into the system folders. That directory is what the handheld shows as `/storage/roms` when TF2 is empty.

### The OS card from Windows 11

Windows cannot mount that ext4 partition by itself. Two ways around it:

**Copy over the network.** SSH and Windows file sharing are off on a fresh flash. Turn them on under Settings, then Services. The login is `root` / `Rediviva` unless you changed the root password.

Find the handheld's address in your router's client list. In File Explorer's address bar type:

```text
\\192.168.x.x\games-roms
```

That share is `/storage/roms`. Copy games into the system folders, then open Games on the handheld. New files show up the next time that list is opened.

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

Art shows on the right of a console list, and on Recents and Favorites. The frame is the theme's `skin/preview-bg.png`. The cover for the highlighted game appears beside the names.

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

Open the system again after you add pictures so the list reads them.

## 3. Themes

Themes live in **Settings**, after Sleep timer. A theme is a **folder**, not a zip left as a zip. Onion's own Theme Switcher unpacks a zip when you apply it. This launcher does not. Unzip on the computer first.

The folder has to contain `theme.json` (native format). Art lives in `icons/` and `backgrounds/` next to it. Put theme fonts in `fonts/` and name them by basename in `theme.json`. See [docs/theming.md](theming.md).

```text
games-internal/roms/themes/Super Pocket/theme.json
games-internal/roms/Themes/Super Pocket/skin/background.png
games-internal/roms/Themes/Super Pocket/icons/gb.png
```

`Themes` and `themes` are both accepted. Copy the folder to one of these:

- `games-internal/roms/Themes/<name>` on the STORAGE partition (the usual place when TF2 is empty)
- `roms/Themes/<name>` on the TF2 card
- `/storage/.config/onion-launcher/themes/<name>`

The folder Dolphin shows as `STORAGE/roms` is not the folder the handheld reads. At boot, Rediviva covers `/storage/roms` with `games-internal/roms` (or with the TF2 card). A theme copied straight into `STORAGE/roms/Themes` sits underneath that cover, so Settings never sees it. Move those folders into `games-internal/roms/Themes`.

Open **Settings**, then **Themes**, highlight the name from `theme.json`, and press the east button. **Default** is already installed under `/usr/share/onion-launcher/themes/default` on a fresh image, including its settings icons, so the list is never empty. Applying a theme returns to Settings. A theme you already chose stays selected after an upgrade. Default is what opens when that choice is missing.

### Settings

Settings starts with Shutdown, then Brightness, Menu Sound, Wi-Fi, Bluetooth, Themes, Device, and System.

Left and right change Brightness and Menu Sound. Brightness is twenty steps, shown as `04/20`, and the backlight changes as soon as the number does. The step is stored as `backlight.level`. The M + Volume hotkey uses those same steps.

Menu sound is `10/20` by default and stored as `audio.menu`. It loops `sound/bgm.mp3` from the current theme folder (`bgm.mp3` in the theme folder works too). 0 is silent. The track stops while a game or tool is open and starts again when the menu returns.

Device opens Sleep Timer, Rumble, Stick LEDs on boards that have them, Audio Output, Clock, Services, Restart, File Manager, and Remove ._ Files.

Sleep timer steps through Off, 1, 2, 5, 10, 15, and 30 minutes, stored as `system.sleep.minutes`. The default is 5 min. While the menu is on screen, the backlight turns off after that long with no button press. The next button turns it back on. The handheld stays awake.

File Manager and Remove ._ Files run those module scripts and do not go into Recents. File Manager uses the same A and B buttons as the launcher: the east button confirms, and the south button goes back.

### System

System opens System Upgrade and About.

About lists the installed version, build date, short build id, branch, device model, DDR type, total memory, SD Card 1, SD Card 2 when that card is mounted, Wi-Fi address, battery, kernel, and uptime. The rows are read-only. Left and Right turn a page, the same way the Clock time zone list does. The footer is B Back and Left/Right Page Up/Down. B returns to System with About selected.

### Hidden systems

Naomi, Atomiswave, PSP Minis, Nintendo 64 Disk Drive, and Nintendo DSiWare start hidden. Screenshots stays hidden. Hack folders such as `roms/gbh` and `roms/snesh` stay on the card and stay off Games. A system whose emulator or core is missing from the image also stays off Games.

While any hideable system is hidden, System shows Hidden Systems under About. That list names the hidden systems. Choosing one shows it again. B returns to System with Hidden Systems selected.

### Games

Games lists the systems that have games and a present emulator, plus ScummVM, Ports, and PICO-8. PC Engine CD uses `icons/pcecd.png`. TurboGrafx-CD uses that same picture and the short name TG-CD. WonderSwan and WonderSwan Color, SNES and Super Famicom, NES and Famicom, Genesis and Mega Drive, and the other paired systems keep distinct short names.

### What runs well

The level is the typical experience on these handhelds, and individual games vary (for example, demanding 3D games on N64 or Dreamcast can struggle while others run well).

| Level | Systems |
| --- | --- |
| Great | Atari 2600, Coleco, Intellivision, NES, Famicom, Master System, Atari 7800, PC Engine, TG-16, Genesis, Mega Drive, Mega Drive JP, SNES, Super Famicom, SNES MSU-1, GB, GBC, Lynx, Game Gear, NG Pocket, NG Pocket Color, PS, GBA, GBA Video, Sega 32X, Sega CD, Mega CD, PC Engine CD, TG-CD, SuperGrafx, FDS, SG-1000, Satellaview, SuFami, WonderSwan, WonderSwan Color, Poke Mini, Supervision, Mega Duck |
| Good | NDS, N64, Dreamcast |
| Rough | PSP, Saturn |

### Ports

Ports keeps PortMaster.sh at the top of the list and does not show the PortMaster folder. That row uses the ship wheel icon.

After storage is mounted, a boot script creates `roms/ports` when it is missing and writes `PortMaster.sh` when that file is missing, unless Ports is hidden. The script writes through `/storage/roms`. With one card that path is the bind of `games-internal/roms`. With two cards it is TF2, or the merged overlay of both cards.

Hide Ports sits at the bottom of Ports.

### ScummVM

ScummVM keeps Scan ScummVM Games at the top and Hide ScummVM at the bottom. Scan runs the existing scan script, then the launcher rebuilds the ScummVM list.

### iDtech

iDtech keeps Scan id Tech Games at the top of that list. Scan runs `generate-idtech.sh`, then the launcher rebuilds the iDtech list without restarting. The scan no longer extracts the bundled Doom shareware. Copy a WAD into `roms/idtech` and scan again.

### PICO-8

Hide PICO-8 sits at the bottom of PICO-8.

### Hiding a system

Hiding a system writes the matching `launcher.hide.<id>=1` line in `/storage/.config/system/configs/system.cfg` and returns to Games. An explicit `launcher.hide.naomi=0` (or the same key for Atomiswave, PSP Minis, N64 Disk Drive, or DSiWare) overrides the default hide. It does not delete or move any files, and it does not ask for confirmation.

Games, Recents, and Favorites skip a hidden system. While Ports is hidden, the boot script does not recreate PortMaster.sh. While PICO-8 is hidden, the PICO-8 boot script does not create Splore.png.

### Wi-Fi

**WIFI** sits under Brightness. Opening it shows the cached list, with no scan until Search for Wi-Fi Networks.

The connected network is first and indented, with a Connected badge. Every other saved network has a Saved badge in the same color. The east button on a saved network switches to it without asking for a password. The east button on the connected network opens Network Details.

A new network asks for a password on the keypad, and Back leaves that keypad without connecting. The password goes to `wifictl` on standard input and is cleared after the call. The result screen says Connected, Failed, or No Wi-Fi Adapter, and does not show helper output.

Y on a saved or connected row forgets that network. The footer is A Select and B Back. A saved or connected row also shows Y Forget.

Three rows at the bottom start a netplay host, join a netplay link, or stop that link. The header icon is filled when the radio link is up. If no adapter is present, the list says No Wi-Fi Adapter.

### Bluetooth

**Bluetooth** is the next settings row. Enable Bluetooth and Disable Bluetooth turn the radio on and off. Bluetooth Details lists the adapter, its address, and whether the pairing agent is running. Scan for Devices looks for devices that are not already paired, and it leaves the radio off when Bluetooth is disabled.

Device rows are indented. The type is written next to the name: Controller, Audio, or Device. A connected device has a Connected badge. A paired device has a Saved badge.

The east button pairs a new device, connects a saved one, or opens Device Details when the device is already connected. X disconnects a connected row. Y forgets a saved or connected row.

The footer on a connected row is A Details, B Back, X Disconnect, and Y Forget. A saved row is A Connect, B Back, and Y Forget. A new row is A Pair and B Back. An empty list says to use Scan for Devices.

Each action shows a progress screen, then a result in a sentence. Pairing Failed asks you to put the device in pairing mode. Timed Out, No Bluetooth Adapter, and Bluetooth Could Not Start each have their own screen. A headset that connects but never appears as an output says Paired, but audio did not start. Disconnecting a headset says Audio returned to speaker when the speaker takes over. Menu sound and the volume keys follow the output that is playing.

### Audio Output

**Audio Output** is on the Device menu. It lists the speaker, the headphone jack, and a connected headset. The one that is playing has an Active badge. The east button switches to the highlighted output. Menu sound stays on the Settings list because that row is the menu-track volume, not the choice of output. Back returns to Device.

### Services

**Services** is on the Device menu. SSH, Samba, Syncthing, and Web Server each show Enabled in green or Disabled in red. The east button (printed A) toggles the highlighted service, and Back returns to Device.

That toggle is stored with `set_setting` in `/storage/.config/system/configs/system.cfg`, so it is still there after a reboot, and the service starts or stops right away. SSH, Samba, Syncthing, and the web server are off until you enable them.

Under those four rows, Generate New Password runs `setrootpass` and replaces the root password. The next row, Root Password, cannot be selected. It shows the current root password, taken from `root.password`, or Not Set when that value is empty.

Brightness, menu sound, and the sleep timer are stored in that same file. Wi-Fi stays in its own menu.

### Theme packs and layout

Themes drawn for 640x480 fit this panel. Onion theme packs can be **remixed** into the native layout (add `theme.json`, move fonts into `fonts/`, rename skin art into `backgrounds/`). A ready remix of CyberOnion Atomic ships as `CyberOnion-theme.zip`. Raw Onion folders that only have `config.json` are not listed.

The home screen uses the theme's own menu art when the pack includes `icons/ic-game-n.png`. Icons stay at their real size, in Onion's four slots, and the highlighted item is the `-f` picture rather than a solid bar. `backgrounds/topbar.png` (from `assets.topbar`) is drawn behind the home icons when present. The battery percent uses the title font and sits inside the power icon, beside the CELL mark and under the charge bars.

Games uses the same kind of layout when the theme has console art such as `icons/gb.png`. The pictures stay at their real size, four columns by two rows. Labels use the grid font and Onion's short names (GB, NES, Genesis, NG Pocket). The highlighted console keeps that picture. Corner brackets and the caption use the theme highlight, so the focus is a shape as well as a color. A theme may still supply `icons/sel/<name>.png` or `<name>-f.png` and that picture is used. The title uses the title font and sits on the battery's line. The footer uses the hint font for `A Select` and `B Back`, plus the page, such as `1/2`. There is no Search entry. A name that is wider than its column, such as Master System, is drawn a step smaller so the whole word stays visible.

Recents, Favorites, Settings, and a console's game list use that same header when the theme has `skin/bg-list-s.png`. The title is centered in the title font. The rows use the list font. The highlighted row is `bg-list-s.png` at its real size. Names leave off the file extension, so `Atomic Punk (USA).gb` is shown as `Atomic Punk (USA)`. A name from `gamelist.xml` is kept as written. The footer is the theme's SELECT and BACK bar, and the counter is the highlighted game, such as `1/59`.

On a game list the footer is A Select, B Back, Y Favorite, X Info, and Left/Right Page Up/Down. On Favorites the footer also shows Y Favorite and X Info. X opens that game's info screen (name, system, art, rating, date, and the rest of the EmulationStation fields). B returns to the same row. X does nothing on a folder. The rating above the footer, and the fields Rediviva reads, are in [gamelist.md](../projects/Rediviva/packages/ui/onion-launcher/docs/gamelist.md).

Two details that change how a theme looks here:

- Title, list, hint, battery, and grid each use the face named in `theme.json` (`fonts.<role>.file`). A theme that omits the bold flag still gets a bold list. Default names Roboto Regular for list, hint, and grid, and Roboto Medium for the title and battery, with bold left off. Fonts resolve from the theme `fonts/` folder, then `/usr/share/onion-launcher/fonts/` (Roboto and Exo 2 Bold), then Rediviva system fonts (Liberation / Noto CJK). Absolute Miyoo paths are not used.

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

PSP is the exception worth knowing. Standalone PPSSPP keeps the memory stick under `/storage/.config/ppsspp`. In-game saves are in `PSP/SAVEDATA` there, and save states are in `PSP/PPSSPP_STATE`. Dreamcast, Naomi, and Atomiswave launch standalone Flycast, which keeps its own files under `/storage/.config/flycast`. N64 and N64DD launch standalone arqN64.

Use the same access as for ROMs:

- TF2 exFAT card: copy in Windows Explorer.
- Network: open `\\<ip>\games-roms` and copy `savestates` plus the `.srm` files next to the games.
- STORAGE partition on Linux or WSL: the same folders under `games-internal/roms`.

Copy them into a dated folder on the computer, for example `rg35xx-saves-2026-10-07`. The `.srm` files are the ones that matter most. States are larger and tied to the emulator core that wrote them.

These are not game saves, but they are worth keeping with the backup:

- `roms/bios` if you added BIOS files
- `/storage/.config/onion-launcher/recentlist.json` and `favourite.json` (recents and favorites)

Eject the card, or finish the network copy, before you boot again.
