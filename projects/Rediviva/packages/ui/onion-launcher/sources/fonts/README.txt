Bundled fonts for onion-launcher.

Roboto-Regular.ttf   weight 400, hinted static TTF, Default list, hint, and system grid
Roboto-Medium.ttf    weight 500, hinted static TTF, Default title and battery role
Roboto-Bold.ttf      weight 700, hinted static TTF, available to themes
Roboto-OFL.txt       SIL Open Font License 1.1 for those three files

Exo2-Bold.ttf        fallback face when a theme font and Roboto are missing
OFL.txt              SIL Open Font License for Exo 2

Inter-Regular.ttf    Minimalist hint
Inter-Medium.ttf     Minimalist grid and battery
Inter-Bold.ttf       Minimalist title and list
Inter-OFL.txt        SIL Open Font License 1.1 for Inter

IBMPlexMono-Regular.ttf   Dot Matrix hint, grid, and battery
IBMPlexMono-SemiBold.ttf  Dot Matrix title and list
IBMPlexMono-OFL.txt       SIL Open Font License 1.1 for IBM Plex Mono
                          Reserved Font Name "Plex". Files are unmodified.

AtkinsonHyperlegible-Regular.ttf
AtkinsonHyperlegible-Bold.ttf
AtkinsonHyperlegible-OFL.txt
  Unmodified files from github.com/google/fonts ofl/atkinsonhyperlegible

PixelifySans[wght].ttf
PixelifySans-OFL.txt
  Unmodified variable file from github.com/google/fonts ofl/pixelifysans

Fredoka[wdth,wght].ttf
Fredoka-OFL.txt
  Unmodified variable file from github.com/google/fonts ofl/fredoka.
  The default instance is Light. That thin look is intended.

BarlowCondensed-Regular.ttf
BarlowCondensed-Medium.ttf
BarlowCondensed-OFL.txt
  Unmodified files from github.com/google/fonts ofl/barlowcondensed

Lora[wght].ttf
Lora-OFL.txt
  Unmodified variable file from github.com/google/fonts ofl/lora.
  Reserved Font Name "Lora". Do not subset or modify this file.

These files are installed to /usr/share/onion-launcher/fonts/.
Theme Creator offers Roboto, Exo 2, Inter, IBM Plex Mono, Atkinson
Hyperlegible, Pixelify Sans, Fredoka, Barlow Condensed, and Lora.

Roboto provenance
  Family version: 3.015 (name table "Version 3.015; 2026")
  Copyright: Copyright 2011 The Roboto Project Authors
             (https://github.com/googlefonts/roboto-classic)
  Files: hinted/static/Roboto-Regular.ttf, Roboto-Medium.ttf, Roboto-Bold.ttf
  from https://github.com/googlefonts/roboto-3-classic/releases/download/v3.015/Roboto_v3.015.zip
  Source commit 91d5d3e5b81efa04a77925cc609fdcdd7ee663d1, which is the commit
  recorded in google/fonts ofl/roboto/METADATA.pb.
  Roboto-OFL.txt is the OFL shipped with that commit. It matches
  https://raw.githubusercontent.com/google/fonts/main/ofl/roboto/OFL.txt
  SHA256
    Roboto-Regular.ttf  58ef696cb53697e15c857c55aa528b06417e7396347c800edf166fedcbc85e35
    Roboto-Medium.ttf   7ef6161cd143394e68bfa2ea38aa0f3321186c154c6425985d1008afa4e62f68
    Roboto-Bold.ttf     070615f757a610d4042a0330402f7df76d9627f1b857ebfbfb76e00a5b00d865
    Roboto-OFL.txt      061402327a96aadb0bfb694a960ed289ecd38d383e396243831ab81feb109c41

google/fonts main currently publishes Roboto as the variable file
Roboto[wdth,wght].ttf. The launcher is built with SDL2_ttf 2.20.2, which can
open a font but cannot set a variation axis. These static TTFs are the
Regular, Medium, and Bold instances. They have no fvar table. Do not run
TTF_SetFontStyle bold on them; the weight is already in the file.

Pixelify Sans, Fredoka, and Lora ship as the variable files named above.
SDL2_ttf opens the default instance. Fredoka's default instance is Light.

CJK coverage comes from the Rediviva image (PKG_FONTS: corefonts + noto-sans-cjk),
not from this folder. Theme authors should put any theme-specific .ttf/.otf under
the theme's fonts/ directory and reference it by basename in theme.json.
Exo 2 stays installed so older themes that name Exo2-Bold.ttf still resolve.
