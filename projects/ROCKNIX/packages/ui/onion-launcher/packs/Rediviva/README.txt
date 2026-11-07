The Rediviva settings-icon theme is the built-in Default theme.

Its files are sources/themes/default/ in this package. make install copies
that directory to /usr/share/onion-launcher/themes/default/. A fresh image
uses it when /storage/.config/onion-launcher/current-theme is absent. A saved
path to another theme is left alone. Builtin and Dusk paths still fall back
to this directory.

There is no second copy of theme.json or the 42 icons in this folder. Editable
SVG sources and the original PNGs are in ../Rediviva-icon-source/. They are
not installed and the launcher does not load the SVGs.

CC0 1.0 covers that icon set only. The notice that ships with Default is
sources/themes/default/LICENSE-ICONS.txt and CC0-1.0.txt. Fonts stay in
sources/fonts/ under their own licenses. There is no backgrounds directory
and no theme-local font files.

Home, console, and boot artwork are not part of this theme. Those are later
work.
