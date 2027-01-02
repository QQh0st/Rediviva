# Decisions

This file records settled Rediviva decisions, one line each, with the date, the decision, why, and the PR when there is one.
Add a line when a decision is settled, newest at the bottom of its section. Read this file before searching old chats or changing settled behavior.

## Hardware and performance

| Date | Decision | Why | PR |
| --- | --- | --- | --- |
| 2026-10-28 | Build only for 640x480 Allwinner H700 handhelds, and refuse any other target. | Focusing on one SoC and one screen size makes H700-specific code possible. | #8, #21 |
| 2026-11-10 | Sleep saves a running RetroArch game to a save state, and the sleep timer suspends instead of only blanking the screen. | True sleep with instant wake is a headline feature. | #25 |
| 2026-11-23 | Ship one DDR4 image for both memory types, with both bootloaders on the FAT boot partition so the flasher can switch DDR3 boards. | Every supported device has a DDR4 variant, and DDR3 differs only in the bootloader and one overlay line. | #36, #40 |
| 2026-11-29 | Before suspend, raise a very low backlight to a wake-safe floor, and restore the saved brightness on wake. | At the lowest brightness the panel stayed black after wake. | #45 |
| 2026-12-09 | Do not turn off Wi-Fi to save power. | Users rely on Wi-Fi for Syncthing, RetroAchievements and netplay. | |
| 2026-12-12 | Test each PR on a fresh flash until in-place updates were proven safe. | An update that restored the DDR4 bootloader could leave DDR3 boards unable to boot. | |
| 2026-12-12 | On shutdown, blank the panel and mute the DAC before powering off. | This stops the boot splash flashing on shutdown and the speaker pop on power off. | #69 |
| 2026-12-12 | Tested devices are the RG35XX Pro (DDR4), RG35XX SP (DDR3) and RG40XX V (DDR3); the other five models are targeted, not yet confirmed. | The three tested models cover all three RAM variants. | #63 |
| 2026-12-16 | The CPU boost clock is on by default only for N64, Dreamcast, PSP, Saturn and Nintendo DS, and is restored when the game exits. | These heavy systems gain from the boost, while light systems should not run pinned at full speed. | #74 |
| 2026-12-16 | The default CPU governor is schedutil, with a one-time move from ondemand for existing cards. | It was expected to help bursty workloads and to get updates more often than ondemand. | #74 |
| 2026-12-18 | Trim unused H700 kernel options, keeping USB Ethernet, Bluetooth HID and UHID, and HDMI CEC, and leaving Btrfs off. | Rediviva supports one SoC, so unused drivers only add size and boot time. | #83, #85, #87 |
| 2026-12-21 | The boot splash plays a short haptic burst, then a ramp while the wordmark fades in. | Haptics at startup make the boot feel finished. | #89 |
| 2026-12-21 | Hotkeys play a 0.20 second pulse at 50 percent strength, and Settings has a Rumble switch that turns rumble off globally. | Feedback on completed hotkeys, with an off switch for users who do not want it. | #92 |
| 2026-12-28 | CPU turbo reaches 1800 MHz for the boost systems, and it is not a user setting. | muOS reaches 1800 MHz on the same chip, and turbo should apply only to specific systems. Reversed: the boost top was 1512 MHz from #74. | #102 |
| 2026-12-28 | Thermal passive trips are 75 C and 85 C with cooling maps for the CPU and GPU, and the critical trip stays 110 C. | Mainline had no cooling maps, so nothing throttled before the 110 C shutdown; the trips match muOS. | #102 |
| 2026-12-28 | The GPU stays capped at 600 MHz by default, and a per-system maxgpuclock line can raise it to 648, 756 or 816 MHz. | CPU and GPU boost should be tested separately per console before any GPU boost is on by default. | #103 |
| 2026-12-28 | Mini HDMI carries audio, switches to the TV on plug, and returns to the speaker at the saved volume on unplug. | HDMI audio was a priority, and the H700 has no HDMI CEC. | #105 |

## Emulators and defaults

