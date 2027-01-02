# Rediviva

Rediviva is ROCKNIX-based firmware for 640x480 Allwinner H700 handhelds only. The models are the bullet list in `README.md`. The device trees for those boards, including panel revisions, are the `<file>` entries in `projects/Rediviva/config.xml`. `documentation/DEVICE-SUPPORT.md` is the board list. This is not a live fork. Do not sync or compare with ROCKNIX upstream.

Base branch is `main`. One PR per task. Never merge.

## Build

`make docker-H700` runs `make H700` in `ghcr.io/rocknix/rocknix-build:latest` (`Makefile`, target `docker-%`). `make H700` builds `PROJECT=Rediviva DEVICE=H700` for `ARCH=arm`, then `ARCH=aarch64`, through `scripts/build_distro`. The disk image is aarch64 only. In `scripts/build_distro` the arm pass builds and installs 32-bit packages and does not write an image. The aarch64 pass is the one that runs `make image`. `config/options` stops the build for any other distro, project, or device, then runs `scripts/check-h700-support`.

`distributions/Rediviva/config/functions` sets `SUBDEVICES` from every child of the H700 element that has `mkimage_options`. For H700 that is `DDR4` only, so `scripts/image` runs `scripts/mkimage` once. `scripts/mkimage` appends `-DDR4` to the image basename. `documentation/DEVICE-SUPPORT.md` ("Where a board becomes a bootable image") describes that image. Do not start the full image build. It does not finish in an agent session.

## First boot

First boot resizes storage and then reboots. The splash plays for about 8 seconds and then holds until sway starts. Both are expected. They should not be fixed.

`scripts/mkimage` writes `.please_resize_me` on the storage filesystem. When `/sysroot/storage/.please_resize_me` is present, `projects/Rediviva/packages/sysutils/busybox/scripts/init` starts `fs-resize.target` instead of a normal boot. `projects/Rediviva/packages/sysutils/busybox/scripts/fs-resize` grows that partition to 100% with `parted`, runs `e2fsck` and `resize2fs`, then reboots. Sway does not start on that boot.

The same init script starts the splash before `switch_root`. The bloom is 96 frames at 12 fps, about 8 seconds (`FRAME_NS` in `projects/Rediviva/packages/tools/rediviva-splash/sources/splash.c`). After the last frame, `splash.c` keeps painting it until SIGUSR1. On a normal boot, `projects/Rediviva/packages/tools/rediviva-splash/scripts/rediviva-splash-stop` sends that signal. The sway drop-in `projects/Rediviva/packages/tools/rediviva-splash/system.d/rediviva-splash.conf` runs the stop script before sway opens the display. The onion launcher service starts after sway. The hold ends when sway is about to start.

## Where things live

- Launcher: `projects/Rediviva/packages/ui/onion-launcher/sources/src/ui.c` and `catalog.c`. Theme assets: `sources/themes/default/` (`theme.json`, `icons/`, `sound/`). `package.mk` says to edit `sources/` directly. The package applies no patches.
- H700 device: `projects/Rediviva/devices/H700/` (only device directory). Board list: `projects/Rediviva/config.xml`. Image helper: `projects/Rediviva/bootloader/mkimage`. On-device bootloader update: `projects/Rediviva/devices/H700/bootloader/update.sh` (`vdd-dram` 1200000 selects the DDR3 SPL, 1100000 selects the DDR4 SPL).
- Boot-time update: `check_update` in `projects/Rediviva/packages/sysutils/busybox/scripts/init`, called from the boot loop. `config/functions` `get_pkg_directory` prefers `projects/Rediviva/packages/` over `packages/`, so that init is the one that ships. `packages/sysutils/busybox/scripts/init` is the other copy.
- Distro options: `distributions/Rediviva/options` (`GIT_ORGANIZATION=QQh0st`, `GIT_REPO=Rediviva`; leave those). Image assembly: `scripts/image`. Disk image: `scripts/mkimage`.
- Flashing guide: https://github.com/QQh0st/Rediviva-Flasher/blob/main/docs/flashing.md in the Rediviva Flasher repo. Name audit from the rename: `docs/rocknix-name-audit.md`.
- Host checks, from the repo root: `bash tools/check-names.sh`, `bash scripts/test-h700-support`, `bash scripts/check-h700-support`, `bash scripts/check-h700-fat-bootloaders`, `bash scripts/test-h700-update-extlinux`, `bash scripts/check-build-paths`, and `bash scripts/check-h700-boot-speed`. Emulator defaults: `bash projects/Rediviva/packages/rediviva/tests/check-emulator-defaults.sh`, `bash projects/Rediviva/packages/emulators/standalone/arqn64-sa/tests/check-arqn64.sh`, `bash projects/Rediviva/packages/rediviva/tests/check-display-defaults.sh`, `bash projects/Rediviva/packages/rediviva/tests/check-cpu-clock.sh`, `bash projects/Rediviva/packages/rediviva/tests/check-portmaster-boot.sh`, and `bash projects/Rediviva/packages/emulators/standalone/pico-8/tests/check-pico8-splore.sh`. From `projects/Rediviva/packages/ui/onion-launcher/sources`, `make check` and `make check-nav` need `pkg-config` for `sdl2`, `SDL2_image`, and `SDL2_ttf` (`sources/Makefile`).

