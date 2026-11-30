# Rediviva system and home artwork (review only, not integrated)

Original AI-generated artwork in the Rediviva palette: charcoal #2B2A28, orchid #E8A0CC, champagne #D8BC7E, ivory #F4EBDD. No CyberOnion artwork was copied; CyberOnion was used only for filenames and canvas sizes. Brand names, logos and text were excluded from prompts, and the few that appeared were painted over (atari, ody).

License: CC BY 4.0. Daniel chose it for these pictures. The legal text is CC-BY-4.0.txt. Attribution: Rediviva system and home-screen artwork — Rediviva project (https://github.com/QQh0st/Rediviva), CC BY 4.0. This does not replace the CC0 dedication on the settings icons.

## Files
- systems/*.png: 54 files, 120x130 RGBA (53 new + approved gb.png, byte-identical).
- home/ic-{game,recent,favorite,setting}-{n,f}.png: 156x278 RGBA. This review draft's focused picture was a 156x164 orchid tile. The shipped files are the later code-drawn set. See "Home icons v5" below.
- large/: high-resolution extracted originals.
- contact/: actual-size contact sheets (charcoal), orchid overview, home sheet, 640x480 preview.
- build.py, contact.py, validate.py: deterministic processing scripts. sheets/ raw generations kept on box only.

## Not produced
- CyberOnion also has a sel/ folder with selected variants for all 64 system names, plus 8 -alt variants (dos-alt fc-alt gba-alt md-alt pico-alt scummvm-alt sfc-alt tic-alt) and search.png, video.png at 120x130. These were not made. Whether the Rediviva launcher reads sel/ is unconfirmed.

## Inventory
| file | category | represents | shape reference |
|---|---|---|---|
| 5200.png | console | Atari 5200 | https://commons.wikimedia.org/wiki/File:Atari-5200-4-Port-wController-L.jpg |
| 7800.png | console | Atari 7800 | https://commons.wikimedia.org/wiki/File:Atari-7800-Console-Set.jpg |
| atari.png | console | Atari 2600 | https://commons.wikimedia.org/wiki/File:Atari-2600-Wood-4Sw-Set.png |
| col.png | console | ColecoVision | https://commons.wikimedia.org/wiki/File:ColecoVision-wController-L.jpg |
| itv.png | console | Intellivision | https://commons.wikimedia.org/wiki/File:Intellivision-Console-Set.png |
| ody.png | console | Magnavox Odyssey 2 / Videopac | https://commons.wikimedia.org/wiki/File:Magnavox-Odyssey-2-Console-Set.jpg |
| fairchild.png | console | Fairchild Channel F | https://commons.wikimedia.org/wiki/File:Fairchild-Channel-F.jpg |
| vectrex.png | console | Vectrex | https://commons.wikimedia.org/wiki/File:Vectrex-Console-Set.jpg |
| fc.png | console | Famicom / NES | https://commons.wikimedia.org/wiki/File:NES-Console-Set.png |
| fds.png | console | Famicom Disk System | https://commons.wikimedia.org/wiki/File:Nintendo-Famicom-Disk-System.png |
| sfc.png | console | Super Famicom / SNES | https://commons.wikimedia.org/wiki/File:SNES-Mod1-Console-Set.png |
| satella.png | console | Satellaview | https://commons.wikimedia.org/wiki/File:Satellaview_with_Super_Famicom.jpg |
| md.png | console | Mega Drive / Genesis | https://commons.wikimedia.org/wiki/File:Sega-Mega-Drive-JP-Mk1-Console-Set.jpg |
| 32X.png | console | Sega 32X | https://commons.wikimedia.org/wiki/File:Sega-Genesis-Model2-32X.jpg |
| segacd.png | console | Sega CD / Mega-CD | https://commons.wikimedia.org/wiki/File:Sega-CD-Model1-Set.jpg |
| ms.png | console | Master System | https://commons.wikimedia.org/wiki/File:Sega-Master-System-Set.png |
| segasgone.png | console | Sega SG-1000 (inferred from filename and CyberOnion art) | https://commons.wikimedia.org/wiki/File:Sega-SG-1000-Console-Set.jpg |
| neogeo.png | console | Neo Geo AES | https://commons.wikimedia.org/wiki/File:Neo-Geo-AES-Console-Set.png |
| neocd.png | console | Neo Geo CD | https://commons.wikimedia.org/wiki/File:Neo-Geo-CD-TopLoader-wController-FL.png |
| pce.png | console | PC Engine / TurboGrafx-16 | https://commons.wikimedia.org/wiki/File:NEC-PC-Engine-SuperGrafx-Console.jpg (photo is SuperGrafx; PC Engine described from text) |
| pcecd.png | console | PC Engine CD-ROM2 (no photo ref, described from memory) | none |
| sgfx.png | console | PC Engine SuperGrafx | https://commons.wikimedia.org/wiki/File:SuperGrafx-Console-Set.jpg |
| ps.png | console | PlayStation | https://commons.wikimedia.org/wiki/File:PlayStation-SCPH-1000-with-Controller.jpg |
| sufami.png | console | Sufami Turbo (no usable photo ref) | search result unsuitable; described from text |
| sgb.png | console | Super Game Boy | https://commons.wikimedia.org/wiki/File:Nintendo-Super-Game-Boy.jpg |
| gb.png | handheld | Game Boy (approved prototype, unchanged) | https://commons.wikimedia.org/wiki/File:Nintendo_Game_Boy_DMG-01-0246.jpg |
| gba.png | handheld | Game Boy Advance | https://commons.wikimedia.org/wiki/File:Nintendo-Game-Boy-Advance-Purple-FL.png |
| gbc.png | handheld | Game Boy Color | https://commons.wikimedia.org/wiki/File:Nintendo-Game-Boy-Color-FL.png |
| gg.png | handheld | Game Gear | https://commons.wikimedia.org/wiki/File:Sega-Game-Gear-WB.png |
| lynx.png | handheld | Atari Lynx | https://commons.wikimedia.org/wiki/File:Atari-Lynx-I-Handheld.jpg |
| nds.png | handheld | Nintendo DS | https://commons.wikimedia.org/wiki/File:Nintendo-DS-Fat-Blue.png |
| ngp.png | handheld | Neo Geo Pocket (Color) | https://commons.wikimedia.org/wiki/File:Neo-Geo-Pocket-Anthra-Left.jpg |
| ws.png | handheld | WonderSwan (Color) | https://commons.wikimedia.org/wiki/File:WonderSwan-Black-Left.jpg |
| megaduck.png | handheld | Mega Duck | https://commons.wikimedia.org/wiki/File:Mega-Duck-Handheld-FL.jpg |
| supervision.png | handheld | Watara Supervision | https://commons.wikimedia.org/wiki/File:Watara-Supervision-Tilted.jpg |
| poke.png | handheld | Pokemon mini | https://commons.wikimedia.org/wiki/File:Pok%C3%A9mon_mini_system.jpg |
| vb.png | handheld | Virtual Boy | https://commons.wikimedia.org/wiki/File:Virtual-Boy-Set.png |
| gw.png | handheld | Game & Watch | https://commons.wikimedia.org/wiki/File:Game_and_watch_Ball.JPG |
| amiga.png | computer | Amiga 500 | https://commons.wikimedia.org/wiki/File:Amiga500_system.jpg |
| atarist.png | computer | Atari ST | https://commons.wikimedia.org/wiki/File:Atari_1040STf.jpg |
| c64.png | computer | Commodore 64 | https://commons.wikimedia.org/wiki/File:Commodore-64-Computer-FL.jpg |
| cpc.png | computer | Amstrad CPC 464 | https://commons.wikimedia.org/wiki/File:Amstrad_CPC_464-IMG_4849.JPG |
| msx.png | computer | MSX (generic) | https://commons.wikimedia.org/wiki/File:Sony_HitBit_HB-10P_(White_Background).jpg |
| zxs.png | computer | ZX Spectrum | https://commons.wikimedia.org/wiki/File:ZXSpectrum48k.jpg |
| dos.png | computer | DOS / IBM PC | https://commons.wikimedia.org/wiki/File:IBM_PC-IMG_7271.jpg |
| vdp.png | computer | UNCLEAR: drawn as Sega SC-3000 keyboard computer; filename meaning unconfirmed | https://commons.wikimedia.org/wiki/File:Sega-SG-1000-Console-Set.jpg (SG-1000 photo used as sibling reference) |
| arcade.png | arcade | Arcade (generic upright cabinet) | https://commons.wikimedia.org/wiki/File:Sega_New_Astro_City_(50356520032).jpg |
| cps1.png | arcade | Capcom CPS-1 (generic stacked boards) | https://commons.wikimedia.org/wiki/File:CPS1_CPU.JPG |
| cps2.png | arcade | Capcom CPS-2 (generic case pair) | https://commons.wikimedia.org/wiki/File:New_CPS_2.jpg |
| cps3.png | arcade | Capcom CPS-3 (generic box) | https://commons.wikimedia.org/wiki/File:CP_System_III.png |
| scummvm.png | engine/generic | ScummVM (generic adventure emblem: chest + pointer) | none |
| pico.png | engine/generic | PICO-8 (generic retro TV, no logo) | none |
| tic.png | engine/generic | TIC-80 (generic tiny computer, no logo) | none |
| ports.png | engine/generic | Ports (generic vertical handheld) | none |

Reference photos are Wikimedia Commons files (various CC licenses). They were used only as generation shape inputs and are not bundled.

## Known weaknesses (candidates for regeneration)
- gbc: reads very close to the Game Boy (model drew a DMG-like body).
- sgfx: inaccurate, overly complex shape.
- atarist: near-duplicate of amiga silhouette.
- vb: dark stand nearly disappears on charcoal.
- ms, supervision, sufami, pcecd: interpretive accuracy.
- Some keyboards carry illegible pseudo-glyph marks at large size; not readable at 120x130.
- Mixed view angles: handhelds are front views, home hardware is three-quarter.

## v2 additions

Four 120x130 tiles added after the review draft: `n64.png`, `dreamcast.png`, `saturn.png`, and `psp.png`. Each has a high-resolution extract in `large/`. Same palette, same CC BY 4.0 attribution, same AI-generated provenance as the set above. Shape references were generation inputs only and are not bundled.

| file | category | represents | shape reference |
|---|---|---|---|
| n64.png | console | Nintendo 64 | https://commons.wikimedia.org/wiki/File:Nintendo-64-wController-L.jpg |
| dreamcast.png | console | Dreamcast | https://commons.wikimedia.org/wiki/File:Dreamcast-Console-Set.png |
| saturn.png | console | Saturn | https://commons.wikimedia.org/wiki/File:Sega-Saturn-Console-Set-Mk1.png |
| psp.png | handheld | PlayStation Portable | https://commons.wikimedia.org/wiki/File:PSP-1000.png |

`saturn.png` is the Saturn drawing. `satella.png` stays the Satellaview drawing. The launcher maps `saturn` to `saturn.png` and `satellaview` to `satella.png`.

The first attempts that named the consoles, or that passed an approved sheet as a style reference, redrew the reference objects instead. The approach that worked was the Wikimedia shape photo as the only reference, with the style described in words. For the PSP, the approved Game Boy drawing was a second reference because it is a face-on handheld in the same style. Prompts avoided brand and product names.

### n64.png

Reference: the Nintendo 64 photo above.

> Flat vector illustration of exactly the console shown in the reference photo (leave out the controller and cable), keeping its distinctive shape: a wide low body, a tall raised hump at the back with a top-loading cartridge slot, a rounded sloping front face with four small round controller ports, two small slider switches on top beside the hump, and a rectangular lid panel on the top front. Three-quarter top view from the front-left. Recolor it in a minimal flat style with only four flat colors: ivory cream (#F4EBDD) for the top surfaces, champagne gold (#D8BC7E) for side faces, edges and thin outlines, charcoal (#2B2A28) for the cartridge slot, ports and grooves, and no other colors. No gradients, no texture, no shading, no shadows. One console centered with lots of empty space on a perfectly flat solid chroma green (#1AAE1A) background. No logos, no text, no letters, no symbols.

### dreamcast.png

Reference: the Dreamcast photo above.

> Flat vector illustration of exactly the console shown in the reference photo (leave out the controller, memory card and cable), keeping its distinctive shape: a compact squarish body with softly rounded corners, a large round lid covering most of the top surface, a round open button at the front left of the top, four square controller ports in a row along the front edge, and a small vent grille on the right side. Three-quarter top view from the front-left. Recolor it in a minimal flat style with only four flat colors: ivory cream (#F4EBDD) for the top surfaces, champagne gold (#D8BC7E) for side faces, edges and thin outlines, charcoal (#2B2A28) for the ports, vent slots and the thin gap around the lid, and one small orchid pink (#E8A0CC) dot for the power light. No gradients, no texture, no shading, no shadows. One console centered with lots of empty space on a perfectly flat solid chroma green (#1AAE1A) background. No logos, no swirl emblem, no text, no letters, no symbols.

### saturn.png

Reference: the Saturn photo above. An earlier accepted version left the side faces pale, so they snapped to ivory and the box read as flat. This prompt asks for solid champagne side faces.

> Flat vector illustration of exactly the console shown in the reference photo (leave out the controller and cable). Keep its distinctive shape: a wide flat body whose front edge bulges forward in a smooth rounded lip, a large perfectly round disc lid with a raised circular ring in the middle of the top surface, a horizontal cartridge slot across the back edge of the top behind the lid, an oval open button at the front center of the top, a small power button and reset button at the front left and right corners of the top, two controller ports in the front face, and a stack of ribbed vents on the right side face. Three-quarter top view from the front-left. Minimal flat style with only four flat colors: ivory cream (#F4EBDD) for the top surfaces, solid champagne gold (#D8BC7E) for all side faces and thin outlines so the box reads as 3D, charcoal (#2B2A28) for the slot, ports, vents and the open button, and one small orchid pink (#E8A0CC) power light. No gradients, no texture, no shading, no shadows. One console centered with lots of empty space on a perfectly flat solid chroma green (#1AAE1A) background. No logos, no text, no letters, no symbols.

### psp.png

References: the PSP photo above, plus the approved Game Boy drawing as a style reference for a face-on handheld.

> Flat vector illustration of exactly the handheld game console shown in the reference photo, drawn straight face-on from the front: a wide horizontal body with rounded pill-shaped ends, a large wide rectangular screen in the center, a cross-shaped directional pad on the left with a small round analog nub below it, four round face buttons in a diamond on the right, a row of small oval buttons along the bottom edge under the screen, and two shoulder buttons along the top edge. Recolor it in a minimal flat style with only four flat colors: ivory cream (#F4EBDD) body, champagne gold (#D8BC7E) thin outlines, bezel trim and small buttons, charcoal (#2B2A28) screen bezel, d-pad and face buttons, and a flat orchid pink (#E8A0CC) screen. No gradients, no texture, no shading, no shadows. One handheld centered with lots of empty space on a perfectly flat solid chroma green (#1AAE1A) background. No logos, no text, no letters, no button symbols.

## Home icons v5

The eight shipped home icons replaced the review-draft home pictures. Each file is 156x278 RGBA. Recents and Settings are the v4 drawings, copied byte for byte from the approved package and not redrawn. Favorites and Games are code-drawn original art from `scripts/home-v5/build.py`. They are not AI-generated. The `-f` file adds the orchid corner brackets (3 px stroke, 16 px arms) and changes nothing else.

`large/home-recent.png`, `home-favorite.png`, `home-game.png`, and `home-setting.png` are the 960x1024 masters, art only. The earlier `home-*-n.png` and `home-*-f.png` extracts are gone. `validation.json` still describes the review draft, including the old home icons. The v5 measurements are `scripts/home-v5/validation.json`.

The Games cartridge used a public Game Boy cartridge photo as a visual reference only. No pixels were copied, and the drawing has no logos or text:

https://www.deviantart.com/blueamnesiac/art/Nintendo-Game-Boy-Cartridge-Silver-457938898

Same CC BY 4.0 attribution as the rest of this pack. The license does not cover hardware trademarks. The installed scope note is `sources/themes/default/LICENSE-SYSTEM-ART.txt`.
