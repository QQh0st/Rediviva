# Device support

This page is a developer reference for supported boards, build entry points, and removed trees.

This fork builds and boots Anbernic Allwinner H700 handhelds with a 640×480 panel. Other ROCKNIX devices are removed from the image list, the build, and the boot trees.

DDR3 and DDR4 boards stay. Both RAM types shipped on these same models. Memory type is not part of the model name: before the single-image cut, the DDR3 and DDR4 subdevices listed the same fourteen device trees, and `projects/Rediviva/devices/H700/bootloader/update.sh` still picks the SPL from the `vdd-dram` voltage. The build writes one DDR4 image. A DDR3 board is prepared by the Rediviva Flasher, which writes the DDR3 bootloader at 8 KiB and adds the DDR3 FDTOVERLAYS line. Panel revisions stay too. A rev6 or v2 panel is the same handheld with a later LCD, still 640×480.

## Kept models

| Model | Device tree | Where the tree lives |
| --- | --- | --- |
| RG35XX Plus | `sun50i-h700-anbernic-rg35xx-plus` | Linux 7.3.9 tree, plus `projects/Rediviva/devices/H700/patches/linux/` |
| RG35XX Plus, rev6 panel | `sun50i-h700-anbernic-rg35xx-plus-rev6-panel` | `projects/Rediviva/devices/H700/linux/dts/allwinner/` |
| RG35XX Pro | `sun50i-h700-anbernic-rg35xx-pro` | same dts directory. Model string `Anbernic RG35XX Pro` |
| RG35XX H | `sun50i-h700-anbernic-rg35xx-h` | Linux 7.3.9 tree, plus the H700 patch series |
| RG35XX H, rev6 panel | `sun50i-h700-anbernic-rg35xx-h-rev6-panel` | dts directory |
| RG35XX SP | `sun50i-h700-anbernic-rg35xx-sp` | Linux 7.3.9 tree, plus the H700 patch series |
| RG35XX SP, v2 panel | `sun50i-h700-anbernic-rg35xx-sp-v2-panel` | dts directory |
| RG35XX (2024) | `sun50i-h700-anbernic-rg35xx-2024` | Linux 7.3.9 tree, plus the H700 patch series |
| RG35XX (2024), rev6 panel | `sun50i-h700-anbernic-rg35xx-2024-rev6-panel` | dts directory |
| RG40XX H | `sun50i-h700-anbernic-rg40xx-h` | dts directory. Model string `Anbernic RG40XX H` |
| RG40XX H, v2 panel | `sun50i-h700-anbernic-rg40xx-h-v2-panel` | dts directory. Panel compatible `anbernic,rg40xx-v2-panel` (4.0 inch, 640×480) |
| RG40XX V | `sun50i-h700-anbernic-rg40xx-v` | dts directory. Model string `Anbernic RG40XX V` |
| RG40XX V, v2 panel | `sun50i-h700-anbernic-rg40xx-v-v2-panel` | dts directory |
| RG28XX | `sun50i-h700-anbernic-rg28xx` | dts directory. Model string `Anbernic RG28XX`. Panel is rotated 270 degrees |

The build produces one file, `Rediviva-H700.aarch64-YYYYMMDD-DDR4.img.gz`. `projects/Rediviva/devices/H700/packages/u-boot/package.mk` still installs both SPL binaries at `/usr/share/bootloader/` (`H700_DDR3_u-boot-sunxi-with-spl.bin` and `H700_DDR4_u-boot-sunxi-with-spl.bin`). `projects/Rediviva/bootloader/mkimage` copies those same two files onto the FAT boot partition (label `REDIVIVA`) at `bootloader/H700_DDR3_u-boot-sunxi-with-spl.bin` and `bootloader/H700_DDR4_u-boot-sunxi-with-spl.bin`. The raw DDR4 write at 8 KiB is unchanged. Each file is 666105 bytes. On the 2048 MiB FAT volume, 4 KiB clusters, the directory plus both files allocate 1339392 bytes. `projects/Rediviva/devices/H700/bootloader/update.sh` picks the matching U-Boot from the `vdd-dram` regulator (1.2 V DDR3, 1.1 V DDR4) and writes it at 8 KiB. It adds or removes `FDTOVERLAYS /overlays/sun50i-h700-anbernic-rg35xx-2024-ddr3.dtbo` in `extlinux/extlinux.conf` so that line matches the bootloader it wrote. It also refreshes the two FAT copies from `/usr/share/bootloader/` and leaves any other file in `bootloader/` in place. `check_update()` in `projects/Rediviva/packages/sysutils/busybox/scripts/init` replaces KERNEL and SYSTEM, then runs `update.sh`. It does not copy a new `extlinux.conf`, and it does not delete `bootloader/`.

