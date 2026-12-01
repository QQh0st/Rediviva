# THEMES.md — authoring themes for onion-launcher (native)

Target: Rediviva H700, **640×480**. Themes are **not** OnionOS-compatible.
A folder is listed in Settings → Themes only when it contains `theme.json`.

## Folder layout

```text
/storage/games-external/roms/themes/MyTheme/
  theme.json              # required
  fonts/
    MyFace.ttf            # optional; referenced by basename in theme.json
  icons/
    icon-shutdown-n.png   # settings: icon-<slug>-n|f.png
    icon-shutdown-f.png
    gb-n.png              # systems: <id>-n|f.png
    ic-recent-n.png       # home chrome
    …
  backgrounds/
    home.png
    list-row.png          # selected list row highlight
    list-row-large.png
    topbar.png
    preview-frame.png
    footer.png
  sound/                  # optional
    bgm.mp3
  preview.png             # optional picker art
```

Also scanned: `games-internal/roms/themes/`, `/storage/roms/themes/`,
`/usr/share/onion-launcher/themes/` (ships **Default**), and
`/storage/.config/onion-launcher/themes/`.

## Minimal `theme.json`

```json
{
  "format": 1,
  "name": "My Theme",
  "author": "you",
  "colors": {
    "background": "#2B2A28",
    "highlight": "#E8A0CC",
    "list": "#F4EBDD",
    "title": "#F4EBDD",
    "hint": "#D8BC7E",
    "page": "#D8BC7E",
    "total": "#D8BC7E",
    "battery": "#D8BC7E",
    "grid": "#F4EBDD",
    "gridSelected": "#2B2A28",
    "icon": "#D8BC7E"
  },
  "fonts": {
    "title": { "file": "Roboto-Medium.ttf", "size": 28, "bold": false, "outline": 0 },
    "list":  { "file": "Roboto-Regular.ttf", "size": 24, "bold": false, "outline": 0 },
    "hint":  { "file": "Roboto-Regular.ttf", "size": 16 },
    "battery": { "file": "Roboto-Medium.ttf", "size": 14 },
    "grid": { "file": "Roboto-Regular.ttf", "size": 22 }
  },
  "battery": { "visible": true },
  "layout": {
    "listRowH": 60,
    "listTextPadX": 20,
    "homeIconSlots": 4,
    "systemsCols": 4,
    "systemsRows": 2,
    "footerY": 450,
    "grid1x4": 22,
    "grid3x4": 16
  },
  "assets": {
    "background": "backgrounds/home.png",
    "listRow": "backgrounds/list-row.png",
    "listRowLarge": "backgrounds/list-row-large.png",
    "topbar": "backgrounds/topbar.png",
    "previewFrame": "backgrounds/preview-frame.png",
    "footer": "backgrounds/footer.png"
  },
  "hideLabels": { "icons": false, "hints": false }
}
```

The `battery` object only honors `visible`. The clock and percent stay in
the top-right bar.

### Fonts

- `file` must be a **basename only** (no `/`, no `..`). Absolute Onion paths are rejected.
- Resolution order: `<theme>/fonts/<file>` → `<theme>/<file>` →
  `/usr/share/onion-launcher/fonts/<file>` → Rediviva system fonts (Noto CJK,
  Liberation) → bundled `Exo2-Bold.ttf`.
- `bold: true` calls `TTF_SetFontStyle(..., TTF_STYLE_BOLD)`. A theme that omits
  the flag still defaults that list role to bold. Default itself sets
  `bold: false` because the Roboto files are already the right weight.
- `outline: N` (N>0) calls `TTF_SetFontOutline`. Default **0** (off).
- Optional `shadow: { "dx", "dy", "color", "alpha" }` — alpha 0 disables.

`colors.gridSelected` is the label drawn on a solid highlight fill. Default uses
charcoal there so the text is not light-on-pink. `colors.icon` tints the drawn
fallback glyphs. Omit `icon` and those glyphs stay the previous lavender.

A solid highlight (no row image) is a filled shape plus a left bar and an edge
in the label color. That mark is how focus stays visible without relying on
hue alone. Themes that ship their own row art keep that art; the launcher does
not paint the bar over it.

Ship only the faces you need under `fonts/`. CJK coverage comes from the image
(`PKG_FONTS="corefonts noto-sans-cjk"`), not from the launcher package.
The installed Roboto files are static TrueType (Regular, Medium, Bold). The
SDL2_ttf in this image cannot select a variable-font axis.

### Icons

Settings rows look up `icons/icon-<slug>-n.png` / `-f.png` (shutdown, themes,
brightness, bluetooth, …). Systems prefer `<id>-n.png` / `<id>-f.png`.

### Playability badges

The system grid draws a small badge on each rated tile. The rating comes
from `ratings.cfg` next to the launcher data. A theme cannot change which
systems are rated, or which level they have. It can only replace the pictures.

| Level | File | Default glyph |
|---|---|---|
| great | `icons/rating-great.png` | U+1F929 star-struck |
| good | `icons/rating-good.png` | U+1F642 slightly smiling face |
| rough | `icons/rating-rough.png` | U+1F610 neutral face |
| experimental | `icons/rating-experimental.png` | U+1F635 U+200D U+1F4AB face with spiral eyes |

