# Theming the launcher

Most people can make a theme on the handheld with Create Theme (Settings, directly below Themes). The rest of this guide is for advanced themes with custom icons, backgrounds, music, and layout.

This is for someone making a theme on a PC and copying it to the card. The screen is 640x480. A theme is a folder with `theme.json`. It is not an OnionOS theme pack: a folder that only has Onion's `config.json` is ignored.

## Quick start

1. Copy the **Default** folder from the handheld: `/usr/share/onion-launcher/themes/default`. You can copy that folder over USB, Samba, or SSH, or from a card reader after you copy it off the device.
2. Rename the copy. The name in the Themes list comes from `name` in `theme.json`. Change that string. The folder name is used only when `name` is missing.
3. Put the folder on the SD card as `roms/themes/<YourTheme>/`, with `theme.json` directly inside it. On the OS card that is `games-internal/roms/themes/<YourTheme>/`. On a second card that is `roms/themes/<YourTheme>/`. The next section says which card that is.
4. On the handheld, open **Settings**, then **Themes**. The Settings row is labeled Themes, and the screen title is Themes. Choose the name from `theme.json`.

## Where themes go

Put a theme folder in one of these places. Both `Themes` and `themes` work, so the capital letter matters.

- `/usr/share/onion-launcher/themes/` on the image. This is where Default is installed.
- `/storage/.config/onion-launcher/themes/`
- `games-internal/roms/themes/` or `games-internal/roms/Themes/` on the OS card
- `roms/themes/` or `roms/Themes/` on a second card

`/storage/games-internal` is the storage on the OS card (the card the firmware is flashed to). The [user guide](user-guide.md) calls that card TF1. On a PC it is the ext4 partition labeled STORAGE, and the folder to use is `games-internal/roms/themes/`.

`/storage/games-external` is where a second card is mounted when the handheld finds one. The same guide calls that slot TF2. On that card the folder is `roms/themes/`.

The folder a file manager shows as `STORAGE/roms` is not always the folder the handheld reads. Use `games-internal/roms/themes/` on the OS card, or `roms/themes/` on the second card.

A directory is listed only when it contains `theme.json`. Names that start with `.` are skipped. An old Onion folder that only has `config.json` is ignored.

## Folder layout

Only files the launcher loads need to be here. Default itself ships `theme.json`, `icons/`, and `sound/bgm.mp3`. It does not ship `backgrounds/` or `fonts/`. The `install` target also drops those two directories if they are present in a build tree.

```text
MyTheme/
  theme.json
  fonts/
    MyFace.ttf
  icons/
    icon-shutdown-n.png
    icon-shutdown-f.png
    gb.png
    ic-game-n.png
    ic-game-f.png
    rating-great.png
  backgrounds/
    list-row.png
    topbar.png
    footer.png
  background.png
  sound/
    bgm.mp3
```

`background.png` is the page picture. It can sit in the theme folder, in `icons/`, or in `backgrounds/`. See Images for the lookup order.

## theme.json

A missing key keeps the built-in value in the tables below. Default's file on the handheld is `/usr/share/onion-launcher/themes/default/theme.json`.

Colors are `#RRGGBB` or `#RGB`. `#RGB` is expanded by repeating each digit (`#ABC` becomes `#AABBCC`).

`author` is not read. `screen` is not read either. Default includes `"screen": { "w": 640, "h": 480 }` as a note for people. The launcher always draws 640x480.

### format and name

| Key | What you see | Default file | Built-in fallback |
| --- | --- | --- | --- |
| `format` | Stored. The screens do not branch on it. | `1` | `1` |
| `name` | The label in Settings, Themes. | `Default` | `Default`, or the folder name in the list when `name` is empty |

### colors

`list` and `listSelected` write the same color. `listSelected` is applied second, so it replaces `list` when both are set. Default does not set `listSelected`.

`total` is stored and is not used when drawing.