| Date | Decision | Why | PR |
| --- | --- | --- | --- |
| 2026-11-09 | Handheld systems default to the LCD shader, TV consoles to the CRT shader, and overlays stay off. | Picture defaults tuned for the 640x480 screen. | #23 |
| 2026-11-12 | PlayStation uses the 64-bit PCSX ReARMed core. | Prefer 64-bit cores on H700 unless compatibility needs 32-bit. | |
| 2026-11-25 | A system is included when about 40 percent of its library runs full speed, and 64-bit cores are preferred. | Only ship systems that play well on the H700. | |
| 2026-11-25 | DraStic is not shipped for Nintendo DS. | It is closed source. | |
| 2026-11-25 | Rewind is on only for SNES-generation and older systems plus GBA, off for PS1 and newer, with 2 rewind frames. | Rewind costs little on light systems and too much on heavier ones. | #38 |
| 2026-11-25 | A fresh card uses the XMB RetroArch menu, auto-incrementing save states with 25 kept per game, and muted fast-forward audio. | XMB suits the screen, and defaults apply on fresh installs only. | #38 |
| 2026-11-25 | Fresh-install defaults never overwrite settings already on a card. | An update or reflash must keep the user's setup. | |
| 2026-12-02 | Screenshots stay off by default on a fresh image. | Kept the existing default when the themed screenshot popup was added. | #51 |
| 2026-12-07 | Fresh XMB defaults are Scale Factor 1.40, Shader Pipeline Off, Color Theme Gray Dark and Shadow Effects Off. | The stock XMB look did not suit 640x480. | #58 |
| 2026-12-15 | Standalone arqN64 replaces RetroArch mupen64plus-next for N64 and N64 Disk Drive. | Its frame skip was seen as the key to full playability. | #73 |
| 2026-12-22 | Dreamcast, Naomi and Atomiswave default to standalone Flycast pinned to upstream master. | Standalone Flycast beat the libretro core on the same commit, and arqDC was far too slow. | #93 |
| 2026-12-22 | PSP and PSP Minis default to standalone PPSSPP 2.0.2. | It held 60 FPS where the RetroArch builds ran far slower. | #93 |
| 2026-12-23 | Standalone Flycast defaults turn on per-strip sorting and automatic frame skipping, and turn off linear interpolation, shadows, fog and delay frame swapping. | Low risk, with a large impact on some games. | #93 |
| 2026-12-25 | Nintendo DS uses DSperate 4.6.0, and ships DSperate 2.1.1 so a one-time prompt can keep old save states working. | 4.6.0 cannot load 2.x save states, and the launcher has no core picker. | #99 |
| 2026-12-25 | Hold RetroArch at its current version until upstream tags a release newer than v1.22.2. | The newer untagged commits and the patch they needed were not wanted. | |
| 2026-12-30 | Remove 32-bit RetroArch, but keep lib32, box86 and the arm userspace. | No remaining core needed 32-bit RetroArch, but PortMaster armhf ports need the 32-bit libraries. | #115 |
| 2026-12-31 | Menu is the only hotkey modifier, the L1 hotkeys are removed, and force-quit is Menu + Select + Start. | Nothing should be bound to L1, and force-quit must not close the launcher. | #119 |
| 2026-12-31 | In PPSSPP, Menu + R1 saves a state and Menu + L1 loads one, matching RetroArch. | The two were swapped before. | #119 |
| 2027-01-01 | Do not carry the nuubOS PanVK Vulkan patches. | Vulkan was not an outright win over OpenGL and needed about 16 Mesa patches that upstream updates could break. | |

## Launcher and UI