The DDR3 overlay source is `projects/Rediviva/packages/kernel-drivers/device-tree-overlays/sources/H700/sun50i-h700-anbernic-rg35xx-2024-ddr3.dts`. That package builds every dts under `sources/H700/` and installs the dtbo files to `/usr/share/bootloader/overlays`. `projects/Rediviva/bootloader/mkimage` copies that `overlays/` directory onto the FAT partition, so the DDR4 image still carries `overlays/sun50i-h700-anbernic-rg35xx-2024-ddr3.dtbo`.

## Removed H700 boards

These were in the old image list and are not 640×480.

| Board | Device tree | Panel |
| --- | --- | --- |
| RG34XX | `sun50i-h700-anbernic-rg34xx` | `anbernic,rg34xx-panel`, 720×480 |
| RG34XX-SP | `sun50i-h700-anbernic-rg34xx-sp` | `anbernic,rg34xx-sp-panel`, 720×480 |
| RG34XX-SP, v2 panel | `sun50i-h700-anbernic-rg34xx-sp-v2-panel` | `anbernic,rg34xx-sp-v2-panel` |
| RG-SP | `sun50i-h700-anbernic-rg-sp` | same 720×480 v2 panel. Model string was `Anbernic RG-SP`. This is not the RG35XX SP |
| RG CubeXX | `sun50i-h700-anbernic-rgcubexx` | `anbernic,rgcubexx-panel`, 720×720 |

The dts files for those five boards were deleted from `projects/Rediviva/devices/H700/linux/dts/allwinner/`. Their panel blobs were removed from `projects/Rediviva/devices/H700/config/kernel-firmware.dat` and from the H700 firmware copy in `projects/Rediviva/packages/linux/package.mk`. The generic MIPI panel binding in `projects/Rediviva/devices/H700/patches/linux/0110-v2_20250226_kikuchan98_drm_panel_add_generic_mipi_panel_driver.patch` no longer lists `anbernic,rg34xx-panel` or `anbernic,rgcubexx-panel`. The new-file hunk header is `@@ -0,0 +1,115 @@`, matching the 115 lines that remain, so `patch` finishes that hunk before the mailbox separator.

`0153-enable-rgb-leds.patch` only edits `sun50i-h700-anbernic-rg35xx-2024.dts`. Its old diffstat named the CubeXX tree, but the patch body never contained that hunk.

## Where a board becomes a bootable image

`projects/Rediviva/config.xml` is the list. `distributions/Rediviva/config/functions` reads it:

- `SUBDEVICES` is every child that has `mkimage_options`. For H700 that is `DDR4` only, so `scripts/image` builds one image. `scripts/mkimage` appends `-DDR4` to the filename.
- `get_kernel_make_extracmd` turns each `<file>` into a kernel make target (`allwinner/<name>.dtb`). That string is `KERNEL_MAKE_EXTRACMD` in `projects/Rediviva/devices/H700/options`.
- `projects/Rediviva/packages/linux/package.mk` copies out-of-tree dts into the kernel tree, builds those targets, then installs a dtb only when its name is in `config.xml`.

Base trees that are not in `devices/H700/linux/dts/` still build, because they ship inside the Linux 7.3.9 tarball (`projects/Rediviva/packages/linux/package.mk`, `PKG_VERSION="7.3.9"`) and the H700 patch series edits them. Those four are `rg35xx-2024`, `rg35xx-h`, `rg35xx-plus`, and `rg35xx-sp`.

## Build entry points