| Key | What you see | Default file | Built-in fallback |
| --- | --- | --- | --- |
| `background` | The color the screen clears to before any picture | `#2B2A28` | `#2B2A28` |
| `highlight` | Filled selection, focus brackets, and the selected home or system caption | `#E8A0CC` | `#E8A0CC` |
| `list` | List text | `#F4EBDD` | `#F4EBDD` |
| `listSelected` | Same field as `list`. Applied after `list`. | not set | same as `list` |
| `title` | Title text | `#F4EBDD` | `#F4EBDD` |
| `hint` | Footer hints | `#D8BC7E` | `#D8BC7E` |
| `page` | Page counter | `#D8BC7E` | `#D8BC7E` |
| `total` | Stored, not drawn | not set | `#D8BC7E` |
| `battery` | Battery outline, and the clock and percent | `#D8BC7E` | `#D8BC7E` |
| `grid` | Idle system and home captions | `#F4EBDD` | `#F4EBDD` |
| `gridSelected` | Label drawn on a highlight fill. On the system grid the selected caption uses `highlight` instead, because charcoal on the charcoal page would disappear. | `#2B2A28` | `#2B2A28` |
| `icon` | Tint of the small glyphs drawn in code when a picture is missing | `#D8BC7E` | unset. Glyphs then use lavender `#ECE8FF` when that color still clears the page. |

A font role can also set `color`. That value is applied after this object, so it replaces the matching title, list, hint, or battery color. System captions keep `colors.grid`. The on-screen volume and brightness colors below are taken from this object before that font color is applied.

### osd

Volume, brightness, and the screenshot notice are mako popups on the Sway desktop. The launcher does not draw them. They use the active theme: the directory in `/storage/.config/onion-launcher/current-theme` (`$ONION_STATE_DIR/current-theme`), or `/usr/share/onion-launcher/themes/default` when that file is missing or the directory has no `theme.json`. A saved Builtin or Dusk path uses Default, the same way the launcher does.

`osd` is optional. A missing or invalid key keeps the fallback in the table. Colors here are `#RRGGBB` or `#RGB`, the same as `colors`. Do not put an alpha byte in `theme.json`. The popup turns each color into `#RRGGBBAA`. The alpha byte is `round(opacity / 100 * 255)`, so 85 becomes 217, which is `D9`.

| Key | What it colors | Fallback |
| --- | --- | --- |
| `fill` | The part of the volume or brightness bar that grows from the left | `colors.highlight` |
| `track` | The rest of that bar | `colors.background` |
| `border` | The popup border color. The stock layout draws no border (`border-size` 0), and the color is still stored. | `colors.hint` |
| `text` | Screenshot text, and any other mako text | `colors.title` |
| `icon` | The volume and brightness glyphs | `colors.icon` when that key is set, otherwise `colors.hint` |
| `opacity` | Alpha for every color above, and for the glyph | `85`. A whole number below 0 becomes 0. A whole number above 100 becomes 100. A missing value, a fraction, or a non-number stays 85. |

Default does not set `osd`, so it uses this table. With Default's `colors`, the fill is `#E8A0CC`, the track is `#2B2A28`, and the border, glyph, and the other gold roles are `#D8BC7E`. Text is `#F4EBDD`. At 85 percent that is fill `#E8A0CCD9`, track `#2B2A28D9`, gold `#D8BC7ED9`, and text `#F4EBDDD9`.

The level popup is a horizontal bar and a glyph. It does not print a number. Brightness sits at the top left and volume at the top right. A level popup stays up for 2.5 seconds. The screenshot text stays at the top center for 1.5 seconds. Those times are not theme keys. A screenshot shown while a bar is still up can cover the inner end of that bar, because each anchor is its own surface and the screenshot stays centered either way. The glyph is a black-on-transparent picture recolored with `icon` (and the same opacity) when the popup is shown. The pictures are rendered at build time from Noto Emoji monochrome, not from Noto Color Emoji: speaker with three sound waves (U+1F50A), speaker with cancellation stroke (U+1F507) at volume 0, and black sun with rays (U+2600). The font file is not installed. The pin, the SHA-256, and the license check are in `projects/Rediviva/packages/apps/mako-notify/sources/glyphs/LICENSE-OSD.txt`.

```json
"osd": {
  "fill": "#E8A0CC",
  "track": "#2B2A28",
  "border": "#D8BC7E",
  "text": "#F4EBDD",
  "icon": "#D8BC7E",
  "opacity": 85
}
```

### fonts

Each role is `title`, `list`, `hint`, `grid`, or `battery`. Fields:

