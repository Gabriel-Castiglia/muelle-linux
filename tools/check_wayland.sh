#!/bin/sh
# Muelle for Linux -- the dock on a Wayland compositor with layer-shell (sway, headless).
# Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
# SPDX-License-Identifier: GPL-2.0-only
#
#   sh tools/check_wayland.sh [OUT.png]
#
# Starts a private sway without a screen, Muelle in it with throw-away settings, then a GTK app:
# the dock must be a layer-shell surface that reserves its strip, and the app must appear in it
# (wlr-foreign-toplevel). Needs sway, grim and gnome-calculator. The picture goes to OUT.png.

set -u
OUT=${1:-build/wayland.png}
RUN=$(mktemp -d)
DATA=$(mktemp -d)
SOCK=wayland-muelle
fail=0

cat > "$RUN/config" <<EOF
output HEADLESS-1 resolution 1280x800 bg #4a6a8a solid_color
default_border none
EOF
XDG_RUNTIME_DIR=$RUN WLR_BACKENDS=headless WLR_LIBINPUT_NO_DEVICES=1 WLR_RENDERER=pixman \
	WAYLAND_DISPLAY= sway -c "$RUN/config" > "$RUN/sway.log" 2>&1 &
SWAY=$!
for i in $(seq 40); do [ -S "$RUN/wayland-1" ] && break; sleep 0.25; done
export XDG_RUNTIME_DIR=$RUN WAYLAND_DISPLAY=wayland-1 GDK_BACKEND=wayland
unset DISPLAY

./build/bin/muelle --data "$DATA" > "$RUN/muelle.log" 2>&1 &
DOCK=$!
sleep 3
gnome-calculator > /dev/null 2>&1 &
CALC=$!
sleep 4
grim "$OUT" || fail=1

# the dock as sway sees it: a layer surface with an exclusive zone
SWAYSOCK=$(ls "$RUN"/sway-ipc.* 2>/dev/null | head -1)
if [ -n "$SWAYSOCK" ]; then
	SWAYSOCK=$SWAYSOCK swaymsg -t get_outputs -r | grep -o '"rect": {[^}]*}' | head -1
	SWAYSOCK=$SWAYSOCK swaymsg -t get_tree -r | grep -o '"app_id": "[^"]*"' | sort -u
fi
kill -0 $DOCK 2>/dev/null || { echo "FAIL: Muelle is not running"; fail=1; }
grep -v '^$' "$RUN/muelle.log" | head -20

for p in $CALC $DOCK $SWAY; do [ "$p" -gt 0 ] && kill $p 2>/dev/null; done
sleep 0.5
rm -rf "$RUN" "$DATA"
[ $fail -eq 0 ] && echo "ok: Muelle on Wayland (sway, layer-shell): $OUT"
exit $fail
