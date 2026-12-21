# Muelle for Linux -- build, install and package.
# Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
# SPDX-License-Identifier: GPL-2.0-only
#
#   make                 build/bin/muelle, with its pictures in build/share/muelle and the helper that
#                        installs updates in build/libexec/muelle (it runs from there)
#   make check           the self-test and the source audit (with a display, also a dock window); it
#                        builds a copy of the helper of its own in build/test, never installed
#   make install         into $(DESTDIR)$(PREFIX), /usr/local by default
#   make shots, guides   the screenshots and the user guides (docs/)
#   make deb             out/muelle_<version>_<arch>.deb (tools/make_deb.sh)

PREFIX  ?= /usr/local
DESTDIR ?=
CC      ?= gcc
APP_ID  := $(shell sed -n 's/^\#define APP_ID *"\(.*\)"/\1/p' src/muelle.h)
VERSION := $(shell sed -n 's/^\#define MUELLE_VERSION_STR *"\(.*\)"/\1/p' src/version.h)
DATE    := $(shell sed -n 's/^\#define MUELLE_DATE_STR *"\(.*\)"/\1/p' src/version.h)

PKGS    := gtk4 gio-unix-2.0 gtk4-x11 gtk4-wayland json-glib-1.0 libsoup-3.0 gnutls wayland-client x11 xext xrandr
# CFLAGS and LDFLAGS may be given to make or come from the environment; what Muelle needs is always added
CFLAGS  ?= -O2 -g
BASE    := -std=gnu11 -D_FORTIFY_SOURCE=2 -fstack-protector-strong $(shell pkg-config --cflags $(PKGS)) -Ibuild/gen
override CFLAGS  += $(BASE) -Wall -Wextra -Wno-unused-parameter
override LDFLAGS += -Wl,-z,relro,-z,now
LDLIBS  := $(shell pkg-config --libs $(PKGS)) -ldl -lm

PROTOCOLS := $(shell pkg-config --variable=pkgdatadir wayland-protocols)
SCANNER   := $(shell pkg-config --variable=wayland_scanner wayland-scanner)

# gtk4-layer-shell 1.0.4 (MIT, vendor/gtk4-layer-shell) is built into the program: Ubuntu 24.04 and
# Linux Mint 22 do not package it (Debian 13 does, at the same version), and one package serves them
# all. Its own sources are compiled as they come, without our warnings.
LS        := vendor/gtk4-layer-shell
LS_SRC    := $(LS)/api.c $(LS)/layer-surface.c $(LS)/libwayland-shim.c $(LS)/wayland-utils.c
LS_FLAGS  := $(BASE) -w -DGTK_LAYER_SHELL_MAJOR=1 -DGTK_LAYER_SHELL_MINOR=0 -DGTK_LAYER_SHELL_MICRO=4
GEN_NAMES := wlr-layer-shell-unstable-v1 xdg-shell wlr-foreign-toplevel-management-unstable-v1
GEN_H     := $(GEN_NAMES:%=build/gen/%-client.h)
GEN_C     := $(GEN_NAMES:%=build/gen/%.c)