| Field | What it does | Built-in when the role is omitted |
| --- | --- | --- |
| `file` | File name only. See Custom fonts for the search order. | empty, then filled with `Exo2-Bold.ttf` if that file can be opened |
| `size` | Pixel size, then clamped (below) | title 28, list 24, hint 16, grid 22, battery 14 |
| `bold` | `true` turns on synthetic bold | list defaults to bold. The other roles default to off. |
| `outline` | Outline width in pixels. `0` is off. | `0` |
| `color` | Replaces the role color from `colors` | the `colors` value |
| `shadow` | `dx`, `dy`, `color`, `alpha`. `alpha` 0 draws no shadow. | dx 0, dy 0, color black, alpha 0 |

Sizes are clamped when the font opens: list 18 to 36, hint 12 to 28, title 14 to 40, battery 12 to 28. Values under 10 use the low end of that range.

`layout.grid1x4` is the caption size on the home screen that uses the `ic-` pictures (default 22, clamped 14 to 32). `layout.grid3x4` is the caption size on the system icon grid (default 16, clamped 12 to 32). If `grid3x4` is above 18, labels wider than the column use an 18px copy of the same face. The plain home and the plain system grid, used when those pictures are absent, draw captions with the hint font instead.

The battery role is loaded. The clock and the percent are drawn with the hint font, in `colors.battery`. Changing `fonts.battery` does not change that line.

Default sets every role to `bold: false` because the Roboto files already have their weight. `bold: true` calls `TTF_SetFontStyle` with synthetic bold. Leave it off for Roboto Medium and Roboto Bold.

This image builds SDL2_ttf 2.20.2. It can open a font and cannot set a variable-font axis. A static `.ttf` or `.otf` is the usual choice. Pixelify Sans, Fredoka, and Lora ship as the variable files named in Fonts you can use without shipping a file. SDL2_ttf opens the default instance of those files.

### battery

| Key | What you see | Default file | Built-in fallback |
| --- | --- | --- | --- |
| `visible` | When `true`, the top bar draws the battery outline and the percent. When `false`, the whole battery indicator is hidden. | `true` | `true` |

No other key inside `battery` is read.

### clock and wifi

| Key | What you see | Built-in fallback |
| --- | --- | --- |
| `clock.visible` | When `true`, the top bar draws the clock. | `true` |
| `wifi.visible` | When `true` and the link is up, the top bar draws the Wi-Fi mark in the hint/icon color. | `true` |

`textSize` is `small`, `medium`, or `large`. Large applies to list views and Game Info. Home and the Systems grid keep the medium caption sizes.

The Wi-Fi mark is an 18 px fan drawn in code: a dot and three upward arcs, tinted with the hint/icon color and cached until the renderer resets. The battery outline uses the same ink. Battery fill stays green, amber, or red, then darkens or lightens in the same hue until it clears 3:1 against the background.

Settings, Create Theme writes a new folder under `$ONION_STATE_DIR/themes/`. Color rows show the swatch name. A custom hex that matches no swatch shows the hex value. When the background changes, a named accent that fails 4.5:1 moves to the same slot in the other light or dark set, and a later row that would land on a color already used takes the next unused passing swatch in hue order. L1 and R1 switch the preview among Home, Systems, and the game list. The footer reads `A Select | B Back | Y Half | L1/R1 Screen`, and drops ` Screen` if that line would leave the left half. Preview fonts stay open until the creator closes or the text size changes. The journal line for the list font is written only when the launcher's real face changes.

The shared QWERTY keyboard binds Y to Space, X to Delete, Start to Done (Connect in Wi-Fi mode), L1 to Shift, and R1 to Sym. A types the focused key. B backs out. Each of those action keys shows the binding in a small rounded badge sized from the measured label, with 6 px beside the word and 6 px before the key edge. The bottom row widens a key when that pair does not fit.

### layout

| Key | What you see | Default file | Built-in fallback |
| --- | --- | --- | --- |
| `grid1x4` | Caption size on the home screen that uses the `ic-` pictures. See fonts. | `22` | `22` |
| `grid3x4` | Caption size on the system icon grid (`gb.png` or `fc.png`). See fonts. | `16` | `16` |
| `listRowH` | Stored. Rows are 56px tall on the picture-backed list, and 52px on the other list. | `60` | `60` |
| `listTextPadX` | Stored. Not used for placement. | `20` | `20` |
| `homeIconSlots` | Stored. The home screen always has four slots. | `4` | `4` |
| `systemsCols` | Stored. The system picture grid is always 4 columns. | `4` | `4` |
| `systemsRows` | Stored. That grid is always 2 rows (8 tiles a page). | `2` | `2` |
| `footerY` | Stored. The footer picture is drawn at y=420. The hint line is at y=454. | `450` | `450` |