## Launcher code map

Function names, not line numbers. Launcher sources: `projects/Rediviva/packages/ui/onion-launcher/sources/src/`. `draw_list` in `ui.c` picks the drawer. `handle_event` in `ui.c` is the input dispatcher.

### `ui.c` startup and main loop

- `main` (`main.c`): dump flags, else `ui_run`.
- `app_init`: state dir, recents, favorites, `catalog_load`, `load_saved_theme`, `load_prefs`, `rebuild_home`.
- `sdl_start`: SDL window and renderer.
- `ui_run`: event loop and `draw_list`.
- `app_shutdown`: free catalog, caches, and SDL objects.

### `ui.c` input and navigation

- `handle_event`: keys, pad, stick. Calls the handlers below.
- `move_selection`: list and grid highlight.
- `side_action`: Left/Right. Adjuster, page, or `creator_side`.
- `page_action`: L1/R1 and Page Up/Down.
- `activate`: A / confirm.
- `go_back`: B / back.
- `on_x`: X. Game Info, or Bluetooth disconnect.
- `on_y`: Y. Favorite, Wi-Fi forget, Bluetooth forget, Theme Creator half preview.
- `apply_repeat`: held direction.

### `ui.c` home

- Open: `rebuild_home`. Title is empty.
- Draw: `draw_onion_home` when `theme_has_onion_home`. Else the home branch of `draw_list`.
- Handler: `handle_event` → `side_action`, `activate`. B stays on home.

### `ui.c` systems list

- Open: `open_systems`. Title `Games`.
- Draw: `draw_onion_systems` when `theme_has_system_icons`. Else the `layout_grid` branch of `draw_list`.
- Handler: `handle_event` → `activate`, `go_back`.

### `ui.c` game list and art

- Open: `open_directory` (`catalog_scan`, `fill_from_games`). Title is the system or folder name.
- Draw: `draw_onion_text_list` when `use_onion_text_list`. Else the text-list branch of `draw_list`.
- Art: `draw_list_art`, `ensure_selected_art`. Shown when `list_shows_art` (`VIEW_GAMES`, `VIEW_FAVORITES`).
- Handler: `handle_event` → `activate`, `on_x`, `on_y`, `go_back`.

### `ui.c` recents

- Open: `open_saved_list` with `VIEW_RECENTS`. Title `Recents`.
- Draw: `draw_onion_recents`, `draw_recent_tile`.
- Handler: `handle_event` → `activate`, `on_y`, `go_back`.

### `ui.c` info screen

- Open: `open_info` from `on_x`. Title is the game label.
- Draw: `draw_info`.
- Handler: `handle_event` → `info_move`, `info_page`, `activate`, `go_back` → `close_info`.

### `ui.c` title bar and status icons

- Title: `draw_onion_title`.
- Clock, battery, Wi-Fi fan: `draw_battery_widget`, `draw_wifi_glyph`, `format_status_text`.

### `ui.c` footer

- Legend: `footer_legend`, `list_hints`.
- Draw: `draw_onion_footer`, `draw_page_counter`.

### `ui.c` settings and sub-screens

Onion text lists use `draw_onion_text_list` and `handle_event` unless a row below names another drawer or handler.