SRC     := $(filter-out src/install-update.c,$(wildcard src/*.c))
OBJ     := $(SRC:src/%.c=build/obj/%.o) $(LS_SRC:$(LS)/%.c=build/obj/ls-%.o) $(GEN_NAMES:%=build/obj/gen-%.o)
HELPER  := build/libexec/muelle/install-update
TEST_HELPER := build/test/install-update
SHARE  := build/share/muelle
ACCENTS := $(patsubst assets/icons/muelle-%.png,%,$(wildcard assets/icons/muelle-*.png))
ICONS   := 16 24 32 48 64 128 256

all: build/bin/muelle $(HELPER) $(SHARE)/icons

# the Wayland protocols the program speaks, turned into C by wayland-scanner
build/gen/wlr-layer-shell-unstable-v1.xml: $(LS)/wlr-layer-shell-unstable-v1.xml
	@mkdir -p build/gen
	cp $< $@
build/gen/xdg-shell.xml: $(PROTOCOLS)/stable/xdg-shell/xdg-shell.xml
	@mkdir -p build/gen
	cp $< $@
build/gen/wlr-foreign-toplevel-management-unstable-v1.xml: vendor/wlr-protocols/wlr-foreign-toplevel-management-unstable-v1.xml
	@mkdir -p build/gen
	cp $< $@
build/gen/%-client.h: build/gen/%.xml
	$(SCANNER) client-header $< $@
build/gen/%.c: build/gen/%.xml
	$(SCANNER) private-code $< $@

build/obj/%.o: src/%.c src/muelle.h src/x11.h src/ui_strings.h src/version.h $(GEN_H)
	@mkdir -p build/obj
	$(CC) $(CFLAGS) -I$(LS) -c $< -o $@

build/obj/ls-%.o: $(LS)/%.c $(GEN_H)
	@mkdir -p build/obj
	$(CC) $(LS_FLAGS) -c $< -o $@

build/obj/gen-%.o: build/gen/%.c
	@mkdir -p build/obj
	$(CC) $(LS_FLAGS) -c $< -o $@

# the layer-shell objects first: GTK has to reach their libwayland calls before libwayland's own
build/bin/muelle: $(OBJ)
	@mkdir -p build/bin
	$(CC) $(LDFLAGS) -o $@ $(filter build/obj/ls-%.o,$^) $(filter-out build/obj/ls-%.o,$^) $(LDLIBS)

# what pkexec runs as root to install an update: the signature code and nothing else of Muelle
$(HELPER): build/obj/install-update.o build/obj/signature.o
	@mkdir -p $(dir $@)
	$(CC) $(LDFLAGS) -o $@ $^ $(shell pkg-config --libs glib-2.0 gnutls)

# the same helper for the self-test alone: test-root, in the folder it runs in, stands in for /,
# so it runs without root; only make check builds it, and nothing installs it
$(TEST_HELPER): src/install-update.c src/muelle.h build/obj/signature.o
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -I$(LS) -DTEST_ROOT='"test-root"' $(LDFLAGS) -o $@ $< build/obj/signature.o \
		$(shell pkg-config --libs glib-2.0 gnutls)

# the icon of Muelle's windows in the twelve colours, found next to the program
$(SHARE)/icons: $(ACCENTS:%=assets/icons/muelle-%.png)
	for a in $(ACCENTS); do install -Dm644 assets/icons/muelle-$$a.png \
		$@/hicolor/256x256/apps/muelle-$$a.png; done
	touch $@

# the man page and the AppStream data take the version and date from src/version.h
build/%: data/%.in src/version.h
	@mkdir -p build
	sed -e 's/@VERSION@/$(VERSION)/g' -e 's/@DATE@/$(DATE)/g' $< > $@

check: all $(TEST_HELPER)
	./build/bin/muelle --selftest=build/selftest.log; rc=$$?; cat build/selftest.log; exit $$rc
	python3 tools/audit_sources.py

check-network: all $(TEST_HELPER)
	./build/bin/muelle --selftest=build/selftest.log --network; rc=$$?; cat build/selftest.log; exit $$rc

install: all build/muelle.1 build/$(APP_ID).metainfo.xml
	install -Dm755 build/bin/muelle $(DESTDIR)$(PREFIX)/bin/muelle
	install -Dm755 $(HELPER) $(DESTDIR)$(PREFIX)/libexec/muelle/install-update
	for a in $(ACCENTS); do install -Dm644 assets/icons/muelle-$$a.png \
		$(DESTDIR)$(PREFIX)/share/muelle/icons/hicolor/256x256/apps/muelle-$$a.png; done
	install -Dm644 data/$(APP_ID).desktop $(DESTDIR)$(PREFIX)/share/applications/$(APP_ID).desktop
	install -Dm644 build/$(APP_ID).metainfo.xml $(DESTDIR)$(PREFIX)/share/metainfo/$(APP_ID).metainfo.xml
	for s in $(ICONS); do install -Dm644 assets/app-icon/$$s.png \
		$(DESTDIR)$(PREFIX)/share/icons/hicolor/$${s}x$${s}/apps/$(APP_ID).png; done
	install -Dm644 build/muelle.1 $(DESTDIR)$(PREFIX)/share/man/man1/muelle.1
	for f in docs/muelle_guide_en.pdf docs/muelle_guide_es.pdf docs/muelle_guide_ja.pdf; do \
		[ -f $$f ] && install -Dm644 $$f $(DESTDIR)$(PREFIX)/share/doc/muelle/$$(basename $$f) || true; done
	# straight into the system (not a package being staged): the menu and the icon show at once
	if [ -z "$(DESTDIR)" ]; then gtk-update-icon-cache -q -t -f $(PREFIX)/share/icons/hicolor 2>/dev/null || true; \
		update-desktop-database -q $(PREFIX)/share/applications 2>/dev/null || true; fi

uninstall:
	rm -f $(DESTDIR)$(PREFIX)/bin/muelle $(DESTDIR)$(PREFIX)/share/applications/$(APP_ID).desktop \
	      $(DESTDIR)$(PREFIX)/share/metainfo/$(APP_ID).metainfo.xml $(DESTDIR)$(PREFIX)/share/man/man1/muelle.1
	for s in $(ICONS); do rm -f $(DESTDIR)$(PREFIX)/share/icons/hicolor/$${s}x$${s}/apps/$(APP_ID).png; done
	rm -rf $(DESTDIR)$(PREFIX)/share/muelle $(DESTDIR)$(PREFIX)/share/doc/muelle $(DESTDIR)$(PREFIX)/libexec/muelle

shots: all
	sh tools/make_shots.sh

guides: shots
	python3 tools/make_guide.py

deb: all build/muelle.1 build/$(APP_ID).metainfo.xml
	sh tools/make_deb.sh $(VERSION)

clean:
	rm -rf build out

# the generated protocol code is kept between builds
.SECONDARY:

.PHONY: all check check-network install uninstall shots guides deb clean