### assets

A value that starts with `/` is ignored, and the built-in relative path stays.

| Key | Built-in path | What the screens do with it |
| --- | --- | --- |
| `background` | `backgrounds/home.png` | Stored. The page picture is the separate file `background.png`, not this path. |
| `listRow` | `backgrounds/list-row.png` | Selected row on game lists, Settings, and the other text lists, once this file exists. Drawn at its own pixel size. |
| `listRowLarge` | `backgrounds/list-row-large.png` | Focused row on the older list, the one used only when the `listRow` file is missing. Stretched to the row box (616 by 46). |
| `topbar` | `backgrounds/topbar.png` | Home screen, at its own size, centered on y=30 and placed at x=20. |
| `previewFrame` | `backgrounds/preview-frame.png` | Stored. Not drawn. |
| `footer` | `backgrounds/footer.png` | Every screen that has the shared footer, at its own size, at x=0, y=420. |

Default's `theme.json` omits `assets`, so these built-in paths are what it asks for. The Default folder does not contain those files, so the page stays the solid background color.

### hideLabels

| Key | What you see | Default file | Built-in fallback |
| --- | --- | --- | --- |
| `icons` | `true` hides home and system captions | `false` | `false` |
| `hints` | `true` hides the footer hint line. The page counter stays. | `false` | `false` |

## Images

`theme_asset()` looks for a name in three places, and stops at the first file that exists:

1. `<theme>/<name>`
2. `<theme>/icons/<name>`
3. `<theme>/backgrounds/<name>`

Pictures are opened with SDL2_image (`IMG_LoadTexture`). Ship PNG under the `.png` names below. Default's files are 8-bit RGBA and the ones checked (a system tile, a home icon, a settings icon, and a rating badge) include transparent pixels. This image builds SDL2_image 2.8.2 with PNG, JPEG, GIF, BMP, TIFF, and WebP enabled, among its other decoders, so those encodings can decode when the file name is one the launcher asks for. A `.jpg` name is not requested.

Rating badges are the pictures that fall back to Default's copy (`theme_asset_or_default`). Other missing pictures do not. Where the table says a glyph, that is a shape drawn in code, tinted with `colors.icon`.

There is no `preview.png` lookup.

### Page, rows, and chrome

| File | Where it goes | What it is | Size | If it is missing |
| --- | --- | --- | --- | --- |
| `background.png` | Theme folder, `icons/`, or `backgrounds/` | Page picture, stretched to 640x480 over the background color | 640x480 matches the screen. Other sizes are stretched. | Solid `colors.background` |
| `assets.listRow` (default `backgrounds/list-row.png`) | Path in `theme.json`, then the three lookup places | Selected row, once this file exists. Native size, not scaled. | No required size. A 640px-wide picture matches the screen. | The older list is used. A focused row is a solid highlight. |
| `assets.listRowLarge` | same | Focused row on that older list. Stretched to 616 by 46. | Drawn stretched | Solid highlight on the focused row |
| `bg-game-item-n.png` and `bg-game-item-f.png` | same lookup | Row pictures on the older list, tried before `listRow`. `n` is idle, `f` is focused. Stretched to 616 by 46. | Drawn stretched | Falls through to `listRow` / `listRowLarge`, then a solid highlight |
| `assets.topbar` (default `backgrounds/topbar.png`) | same | Home decoration, native size | Native size | Nothing drawn there |
| `bg-title.png` | same | Home, native size, at 0,0 | Native size | Nothing drawn |
| `div-line-h.png` | same | Home, native size, at 0,60 | Native size | Nothing drawn |
| `assets.footer` (default `backgrounds/footer.png`) | same | Footer picture, native size, at 0,420 | Native size | Nothing drawn. The hint text still draws. |

`assets.background` and `assets.previewFrame` are not in this table because the drawer does not load them. Once the `listRow` file exists, game lists and Settings use that picture and do not look at `bg-game-item-n.png` or `bg-game-item-f.png`.

