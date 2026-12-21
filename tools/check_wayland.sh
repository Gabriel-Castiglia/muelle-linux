#!/bin/sh
# Muelle for Linux -- the dock on a Wayland compositor with layer-shell (sway, headless).
# Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
# SPDX-License-Identifier: GPL-2.0-only
#
#   sh tools/check_wayland.sh [OUT.png]
#
# Starts a private sway without a screen, Muelle in it with throw-away settings, then a GTK app:
# the dock must be a layer-shell surface that reserves its strip, and sway must list the app, which
# the dock then shows with its dot (wlr-foreign-toplevel): that last part is for the eye, in the
# picture, which goes to OUT.png. Needs sway, grim and gnome-calculator.

set -u
OUT=${1:-build/wayland.png}
RUN=$(mktemp -d)
DATA=$(mktemp -d)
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

# as sway sees it: the workspace is what the dock's strip leaves of the 1280x800 screen
SWAYSOCK=$(ls "$RUN"/sway-ipc.* 2>/dev/null | head -1)
export SWAYSOCK
if [ -n "$SWAYSOCK" ]; then
	AREA=$(swaymsg -t get_workspaces -r | tr -d ' \t\n' | grep -o '"rect":{[^}]*}' | head -1)
	case "$AREA" in
	"" | *'"width":1280,"height":800'*) echo "FAIL: the dock reserves no strip of the screen: $AREA"; fail=1 ;;
	esac
	swaymsg -t get_tree -r | grep -q '"app_id": *"org.gnome.Calculator"' || { echo "FAIL: sway does not list the app"; fail=1; }
else
	echo "FAIL: sway did not start"; fail=1
fi
kill -0 $DOCK 2>/dev/null || { echo "FAIL: Muelle is not running"; fail=1; }
grep -v '^$' "$RUN/muelle.log" | head -20

for p in $CALC $DOCK $SWAY; do [ "$p" -gt 0 ] && kill $p 2>/dev/null; done
sleep 0.5
rm -rf "$RUN" "$DATA"
[ $fail -eq 0 ] && echo "ok: Muelle on Wayland (sway, layer-shell): $OUT"
exit $fail
