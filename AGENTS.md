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

- Launcher: `projects/Rediviva/packages/ui/onion-launcher/sources/src/ui.c` and `catalog.c`. Ratings: `sources/data/ratings.cfg` (`system_id=level`). Theme assets: `sources/themes/default/` (`theme.json`, `icons/`, `sound/`). `package.mk` says to edit `sources/` directly. The package applies no patches.
- H700 device: `projects/Rediviva/devices/H700/` (only device directory). Board list: `projects/Rediviva/config.xml`. Image helper: `projects/Rediviva/bootloader/mkimage`. On-device bootloader update: `projects/Rediviva/devices/H700/bootloader/update.sh` (`vdd-dram` 1200000 selects the DDR3 SPL, 1100000 selects the DDR4 SPL).
- Boot-time update: `check_update` in `projects/Rediviva/packages/sysutils/busybox/scripts/init`, called from the boot loop. `config/functions` `get_pkg_directory` prefers `projects/Rediviva/packages/` over `packages/`, so that init is the one that ships. `packages/sysutils/busybox/scripts/init` is the other copy.
- Distro options: `distributions/Rediviva/options` (`GIT_ORGANIZATION=QQh0st`, `GIT_REPO=Rediviva`; leave those). Image assembly: `scripts/image`. Disk image: `scripts/mkimage`.
- Flashing guide: https://github.com/QQh0st/Rediviva-Flasher/blob/main/docs/flashing.md in the Rediviva Flasher repo. Name audit from the rename: `docs/rocknix-name-audit.md`.
- Host checks, from the repo root: `bash tools/check-names.sh`, `bash scripts/test-h700-support`, `bash scripts/check-h700-support`, `bash scripts/check-h700-fat-bootloaders`, `bash scripts/test-h700-update-extlinux`, `bash scripts/check-build-paths`, and `bash scripts/check-h700-boot-speed`. Emulator defaults: `bash projects/Rediviva/packages/rediviva/tests/check-emulator-defaults.sh`, `bash projects/Rediviva/packages/emulators/standalone/arqn64-sa/tests/check-arqn64.sh`, `bash projects/Rediviva/packages/rediviva/tests/check-display-defaults.sh`, `bash projects/Rediviva/packages/rediviva/tests/check-cpu-clock.sh`, `bash projects/Rediviva/packages/rediviva/tests/check-portmaster-boot.sh`, and `bash projects/Rediviva/packages/emulators/standalone/pico-8/tests/check-pico8-splore.sh`. Launcher ratings, no SDL: `python3 projects/Rediviva/packages/ui/onion-launcher/sources/tests/check_ratings.py`. From `projects/Rediviva/packages/ui/onion-launcher/sources`, `make check` and `make check-nav` need `pkg-config` for `sdl2`, `SDL2_image`, and `SDL2_ttf` (`sources/Makefile`).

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
- Keep SPDX headers. New art and audio are CC BY 4.0 with an attribution file beside the asset. Examples: `projects/Rediviva/packages/ui/onion-launcher/sources/themes/default/CC-BY-4.0.txt`, `LICENSE-SYSTEM-ART.txt`, `LICENSE-BGM.txt`, and `LICENSE-EMOJI.txt` in that directory, plus `projects/Rediviva/packages/ui/onion-launcher/sources/branding/PROVENANCE.txt`. Emoji art is Noto Color Emoji only.
- No usernames, personal emails, physical addresses, or computer names in commits, PRs, or code. Repo-relative paths only. The owner's name and GitHub noreply address are fine.
- PR text separates verified (what you ran), not run (full `make docker-H700`, hardware), and assumed.
- Read the paths in this file first. Do not crawl the whole tree or download upstream repos unless the task needs it.