### Settings icons

Settings asks for `icons/icon-<slug>-n.png` (idle) and `icons/icon-<slug>-f.png` (focused). Focused is tried first. Default ships both for these slugs, from `theme_settings_icon()`:

`shutdown`, `restart`, `language`, `brightness`, `wifi`, `menusound`, `sleeptimer`, `clock`, `themes`, `bluetooth`, `services`, `scummvm`, `portmaster`, `filemanager`, `removedotfiles`, `scanscummvm`

That is 16 slugs and 32 files. Any other stem maps to `icon-<stem>-n.png` and `icon-<stem>-f.png`.

Default's files are 48x48 RGBA. On Default, Settings uses the older list (there is no list-row picture), and the icon is drawn at 36x36. After you add a `listRow` picture, those lists draw the icon at 40x40. The Wi-Fi mark in the top bar is the drawn 18 px fan.

Folders look up `icon-folder-f.png` when selected, then `icon-folder.png`. Default does not ship those two.

A missing settings picture leaves an empty spot on the older list. On the list that has a `listRow` picture, a missing picture is replaced by a glyph.

### System tiles

The system screen uses the icon grid when `icons/gb.png` or `icons/fc.png` exists. Default ships both, so Games is that grid: 4 columns, 2 rows. Without either file, Games is a plain grid and icons are drawn at 64x64.

For a selected tile the launcher tries, in order:

1. `icons/sel/<id>.png`
2. `<id>-f.png`
3. `<id>-n.png`
4. `<id>.png`
5. The same `<id>.png` name again, case-insensitive, in `icons/` and then in the theme folder

`<id>` is the system stem. Default's stems are the file names below, in the plain `<id>.png` form. Default has no `-n`, `-f`, or `icons/sel/` copies.

Pictures are drawn at their own size. If the width or the height is over 150, that side is scaled down to 150 and the other side follows. Default's 68 tiles are 120x130, so they are not scaled. The caption sits under the picture.

The 68 files, all 120x130 RGBA:

`32X.png`, `5200.png`, `7800.png`, `amiga.png`, `arcade.png`, `arduboy.png`, `atari.png`, `atarist.png`, `c64.png`, `chip-8.png`, `col.png`, `cpc.png`, `cps1.png`, `cps2.png`, `cps3.png`, `daphne.png`, `doom.png`, `dos.png`, `dreamcast.png`, `easyrpg.png`, `fairchild.png`, `fc.png`, `fds.png`, `gb.png`, `gba.png`, `gbc.png`, `gg.png`, `gw.png`, `idtech.png`, `itv.png`, `lynx.png`, `md.png`, `megaduck.png`, `ms.png`, `msx.png`, `n64.png`, `nds.png`, `neocd.png`, `neogeo.png`, `ngp.png`, `ody.png`, `pce.png`, `pcecd.png`, `pico.png`, `poke.png`, `ports.png`, `ps.png`, `psp.png`, `satella.png`, `saturn.png`, `scummvm.png`, `scv.png`, `segacd.png`, `segasgone.png`, `sfc.png`, `sgb.png`, `sgfx.png`, `sufami.png`, `supervision.png`, `tic.png`, `uzebox.png`, `vb.png`, `vdp.png`, `vectrex.png`, `vircon32.png`, `wasm4.png`, `ws.png`, `zxs.png`

A missing tile on this grid is a glyph in the same box. `tg-cd` and `pce-cd` share `pcecd.png`.

### Home icons

The home screen uses the four Onion slots when `ic-game-n.png` can be loaded. The stems are `ic-game` (Games), `ic-recent` (Recents), `ic-favorite` (Favorites), and `ic-setting` (Settings). Selected uses `-f` when that file exists, otherwise `-n`.

Default ships all eight, each 156x278 RGBA. They are drawn at that size, not scaled. Without `ic-game-n.png`, home falls back to 96x96 slots.

### Playability badges

The system grid draws a badge on each rated tile. The level comes from `ratings.cfg` next to the launcher (`/usr/share/onion-launcher/ratings.cfg` on the image). A theme can replace the pictures. It cannot change which systems are rated.

