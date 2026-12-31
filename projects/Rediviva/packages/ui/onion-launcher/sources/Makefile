# SPDX-License-Identifier: GPL-2.0-or-later

CC ?= gcc
PKG_CONFIG ?= pkg-config
CFLAGS ?= -O2
CFLAGS += -std=c11 -Wall -Wextra -D_GNU_SOURCE
CPPFLAGS += $(shell $(PKG_CONFIG) --cflags sdl2 SDL2_image SDL2_ttf)
LDLIBS += $(shell $(PKG_CONFIG) --libs sdl2 SDL2_image SDL2_ttf) -lm

PREFIX ?= /usr
DESTDIR ?=

CORE_SRC = src/json.c src/util.c src/about.c src/eslist.c src/catalog.c src/lists.c src/theme.c src/services.c src/clock.c src/ratings.c src/bgm.c src/upgrade.c src/dsperate.c src/proc.c src/hide.c src/contrast.c src/keyboard.c src/theme_create.c
UI_SRC = src/ui.c src/main.c

.PHONY: all check check-nav check-perf install clean demo

all: onion-launcher

onion-launcher: $(CORE_SRC) $(UI_SRC)
	$(CC) $(CFLAGS) $(CPPFLAGS) -o $@ $(CORE_SRC) $(UI_SRC) $(LDLIBS)

check: onion-launcher-tests onion-launcher
	./onion-launcher-tests
	python3 tests/check_ratings.py
	python3 tests/check_redrawn_tiles.py
	./tests/check_ratings.sh
	python3 tests/check_ink_theme.py
	python3 tests/check_showcase_themes.py
	python3 tests/check_theme_creator.py

check-nav: onion-launcher
	./tests/check_nav.sh
	./tests/check_library.sh

check-perf: onion-launcher-tests
	./tests/check_perf.sh

onion-launcher-tests: src/tests.c $(CORE_SRC)
	$(CC) $(CFLAGS) -o $@ src/tests.c $(CORE_SRC) -lm

demo: onion-launcher
	python3 tests/make_demo.py demo
	ONION_SYSTEMS=demo/es_systems.cfg ONION_ROM_PREFIX=demo ONION_STATE_DIR=demo/state \
		ONION_SHARE=$(CURDIR) SDL_VIDEODRIVER=offscreen \
		./onion-launcher --dump-home demo/home.ppm --dump-systems demo/systems.ppm --dump-roms demo/roms.ppm

