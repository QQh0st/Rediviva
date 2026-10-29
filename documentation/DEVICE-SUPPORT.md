# Device support

This fork builds and boots Anbernic Allwinner H700 handhelds with a 640×480 panel. Other ROCKNIX devices are removed from the image list, the build, and the boot trees.

DDR3 and DDR4 stay. Both RAM types shipped on these same models. Panel revisions stay too. A rev6 or v2 panel is the same handheld with a later LCD, still 640×480.

## Kept models

| Model | Device tree | Where the tree lives |
| --- | --- | --- |
| RG35XX Plus | `sun50i-h700-anbernic-rg35xx-plus` | Linux 7.2 tree, plus `projects/ROCKNIX/devices/H700/patches/linux/` |
| RG35XX Plus, rev6 panel | `sun50i-h700-anbernic-rg35xx-plus-rev6-panel` | `projects/ROCKNIX/devices/H700/linux/dts/allwinner/` |
| RG35XX Pro | `sun50i-h700-anbernic-rg35xx-pro` | same dts directory. Model string `Anbernic RG35XX Pro` |
| RG35XX H | `sun50i-h700-anbernic-rg35xx-h` | Linux 7.2 tree, plus the H700 patch series |
| RG35XX H, rev6 panel | `sun50i-h700-anbernic-rg35xx-h-rev6-panel` | dts directory |
| RG35XX SP | `sun50i-h700-anbernic-rg35xx-sp` | Linux 7.2 tree, plus the H700 patch series |
| RG35XX SP, v2 panel | `sun50i-h700-anbernic-rg35xx-sp-v2-panel` | dts directory |
| RG35XX (2024) | `sun50i-h700-anbernic-rg35xx-2024` | Linux 7.2 tree, plus the H700 patch series |
| RG35XX (2024), rev6 panel | `sun50i-h700-anbernic-rg35xx-2024-rev6-panel` | dts directory |
| RG40XX H | `sun50i-h700-anbernic-rg40xx-h` | dts directory. Model string `Anbernic RG40XX H` |
| RG40XX H, v2 panel | `sun50i-h700-anbernic-rg40xx-h-v2-panel` | dts directory. Panel compatible `anbernic,rg40xx-v2-panel` (4.0 inch, 640×480) |
| RG40XX V | `sun50i-h700-anbernic-rg40xx-v` | dts directory. Model string `Anbernic RG40XX V` |
| RG40XX V, v2 panel | `sun50i-h700-anbernic-rg40xx-v-v2-panel` | dts directory |
| RG28XX | `sun50i-h700-anbernic-rg28xx` | dts directory. Model string `Anbernic RG28XX`. Panel is rotated 270 degrees |

The image still produces two files, `H700-DDR4` and `H700-DDR3`. `projects/ROCKNIX/devices/H700/bootloader/update.sh` picks the matching U-Boot from the `vdd-dram` regulator (1.2 V DDR3, 1.1 V DDR4). The DDR3 image adds `sun50i-h700-anbernic-rg35xx-2024-ddr3.dtbo` from `projects/ROCKNIX/packages/kernel-drivers/device-tree-overlays/sources/H700/`.

## Removed H700 boards

These were in the old image list and are not 640×480.

| Board | Device tree | Panel |
| --- | --- | --- |
| RG34XX | `sun50i-h700-anbernic-rg34xx` | `anbernic,rg34xx-panel`, 720×480 |
| RG34XX-SP | `sun50i-h700-anbernic-rg34xx-sp` | `anbernic,rg34xx-sp-panel`, 720×480 |
| RG34XX-SP, v2 panel | `sun50i-h700-anbernic-rg34xx-sp-v2-panel` | `anbernic,rg34xx-sp-v2-panel` |
| RG-SP | `sun50i-h700-anbernic-rg-sp` | same 720×480 v2 panel. Model string was `Anbernic RG-SP`. This is not the RG35XX SP |
| RG CubeXX | `sun50i-h700-anbernic-rgcubexx` | `anbernic,rgcubexx-panel`, 720×720 |