| Level | File | Default size |
| --- | --- | --- |
| great | `icons/rating-great.png` | 27x17 |
| good | `icons/rating-good.png` | 27x17 |
| rough | `icons/rating-rough.png` | 27x17 |
| experimental | `icons/rating-experimental.png` | 27x17 |

Recommended size is 25x15. Default is 27x17: a 25x15 capsule with a 1px ring outside it (`LICENSE-EMOJI.txt`). The picture is drawn at its own size. Its top-right corner sits 1px in from the right of the system art and 2px below the top, and the copy is clipped to that art. A theme may ship another size.

If the active theme has no file, the launcher uses Default's copy. If that is missing too, that level draws nothing. It does not draw a box. These four textures are blended (`SDL_BLENDMODE_BLEND`).

## Changing colors

Edit `colors` in `theme.json`. This turns the page a darker charcoal and the selection a stronger pink, and keeps the selected caption readable on that pink:

```json
"colors": {
  "background": "#1E1D1B",
  "highlight": "#E8A0CC",
  "list": "#F4EBDD",
  "title": "#F4EBDD",
  "hint": "#D8BC7E",
  "page": "#D8BC7E",
  "battery": "#D8BC7E",
  "grid": "#F4EBDD",
  "gridSelected": "#2B2A28",
  "icon": "#D8BC7E"
}
```

`gridSelected` is the label on a highlight fill. Default uses charcoal there. Ivory on the orchid fill is hard to read, so leave a dark color in `gridSelected` when `highlight` is light. The system-grid caption uses `highlight` itself, drawn on the page color.

### Analog stick LEDs

On RG40XX H and RG40XX V, the analog stick LEDs take their color from the active theme. Optional `colors.led` is a `#RRGGBB` or `#RGB` value. It is there so a theme can tune a color that does not come out right on the LEDs. The on-screen highlight stays `colors.highlight`.

If `colors.led` is missing or not a valid hex color, the sticks use `colors.highlight`. If highlight is missing or invalid too, they use Default's highlight, `#E8A0CC`.

Default leaves `highlight` at `#E8A0CC` and sets `colors.led` to `#FF3CA0`. The stick LEDs mix the orchid highlight toward violet, and `#FF3CA0` is the pink used for the sticks instead. Both sticks use that one color. Brightness is the Settings choice Off, Low, Medium, or High. It is stored as `analogsticks.brightness` and is not part of the theme.

```json
"colors": {
  "highlight": "#E8A0CC",
  "led": "#FF3CA0"
}
```

The stick LEDs wash colors toward white, more so at higher brightness, so the on-screen highlight usually looks pale on the sticks. Two themes were tuned by eye on an RG40XX V. Default's highlight `#E8A0CC` uses `#FF3CA0`, and Ink's highlight `#8878C3` uses `#7333FF`. In HSV terms, both needed about 43 more points of saturation, full brightness (V 100%), and a hue shift of about 6 degrees. Only pink and purple were tested. Other colors, such as green or orange, may behave differently, so check a new theme on hardware and set `colors.led` if needed. There is no automatic correction: without `colors.led`, the sticks use `colors.highlight` as is.

## Custom fonts

Put `.ttf` or `.otf` files in the theme's `fonts/` folder. In `theme.json`, `file` is the file name only. A name that contains `/`, or that starts with `.`, is rejected, and that role is filled with Exo 2 if Exo 2 can be opened.

`theme_resolve_font()` tries these, and stops at the first file that exists:

1. `<theme>/fonts/<file>`
2. `<theme>/<file>`
3. `$ONION_SHARE/fonts/<file>` (on the image, `/usr/share/onion-launcher/fonts/<file>`)
4. `/usr/share/onion-launcher/fonts/<file>` (the shared launcher fonts)
5. `/usr/share/fonts/liberation/<file>`
6. `/usr/share/fonts/truetype/noto-cjk/<file>`

If that name is not a real file, the role uses `Exo2-Bold.ttf` from the launcher fonts, then from `$ONION_SHARE/fonts`. A missing or misspelled file name falls through to `Exo2-Bold.ttf`. Name `NotoSansCJKsc-Regular.otf` or `LiberationSans-Regular.ttf` when you want those faces.

Include the font's license file in the theme folder.

## Fonts you can use without shipping a file

The same directories as above, and no others. Fonts installed somewhere else cannot be named from `theme.json`. A theme can name these files without adding a copy.

