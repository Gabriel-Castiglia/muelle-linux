#!/bin/sh
# Muelle -- builds the Debian package: out/muelle_<version>_<arch>.deb
# Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
# SPDX-License-Identifier: GPL-2.0-only
#
# Run by "make deb" after the program is built. The library dependencies are worked out by
# dpkg-shlibdeps from what the program and its update helper really link against; pkexec, which
# runs that helper as root, is added by hand.
set -eu

VERSION="$1"
ARCH="$(dpkg --print-architecture)"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
STAGE="$ROOT/build/deb"
PKG="$STAGE/muelle"
OUT="$ROOT/out"
MAINTAINER="Gabriel Castiglia <gabriel.castiglia@icloud.com>"
HOME_PAGE="https://$(sed -n 's/^#define MUELLE_REPO_STR *"\(.*\)"/\1/p' "$ROOT/src/version.h")"

rm -rf "$STAGE"
mkdir -p "$PKG/DEBIAN" "$OUT"
make -C "$ROOT" install DESTDIR="$PKG" PREFIX=/usr >/dev/null

# stripped, as Debian expects; the man page compressed
strip --strip-unneeded --remove-section=.comment --remove-section=.note "$PKG/usr/bin/muelle" \
	"$PKG/usr/libexec/muelle/install-update"
gzip -9n "$PKG/usr/share/man/man1/muelle.1"

# the licence text of a Wayland protocol, from the <copyright> of its XML file
protocol_licence() {
	sed -n '/<copyright>/,/<\/copyright>/p' "$1" | sed -e '/copyright>/d' -e 's/^[[:space:]]*//' \
		-e 's/^$/./' -e 's/^/ /'
}

# copyright and changelog, in the places and forms Debian expects
DOC="$PKG/usr/share/doc/muelle"
mkdir -p "$DOC"
{
	cat <<EOF
Format: https://www.debian.org/doc/packaging-manuals/copyright-format/1.0/
Upstream-Name: Muelle
Source: $HOME_PAGE

Files: *
Copyright: 2026 Gabriel Castiglia
License: GPL-2.0-only and MIT and HPND-wlr-layer-shell and HPND-wlr-foreign-toplevel and MIT-xdg-shell
Comment: The program is Muelle's own (GPL-2.0-only). Built into usr/bin/muelle are
 gtk4-layer-shell, copyright 2023 Sophie Winter (MIT), and the code generated from three
 Wayland protocols: wlr-layer-shell, wlr-foreign-toplevel-management and xdg-shell.
 .
 The icon is drawn from the three-master of Frans Huys's engraving after Pieter Bruegel the
 Elder (The Sailing Vessels, c. 1561-1565), The Metropolitan Museum of Art, public domain (CC0).

License: GPL-2.0-only
 This program is free software; you can redistribute it and/or modify it under the terms of
 the GNU General Public License, version 2, as published by the Free Software Foundation.
 .
 On Debian systems, the full text of the license is in /usr/share/common-licenses/GPL-2.

License: MIT
EOF
	sed -e 's/^[[:space:]]*$/./' -e 's/^/ /' "$ROOT/vendor/gtk4-layer-shell/LICENSE"
	printf '\nLicense: HPND-wlr-layer-shell\n'
	protocol_licence "$ROOT/vendor/gtk4-layer-shell/wlr-layer-shell-unstable-v1.xml"
	printf '\nLicense: HPND-wlr-foreign-toplevel\n'
	protocol_licence "$ROOT/vendor/wlr-protocols/wlr-foreign-toplevel-management-unstable-v1.xml"
	printf '\nLicense: MIT-xdg-shell\n'
	protocol_licence "$(pkg-config --variable=pkgdatadir wayland-protocols)/stable/xdg-shell/xdg-shell.xml"
} > "$DOC/copyright"
DATE="$(date -R -d "$(sed -n 's/^#define MUELLE_DATE_STR *"\(.*\)"/\1/p' "$ROOT/src/version.h") 12:00")"
printf 'muelle (%s) stable; urgency=medium\n\n  * Muelle %s for Linux. See CHANGELOG.md.\n\n -- %s  %s\n' \
	"$VERSION" "$VERSION" "$MAINTAINER" "$DATE" | gzip -9n > "$DOC/changelog.gz"

# the dependencies: the libraries of the program and its helper, then pkexec
mkdir -p "$STAGE/debian"
printf 'Source: muelle\n\nPackage: muelle\nArchitecture: any\n' > "$STAGE/debian/control"
DEPENDS="$(cd "$STAGE" && dpkg-shlibdeps -O -e"$PKG/usr/bin/muelle" -e"$PKG/usr/libexec/muelle/install-update" 2>/dev/null \
	| sed -n 's/^shlibs:Depends=//p')"
DEPENDS="$DEPENDS, pkexec"

SIZE="$(du -sk --exclude=DEBIAN "$PKG" | cut -f1)"
cat > "$PKG/DEBIAN/control" <<EOF
Package: muelle
Version: $VERSION
Architecture: $ARCH
Maintainer: $MAINTAINER
Installed-Size: $SIZE
Depends: $DEPENDS
Section: x11
Priority: optional
Homepage: $HOME_PAGE
Description: dock, floating like the Mac's or fixed like Ubuntu's
 Muelle is an application dock: a floating dock whose icons grow under the
 pointer, or a fixed panel from edge to edge. It opens applications and
 brings their windows to the front, marks the open ones with a dot, shows
 open apps that are not pinned, keeps several shortcuts under one icon as a
 stack, and can give each screen its own icons. X11 desktops, and Wayland
 desktops with layer-shell. English, Spanish and Japanese; GTK 4.
EOF

find "$PKG" -type d -exec chmod 755 {} +
find "$PKG/usr/share" -type f -exec chmod 644 {} +
DEB="$OUT/muelle_${VERSION}_${ARCH}.deb"
dpkg-deb --root-owner-group --build "$PKG" "$DEB" >/dev/null
echo "$DEB"
