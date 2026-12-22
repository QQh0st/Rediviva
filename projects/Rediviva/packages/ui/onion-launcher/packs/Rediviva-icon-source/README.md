# CyberOnion settings icons v2

Flat folder layout matching Daniel's naming scheme zip (`settingsicons/`).

## Naming
`icon-{slug}-n.png` — normal (magenta `#a703f8`)
`icon-{slug}-f.png` — focused/selected (white `#ffffff`)

All PNGs are **48×48** RGBA with transparent backgrounds.
SVG sources in `svg/icon-{slug}.svg`.

## File → Settings entry

| Files | Menu entry | Glyph | Slug source |
|-------|------------|-------|-------------|
| icon-shutdown-n/f.png | Shutdown | Power symbol | guessed (Daniel example) |
| icon-restart-n/f.png | Restart | Circular arrow | from naming zip |
| icon-language-n/f.png | Language | Speech bubbles A / 文 | guessed |
| icon-brightness-n/f.png | Brightness | Sun with rays | guessed |
| icon-wifi-n/f.png | WIFI | Wifi arcs + dot | guessed |
| icon-menusound-n/f.png | Menu sound | Speaker + waves | guessed |
| icon-sleeptimer-n/f.png | Sleep timer | Crescent + Zz | from naming zip |
| icon-rumble-n/f.png | Rumble | Handheld body + vibration arcs | original, make_rumble_icon.py |
| icon-clock-n/f.png | Clock | Face, hour hand up, minute hand toward four | original, make_clock_icon.py |
| icon-stickleds-n/f.png | Stick LEDs | Stick with three LED dots | original, make_stickleds_icon.py |
| icon-upgrade-n/f.png | System Upgrade | Down arrow into an open tray | original, make_upgrade_icon.py |
| icon-themes-n/f.png | Themes | Overlapping cards | from naming zip |
| icon-bluetooth-n/f.png | Bluetooth | Bluetooth rune | from naming zip |
| icon-services-n/f.png | Services | Two gears | from naming zip |
| icon-retroarch32-n/f.png | Start RetroArch (32-bit) | Gamepad + 32 | from naming zip |
| icon-retroarch64-n/f.png | Start RetroArch (64-bit) | Gamepad + 64 | from naming zip |
| icon-scummvm-n/f.png | Start ScummVM | Point-and-click cursor | from naming zip |
| icon-portmaster-n/f.png | PortMaster | Ship's wheel | from naming zip |
| icon-filemanager-n/f.png | File Manager | Folder | guessed |
| icon-rclonebackup-n/f.png | RCLONE Backup | Cloud + up arrow | from naming zip |
| icon-rclonerestore-n/f.png | RCLONE Restore | Cloud + down arrow | from naming zip |
| icon-mountnfs-n/f.png | Mount NFS | Drive + network nodes | from naming zip |
| icon-removedotfiles-n/f.png | Remove ._ Files | Document with ._ + X | guessed |
| icon-scanidtech-n/f.png | Scan id Tech Games | Crosshair + magnifier | from naming zip |
| icon-scanscummvm-n/f.png | Scan ScummVM Games | Cursor + magnifier | guessed |

## Palette
- Normal: `#a703f8` (RGB 167, 3, 248)
- Focused: `#ffffff`
- Style: original line-art matching Icons8 Dotted / CyberOnion [Atomic] (not Icons8 assets)

## Layout
```
settingsicons/     50 PNGs (25 n + 25 f)
svg/               25 SVG sources
make_clock_icon.py renders svg/icon-clock.svg into both pairs
make_stickleds_icon.py renders svg/icon-stickleds.svg into both pairs
make_upgrade_icon.py draws svg/icon-upgrade.svg into both pairs
make_rumble_icon.py draws the Rumble icon into both pairs
README.md
preview_settings_v2.png
```