| Location | What it does now |
| --- | --- |
| `Makefile` | `world` and `make` build `DEVICE=H700` only. `make update` uses H700 |
| `config/options` | Defaults are `DISTRO=Rediviva`, `PROJECT=Rediviva`, `DEVICE=H700`. Any other distro, project, or device stops the build before those files are read |
| `scripts/check-h700-support` | Requires the DDR4 `<file>` list to be the 14 trees above, rejects a DDR3 image subdevice, requires the DDR3 overlay source, and requires the six 640×480 panel blobs. A 720 or 720×720 panel or tree fails the build |
| `scripts/test-h700-support` | Checks a valid H700 config, a rejected SoC, a rejected project, a rejected distro, and the board and panel names |
| `scripts/test-h700-update-extlinux` | Runs `update.sh` with a fake vdd-dram sysfs and checks that the DDR3 FDTOVERLAYS line is added, kept, or removed with the SPL. Also checks that `bootloader/` on the FAT mount is refreshed and that an extra file there is kept |
| `scripts/check-h700-fat-bootloaders` | Fails if the image script stops copying both SPL binaries to `/bootloader` on the FAT partition, if the raw 8 KiB DDR4 write changes, or if `SYSTEM_SIZE` cannot hold that copy |

There is no `.github/workflows` directory in this tree. Release and nightly matrices are not configured here. `.github` only has an issue template and a pull-request template.

`tools/imgburn.sh` selects an image by device name. `H700` and `H700-DDR4` both match `Rediviva-H700.aarch64-*-DDR4.img.gz`. There is no second image for `H700-DDR3` to select.

## Device directories that were removed

`projects/Rediviva/devices/` now contains only `H700`. These SoC trees were deleted, including their kernels, U-Boot, and bootloaders:

`AMD64`, `RK3326`, `RK3399`, `RK3566`, `RK3576`, `RK3588`, `S922X`, `SM4450`, `SM6115`, `SM8250`, `SM8550`, `SM8650`, `SM8750`.

`documentation/PER_DEVICE_DOCUMENTATION/` now contains only `H700`.

## Quirks

Runtime quirks are selected by the built-in `HW_DEVICE` value and by the device-tree `model` string (`projects/Rediviva/packages/sysutils/sleep/sources/sleep.sh`).

`projects/Rediviva/packages/hardware/quirks/package.mk` now installs `platforms/${DEVICE}` only. The only platform directory left is `platforms/H700`.

Per-model directories left, because those model strings exist on kept boards:

- `projects/Rediviva/packages/hardware/quirks/devices/Anbernic RG40XX H`
- `projects/Rediviva/packages/hardware/quirks/devices/Anbernic RG40XX V`

RG35XX, RG35XX Plus, RG35XX H, RG35XX SP, RG35XX Pro, and RG28XX never had their own quirk directory. They use `platforms/H700`. Every other model directory (Anbernic RK boards, AYANEO, AYN, Powkiddy, Retroid, and `Anbernic RG CubeXX`) was deleted.

## Package trees named after another SoC

The build installs `config/${DEVICE}`, `sources/${DEVICE}`, or `patches/${DEVICE}`. Directories whose name was another SoC were deleted under `projects/Rediviva/packages/`. H700 directories that the image still builds were kept, including:

- `projects/Rediviva/packages/emulators/libretro/retroarch/sources/H700`
- `projects/Rediviva/packages/apps/m8c/config/H700`
- `projects/Rediviva/packages/audio/alsa-ucm-conf/patches/H700`
- `projects/Rediviva/packages/tools/atf/patches/H700`
- `projects/Rediviva/packages/kernel-drivers/device-tree-overlays/sources/H700`

These standalone trees are back in the source for a later restoration. The H700 emulator recipe does not build them:

- `projects/Rediviva/packages/emulators/standalone/dsperate-sa/config/H700`
- `projects/Rediviva/packages/emulators/standalone/mupen64plus-sa/mupen64plus-sa-core/config/H700`
- `projects/Rediviva/packages/emulators/standalone/mupen64plus-sa/mupen64plus-sa-input-sdl/config/H700`
- `projects/Rediviva/packages/emulators/standalone/yabasanshiro-sa`
- `projects/Rediviva/packages/emulators/standalone/openbor`
- `projects/Rediviva/packages/emulators/standalone/hypseus-singe`

Overlay sources for RK3566, RK3588, and S922X were deleted.

`projects/Rediviva/packages/apps/device-switch/` only had an RK3326 script. That script is gone. The package install is a no-op unless `scripts/${DEVICE}/device-switch` exists. Nothing in the H700 dependency tree calls this package.

## Input maps

