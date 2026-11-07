# SPDX-License-Identifier: GPL-2.0-or-later

CC ?= gcc
PKG_CONFIG ?= pkg-config
CFLAGS ?= -O2
CFLAGS += -std=c11 -Wall -Wextra -D_GNU_SOURCE
CPPFLAGS += $(shell $(PKG_CONFIG) --cflags sdl2 SDL2_image SDL2_ttf)
LDLIBS += $(shell $(PKG_CONFIG) --libs sdl2 SDL2_image SDL2_ttf) -lm

PREFIX ?= /usr
DESTDIR ?=

CORE_SRC = src/json.c src/util.c src/catalog.c src/lists.c src/theme.c src/services.c
UI_SRC = src/ui.c src/main.c

.PHONY: all check install clean demo

all: onion-launcher

onion-launcher: $(CORE_SRC) $(UI_SRC)
	$(CC) $(CFLAGS) $(CPPFLAGS) -o $@ $(CORE_SRC) $(UI_SRC) $(LDLIBS)

check: onion-launcher-tests
	./onion-launcher-tests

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
	# builds copy the working tree, so an empty leftover directory must not
	# fail install. A directory that contains a file is still an error.
	@for extra in backgrounds fonts; do \
	  dir=themes/default/$$extra; \
	  if [ -e "$$dir" ]; then \
	    if find "$$dir" -type f -print -quit | grep -q .; then \
	      echo "Default theme must not ship $$dir" >&2; \
	      find "$$dir" -type f >&2; \
	      exit 1; \
	    fi; \
	    rm -rf "$$dir"; \
	  fi; \
	done
	cp -a themes/default/. $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/default/
	test ! -e $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/default/backgrounds
	test ! -e $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/default/fonts
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/default/icons/icon-wifi-n.png
	# Exo 2 stays for themes that name it. Roboto static faces are the Default UI.
	install -m 0644 fonts/Exo2-Bold.ttf fonts/OFL.txt \
		fonts/Roboto-Regular.ttf fonts/Roboto-Medium.ttf fonts/Roboto-Bold.ttf \
		fonts/Roboto-OFL.txt \
		$(DESTDIR)$(PREFIX)/share/onion-launcher/fonts/
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/fonts/Roboto-Regular.ttf
	test -f $(DESTDIR)$(PREFIX)/share/onion-launcher/fonts/Roboto-Medium.ttf
	test ! -f fonts/README.txt || install -m 0644 fonts/README.txt $(DESTDIR)$(PREFIX)/share/onion-launcher/fonts/
	install -m 0644 branding/rediviva-art-deco.jpg branding/PROVENANCE.txt \
		$(DESTDIR)$(PREFIX)/share/onion-launcher/branding/
	install -d $(DESTDIR)/usr/lib/autostart/daemons
	install -m 0755 daemons/008-simplehttp $(DESTDIR)/usr/lib/autostart/daemons/008-simplehttp

clean:
	rm -f onion-launcher onion-launcher-tests
	rm -rf demo
