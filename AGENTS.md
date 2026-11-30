# Rediviva

Rediviva is ROCKNIX-based firmware for 640x480 Allwinner H700 handhelds only: RG35XX Pro, RG40XX V, RG40XX H, RG35XX SP, RG28XX, RG35XX 2024, RG35XX H, and RG35XX Plus. The device trees for those boards, including panel revisions, are the `<file>` entries in `projects/Rediviva/config.xml`. `documentation/DEVICE-SUPPORT.md` is the board list. The README says the RG35XX Pro is the handheld this work is confirmed on. This is not a live fork. Do not sync or compare with ROCKNIX upstream.

Base branch is `cursor/onion-launcher-4e60`. One PR per task. Never merge.

## Build

`make docker-H700` runs `make H700` in `ghcr.io/rocknix/rocknix-build:latest` (`Makefile`, target `docker-%`). `make H700` builds `PROJECT=Rediviva DEVICE=H700` for `ARCH=arm`, then `ARCH=aarch64`, through `scripts/build_distro`. `config/options` stops the build for any other distro, project, or device, then runs `scripts/check-h700-support`.

`distributions/Rediviva/config/functions` sets `SUBDEVICES` from every child of the H700 element that has `mkimage_options`. This branch has `DDR4` and `DDR3`, and `scripts/image` runs `scripts/mkimage` once per subdevice. `scripts/mkimage` appends `-${SUBDEVICE}` to the image basename. Open PR #36 (not merged) removes the DDR3 subdevice and leaves one DDR4 image. Do not start the full image build. It does not finish in an agent session.

## Where things live

- Launcher: `projects/Rediviva/packages/ui/onion-launcher/sources/src/ui.c` and `catalog.c`. Ratings: `sources/data/ratings.cfg` (`system_id=level`). Theme assets: `sources/themes/default/` (`theme.json`, `icons/`, `sound/`). `package.mk` says to edit `sources/` directly. The package applies no patches.
- H700 device: `projects/Rediviva/devices/H700/` (only device directory). Board list: `projects/Rediviva/config.xml`. Image helper: `projects/Rediviva/bootloader/mkimage`. On-device bootloader update: `projects/Rediviva/devices/H700/bootloader/update.sh` (`vdd-dram` 1200000 selects the DDR3 SPL, 1100000 selects the DDR4 SPL).
- Boot-time update: `check_update` in `projects/Rediviva/packages/sysutils/busybox/scripts/init`, called from the boot loop. `config/functions` `get_pkg_directory` prefers `projects/Rediviva/packages/` over `packages/`, so that init is the one that ships. `packages/sysutils/busybox/scripts/init` is the other copy.
- Distro options: `distributions/Rediviva/options` (`GIT_ORGANIZATION=QQh0st`, `GIT_REPO=Rediviva`; leave those). Image assembly: `scripts/image`. Disk image: `scripts/mkimage`.
- Host checks, from the repo root: `bash scripts/test-h700-support`, `bash scripts/check-h700-fat-bootloaders`, and `bash scripts/test-h700-update-extlinux`. Launcher ratings, no SDL: `python3 projects/Rediviva/packages/ui/onion-launcher/sources/tests/check_ratings.py`. From `projects/Rediviva/packages/ui/onion-launcher/sources`, `make check` and `make check-nav` need `pkg-config` for `sdl2`, `SDL2_image`, and `SDL2_ttf` (`sources/Makefile`).

## Skip

Unused for the H700 image. Do not crawl these.

- `projects/Rediviva/bootloader/rkhelper`. Rockchip idbloader helper for RK3326, RK3399, RK3566, RK3576, and RK3588. Nothing in the tree references that file. H700 boot is u-boot.
- `projects/Rediviva/packages/apps/device-switch/`. Only `package.mk`. There is no `scripts/H700/device-switch`, and no package depends on it. Install returns immediately.
- These standalone trees are not in `PKG_EMUS` (`projects/Rediviva/packages/virtual/emulators/package.mk`). That recipe builds `pico-8`, `scummvm-sa`, and on aarch64 `box64` and `portmaster`, plus the libretro cores named there (`ppsspp-lr`, `yabasanshiro-lr`, `mupen64plus-lr`, `mupen64plus-nx-lr`, and the rest). Skip only: `standalone/dsperate-sa`, `standalone/mupen64plus-sa`, `standalone/ppsspp-sa`, `standalone/yabasanshiro-sa`, `standalone/openbor`, `standalone/hypseus-singe`.
- `packages/mediacenter` (Kodi). The image package that is selected, `projects/Rediviva/packages/virtual/image/package.mk`, does not depend on it. `MEDIACENTER` is unset in the distro and project options.
- `packages/addons` (addon `package.mk` files) and `packages/linux-driver-addons`. They are not in that image dependency list. `DRIVER_ADDONS_SUPPORT=no`.
- `packages/testing` and `packages/oem`. `TESTING=no` and `OEM_SUPPORT=no`. The image package adds them only when those are `yes`.
- `config/noobs`. `scripts/image` reads it only when invoked as `noobs` (`make noobs`). `make docker-H700` does not.

`packages/`, `config/`, `scripts/`, `tools/`, `distributions/Rediviva`, and the rest of `projects/Rediviva` are the image build. `documentation/PER_DEVICE_DOCUMENTATION/` contains only `H700`.

## Rules

- Plain, readable, commented source. No base64 blobs, generated patch files, or opaque build-time fixups.
- Keep SPDX headers. New art and audio are CC BY 4.0 with an attribution file beside the asset. Examples: `projects/Rediviva/packages/ui/onion-launcher/sources/themes/default/CC-BY-4.0.txt`, `LICENSE-SYSTEM-ART.txt`, and `LICENSE-EMOJI.txt` in that directory, plus `projects/Rediviva/packages/ui/onion-launcher/sources/branding/PROVENANCE.txt`. Emoji art is Noto Color Emoji only.
- No usernames, personal emails, physical addresses, or computer names in commits, PRs, or code. Repo-relative paths only. The owner's name and GitHub noreply address are fine.
- PR text separates verified (what you ran), not run (full `make docker-H700`, hardware), and assumed.
- Read the paths in this file first. Do not crawl the whole tree or download upstream repos unless the task needs it.
- Root `.merge-head` is a tracked leftover (one commit SHA). Do not delete it.
