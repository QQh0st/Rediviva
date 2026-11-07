Rediviva theme pack for the native launcher.

Install by copying this folder to:

/storage/games-external/roms/themes/Rediviva

Then open Settings, Themes, and choose Rediviva. That writes the folder path
to /storage/.config/onion-launcher/current-theme. It does not edit any other
theme and it does not replace the built-in Default theme.

There is no backgrounds folder. Menus stay solid charcoal #2B2A28. The orchid
fill is the selection. Text on that fill is charcoal. Other text is ivory.
Hint, page, and battery text are champagne gold.

Fonts are not in this folder. theme.json names Roboto-Regular.ttf and
Roboto-Medium.ttf. The launcher looks those up in
/usr/share/onion-launcher/fonts/ (shipped with the image) and falls back to
Exo2-Bold.ttf if Roboto is not installed yet. unispace.ttf is not included.

The icons in icons/ are the 48x48 settings set, recolored only.
-n is gold #D8BC7E for the charcoal page. -f is charcoal #2B2A28 for the
orchid fill. Daniel dedicated that set, the 21 SVG sources, and the 42
original PNGs under CC0 1.0 Universal. The legal code is CC0-1.0.txt.
What it covers, and what it does not, is LICENSE-ICONS.txt. It does not
cover the fonts, the bitterroot picture, or upstream CyberOnion files.

The SVG sources are not in this folder. They are in
packs/Rediviva-icon-source/svg/ and are not loaded by the launcher.
The source README describes them as original line art in the manner of
Icons8 Dotted and CyberOnion [Atomic], not as Icons8 files. The PortMaster
picture is a ship's wheel. The RetroArch pictures are a gamepad marked
32 or 64. They are not those projects' logos.

Home, console, and game-list pictures from CyberOnion are not in this pack.
CyberOnion [Atomic] by Aemiii91 remains a separate upstream theme. Its app
icons are credited there to Icons8 and are not these files.

This is not the built-in Default theme. Default stays what the image shipped.
Making this the shipped Default later means copying this theme.json and icons
over themes/default on purpose. That step is not done here.

See AUDIT.txt.