- Settings: `open_settings`. Title `Settings`.
- Device: `open_device`. Title `Device`.
- System: `open_system_menu`. Title `System`.
- About: `open_about`. Title `About`.
- Hidden Systems: `open_hidden_systems`. Title `Hidden Systems`.
- Wi-Fi: `open_wifi`, `wifi_paint`. Title `Wi-Fi`.
- Network Details: `open_netinfo`. Title `Network Details`.
- Bluetooth: `open_bluetooth`, `bluetooth_paint`. Title `Bluetooth`.
- Bluetooth Details: `open_btinfo`. Title `Bluetooth Details`. Same `VIEW_BTINFO`.
- Device Details: `open_btdevice`. Title `Device Details`. Same `VIEW_BTINFO`.
- Audio Output: `open_btaudio`. Title `Audio Output`.
- Services: `open_services`, `activate_service`. Title `Services`.
- USB Game Transfer: `usb_transfer_page`. Draw: `draw_upgrade_notice`. Not a `View`.
- Clock: `open_clock`. Title `Clock`. Edit: `clock_nudge_field`, `clock_shift_field`.
- Time Zone: `open_timezones`, `apply_timezone`. Title `Time Zone`.
- Favorites: `open_saved_list` with `VIEW_FAVORITES`. Title `Favorites`. Sort: `sort_favorites`.

### `ui.c` themes and theme apply

- Themes list: `open_themes`. Title `Themes`. Apply: `apply_theme_index`, `load_theme_dir`.
- Create Theme: `open_theme_create`. Draw: `draw_theme_create`. Handler: `creator_activate`, `creator_side`.
- Hex: `hex_edit_open`. Draw: `draw_theme_create`. Handler: `hex_edit_nudge`, `hex_edit_move`, `creator_activate`.
- Apply theme?: `VIEW_THEME_APPLY`. Draw: `draw_theme_create`. Handler: `creator_activate`.

### `ui.c` keyboard

- Open: `open_keypad` (Wi-Fi) or `creator_activate` on Name (theme name).
- Draw: `draw_keypad`, `draw_key_outline`, `draw_key_badge`.
- Handler: `keypad_move`, `keypad_press`, `keypad_shortcut`, `keypad_confirm`, `go_back`.
- Key labels: `keyboard_label` in `keyboard.c`.

### `ui.c` Theme Creator helpers

- Save: `save_created_theme`. Progress: `draw_progress_bar`.
- Preview: `render_preview_slice`, `apply_draft_preview`.

### `ui.c` upgrade

- List: `open_upgrade`. Title `System Upgrade`. Draw: `draw_onion_text_list`.
- Check: `upgrade_check_now`. Notice: `draw_upgrade_notice`.
- Download: `upgrade_download_tar`, `draw_upgrade_download`, `draw_upgrade_bar`.
- Stage: `upgrade_stage_now`, `upgrade_verify_and_stage`.

### `ui.c` wait, notice, and progress

- Wait: `run_progress` draws `draw_wait`.
- Result notice: `wait_dismiss`.
- Theme save bar: `draw_progress_bar`.

### `ui.c` self-test and screenshots

- `save_ppm`: renderer to PPM.
- `ui_dump`, `ui_dump_settings`, `ui_dump_navigation`, `ui_dump_lists`, `ui_dump_theme_creator`.
- Checks live in the same file: `check_list_art`, `check_recents`, `check_shared_chrome`, `check_theme_back`, `check_footers_all_themes`, `check_system_labels_fit`.

### `catalog.c`

Owns `es_systems.cfg`, ROM folders, launch commands, box art, and Recents pictures.

- `catalog_load`, `catalog_scan`, `catalog_scan_cache_clear`.
- `catalog_build_command`, `catalog_direct_launch`.
- `catalog_find_image`, `catalog_find_savestate`, `catalog_recent_picture`.
- `catalog_system_has_content`, `catalog_system_label`, `catalog_onion_icon`.

### `theme_create.c`

Owns the Theme Creator draft, swatches, hex digits, and `theme.json` write.

- `theme_draft_defaults`, `theme_draft_cycle_bg`, `theme_draft_cycle_accent`, `theme_draft_cycle_font`, `theme_draft_cycle_size`.
- `hex_edit_open`, `hex_edit_nudge`, `hex_edit_move`, `hex_edit_color`.
- `theme_draft_apply_theme`, `theme_draft_write_json`, `theme_draft_unique_dir`.
- `theme_create_row_label`.

### `runemu.sh` and `setsettings.sh`

Paths: `projects/Rediviva/packages/rediviva/sources/scripts/`.

- `runemu.sh`: launch wrapper. `catalog_build_command` defaults to `/usr/bin/runemu.sh`. Functions: `log`, `loginit`, `quit`, `clear_screen`. RetroArch launches call `setsettings.sh`.
- `setsettings.sh`: writes RetroArch settings. Functions: `set_retroarch_paths`, `setup_controllers`, `configure_hotkeys`, `set_netplay`, `set_savestates`, `set_autosave`, `flush_settings`, `cleanup`.

### HDMI hotplug

Paths: `projects/Rediviva/packages/rediviva/`.