Launcher fonts, installed from `projects/Rediviva/packages/ui/onion-launcher/sources/fonts/` to `/usr/share/onion-launcher/fonts/`. All of these are SIL Open Font License 1.1:

* Roboto Regular, Medium, and Bold: `Roboto-Regular.ttf`, `Roboto-Medium.ttf`, `Roboto-Bold.ttf`
* Exo 2 Bold: `Exo2-Bold.ttf`
* Inter Regular, Medium, and Bold: `Inter-Regular.ttf`, `Inter-Medium.ttf`, `Inter-Bold.ttf`
* IBM Plex Mono Regular and SemiBold: `IBMPlexMono-Regular.ttf`, `IBMPlexMono-SemiBold.ttf`
* Atkinson Hyperlegible Regular and Bold: `AtkinsonHyperlegible-Regular.ttf`, `AtkinsonHyperlegible-Bold.ttf`
* Pixelify Sans: `PixelifySans[wght].ttf`
* Fredoka: `Fredoka[wdth,wght].ttf`
* Barlow Condensed Regular and Medium: `BarlowCondensed-Regular.ttf`, `BarlowCondensed-Medium.ttf`
* Lora: `Lora[wght].ttf`

Theme Creator offers those families. Pixelify Sans, Fredoka, and Lora are variable files. The launcher opens the default instance.

Noto Sans CJK Simplified Chinese 2.004, from the `noto-sans-cjk` package. The image pulls it in with `PKG_FONTS="corefonts noto-sans-cjk"`:

* `NotoSansCJKsc-Regular.otf` in `/usr/share/fonts/truetype/noto-cjk/`

Liberation fonts 2.1.5, from `liberation-fonts-ttf`, which `corefonts` installs because `CUSTOM_FONTS` is unset. The recipe copies every `.ttf` from the 2.1.5 tarball into `/usr/share/fonts/liberation/`:

* `LiberationSans-Regular.ttf`
* `LiberationSans-Bold.ttf`
* `LiberationSans-Italic.ttf`
* `LiberationSans-BoldItalic.ttf`
* `LiberationSerif-Regular.ttf`
* `LiberationSerif-Bold.ttf`
* `LiberationSerif-Italic.ttf`
* `LiberationSerif-BoldItalic.ttf`
* `LiberationMono-Regular.ttf`
* `LiberationMono-Bold.ttf`
* `LiberationMono-Italic.ttf`
* `LiberationMono-BoldItalic.ttf`

Default uses Roboto 3.015, static files, from `projects/Rediviva/packages/ui/onion-launcher/sources/themes/default/theme.json`. Roboto Medium is the title face. Roboto Regular is the list, hint, and system-grid face. The battery role also names Roboto Medium. The clock and the percent are drawn with the hint font, so that line is Roboto Regular on Default.

Provenance, the source commit, and the SHA256 sums are in `projects/Rediviva/packages/ui/onion-launcher/sources/fonts/README.txt`, installed beside the fonts. The OFL texts are indexed in [LICENSE.md](../LICENSE.md).

## Music

Menu sound loops `sound/bgm.mp3` from the active theme. `bgm.mp3` in the theme folder is also accepted. The name match is case-insensitive. The file is read from that theme only. With no file, the menu stays silent.

The decoder is the bundled minimp3. The code accepts an MPEG layer III file of any sample rate and channel count the decoder returns, then mixes it to 44100 Hz stereo. Mono is copied to both speakers. More than two channels keeps the first two. Playback is cut at 180 seconds. A file larger than 16 MB is rejected. If the decode fails, the menu stays silent.

Default's file is MPEG-1 layer III, 48 kHz, mono, 160 kbps. It is under that size cap, so the 48 kHz mono file is what gets resampled.

## Selecting and resetting

Choosing a theme writes its directory to `/storage/.config/onion-launcher/current-theme` (the file is `$ONION_STATE_DIR/current-theme`). Theme files are not rewritten.

Deleting that file loads Default from `/usr/share/onion-launcher/themes/default`. Choosing the Default entry writes that directory and loads it too.

A saved path that points at the retired Builtin or Dusk folders loads Default. The check looks for `/themes/Builtin`, `/themes/builtin`, `/themes/Dusk`, and `/themes/dusk`. Any other saved path that cannot be loaded does the same.

