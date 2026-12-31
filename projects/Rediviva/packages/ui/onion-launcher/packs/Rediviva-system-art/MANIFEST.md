# Rediviva system and home artwork (review only, not integrated)

Original AI-generated artwork in the Rediviva palette: charcoal #2B2A28, orchid #E8A0CC, champagne #D8BC7E, ivory #F4EBDD. No CyberOnion artwork was copied; CyberOnion was used only for filenames and canvas sizes. Brand names, logos and text were excluded from prompts, and the few that appeared were painted over (atari, ody).

License: CC BY 4.0. Daniel chose it for these pictures. The legal text is CC-BY-4.0.txt. Attribution: Rediviva system and home-screen artwork — Rediviva project (https://github.com/QQh0st/Rediviva), CC BY 4.0. This does not replace the CC0 dedication on the settings icons.

## Files
- systems/*.png: 54 files, 120x130 RGBA (53 new + gb.png). The shipped `large/gb.png` and runtime `icons/gb.png` are byte copies of `gbc.png`.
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
| fc.png | console | original US front-loading NES | https://commons.wikimedia.org/wiki/File:NES-Console-Set.png |
| fds.png | console | Famicom Disk System | https://commons.wikimedia.org/wiki/File:Nintendo-Famicom-Disk-System.png |
| sfc.png | console | US SNES (file name stays sfc.png) | https://commons.wikimedia.org/wiki/File:SNES-Mod1-Console-Set.png |
| satella.png | console | Satellaview | https://commons.wikimedia.org/wiki/File:Satellaview_with_Super_Famicom.jpg |
| md.png | console | Mega Drive / Genesis | https://commons.wikimedia.org/wiki/File:Sega-Mega-Drive-JP-Mk1-Console-Set.jpg |
| 32X.png | console | Sega 32X | https://commons.wikimedia.org/wiki/File:Sega-Genesis-Model2-32X.jpg |
| segacd.png | console | Sega CD / Mega-CD | https://commons.wikimedia.org/wiki/File:Sega-CD-Model1-Set.jpg |
| ms.png | console | Master System | https://commons.wikimedia.org/wiki/File:Sega-Master-System-Set.png |
| segasgone.png | console | Sega SG-1000 (inferred from filename and CyberOnion art) | https://commons.wikimedia.org/wiki/File:Sega-SG-1000-Console-Set.jpg |
| neogeo.png | console | Neo Geo AES | https://commons.wikimedia.org/wiki/File:Neo-Geo-AES-Console-Set.png |
| neocd.png | console | Neo Geo CD | https://commons.wikimedia.org/wiki/File:Neo-Geo-CD-TopLoader-wController-FL.png |
| pce.png | console | small Japanese PC Engine | https://commons.wikimedia.org/wiki/File:NEC-PC-Engine-Console-FL.jpg |
| pcecd.png | console | PC Engine docked with the CD-ROM2 unit | https://commons.wikimedia.org/wiki/File:NEC_CD-Rom_2_Unit.jpg |
| sgfx.png | console | PC Engine SuperGrafx | https://commons.wikimedia.org/wiki/File:SuperGrafx-Console-Set.jpg |
| ps.png | console | PlayStation | https://commons.wikimedia.org/wiki/File:PlayStation-SCPH-1000-with-Controller.jpg |
| sufami.png | console | Sufami Turbo (no usable photo ref) | search result unsuitable; described from text |
| sgb.png | console | Super Game Boy | https://commons.wikimedia.org/wiki/File:Nintendo-Super-Game-Boy.jpg |
| gb.png | handheld | Game Boy. The shipped file is a byte copy of gbc.png | same picture as gbc.png |
| gba.png | handheld | Game Boy Advance | https://commons.wikimedia.org/wiki/File:Game_Boy_Advance_front.jpg |
| gbc.png | handheld | Game Boy Color | https://commons.wikimedia.org/wiki/File:Nintendo-Game-Boy-Color-FL.png |
| gg.png | handheld | Game Gear | https://commons.wikimedia.org/wiki/File:Game-Gear-Handheld.jpg |
| lynx.png | handheld | Atari Lynx I | not listed (accuracy redraw) |
| nds.png | handheld | Nintendo DS | https://commons.wikimedia.org/wiki/File:Nintendo-DS-Fat-Blue.png |
| ngp.png | handheld | Neo Geo Pocket | https://commons.wikimedia.org/wiki/File:Neo_Geo_Pocket_Flat_Front.jpg |
| ws.png | handheld | WonderSwan (Color) | https://commons.wikimedia.org/wiki/File:WonderSwan-Black-Left.jpg |
| megaduck.png | handheld | Mega Duck, with Select and Start | not listed (accuracy redraw) |
| supervision.png | handheld | Watara Supervision, screen on a tilting hinge | not listed (accuracy redraw) |
| poke.png | handheld | Pokemon Mini, three face buttons | not listed (accuracy redraw) |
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
| arcade.png | arcade | Capcom upright cabinet, shared with cps1, cps2, and cps3 | not listed (accuracy redraw) |
| cps1.png | arcade | same Capcom upright cabinet as arcade.png | not listed (accuracy redraw) |
| cps2.png | arcade | same Capcom upright cabinet as arcade.png | not listed (accuracy redraw) |
| cps3.png | arcade | same Capcom upright cabinet as arcade.png | not listed (accuracy redraw) |
| scummvm.png | engine/generic | ScummVM (generic adventure emblem: chest + pointer) | none |
| pico.png | engine/generic | PICO-8 (generic retro TV, no logo) | none |
| tic.png | engine/generic | TIC-80 (generic tiny computer, no logo) | none |
| ports.png | engine/generic | Ports (vertical handheld with the PortMaster wheel on the screen) | packs/Rediviva-icon-source/svg/icon-portmaster.svg |

Reference photos are Wikimedia Commons files (various CC licenses). They were used only as generation shape inputs and are not bundled. Batch 1 of the accuracy redraws replaces the shape-reference URLs for fc, pce, pcecd, gg, ngp, gba, and sfc. Batch 2 (arcade, cps1, cps2, cps3, lynx, megaduck, poke, supervision) has no reference list, by the maintainer's choice. See "Accuracy redraws" below.

## Known weaknesses (candidates for regeneration)
- gbc: reads very close to the Game Boy (model drew a DMG-like body).
- sgfx: inaccurate, overly complex shape.
- atarist: near-duplicate of amiga silhouette.
- vb: dark stand nearly disappears on charcoal.
- ms, sufami: interpretive accuracy. supervision and pcecd were redrawn; see "Accuracy redraws".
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

## Accuracy redraws

Fifteen Default tiles were redrawn after the review draft because the first pictures did not match the hardware. Daniel approved the replacements. The runtime files in `sources/themes/default/icons/` and the extracts in `large/` are those approved bytes, copied straight in. `scripts/build.py` was not rerun in the repository. Every other Default tile, and every home icon, is unchanged.

The pictures are still AI-generated, still in the four-color palette (charcoal `#2B2A28`, orchid `#E8A0CC`, champagne `#D8BC7E`, ivory `#F4EBDD`), and still CC BY 4.0. Attribution stays: Rediviva system and home-screen artwork, Rediviva project (https://github.com/QQh0st/Rediviva), CC BY 4.0. The license does not cover hardware trademarks.

### Batch 1

`fc`, `pce`, `pcecd`, `gg`, `ngp`, `gba`, and `sfc`. `sfc.png` is the US SNES drawing. The file name stays `sfc.png`. The palette has no lavender, so the SNES buttons are orchid `#E8A0CC`. The Game Gear and Neo Geo Pocket bodies are ivory, like the other Default handhelds, so they stay visible on the charcoal page. The Game Boy Advance body is mostly ivory, with champagne only for a thin outline and the two small buttons.

The Wikimedia Commons photos in the table were generation inputs only. They are not bundled, and they are not part of the licensed artwork. No logos or wordmarks from the photos were kept. License data was read from the Commons API on 2026-12-07.

| Tile | Commons file | License | Credit | Commons page |
| --- | --- | --- | --- | --- |
| fc | NES-Console-Set.png | Public domain | Evan-Amos, own work | https://commons.wikimedia.org/wiki/File:NES-Console-Set.png |
| pce | NEC-PC-Engine-Console-FL.jpg | Public domain | Evan-Amos, own work | https://commons.wikimedia.org/wiki/File:NEC-PC-Engine-Console-FL.jpg |
| pcecd | NEC CD-Rom 2 Unit.jpg | CC BY 4.0 (attribution required) | derived from work by Jzh2074, John Cummings, and Hotaru3 | https://commons.wikimedia.org/wiki/File:NEC_CD-Rom_2_Unit.jpg |
| gg | Game-Gear-Handheld.jpg | Public domain | Evan-Amos, own work | https://commons.wikimedia.org/wiki/File:Game-Gear-Handheld.jpg |
| ngp | Neo Geo Pocket Flat Front.jpg | Public domain | Evan-Amos, own work | https://commons.wikimedia.org/wiki/File:Neo_Geo_Pocket_Flat_Front.jpg |
| gba | Game Boy Advance front.jpg | CC BY 4.0 (attribution required) | gekkio (Joonas Javanainen), https://gbhwdb.gekkio.fi/consoles/agb/AJ10005957.html | https://commons.wikimedia.org/wiki/File:Game_Boy_Advance_front.jpg |
| sfc | SNES-Mod1-Console-Set.png | CC BY-SA 3.0 (attribution required) | Evan-Amos, own work | https://commons.wikimedia.org/wiki/File:SNES-Mod1-Console-Set.png |

A matching NES-Console-Set.jpg (also public domain, Evan-Amos) was fetched during research. It was not the file passed to the generator.

Common tail on every prompt: flat style, four colors only (ivory #F4EBDD, champagne #D8BC7E, charcoal #2B2A28, orchid #E8A0CC), no gradients/texture/shading/shadows, centered on solid chroma green #1AAE1A, no logos/text/letters/symbols. Each picked sheet was aspect 4:3, with one reference photo.

#### fc.png

Reference: NES-Console-Set.png above. Sheet `fc_a4`.

> Console only, three-quarter top view from the front-left: low wide rectangular box, flat ivory top, front raised panel with two tiny dark square buttons at the left end and a large solid charcoal door flap in the middle, charcoal strip beside a block of bold widely spaced charcoal vent slots across the right end of the top, lower third a solid champagne base band, right side ivory with champagne outline, one small orchid power light on the right side face. "Absolutely no add-ons, no attachments, no accessories, no cartridge, no controller, no light gun, no cable."

#### pce.png

Reference: NEC-PC-Engine-Console-FL.jpg above. Sheet `pce_a1`.

> Very small squarish white box, softly rounded corners, slightly domed top, wide shallow recessed rectangular card slot in the middle of the top with a thin dark slit, sloped panel in front of it, ribbed vent lines upper left, round port on the front, small slider switch on the left side; ivory top/body, solid champagne side faces, charcoal slot/vents/port/slider, orchid slider accent.

#### pcecd.png

Reference: NEC CD-Rom 2 Unit.jpg above. Sheet `pcecd_a1`.

> Two units side by side on one long flat tray: wide low CD player on the left with a large circular disc lid and small buttons, small squarish console docked on the right with a card slot on top and a slider on its front, long dark charcoal interface bar across the back with a small rectangular tab, thin champagne tray; ivory tops, champagne sides, charcoal bar/lid/slot, orchid slider.

#### gg.png

Reference: Game-Gear-Handheld.jpg above. Sheet `gg_a2`.

> Straight face-on handheld, wide body with rounded ends slightly taller at the ends, no shoulder buttons; large charcoal trapezoid bezel (wider at top, narrower at bottom, curved slanted sides) with pink screen; big round charcoal disc-shaped d-pad with shallow cross groove on the left; solid charcoal oval Start button upper right and two large round charcoal buttons staggered below it; prominent speaker grill of bold dots, 4 rows of 5, under the d-pad; tiny orchid power light upper left of bezel; ivory body, champagne outlines.

#### ngp.png

Reference: Neo Geo Pocket Flat Front.jpg above. Sheet `ngp_a2`.

> Straight face-on handheld, wide body, rounded corners, curved bottom edge; nearly square dark bezel with pink screen; large round joystick (charcoal nub in a solid champagne ring) with a circle of eight bold charcoal notches/indents around it; solid charcoal oval slider power button at top left with an orchid power light next to it; speaker grill of bold dots, 4 rows of 5, below the joystick; two large round charcoal buttons staggered diagonally on the right; small round champagne option button at the top right; ivory body.

#### gba.png

Reference: Game Boy Advance front.jpg above. Sheet `gba_a1`.

> Straight face-on handheld, wide body with gently curved top/bottom and bulging wing ends; large dark rounded bezel with pink screen; cross d-pad and two small slanted champagne Select/Start buttons on the left; two round charcoal A/B buttons staggered on the right with five short diagonal speaker lines beneath; small orchid power light; ivory for almost the whole body (reads as neutral light plastic), champagne only for a thin outline/trim and the two small buttons.

#### sfc.png

Reference: SNES-Mod1-Console-Set.png above. Sheet `sfc_a2`. The drawing is the US SNES. The file name stays `sfc.png`.

> Boxy squared-off low console, three-quarter top view from the front-left: wide shallow rectangular cartridge cover panel at the back of the top, two slanted parallelogram push buttons (orchid) at the front of the top with the left one set further back, narrow charcoal slider panel between them, front face split by a vertical seam into left and right blocks with two small rectangular controller port openings near the right-center; ivory top/body, champagne side faces. "Squared off and boxy, not rounded."

Rejected prompts/results: fc_a1/a2/a3 (a2 vents snapped to noise, a1/a3 door misplaced), sfc_a1 (my first prompt, came out Famicom-like with square pink buttons; kept as sfc_a1_rejected_famicom_like.jpg), sfc_a3 (right-side snap speckle), pce_a2 (washed out, no depth), gg_a1 (Start button and grill too faint), ngp_a1 (ring indents too subtle at 1x; good alternate). Those sheets are not in this pack.

### Batch 2

`arcade`, `cps1`, `cps2`, `cps3`, `lynx`, `megaduck`, `poke`, and `supervision`. There is no prompt log and no reference list. The maintainer chose not to keep one. Public photos were used only as shape references for accuracy. They are not included, and the tiles are new drawings, not traces of those photos.

`arcade.png`, `cps1.png`, `cps2.png`, and `cps3.png` are one shared drawing of a Street Fighter II era Capcom upright cabinet: marquee, screen, and a control panel with a joystick and buttons. The four runtime files are the same bytes, and the four extracts are the same bytes. `lynx.png` is the original Atari Lynx (Lynx I): a long body with rounded grips, a round d-pad on the left, the screen in the center, and buttons on the right with the speaker grill. `megaduck.png` is the Mega Duck with its d-pad and with Select and Start. `poke.png` is the Pokemon Mini with three face buttons and its bezel and body shape. `supervision.png` is the original Watara Supervision, with the screen on a tilting hinge above the controller body.

## SVG tiles

Ten 120x130 tiles added from approved SVG drawings. Each has a high-resolution extract in `large/`. Same palette and CC BY 4.0 attribution as the set above. These pictures are original drawings, not AI-generated. `scripts/render_systems.py` rasterizes the SVG, snaps opaque pixels to the four Default colors, and fits the runtime tile. CHIP-8 is stored as `svg/chip8.svg`; the output stem is `chip-8`. License research is `LICENSES-NOTES-systems.md`. Reference photos were shape inputs only and are not bundled.

| file | category | represents | shape reference |
|---|---|---|---|
| arduboy.png | handheld | Arduboy, held vertically | https://commons.wikimedia.org/wiki/File:Arduboy_front_back.jpg |
| chip-8.png | engine/generic | CHIP-8 64x32 display as a 16x8 pixel grid | none |
| scv.png | console | Super Cassette Vision with its controller | https://commons.wikimedia.org/wiki/File:Super-Cassette-Vision-Console-L.jpg |
| doom.png | engine/generic | helmeted marine face in the Doom status-bar style | none |
| daphne.png | engine/generic | laserdisc, no logo | none |
| easyrpg.png | engine/generic | closed treasure chest, no EasyRPG logo | none |
| uzebox.png | console | Uzebox console shape, no wordmark | none |
| wasm4.png | handheld | square fantasy handheld with four palette swatches | none |
| idtech.png | engine/generic | one-point perspective corridor on a screen | none |
| vircon32.png | console | virtual console and gamepad, no letter mark | none |
