# Distro name: final outcome

Rediviva is the distro name. Display text uses `Rediviva`. Identifiers, paths, and lowercase names use `rediviva`. There is no installed base, so this change has no compatibility aliases, no old-key readers, and no one-release symlinks.

The inventory this replaced is the draft in PR #46. That PR is closed. The rename landed in PR #47. This file is the record of what changed and what stayed.

## How to check

From the repo root:

```bash
bash tools/check-names.sh
```

The script searches tracked file contents and tracked path names for `rocknix` and `rocknx`, in any casing. A hit is allowed only when a pattern in `tools/check-names.allow` matches the line or the path. Anything else prints `path:line` (or the path, for a filename) and the script exits non-zero. It does not read git history. `tools/check-names.sh` and `tools/check-names.allow` are not scanned, because they contain the search and the Keep patterns on purpose.

## Renamed

Build identity:

- `projects/ROCKNIX` is `projects/Rediviva`. `distributions/ROCKNIX` is `distributions/Rediviva`.
- `DISTRO` and `PROJECT` default to `Rediviva`, which is the directory name under `distributions/` and `projects/`. `config/options` rejects any other distro, project, or device.
- The device list root is `<rediviva>` in `projects/Rediviva/config.xml`. `distributions/Rediviva/config/functions` reads `//rediviva/`.
- `scripts/build_distro` prunes `release/${DISTRO}-*` and `target/${DISTRO}-*`. With `DISTRO=Rediviva` that is the `Rediviva-H700.*` files this tree writes. The image basename still comes from `DISTRONAME` (`Rediviva`).
- Host option files are `.rediviva/options` in the repo root and in the home directory. The old `.rocknix` and `.ROCKNIX` paths are not read. `REDIVIVA_GHTOKEN` replaces the old token variable. Build stamps are `.rediviva-unpack` and `.rediviva-package`.

On-device names:

- `rediviva.target` is the default target. Units order on that name. Syncthing orders on `rediviva.target` (the old unit name it used was not a unit in this tree).
- Programs that were `rocknix-*` are `rediviva-*` under `/usr/bin`, including settings, config, bluetooth, screenshot, and the memory manager. `/usr/lib/rediviva/` holds the shared shell helpers.
- The four settings keys are `rediviva.mangohud.enabled`, `rediviva.mangohud.state`, `rediviva.screenshot.enabled`, and `rediviva.touchscreen-keyboard.enabled`. Readers and writers use only the new keys.
- Boot config path is `/storage/.config/system/configs/rediviva-boot.conf`. The debug marker is `/storage/.cache/debug.rediviva`.
- Runtime directories are `/run/rediviva` and `/tmp/rediviva`. The bluetooth agent registers `/rediviva/agent`.
- Device trees set `rediviva-dt-id`. `projects/Rediviva/devices/H700/bootloader/update.sh` reads `/proc/device-tree/rediviva-dt-id`. There is no fallback to the old property.
- The toolchain tuple is `*-rediviva-linux-gnu` (`config/path`, the Rust target JSON files, and the kernel Rust patches).
- The extlinux menu label is `LABEL ${DISTRO}`, so a new image says `LABEL Rediviva`. The FAT label stays `REDIVIVA` (`DISTRO_BOOTLABEL`). `installtointernal` names its boot partition and FAT label `REDIVIVA` as well.
- Samba's server string is `Rediviva`. Recovery USB manufacturer is `Rediviva`. Tools-menu strings say `Rediviva`. The RG35XX Pro guide documents the boot volume as `REDIVIVA` and the root password as `Rediviva`.
- `tools/imgburn.sh` selects `target/Rediviva-*.img.gz`. `-N` exits with an error. There is no nightly download.
- The root password in `distributions/Rediviva/options` is `Rediviva`. It was already that value.

The static wordmark program still builds from the upstream splash archive. The upstream Makefile at the pinned commit installs `rocknix-splash` to `$(DESTDIR)/usr/bin` (`PREFIX=/usr`). `package.mk` renames that file to `/usr/bin/rediviva-wordmark-splash` during the init install. The initramfs package depends on `rocknix-splash:init`. The system image package depends on `rediviva-splash` and does not build `rocknix-splash`, so a running system has `/usr/bin/rediviva-splash` and `/usr/bin/rediviva-splash-stop` and does not have `/usr/bin/rediviva-wordmark-splash`.

The install scripts place the wordmark at `build.Rediviva-H700.aarch64/initramfs/usr/bin/rediviva-wordmark-splash`. `scripts/install` uses `build.Rediviva-H700.aarch64/initramfs` as `INSTALL` for an init package, and `projects/Rediviva/packages/linux/package.mk` passes that directory to `CONFIG_INITRAMFS_SOURCE`. Listing that path after an aarch64 image build is the check, without booting hardware. The system image staging directory is `build.Rediviva-H700.aarch64/image/system` (`config/path`). The wordmark binary is not part of that tree.

Init's `load_splash` calls `/usr/bin/rediviva-wordmark-splash` with that absolute path while the initramfs is still the root, before `switch_root`. `rediviva-splash` execs the same name only if the bloom asset fails before the first painted frame, which is the same window. The package directory stays `rocknix-splash` because the archive URL and the extracted directory use that name.

## Kept, and why

Copyright and license headers, the license index, and credit sentences still name the upstream project, JELOS, and 351ELEC. `LICENSE.md` paths that pointed at `projects/ROCKNIX/` and `distributions/ROCKNIX/` now point at `projects/Rediviva/` and `distributions/Rediviva/` so the index still finds the files. The attribution sentences were not rewritten. `distributions/Rediviva/logos/rocknix-logo.png` keeps its filename because the license index names that file.

Upstream `PKG_SITE` homepages and fetch URLs stay, including `github.com/ROCKNIX/...`, `github.com/rocknix/rockchip-wlroots`, `rocknix.org`, and `DISTRO_MIRROR`. The menu-track credit used to point at `github.com/QQh0st/Rocknix`. That repository no longer exists. The credit now points at `https://github.com/QQh0st/Rediviva`.

These names stay because they are inside an external download, or they have to match one:

- `ghcr.io/rocknix/rocknix-build:latest` is the image `make docker-H700` runs. This tree does not publish a replacement.
- `rocknix-singleadc-joypad` is the compatible string in the upstream joypad module. The device-tree patches keep it. The local package directory is `rediviva-joypad`; the fetch URL still points at the upstream repository.
- `rocknix-splash` is the upstream package name and GitHub archive directory. `check_boot_splash.py` still fails if the built wordmark binary contains the old wordmark string.
- `mod_ROCKNIX.txt` is the filename PortMaster looks for. This tree does not ship that file. The comment records the external name.
- `H700_rocknix_enhancement` is the external repository name in the suspend-patch provenance lines. Renaming it would invent a repository.
- `rocknix-abl-v*` is the filename of the upstream ABL release tarball. The local package directory is `rediviva-abl`.

## After a local build

The tuple change invalidates an existing toolchain. Delete `build.Rediviva-H700.arm` and `build.Rediviva-H700.aarch64` before the next image build, and point any host options file at `.rediviva/options`. A tokenized fetch uses `REDIVIVA_GHTOKEN`.

`make docker-H700` was not run for this change. It will not finish in an agent session, and the new tuple forces a full rebuild from scratch.