The dts files for those five boards were deleted from `projects/ROCKNIX/devices/H700/linux/dts/allwinner/`. Their panel blobs were removed from `projects/ROCKNIX/devices/H700/config/kernel-firmware.dat` and from the H700 firmware copy in `projects/ROCKNIX/packages/linux/package.mk`. The generic MIPI panel binding in `projects/ROCKNIX/devices/H700/patches/linux/0110-v2_20250226_kikuchan98_drm_panel_add_generic_mipi_panel_driver.patch` no longer lists `anbernic,rg34xx-panel` or `anbernic,rgcubexx-panel`. The new-file hunk header is `@@ -0,0 +1,115 @@`, matching the 115 lines that remain, so `patch` finishes that hunk before the mailbox separator.

`0153-enable-rgb-leds.patch` only edits `sun50i-h700-anbernic-rg35xx-2024.dts`. Its old diffstat named the CubeXX tree, but the patch body never contained that hunk.

## Where a board becomes a bootable image

`projects/ROCKNIX/config.xml` is the list. `distributions/ROCKNIX/config/functions` reads it:

- `SUBDEVICES` is every child that has `mkimage_options`. For H700 that is `DDR4` and `DDR3`, so `scripts/image` builds one image per RAM type.
- `get_kernel_make_extracmd` turns each `<file>` into a kernel make target (`allwinner/<name>.dtb`). That string is `KERNEL_MAKE_EXTRACMD` in `projects/ROCKNIX/devices/H700/options`.
- `projects/ROCKNIX/packages/linux/package.mk` copies out-of-tree dts into the kernel tree, builds those targets, then installs a dtb only when its name is in `config.xml`.

Base trees that are not in `devices/H700/linux/dts/` still build, because they ship inside the Linux 7.2 tarball (`projects/ROCKNIX/packages/linux/package.mk`, `PKG_VERSION="7.2"`) and the H700 patch series edits them. Those four are `rg35xx-2024`, `rg35xx-h`, `rg35xx-plus`, and `rg35xx-sp`.

## Build and CI entry points

| Location | What it does now |
| --- | --- |
| `Makefile` | `world` and `make` build `DEVICE=H700` only. `make update` uses H700 |
| `config/options` | Default `DEVICE` is `H700`. Any other `PROJECT=ROCKNIX` device stops the build |
| `.github/workflows/build-nightly.yml` | Matrix is H700 only, including the scheduled run |
| `.github/workflows/update-kernel-configs-docs.yml` | Matrix is H700 only |
| `.github/workflows/update-mirror-sources.yml` | Matrix is H700 only |
| `tools/imgburn.sh` | Usage example is H700 |
| `.github/scripts/generate-release-body.sh` | Reads `config.xml`, so release notes follow the trimmed list |

These workflows still contain `if:` lines that name other SoCs. They do not add those SoCs to the matrix. For an H700 build they either still run (`build-aarch64.yml`, which includes H700) or they stay skipped, which is how H700 already behaved:

- `.github/workflows/build-aarch64-emu-libretro.yml`
- `.github/workflows/build-aarch64-emu-standalone.yml`
- `.github/workflows/build-aarch64-qt6.yml`
- `.github/workflows/build-aarch64-toolchain.yml`
- `.github/workflows/build-aarch64.yml`

## Device directories that were removed

`projects/ROCKNIX/devices/` now contains only `H700`. These SoC trees were deleted, including their kernels, U-Boot, and bootloaders:

`AMD64`, `RK3326`, `RK3399`, `RK3566`, `RK3576`, `RK3588`, `S922X`, `SM4450`, `SM6115`, `SM8250`, `SM8550`, `SM8650`, `SM8750`.

`documentation/PER_DEVICE_DOCUMENTATION/` now contains only `H700`.

## Quirks

Runtime quirks are selected by the built-in `HW_DEVICE` value and by the device-tree `model` string (`projects/ROCKNIX/packages/sysutils/sleep/sources/sleep.sh`).