- `sources/scripts/handle-hdmi-hotplug`: reads `/run/hdmi-status.last`. `wayland_ready`, `route_hdmi_audio`.
- `system.d/hdmi-hotplug.path`: `PathModified=/run/hdmi-status.last`.
- `system.d/hdmi-hotplug.service`: `ExecStart=/usr/bin/handle-hdmi-hotplug`.

### Kernel patches and DTS

- H700 kernel patches: `projects/Rediviva/devices/H700/patches/linux/`. `config/options` adds that directory to `LINUX_DEPENDS`.
- Shared linux patches: `projects/Rediviva/packages/linux/patches/mainline/` and `projects/Rediviva/packages/linux/patches/7.0/`.
- Extra board DTS: `projects/Rediviva/devices/H700/linux/dts/allwinner/`. `projects/Rediviva/packages/linux/package.mk` `post_patch` copies `devices/${DEVICE}/linux/dts`.
- DDR3 overlay: `projects/Rediviva/packages/kernel-drivers/device-tree-overlays/sources/H700/`.

## Launcher glossary

Plain name is the title `ui.c` sets, or the label drawn on the device. Code name is the `View` value, or the state for a part that is not a view.

| Plain name | Code name | Draw function | Input handler |
| --- | --- | --- | --- |
| Home | `VIEW_HOME` | `draw_onion_home` | `handle_event` |
| Game list | `VIEW_GAMES` | `draw_onion_text_list` | `handle_event` |
| Recents | `VIEW_RECENTS` | `draw_onion_recents` | `handle_event` |
| Favorites | `VIEW_FAVORITES` | `draw_onion_text_list` | `handle_event` |
| Themes | `VIEW_THEMES` | `draw_onion_text_list` | `handle_event` |
| Settings | `VIEW_SETTINGS` | `draw_onion_text_list` | `handle_event` |
| Device | `VIEW_DEVICE` | `draw_onion_text_list` | `handle_event` |
| System | `VIEW_SYSTEM` | `draw_onion_text_list` | `handle_event` |
| About | `VIEW_ABOUT` | `draw_onion_text_list` | `handle_event` |
| Hidden Systems | `VIEW_HIDDEN` | `draw_onion_text_list` | `handle_event` |
| Games | `VIEW_SYSTEMS` | `draw_onion_systems` | `handle_event` |
| Wi-Fi | `VIEW_WIFI` | `draw_onion_text_list` | `handle_event` |
| Bluetooth | `VIEW_BLUETOOTH` | `draw_onion_text_list` | `handle_event` |
| Bluetooth Details | `VIEW_BTINFO` (`open_btinfo`) | `draw_onion_text_list` | `handle_event` |
| Device Details | `VIEW_BTINFO` (`open_btdevice`) | `draw_onion_text_list` | `handle_event` |
| Audio Output | `VIEW_BTAUDIO` | `draw_onion_text_list` | `handle_event` |
| Services | `VIEW_SERVICES` | `draw_onion_text_list` | `handle_event` |
| Wi-Fi Password | `VIEW_KEYPAD` (`KEYBOARD_WIFI`) | `draw_keypad` | `keypad_move`, `keypad_press` |
| Theme Name | `VIEW_KEYPAD` (`KEYBOARD_NAME`) | `draw_keypad` | `keypad_move`, `keypad_press` |
| Network Details | `VIEW_NETINFO` | `draw_onion_text_list` | `handle_event` |
| Clock | `VIEW_CLOCK` | `draw_onion_text_list` | `handle_event` |
| Time Zone | `VIEW_TZ` | `draw_onion_text_list` | `handle_event` |
| Game Info | `VIEW_INFO` | `draw_info` | `info_move`, `activate` |
| System Upgrade | `VIEW_UPGRADE` | `draw_onion_text_list` | `handle_event` |
| Create Theme | `VIEW_THEME_CREATE` | `draw_theme_create` | `creator_activate`, `creator_side` |
| Hex | `VIEW_HEX` | `draw_theme_create` | `hex_edit_nudge`, `creator_activate` |
| Apply theme? | `VIEW_THEME_APPLY` | `draw_theme_create` | `creator_activate` |
| Title bar | `app->title` | `draw_onion_title` | none |
| Status icons | `wifi_link_up`, `theme.battery_visible`, `theme.clock_visible`, `theme.wifi_visible` | `draw_battery_widget`, `draw_wifi_glyph` | none |
| Footer legend | `footer_legend` | `draw_onion_footer` | none |
| Page counter | `selected`, `item_count` | `draw_page_counter` | none |
| Focus highlight | `selected` | `draw_focus_fill`, `draw_focus_brackets`, `asset_list_row` in `draw_onion_text_list` | `move_selection` |
| Game art panel | `list_shows_art` | `draw_list_art` | none |
| Wait screen | `run_progress` | `draw_wait` | none |
| Result notice | `wait_dismiss` | `wait_dismiss` | `dismiss_pressed` |
| Progress bar | `draw_progress_bar`, `draw_upgrade_bar`, bar inside `draw_wait` | those drawers | none |
| On-screen keyboard keys | `keyboard.row`, `keyboard.col` | `draw_keypad` | `keypad_move`, `keypad_press` |
| USB Game Transfer | `usb_transfer_page` | `draw_upgrade_notice` | `event_is_b` |