| Date | Decision | Why | PR |
| --- | --- | --- | --- |
| 2026-10-29 | The launcher starts with no network dependency, and Wi-Fi is the only network service on by default. | The handheld must work fully offline. | |
| 2026-10-30 | A confirms and B goes back, matching the printed H700 face buttons. | The Onion layout had A and B the other way round. | #13 |
| 2026-11-12 | English is the only language for now. | Keeps the launcher simple while it is built out. | |
| 2026-11-16 | Wi-Fi uses iwd alone instead of NetworkManager, and USB gadget mode is dropped so USB-C is host and charging only. | A simpler Wi-Fi stack with one owner of saved networks. | #31 |
| 2026-11-17 | Long lists page a full screen at a time with Left and Right, keeping the cursor at the same on-screen position. | One paging behavior across the whole launcher. | #34 |
| 2026-11-28 | Recents is a two-tile page showing save-state screenshots, and game lists and Favorites show larger box art. | Save-state previews and readable art on the small screen. | #42, #43 |
| 2026-12-01 | Volume and brightness popups are themed bars with no numbers, using recolorable black-and-white glyphs. | The bars follow the active theme, and numbers stay in Settings. | #51 |
| 2026-12-03 | Read EmulationStation gamelist.xml, with miyoogamelist.xml as fallback, and never write it. | A ROM card from another device must keep working there. | #54 |
| 2026-12-07 | The stick LED color follows the theme. | The lighting should match the theme. | #59 |
| 2026-12-17 | Bluetooth pairing, status and audio follow the Wi-Fi screens, with X to disconnect and Y to forget. | One consistent network menu pattern, in plain language. | #81 |
| 2026-12-21 | USB game transfer is a service the user turns on from Services, not automatic. | The handheld cannot tell a charger from a PC. | #90 |
| 2026-12-21 | Favorites stores each game's rating, and Select sorts Favorites by title. | Opening Favorites should not read every gamelist. | #91 |
| 2026-12-29 | Settings groups less-used options under Device and System, and System holds System Upgrade and About. | A shorter top-level Settings list. | #109 |
| 2026-12-30 | About shows total memory rounded to the marketed size, and names storage SD1 and SD2. | Readable values without a duplicate storage row. | #109, #112 |
| 2026-12-30 | Ports, ScummVM and PICO-8 can be hidden and shown again from Hidden Systems, and hiding never deletes files. | Users can tidy the launcher and remove files themselves. | #113 |
| 2026-12-30 | Games lists a system only when its folder has a game and its emulator is installed, and an empty library shows how to copy games. | Do not crowd the interface with systems that have no games. | #114 |
| 2026-12-30 | Naomi, Atomiswave, PSP Minis, N64 Disk Drive and DSiWare are hidden by default. | These are variants of systems already shown. | #114 |
| 2026-12-30 | Unsupported and hack system folders are never deleted or renamed on either card. | TF2 must stay usable when moved to other devices such as a Steam Deck. | #114, #115 |
| 2026-12-31 | Theme Creator builds a theme on the handheld with a live preview, and saves it as a new theme. | Easier than editing theme.json by hand. | #117 |
| 2026-12-31 | Wi-Fi passwords and theme names use one shared QWERTY on-screen keyboard. | One keyboard for both, with shortcuts shown on the keys. | #117 |
| 2027-01-01 | The Games grid shows no playability badges, and the levels stay as a table in the user guide. | One rating per system was too coarse, and custom themes recolored the badges. Reversed: badges were added in #35. | #120 |

## Art and assets

| Date | Decision | Why | PR |
| --- | --- | --- | --- |
| 2026-11-07 | The Rediviva theme ships as the built-in Default on fresh flashes. | A consistent first look. | #17 |
| 2026-11-07 | New art and audio are CC BY 4.0, with an attribution file beside the asset. | Clear reuse terms separate from upstream branding. | #20 |
| 2026-11-17 | The boot splash is a timed 8 second Lewisia rediviva bloom that holds until the launcher starts. | Named for the plant, with no boot-progress sync. | #33 |
| 2026-11-28 | Home icons are a gear for Settings, a cartridge for Games, a pixel heart for Favorites and an open book for Recents. | Approved artwork for the Default theme. | #41 |
| 2026-12-07 | Game Boy and Game Boy Color share one Game Boy Color picture. | One picture for both systems. | #60 |
| 2026-12-08 | Ink is a monochrome theme made by tonal conversion of the Default art, and fresh cards still open Default. | A neutral theme that dark themes can reuse. | #60 |
| 2026-12-27 | Minimalist and Dot Matrix join Default and Ink as built-in themes, and fresh flashes still load Default. | Seed more themes that look clearly different from Default. | #101 |
| 2026-12-27 | Wi-Fi, Bluetooth and Services never draw fallback letter glyphs, on any theme. | The boxed two-letter fallbacks looked wrong. | #101 |
| 2026-12-31 | Theme Creator names accent colors, but fonts keep their actual font names. | Color names fit the branding, while font names must stay recognizable. | #117 |
| 2027-01-01 | New icons, tiles, glyphs and UI art are drawn and previewed at native size on a 640x480 screen for approval, then committed unchanged. | Cloud agents had produced bad art, such as the Atari tile that looked like a coat hanger. | |