`projects/ROCKNIX/packages/hardware/quirks/package.mk` now installs `platforms/${DEVICE}` only. The only platform directory left is `platforms/H700`.

Per-model directories left, because those model strings exist on kept boards:

- `projects/ROCKNIX/packages/hardware/quirks/devices/Anbernic RG40XX H`
- `projects/ROCKNIX/packages/hardware/quirks/devices/Anbernic RG40XX V`

RG35XX, RG35XX Plus, RG35XX H, RG35XX SP, RG35XX Pro, and RG28XX never had their own quirk directory. They use `platforms/H700`. Every other model directory (Anbernic RK boards, AYANEO, AYN, Powkiddy, Retroid, and `Anbernic RG CubeXX`) was deleted.

## Package trees named after another SoC

The build installs `config/${DEVICE}`, `sources/${DEVICE}`, or `patches/${DEVICE}`. Directories whose name was another SoC were deleted under `projects/ROCKNIX/packages/`. H700 directories were kept, including:

- `projects/ROCKNIX/packages/emulators/libretro/retroarch/sources/H700`
- `projects/ROCKNIX/packages/emulators/standalone/flycast-sa/config/H700`
- `projects/ROCKNIX/packages/emulators/standalone/duckstation-sa/config/H700`
- `projects/ROCKNIX/packages/emulators/standalone/drastic-sa/config/H700`
- `projects/ROCKNIX/packages/emulators/standalone/dsperate-sa/config/H700`
- `projects/ROCKNIX/packages/emulators/standalone/mupen64plus-sa/mupen64plus-sa-core/config/H700`
- `projects/ROCKNIX/packages/emulators/standalone/mupen64plus-sa/mupen64plus-sa-input-sdl/config/H700`
- `projects/ROCKNIX/packages/emulators/standalone/ppsspp-sa/sources/H700`
- `projects/ROCKNIX/packages/apps/m8c/config/H700`
- `projects/ROCKNIX/packages/audio/alsa-ucm-conf/patches/H700`
- `projects/ROCKNIX/packages/tools/atf/patches/H700`
- `projects/ROCKNIX/packages/kernel-drivers/device-tree-overlays/sources/H700`

Overlay sources for RK3566, RK3588, and S922X were deleted.

`projects/ROCKNIX/packages/apps/device-switch/` only had an RK3326 script. That script is gone. The package install is a no-op unless `scripts/${DEVICE}/device-switch` exists. Nothing in the H700 dependency tree calls this package.

## Input maps

Removed RetroArch profiles that named another handheld, under `projects/ROCKNIX/packages/emulators/libretro/retroarch/retroarch-joypads/gamepads/`:

`AYN Odin2 Gamepad`, `GameForce ACE Gamepad`, `GO-Super Gamepad`, `GO-Ultra Gamepad`, `RGB20S Gamepad`, `Retro Lite CM5 Gamepad`, `XU10 Gamepad`, `XU Mini M Gamepad`, `gkd_pixel2_joypad`, `odroidgo2_joypad`, `odroidgo2_v11_joypad`, `odroidgo3_joypad`, `r33s_joypad`, `r36s_Gamepad`, `rg552_joypad`, `rg_arc_joypad`.

The same handheld names were removed from `projects/ROCKNIX/packages/rocknix/config/emulationstation/es_input.cfg`. `H700 Gamepad` stays. USB pads (Xbox, DualSense, 8BitDo, keyboard) stay.

`projects/ROCKNIX/packages/emulators/standalone/yabasanshiro-sa/config/devices/keymapv2_rg_arc_joypad.json` was the only per-pad map in that directory, and it was for the RG Arc. The install copies that directory only when it has files.

`projects/ROCKNIX/packages/emulators/libretro/retroarch/retroarch-joypads/gamepads/H700 Gamepad.cfg` is the onboard pad. Its display name is `Anbernic RG35XX Gamepad`.

## Left in the tree on purpose

These do not add a bootable board. `config/options` rejects `DEVICE` other than `H700` before a package recipe runs.