Settled decisions: `docs/decisions.md`. Read it before changing settled behavior, and add a line when a decision is made.

## Cloud agent VMs

`.cursor/environment.json` prepares cloud agent VMs. Its `install` step enters this repository and runs `.cursor/install.sh`, which installs the Ubuntu packages those checks need: `pkg-config`, `libsdl2-dev`, `libsdl2-image-dev`, `libsdl2-ttf-dev`, `make`, `gcc`, `libc6-dev`, `python3`, `python3-pil`, `python3-numpy`, `ffmpeg`, `mtools`, `curl`, `git`, and `ca-certificates`. That covers the host checks listed above, including the live FAT copy in `scripts/check-h700-fat-bootloaders`, plus `make check` and `make check-nav` in the launcher sources.

## Skip

Unused for the H700 image. Do not crawl these.

- `projects/Rediviva/bootloader/rkhelper`. Rockchip idbloader helper for RK3326, RK3399, RK3566, RK3576, and RK3588. Nothing in the tree references that file. H700 boot is u-boot.
- `projects/Rediviva/packages/apps/device-switch/`. Only `package.mk`. There is no `scripts/H700/device-switch`, and no package depends on it. Install returns immediately.
- These standalone trees are not in `PKG_EMUS` (`projects/Rediviva/packages/virtual/emulators/package.mk`). That recipe builds `pico-8`, `scummvm-sa`, `dsperate-sa`, and on aarch64 `box64`, `portmaster`, `arqn64-sa`, `flycast-sa`, and `ppsspp-sa`, plus the libretro cores named there (`yabasanshiro-lr`, and the rest). N64 is standalone arqN64 (`arqn64-sa`), not `mupen64plus-nx-lr`. Dreamcast, Naomi, and Atomiswave default to standalone Flycast (`flycast-sa`). PSP and PSP Minis default to standalone PPSSPP (`ppsspp-sa`). Skip only: `standalone/mupen64plus-sa`, `standalone/yabasanshiro-sa`, `standalone/openbor`, `standalone/hypseus-singe`.
- `packages/mediacenter` (Kodi). The image package that is selected, `projects/Rediviva/packages/virtual/image/package.mk`, does not depend on it. `MEDIACENTER` is unset in the distro and project options.
- `packages/addons` (addon `package.mk` files) and `packages/linux-driver-addons`. They are not in that image dependency list. `DRIVER_ADDONS_SUPPORT=no`.
- `packages/testing` and `packages/oem`. `TESTING=no` and `OEM_SUPPORT=no`. The image package adds them only when those are `yes`.
- `config/noobs`. `scripts/image` reads it only when invoked as `noobs` (`make noobs`). `make docker-H700` does not.

`packages/`, `config/`, `scripts/`, `tools/`, `distributions/Rediviva`, and the rest of `projects/Rediviva` are the image build. `documentation/PER_DEVICE_DOCUMENTATION/` contains only `H700`.

## Rules

- Plain, readable, commented source. No base64 blobs, generated patch files, or opaque build-time fixups.
- Keep SPDX headers. New art and audio are CC BY 4.0 with an attribution file beside the asset. Examples: `projects/Rediviva/packages/ui/onion-launcher/sources/themes/default/CC-BY-4.0.txt`, `LICENSE-SYSTEM-ART.txt`, and `LICENSE-BGM.txt` in that directory, plus `projects/Rediviva/packages/ui/onion-launcher/sources/branding/PROVENANCE.txt`. Emoji art is Noto Color Emoji only.
- No usernames, personal emails, physical addresses, or computer names in commits, PRs, or code. Repo-relative paths only. The owner's name and GitHub noreply address are fine.
- PR text separates verified (what you ran), not run (full `make docker-H700`, hardware), and assumed.
- Read the paths in this file first. Do not crawl the whole tree or download upstream repos unless the task needs it.
