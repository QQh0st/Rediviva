# THEMES.md — authoring themes for onion-launcher (native)

Target: ROCKNIX H700, **640×480**. Themes are **not** OnionOS-compatible.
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
    "background": "#12141C",
    "highlight": "#7A4ED6",
    "list": "#FFFFFF",
    "title": "#FFFFFF",
    "hint": "#D7DCE4",
    "page": "#FFFFFF",
    "total": "#B4BAC4",
    "battery": "#FFFFFF",
    "grid": "#FFFFFF",
    "gridSelected": "#FFFFFF"
  },
  "fonts": {
    "title": { "file": "Exo2-Bold.ttf", "size": 28, "bold": false, "outline": 0 },
    "list":  { "file": "Exo2-Bold.ttf", "size": 24, "bold": true,  "outline": 0 },
    "hint":  { "file": "Exo2-Bold.ttf", "size": 16 },
    "battery": { "file": "Exo2-Bold.ttf", "size": 14 },
    "grid": { "file": "Exo2-Bold.ttf", "size": 22 }
  },
  "battery": { "visible": true, "align": "center" },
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

### Fonts

- `file` must be a **basename only** (no `/`, no `..`). Absolute Onion paths are rejected.
- Resolution order: `<theme>/fonts/<file>` → `<theme>/<file>` →
  `/usr/share/onion-launcher/fonts/<file>` → ROCKNIX system fonts (Noto CJK,
  Liberation) → bundled `Exo2-Bold.ttf`.
- `bold: true` calls `TTF_SetFontStyle(..., TTF_STYLE_BOLD)` (matches real Onion LIST).
- `outline: N` (N>0) calls `TTF_SetFontOutline`. Default **0** (off).
- Optional `shadow: { "dx", "dy", "color", "alpha" }` — alpha 0 disables.

Ship only the faces you need under `fonts/`. CJK coverage comes from the image
(`PKG_FONTS="corefonts noto-sans-cjk"`), not from the launcher package.

### Icons

Settings rows look up `icons/icon-<slug>-n.png` / `-f.png` (shutdown, themes,
brightness, bluetooth, …). Systems prefer `<id>-n.png` / `<id>-f.png`.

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

Installed at `/usr/share/onion-launcher/themes/default/`. The package ships
`Exo2-Bold.ttf` + `OFL.txt` under `/usr/share/onion-launcher/fonts/`.
There is no Dusk theme.