**LibreELEC project trees.** The ROCKNIX image is `PROJECT=ROCKNIX`. Package lookup does not search the other project directories. They are the upstream LibreELEC ports, not the handheld image:

- `projects/Allwinner` (A64, H2-plus, H3, H5, H6, R40)
- `projects/Amlogic`
- `projects/ARM`
- `projects/Generic`
- `projects/NXP`
- `projects/Qualcomm`
- `projects/Rockchip` (RK3288, RK3328, RK3399, RK356X, RK3576, RK3588 SBCs)
- `projects/RPi`
- `projects/Samsung`
- `distributions/LibreELEC` and `distributions/LEIoT`

**SoC branches inside shared recipes.** These files still name other SoCs in `case` statements. The H700 arm is the one that runs. Rewriting them does not change which board boots, and it is easy to break the H700 flags while doing it:

`projects/ROCKNIX/packages/linux/package.mk`, `graphics/vulkan-wsi-layer/package.mk`, `graphics/gpudriver/package.mk`, `graphics/libmali/package.mk`, `graphics/libmali-vulkan/package.mk`, `graphics/mesa/package.mk`, `wayland/compositor/sway/package.mk`, `wayland/lib/wlroots/package.mk`, `virtual/gamesupport/package.mk`, `devel/glibc/package.mk`, `devel/libfmt/package.mk`, `debug/strace/package.mk`, `compat/box64/package.mk`, `compat/box86/package.mk`, `multimedia/mpv/package.mk`, `multimedia/rkmpp/package.mk`, `multimedia/ffmpeg/package.mk`, `linux-firmware/kernel-firmware/package.mk`, `linux-firmware/extra-firmware/package.mk`, `linux-firmware/g610-mali-csffw/package.mk`, `linux-drivers/mali-bifrost/package.mk`, `kernel-drivers/device-tree-overlays/package.mk`, `misc/modules/package.mk`, `rocknix/package.mk`, `apps/sdltouchtest/package.mk`, `apps/gamepadtester/package.mk`, `apps/mangohud/package.mk`, `tools/rkbin/package.mk`, and the per-core `package.mk` files under `emulators/standalone/mupen64plus-sa/`, plus `mednafen`, `melonds-sa`, `drastic-sa`, `dsperate-sa`, `scummvm-sa`, `aethersx2-sa`, `armsx2-sa`, `parallel-n64-lr`, and `pokemini-lr`.

**Runtime scripts with a branch for another handheld.** They key off `HW_DEVICE` or `QUIRK_DEVICE`. On this image `HW_DEVICE` is H700, and the model strings are the models in the table above:

- `projects/ROCKNIX/packages/rocknix/sources/scripts/runemu.sh`
- `projects/ROCKNIX/packages/rocknix/sources/scripts/setsettings.sh`
- `projects/ROCKNIX/packages/rocknix/sources/scripts/bezels.sh`
- `projects/ROCKNIX/packages/emulators/standalone/yabasanshiro-sa/scripts/start_yabasanshiro.sh`
- `projects/ROCKNIX/packages/emulators/standalone/melonds-sa/scripts/start_melonds.sh`
- `projects/ROCKNIX/packages/emulators/standalone/azahar-sa/scripts/start_azahar.sh`
- `projects/ROCKNIX/packages/emulators/standalone/steam/scripts/start_steam.sh`
- `projects/ROCKNIX/packages/emulators/standalone/mednafen/scripts/start_mednafen.sh`
- `projects/ROCKNIX/packages/tools/gamepadcalibration/scripts/GPcal.sh`
- `projects/ROCKNIX/packages/apps/qterminal/scripts/qterminal.sh`
- `projects/ROCKNIX/packages/virtual/emulators/sources/Start MelonDS.sh`

Emulator packages that copy `config/${DEVICE}` and never had an H700 directory (dolphin, cemu, rpcs3, xemu, supermodel, azahar, aethersx2, and the rest) are unchanged. They were already outside the H700 package set. Their other-SoC config directories are gone.