Great uses star-struck. U+1F601 (grinning face with smiling eyes) reads as a
grimace at 13 px, so the Default picture does not use it. A theme can still
supply its own `rating-great.png`. It cannot change the rating.

Recommended size is 25×15. The Default files are 27×17: a 25×15 capsule
with a 1 px charcoal ring drawn outside it. The launcher anchors the
top-right corner of the picture 1 px in from the right edge of the system
art and 2 px below its top. On the Default files, that puts the colored
capsule 2 px in and 3 px down, just under the focus bracket. A theme may
ship a different size. The picture is clipped to the art box, so it cannot
draw outside the tile.

If the active theme has no file for a level, the launcher uses the Default
theme's copy. If that copy is missing too, it draws nothing for that level.
It does not draw a box.

### Selection storage

Applying a theme writes its absolute directory path to:

`/storage/.config/onion-launcher/current-theme`

If that path points at a retired Builtin/Dusk install, the launcher falls back
to **Default** (`…/themes/default`).

## Remixing an Onion pack (e.g. CyberOnion)

1. Copy the pack into a new folder (e.g. `CyberOnion/`).
2. Add `theme.json` (see the ready-made remix under
   `themes/CyberOnion/` in the deliverables).
3. Move `unispace.ttf` (or your face) into `fonts/` and reference the basename.
4. Map skin art into `backgrounds/` (`background.png` → `home.png`,
   `bg-list-s.png` → `list-row.png`, `miyoo-topbar.png` → `topbar.png`, …).
5. Copy settings icons into `icons/` with `-n`/`-f` names.
6. Drop the pack on the SD card under `roms/themes/`. Old Onion folders that
   only have `config.json` are **not** listed.

## Bundled Default theme

A fresh image installs this theme at `/usr/share/onion-launcher/themes/default/`
and opens it when `current-theme` is missing. Menu screens clear to
`colors.background`. There is no `backgrounds/` directory and no font file in
the theme. Title and battery name `Roboto-Medium.ttf`. List, hint, and grid
name `Roboto-Regular.ttf`. Those files are the shared faces under
`/usr/share/onion-launcher/fonts/`.

`icons/` has the 44 settings pictures (`icon-<slug>-n.png` and `-f.png`).
`-n` is gold. `-f` is charcoal, for the orchid selection fill. CC0 1.0 for
this settings set only is `CC0-1.0.txt` and `LICENSE-ICONS.txt`. The SVG
originals are `packs/Rediviva-icon-source/svg/` and are not installed.

The same `icons/` directory also has the approved system illustrations
(`gb.png` and the other console stems) and the four home pairs
(`ic-game`, `ic-recent`, `ic-favorite`, `ic-setting`, each `-n` and `-f`).
`gb.png` turns on the console icon grid. It does not add a background image.
There is still no `backgrounds/` directory. On Default, each home `-f`
picture is the same drawing as `-n` with orchid corner brackets baked in.
The screen does not paint a second selection fill behind it. A custom
theme still supplies its own `-n` and `-f` files, and those files are
left alone. The selected home caption uses the theme highlight, the same
ink as a selected console caption.
System captions are drawn under the picture.

The same `icons/` directory also has four playability badges
(`rating-great.png`, `rating-good.png`, `rating-rough.png`,
`rating-experimental.png`) and four later system tiles (`n64.png`,
`dreamcast.png`, `saturn.png`, `psp.png`). The badges are documented
under Playability badges above. Their emoji notice is `LICENSE-EMOJI.txt`.
Themes can replace the badge pictures. They cannot change the ratings.

The system pictures are AI-generated, then cropped and resized. They were
not drawn by hand. The eight home pictures are code-drawn original art.
They are not AI-generated. Daniel licensed both under CC BY 4.0:
Rediviva system and home-screen artwork — Rediviva project (https://github.com/QQh0st/Rediviva), CC BY 4.0.
The legal text installed with Default is `CC-BY-4.0.txt`. The file list is
`LICENSE-SYSTEM-ART.txt`. That license does not cover the settings icons,
which stay CC0, and it does not license hardware trademarks. The review
draft and high-resolution extracts are in `packs/Rediviva-system-art/`.
Contact sheets and reference photos are not in the repository.

The README poster, `branding/rediviva-art-deco.jpg`, is also CC BY 4.0
under its own notice. It is generated media, not one of these icons.

The Art Deco bitterroot JPEG is installed beside the package at
`/usr/share/onion-launcher/branding/rediviva-art-deco.jpg`. It is not a theme
background and not a boot splash.

The package installs these files under `/usr/share/onion-launcher/fonts/`:

- `Roboto-Regular.ttf`, `Roboto-Medium.ttf`, `Roboto-Bold.ttf`, `Roboto-OFL.txt`
- `Exo2-Bold.ttf`, `OFL.txt` (Exo 2, still the fallback face)

There is no Dusk theme. A saved `current-theme` path that still points at
Builtin or Dusk falls back to Default. Any other saved theme directory is
loaded as saved. Other theme folders are left as they are.