## Licenses for shared themes

Default's system pictures and home pictures are CC BY 4.0. Its settings icons are CC0 1.0. The shared launcher fonts are SIL Open Font License 1.1. The index is [LICENSE.md](../LICENSE.md). If you reuse Default art in your own theme, keep the attribution file with it (`CC-BY-4.0.txt` for the system and home pictures, `CC0-1.0.txt` for the settings icons).

The Default menu track is also CC BY 4.0. Its note is `LICENSE-BGM.txt` in the Default folder.

## About the Default theme

A fresh image installs this folder at `/usr/share/onion-launcher/themes/default/` and opens it when `current-theme` is missing. There is no `backgrounds/` directory and no font file inside the theme. Title and the battery role name `Roboto-Medium.ttf`. List, hint, and grid name `Roboto-Regular.ttf`. Those files live in `/usr/share/onion-launcher/fonts/`. The clock and the percent use the hint font, so that line is Roboto Regular on Default.

`icons/` has 46 settings pictures (`icon-<slug>-n.png` and `icon-<slug>-f.png`), 48x48. `-n` is champagne gold `#D8BC7E`. `-f` is charcoal `#2B2A28`, for the orchid selection. That set is CC0 1.0: `CC0-1.0.txt` and `LICENSE-ICONS.txt`. The SVG originals are in `projects/Rediviva/packages/ui/onion-launcher/packs/Rediviva-icon-source/` and are not installed.

The same `icons/` directory has the 68 system pictures listed above, the eight home pictures (`ic-game`, `ic-recent`, `ic-favorite`, `ic-setting`, each `-n` and `-f`), and the four rating badges. `gb.png` turns on the console icon grid. It does not add a background image.

Most system pictures are AI-generated, then cropped and resized. They were not drawn by hand. `ports.png` and the ten later tiles (`arduboy.png`, `chip-8.png`, `daphne.png`, `doom.png`, `easyrpg.png`, `idtech.png`, `scv.png`, `uzebox.png`, `vircon32.png`, `wasm4.png`) are SVG drawings. The eight home pictures are code-drawn. They are not AI-generated. Each home file is 156x278. On Default, each `-f` picture is the same drawing as `-n` with orchid corner brackets baked in, and the screen does not paint a second selection fill behind it. Both sets are CC BY 4.0. The file list and the attribution line are in `LICENSE-SYSTEM-ART.txt`, next to `CC-BY-4.0.txt`. That license does not cover the settings icons, and it does not license hardware trademarks.

The badges are documented above. Their notice is `LICENSE-EMOJI.txt`. The menu track is `sound/bgm.mp3`, under `LICENSE-BGM.txt`.

## Internals

The launcher reads themes in `projects/Rediviva/packages/ui/onion-launcher/sources/src/theme.c` and draws them in `ui.c`. Paths in this section are the ones those files use.

`open_themes()` in `ui.c` scans these directories, in this order. A later copy of the same folder is skipped. Both `Themes` and `themes` are separate paths, so the capital letter matters.

1. `/usr/share/onion-launcher/themes/` (the image). This is where Default is installed. The code uses `$ONION_SHARE/themes`, and that variable defaults to `/usr/share/onion-launcher`.
2. `/storage/.config/onion-launcher/themes/` (`$ONION_STATE_DIR/themes`, default `/storage/.config/onion-launcher`).
3. `/storage/roms/Themes/`
4. `/storage/roms/themes/`
5. `/storage/games-internal/roms/Themes/`
6. `/storage/games-internal/roms/themes/`
7. `/storage/games-external/roms/Themes/`
8. `/storage/games-external/roms/themes/`
9. `/storage/Themes/`
10. `/storage/themes/`

`/storage/roms` is usually a bind of `games-external/roms` when a second card is mounted, and of `games-internal/roms` when it is not (`projects/Rediviva/packages/rediviva/sources/scripts/automount`). When merged storage is on and the card supports it, the two `roms` trees are layered instead. Copying a theme into the `roms` folder a file manager shows at the top of the STORAGE partition can land underneath that mount.

A directory is listed only when it contains `theme.json` (`discover_root()` in `theme.c`).

The Default source tree used to build the image is `projects/Rediviva/packages/ui/onion-launcher/sources/themes/default`.
