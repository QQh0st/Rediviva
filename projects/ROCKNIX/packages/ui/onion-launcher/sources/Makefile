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
	$(CC) $(CFLAGS) -o $@ src/tests.c $(CORE_SRC)

demo: onion-launcher
	python3 tests/make_demo.py demo
	ONION_SYSTEMS=demo/es_systems.cfg ONION_ROM_PREFIX=demo ONION_STATE_DIR=demo/state \
		ONION_SHARE=$(CURDIR) SDL_VIDEODRIVER=offscreen \
		./onion-launcher --dump-home demo/home.ppm --dump-systems demo/systems.ppm --dump-roms demo/roms.ppm

install: onion-launcher
	install -d $(DESTDIR)$(PREFIX)/bin
	install -m 0755 onion-launcher $(DESTDIR)$(PREFIX)/bin
	install -d $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/builtin
	install -d $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/dusk
	install -d $(DESTDIR)$(PREFIX)/share/onion-launcher/fonts
	cp -a themes/builtin/. $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/builtin/
	cp -a themes/dusk/. $(DESTDIR)$(PREFIX)/share/onion-launcher/themes/dusk/
	cp -a fonts/. $(DESTDIR)$(PREFIX)/share/onion-launcher/fonts/
	install -d $(DESTDIR)/mnt/SDCARD/miyoo
	ln -sfn $(PREFIX)/share/onion-launcher/fonts $(DESTDIR)/mnt/SDCARD/miyoo/app
	install -d $(DESTDIR)/usr/lib/autostart/daemons
	install -m 0755 daemons/008-simplehttp $(DESTDIR)/usr/lib/autostart/daemons/008-simplehttp

clean:
	rm -f onion-launcher onion-launcher-tests
	rm -rf demo