## Build and packaging

| Date | Decision | Why | PR |
| --- | --- | --- | --- |
| 2026-11-11 | Build recipes and source are plain readable text, with no encoded build-time patches. | Readable, maintainable source. | #28 |
| 2026-11-11 | Plain make produces dev builds, RELEASE=yes produces release builds, and the image contacts no ROCKNIX servers. | Separate development and release builds without upstream phone-home. | #29 |
| 2026-11-22 | Keep a short AGENTS.md so cloud agents do not crawl the whole tree. | Faster, more focused agent work. | #37 |
| 2026-11-30 | Rename every ROCKNIX name with no compatibility fallbacks, keeping only copyright, credits and upstream fetch URLs. | Rediviva is a standalone distro with no installed base to migrate. | #47 |
| 2026-12-02 | Fresh cards use the root password Rediviva with SSH and Samba off, and Samba requires the root login with no guest access. | Network services stay off until the user turns them on, with no anonymous share access. | #50 |
| 2026-12-12 | Remove packages the H700 image never builds, and keep unpack-only build dependencies. | Leftover upstream packages kept turning up after earlier cleanups. | #64, #65, #67 |
| 2026-12-17 | Do not support in-place upgrades from ROCKNIX. | Keeps Rediviva free of ROCKNIX layout and config constraints. | |
| 2026-12-25 | Maintain packages in three tiers: weekly network and security, monthly user-facing and performance, and plumbing left alone unless required. | Focus update checks where they matter. | #100 |
| 2026-12-29 | Cloud agents use the saved environment that installs the host-check tools. | Agents should start with the build and check tools installed. | #110 |
| 2026-12-29 | Remove rclone and the inherited cloud backup feature; rsync and Syncthing stay. | It was never used or tested, and any future cloud backup should be designed from scratch. | #115 |

## Releases and docs

| Date | Decision | Why | PR |
| --- | --- | --- | --- |
| 2026-11-30 | Release notes go in the GitHub Release, and each release publishes the image and update archive with SHA-256 files. | One place for release notes and downloads. | |
| 2026-12-06 | The flashing guide lives only in the Rediviva Flasher repo, and Rediviva links to it. | Avoid maintaining two guides. | #56 |
| 2026-12-22 | Release versions move to the next unused number, so v0.3.1 followed v0.3.0. | Keep version numbers in order. | |
| 2026-12-31 | Known issues live in the release notes, and the README links to them. | The README should not need constant maintenance. | #118 |
| 2026-12-31 | The README points to docs/hotkeys.md, and the font list lives in docs/theming.md. | Hotkeys are easy to find, and fonts sit with the theming guide. | #118 |

## Process

| Date | Decision | Why | PR |
| --- | --- | --- | --- |
| 2026-12-01 | Cloud-agent briefs are drafted for review, and launched only after approval, with Fast mode off. | Review before spending tokens, and lower cost matters more than speed. | |
| 2026-12-01 | Open questions for a brief are asked in chat and answered in the brief, not left as TODO comments in the PR. | Keep PRs free of review notes. | |
| 2026-12-05 | Commits and PRs use the maintainer's name and GitHub noreply address, with no other usernames, personal emails or machine paths. | Privacy. | |
| 2026-12-31 | User-facing documentation plans get a marketing review before merge. | The marketing side understands the target audience better than people deep in the code. | |
| 2027-01-02 | Read this decisions log before searching old chats, and add a line whenever a decision is settled. | Settled decisions were being looked up in old chats again and again. | |
