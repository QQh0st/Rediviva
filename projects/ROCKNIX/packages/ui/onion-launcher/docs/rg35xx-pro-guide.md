# RG35XX Pro: ROMs, box art, themes, and saves

This is for the Anbernic RG35XX Pro running the ROCKNIX H700 image with the Onion-style launcher. TF1 is the OS card. The screen is 640×480.

The east button (printed A) confirms. The south button (printed B) goes back. On the home screen the d-pad moves across Recents, Favorites, Games, and Settings. Game lists stay in the text layout.

## 1. Copy ROMs onto the card

Windows Explorer only shows the small boot partition labeled **ROCKNIX**. That partition holds the boot files. ROM folders are not there. Putting games on that partition does nothing useful.

The library lives under a `roms` folder. On the device that path is `/storage/roms`. Each system is one folder inside it. The home screen is four icons: Recents, Favorites, Games, and Settings. Systems such as Game Boy Color are inside Games. A system stays out of that list until its folder contains at least one game.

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

The folder has to contain `config.json`. Art lives in `skin/` and `icons/` next to it. Fonts sitting next to `config.json` are used as they are.

```text
games-internal/roms/Themes/Super Pocket/config.json
games-internal/roms/Themes/Super Pocket/skin/background.png
games-internal/roms/Themes/Super Pocket/icons/gb.png
```

`Themes` and `themes` are both accepted. Copy the folder to one of these:

- `games-internal/roms/Themes/<name>` on the STORAGE partition (the usual place when TF2 is empty)
- `roms/Themes/<name>` on the TF2 card
- `/storage/.config/onion-launcher/themes/<name>`

The folder Dolphin shows as `STORAGE/roms` is not the folder the handheld reads. At boot, ROCKNIX covers `/storage/roms` with `games-internal/roms` (or with the TF2 card). A theme copied straight into `STORAGE/roms/Themes` sits underneath that cover, so Settings never sees it. Move those folders into `games-internal/roms/Themes`.

Open **Settings**, then **Themes**, highlight the name from `config.json`, and press the east button. Builtin and Dusk are already installed, so the list is never empty. Builtin is the purple list. Dusk is the same layout with a blue bar. Applying a theme returns to Settings.

Settings starts with Shutdown and Restart, then Brightness, WIFI, Menu sound, and Sleep timer. Left and right change those three. Brightness is ten steps, shown as `04/10`, and the backlight changes as soon as the number does. The step is stored as `backlight.level`. Menu sound is `10/20` by default and stored as `audio.menu`. It loops `sound/bgm.mp3` from the current theme folder (`bgm.mp3` in the theme folder works too). 0 is silent. The track stops while a game or tool is open and starts again when the menu returns. Sleep timer steps through Off, 1, 2, 5, 10, 15, and 30 minutes, stored as `system.sleep.minutes`. The default is 5 min. While the menu is on screen, the backlight turns off after that long with no button press. The next button turns it back on. The handheld stays awake. Themes, Bluetooth, and Services follow those rows. The tool scripts come after Services: Start RetroArch, Start ScummVM, PortMaster, File Manager, RCLONE Backup, RClone Restore, Mount NFS, Remove ._ Files, Scan id Tech Games, then Scan ScummVM Games. Each script is listed once. A tool that is a script runs when you press the east button. A tool that is a folder opens, and Back returns to Settings. Games lists the RetroArch systems, plus ScummVM, PortMaster, and PICO-8. Standalone emulators and the Music Player are not installed. PC Engine CD uses `icons/pcecd.png`. TurboGrafx-CD uses that same picture and the short name TG-CD.

**WIFI** sits under Brightness. It turns the radio on, scans, and joins a network. The password is typed with the on-screen keypad, and Back leaves that keypad without connecting. Connecting shows a bar that counts down the worst-case wait, then a Connected or Failed screen with the NetworkManager message and its exit code. Network Status sits under Disable Wi-Fi: Connected in green, Disconnected in red. Opening it lists the IP address, gateway, DNS, and physical address. Bluetooth turns the radio on, scans, and connects a controller. Radio control still goes through `wifictl` and `rocknix-bluetooth`. The join itself is `nmcli`, so the result text is the real error.

**Services** is under Bluetooth and above the tool scripts. SSH, Samba, Syncthing, and Web Server each show Enabled in green or Disabled in red. The east button (printed A) toggles the highlighted row, and Back returns to Settings. The choice is stored with `set_setting` in `/storage/.config/system/configs/system.cfg`, so it is still there after a reboot, and the service starts or stops right away. SSH and Samba are on in the community image. Syncthing and the web server are off until you enable them. Brightness, menu sound, and the sleep timer are stored in that same file. Wi-Fi stays in its own menu.

Themes drawn for 640×480 fit this panel. That is the Miyoo Mini / Mini Plus size used by the [Onion theme repository](https://github.com/OnionUI/Themes). Download a theme from that repo, unzip it, and copy the inner folder (the one that holds `config.json`) into `games-internal/roms/Themes`.

The home screen uses the theme's own menu art when the pack includes `skin/ic-game-n.png`. Icons stay at their real size, in Onion's four slots, and the highlighted item is the `-f` picture rather than a solid bar. `skin/miyoo-topbar.png` is drawn the same way MainUI draws it, which is how packs such as CyberOnion put the circuit frame behind the icons. The battery percent uses the title font and sits inside the power icon, beside the CELL mark and under the charge bars.

Games uses the same kind of layout when the theme has console art such as `icons/gb.png`. The pictures stay at their real size, four columns by two rows. Labels use the grid font and Onion's short names (GB, NES, Genesis, NG Pocket). The highlighted console is the picture in `icons/sel`. The title uses the title font and sits on the battery's line. The footer uses the hint font for SELECT and BACK, plus the page, such as `1/2`. There is no Search entry. A name that is wider than its column, such as Master System, is drawn a step smaller so the whole word stays visible.

Recents, Favorites, Settings, and a console's game list use that same header when the theme has `skin/bg-list-s.png`. The title is centered in the title font. The rows use the list font. The highlighted row is `bg-list-s.png` at its real size. Names leave off the file extension, so `Atomic Punk (USA).gb` is shown as `Atomic Punk (USA)`. A name from `gamelist.xml` is kept as written. The footer is the theme's SELECT and BACK bar, and the counter is the highlighted game, such as `1/59`. There is no clock in that header.

Two details that change how a theme looks here:

- System icons use Onion's names, and the match ignores capitalization. Super Nintendo art is `icons/sfc.png`, NES is `icons/fc.png`, Mega Drive is `icons/md.png`, Game Boy Color is `icons/gbc.png`, PlayStation is `icons/ps.png`, and Neo Geo Pocket is `icons/ngp.png`. Neo Geo Pocket Color uses that same picture and the short name NG Pocket.
- The title, the list, and the footer each use the face named in `config.json` (`title.font`, `list.font`, `hint.font`). Game rows use the proportional WenQuanYi Micro Hei face from `list.font`. A fixed face, including Micro Hei Mono and the title face, is not used for those names. After boot, `onion-launcher.log` contains `onion-launcher: list font WenQuanYi Micro Hei` and the logged `WWW` width is wider than `iii`. A font path under `/mnt/SDCARD/miyoo/app/` resolves from the fonts shipped with the launcher (Exo 2, Adobe Blank, BPreplay, WenQuanYi Micro Hei). The image also links that Onion path at the bundled font folder. Helvetica Neue and Microsoft YaHei are not included. If a theme still asks for one of those, copy the file into `games-internal/roms/miyoo/app/` and it will be picked up by name.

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