install: onion-launcher
	install -d $(DESTDIR)$(PREFIX)/bin
	install -m 0755 onion-launcher $(DESTDIR)$(PREFIX)/bin
	install -d $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/default
	install -d $(DESTDIR)$(PREFIX)/share/onion-launcher/fonts
	install -d $(DESTDIR)$(PREFIX)/share/onion-launcher/branding
	test -f themes/default/theme.json
	test -f themes/default/icons/icon-shutdown-n.png
	test -f themes/default/icons/icon-shutdown-f.png
	test -f themes/default/CC0-1.0.txt
	# Default ships no menu art and no theme-private fonts. Docker image
	# builds copy the working tree, so a local backgrounds or fonts
	# directory must not fail install and must not be packaged.
	cp -a themes/default/. $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/default/
	rm -rf $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/default/backgrounds \
		$(DESTDIR)$(PREFIX)/share/onion-launcher/themes/default/fonts
	@for extra in backgrounds fonts; do \
	  dir=themes/default/$$extra; \
	  if [ -e "$$dir" ]; then \
	    echo "Left $$dir out of the image" >&2; \
	    find "$$dir" -type f >&2 || true; \
	  fi; \
	done
	test ! -e $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/default/backgrounds
	test ! -e $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/default/fonts
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/default/icons/icon-wifi-n.png
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/default/icons/icon-clock-n.png
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/default/icons/icon-clock-f.png
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/default/icons/icon-upgrade-n.png
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/default/icons/icon-upgrade-f.png
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/default/icons/icon-stickleds-n.png
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/default/icons/icon-stickleds-f.png
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/default/icons/icon-rumble-n.png
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/default/icons/icon-rumble-f.png
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/default/icons/gb.png
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/default/icons/megaduck.png
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/default/icons/n64.png
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/default/icons/dreamcast.png
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/default/icons/saturn.png
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/default/icons/psp.png
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/default/icons/arduboy.png
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/default/icons/chip-8.png
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/default/icons/scv.png
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/default/icons/doom.png
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/default/icons/daphne.png
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/default/icons/easyrpg.png
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/default/icons/uzebox.png
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/default/icons/wasm4.png
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/default/icons/idtech.png
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/default/icons/vircon32.png
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/default/icons/rating-great.png
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/default/icons/rating-good.png
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/default/icons/rating-rough.png
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/default/icons/rating-experimental.png
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/default/LICENSE-EMOJI.txt
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/default/icons/ic-game-n.png
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/default/icons/ic-game-f.png
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/default/CC-BY-4.0.txt
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/default/LICENSE-SYSTEM-ART.txt
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/default/LICENSE-BGM.txt
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/default/sound/bgm.mp3
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/default/CC0-1.0.txt
	test ! -e $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/default/background.png
	test ! -e $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/default/icons/background.png
	# Ink is an alternate theme. A fresh flash still loads Default.
	# Home, settings, rating, and sound files are relative links into
	# themes/default. cp -a keeps those links. The 68 system tiles are real files.
	install -d $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/ink
	cp -a themes/ink/. $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/ink/
	test ! -e $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/ink/backgrounds
	test ! -e $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/ink/fonts
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/ink/theme.json
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/ink/LICENSE-MONO-TILES.txt
	ink_dir="$(DESTDIR)$(PREFIX)/share/onion-launcher/themes/ink"; \
	for tile in 32X 5200 7800 amiga arcade arduboy atari atarist c64 chip-8 col cpc \
		cps1 cps2 cps3 daphne doom dos dreamcast easyrpg fairchild fc fds gb gba gbc \
		gg gw idtech itv lynx md megaduck ms msx n64 nds neocd neogeo ngp ody pce \
		pcecd pico poke ports ps psp satella saturn scummvm scv segacd segasgone sfc \
		sgb sgfx sufami supervision tic uzebox vb vdp vectrex vircon32 wasm4 ws zxs; do \
	  test -f "$$ink_dir/icons/$$tile.png"; \
	done
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/ink/icons/ic-game-n.png
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/ink/icons/icon-shutdown-n.png
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/ink/icons/rating-great.png
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/ink/sound/bgm.mp3
	# Minimalist and Dot Matrix are extra showcase themes. A fresh flash
	# still loads Default. Each ships chrome and icons. Fonts live in the
	# shared fonts/ folder and resolve by basename.
	install -d $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/minimalist
	cp -a themes/minimalist/. $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/minimalist/
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/minimalist/theme.json
	test ! -e $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/minimalist/fonts
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/minimalist/icons/gb.png
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/minimalist/icons/arduboy.png
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/minimalist/icons/chip-8.png
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/minimalist/icons/vircon32.png
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/minimalist/icons/icon-shutdown-n.png
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/minimalist/backgrounds/list-row.png
	test ! -e $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/minimalist/sound
	test ! -e $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/minimalist/sound/bgm.mp3
	install -d $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/dot-matrix
	cp -a themes/dot-matrix/. $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/dot-matrix/
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/dot-matrix/theme.json
	test ! -e $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/dot-matrix/fonts
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/dot-matrix/icons/gb.png
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/dot-matrix/icons/arduboy.png
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/dot-matrix/icons/chip-8.png
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/dot-matrix/icons/vircon32.png
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/dot-matrix/icons/icon-shutdown-n.png
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/dot-matrix/background.png
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/dot-matrix/sound/bgm.mp3
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/dot-matrix/LICENSE-BGM.txt
	# Shared faces: Default uses Roboto, showcase themes use Inter and IBM Plex
	# Mono, and Theme Creator offers the rest. Variable files ship unmodified.
	install -m 0644 fonts/Exo2-Bold.ttf fonts/OFL.txt \
		fonts/Roboto-Regular.ttf fonts/Roboto-Medium.ttf fonts/Roboto-Bold.ttf \
		fonts/Roboto-OFL.txt \
		fonts/Inter-Regular.ttf fonts/Inter-Medium.ttf fonts/Inter-Bold.ttf fonts/Inter-OFL.txt \
		fonts/IBMPlexMono-Regular.ttf fonts/IBMPlexMono-SemiBold.ttf fonts/IBMPlexMono-OFL.txt \
		fonts/AtkinsonHyperlegible-Regular.ttf fonts/AtkinsonHyperlegible-Bold.ttf \
		fonts/AtkinsonHyperlegible-OFL.txt \
		"fonts/PixelifySans[wght].ttf" fonts/PixelifySans-OFL.txt \
		"fonts/Fredoka[wdth,wght].ttf" fonts/Fredoka-OFL.txt \
		fonts/BarlowCondensed-Regular.ttf fonts/BarlowCondensed-Medium.ttf \
		fonts/BarlowCondensed-OFL.txt \
		"fonts/Lora[wght].ttf" fonts/Lora-OFL.txt \
		$(DESTDIR)$(PREFIX)/share/onion-launcher/fonts/
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/fonts/Roboto-Regular.ttf
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/fonts/Roboto-Medium.ttf
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/fonts/Inter-Bold.ttf
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/fonts/IBMPlexMono-SemiBold.ttf
	test -f "$(DESTDIR)$(PREFIX)/share/onion-launcher/fonts/Lora[wght].ttf"
	test ! -f fonts/README.txt || install -m 0644 fonts/README.txt $(DESTDIR)$(PREFIX)/share/onion-launcher/fonts/
	install -m 0644 branding/rediviva-art-deco.jpg branding/PROVENANCE.txt \
		branding/CC-BY-4.0.txt \
		$(DESTDIR)$(PREFIX)/share/onion-launcher/branding/
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/branding/CC-BY-4.0.txt
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/branding/PROVENANCE.txt
	# ratings.cfg is image data next to the Default theme. It is not copied
	# into /storage, so an upgrade does not replace a file a user edited
	# under their own theme or config directory.
	install -m 0644 data/ratings.cfg $(DESTDIR)$(PREFIX)/share/onion-launcher/ratings.cfg
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/ratings.cfg
	install -d $(DESTDIR)/usr/lib/autostart/daemons
	install -m 0755 daemons/008-simplehttp $(DESTDIR)/usr/lib/autostart/daemons/008-simplehttp

clean:
	rm -f onion-launcher onion-launcher-tests
	rm -rf demo