Removed RetroArch profiles that named another handheld, under `projects/Rediviva/packages/emulators/libretro/retroarch/retroarch-joypads/gamepads/`:

`AYN Odin2 Gamepad`, `GameForce ACE Gamepad`, `GO-Super Gamepad`, `GO-Ultra Gamepad`, `RGB20S Gamepad`, `Retro Lite CM5 Gamepad`, `XU10 Gamepad`, `XU Mini M Gamepad`, `gkd_pixel2_joypad`, `odroidgo2_joypad`, `odroidgo2_v11_joypad`, `odroidgo3_joypad`, `r33s_joypad`, `r36s_Gamepad`, `rg552_joypad`, `rg_arc_joypad`.

The same handheld names were removed from `projects/Rediviva/packages/rediviva/config/emulationstation/es_input.cfg`. `H700 Gamepad` stays. USB pads (Xbox, DualSense, 8BitDo, keyboard) stay.

`projects/Rediviva/packages/emulators/libretro/retroarch/retroarch-joypads/gamepads/H700 Gamepad.cfg` is the onboard pad. Its display name is `Anbernic RG35XX Gamepad`.

`projects/Rediviva/packages/emulators/standalone/yabasanshiro-sa/config/devices/keymapv2_rg_arc_joypad.json` was the only per-pad map in that directory, and it was for the RG Arc. The install copies that directory only when it has files. The H700 recipe still launches Saturn with the yabasanshiro libretro core.

## Removed because nothing in the H700 image used them

These directories were other products. Package lookup for `PROJECT=Rediviva` does not search them, and no script, Makefile rule, or Rediviva package referenced them. They are gone:

- `projects/Allwinner`, `projects/Amlogic`, `projects/ARM`, `projects/Generic`, `projects/NXP`, `projects/Qualcomm`, `projects/RPi`, `projects/Rockchip`, `projects/Samsung`
- `distributions/LibreELEC` and `distributions/LEIoT`
- `tools/RPi`

The same pass removed packages whose only callers were those other SoCs: `rkbin`, `rkmpp`, `librga`, `mkbootimg`, `extra-firmware`, `generic-dsi`, `mali-bifrost`, `libmali-vulkan`, `g610-mali-csffw`, and `ap6611s`. The Rockchip RK817 kernel patches, the Rockchip UCM overlay, and the 720×480 / 720×720 panel blobs are gone with them.

`projects/Rediviva/packages/apps/portmaster/sources/control.txt` only matches the model strings in the table above. RG35XX H, RG40XX H, and RG35XX Pro report two analog sticks. RG40XX V reports one. RG35XX Plus, RG35XX 2024, RG35XX SP, and RG28XX report none. An unmatched model uses that no-stick profile. It does not report itself as an RG552.

## Left in the tree on purpose

**Shared build infrastructure.** `packages/`, `config/`, `scripts/`, `tools/` (other than `tools/RPi`), `distributions/Rediviva`, and `projects/Rediviva` are the image build. H700 uses them.

**Graphics the H700 image actually links.** `GRAPHIC_DRIVERS` is `panfrost` and `OPENGLES` is `mesa`. `libmali` stays so a Mali-G31 blob can still be built if that package is selected. `MALI_FAMILY` is `g31`. Wayland, sway, and wlroots stay. The H700 device-tree overlay package stays because `REDIVIVA_DEVICE_TREE_OVERLAYS` is `yes`.

**Kernel suspend patches.** `projects/Rediviva/devices/H700/patches/linux/0158`, `0161`, `0162`, and `0163` gate clocks and pads on the H700. Their commit text records measurements taken on an RG34XX-SP. The comments stay. The board itself is not in the image.

**Emulator game systems.** `config/emulators/*.conf` names game systems (Game Boy, Mega Duck, and the rest). Those are not handheld boards.

**Licenses and credits.** SPDX headers, the LibreELEC and ROCKNIX copyright lines, `README.md` attribution, and the CC0, CC BY 4.0, and OFL files stay. The docker helper in `tools/docker` is the LibreELEC container. Its image tag is still `libreelec`. The example build command is `PROJECT=Rediviva DEVICE=H700`.

**Generic runtime tests.** Some scripts still test `DEVICE_HAS_DUAL_SCREEN`. Nothing in this tree sets that variable, so those branches do not run. They are ordinary conditionals, not a second device.
