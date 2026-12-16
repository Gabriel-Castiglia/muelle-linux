#!/bin/sh
# Muelle -- the screenshots of the READMEs and the guides.
# Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
# SPDX-License-Identifier: GPL-2.0-only
#
# The windows (Settings, the stack editor, About, a new version) are drawn by Muelle itself
# (--shot) on a virtual screen (Xvfb), with the default settings and example icons: nothing of
# the computer it runs on. The dock itself needs a desktop with a compositor, so its pictures
# (the dock, the menu of an icon, an open stack) are taken on the desktop given by DISPLAY, with
# throw-away settings, over a plain backdrop that hides the wallpaper and every other window;
# without a desktop, they are left as they are.
set -e
cd "$(dirname "$0")/.."
mkdir -p docs/images

# at scale 2, so the pictures stay sharp in the guides; the names of the applications in the
# language of the picture
run() {
	LANGUAGE=$l GDK_SCALE=2 xvfb-run -a -s "-screen 0 3200x2600x24" ./build/bin/muelle "$@" 2>/dev/null \
		|| { echo "no picture: muelle $*" >&2; exit 1; }
}
for l in en es ja; do
	run --shot=docs/images/settings_$l.png --window=settings --lang=$l --theme=light
	run --shot=docs/images/settings_locked_$l.png --window=locked --lang=$l --theme=light
	run --shot=docs/images/stack_editor_$l.png --window=stack --lang=$l --theme=light
	run --shot=docs/images/about_$l.png --window=about --lang=$l --theme=light
	run --shot=docs/images/update_$l.png --window=update --lang=$l --theme=light
	run --shot=docs/images/settings_dark_$l.png --window=settings --lang=$l --theme=dark
done

[ -n "${DISPLAY:-}" ] || { echo "no desktop (DISPLAY): the pictures of the dock are left as they are"; exit 0; }
command -v xdotool >/dev/null && command -v import >/dev/null && command -v display >/dev/null \
	|| { echo "xdotool and ImageMagick are needed"; exit 1; }

# a plain colour over the whole desktop, in a window of its own (ImageMagick's backdrop), mapped
# before the dock so that the dock stays above it; marked as a desktop window, so the window
# manager gives it no title bar and keeps it below everything
PLAIN=
plain() {
	display -backdrop -background "$1" -borderwidth 0 -size 1x1 "xc:$1" &
	PLAIN=$!
	sleep 1.5
	# the window manager decides on a title bar when a window is mapped: unmap, mark, map again
	for w in $(xdotool search --onlyvisible --classname display 2>/dev/null); do
		xdotool windowunmap --sync "$w"
		xprop -id "$w" -f _NET_WM_WINDOW_TYPE 32a -set _NET_WM_WINDOW_TYPE _NET_WM_WINDOW_TYPE_DESKTOP
		xdotool windowmap --sync "$w" windowmove "$w" 0 0
	done
	sleep 0.5
}
trap '[ -n "$PLAIN" ] && kill $PLAIN 2>/dev/null' EXIT

# the dock along the top of the screen (the bottom is the desktop's own panel): where it is, as
# the window manager placed it
geometry() {
	W=
	for i in $(seq 40); do
		W=$(xdotool search --onlyvisible --name '^Muelle$' 2>/dev/null | head -1)
		[ -n "$W" ] && break
		sleep 0.25
	done
	[ -n "$W" ] || { echo "the dock did not show"; kill $DOCK; exit 1; }
	eval "$(xwininfo -id "$W" | sed -n 's/^ *Absolute upper-left X: *\([0-9]*\)/X=\1/p; s/^ *Absolute upper-left Y: *\([0-9]*\)/Y=\1/p; s/^ *Width: *\([0-9]*\)/WIDTH=\1/p; s/^ *Height: *\([0-9]*\)/HEIGHT=\1/p')"
}

for theme in light dark; do
	if [ "$theme" = dark ]; then plain '#2e3238'; else plain '#e6e8eb'; fi
	for l in en es ja; do
		DATA=$(mktemp -d)
		mkdir -p "$DATA/config"
		# the same example applications as --shot (src/muelle.c), with the stack of utilities, in that language
		python3 - "$DATA/config/config.json" "$l" "$theme" <<'EOF'
import json, re, sys
path, lang, theme = sys.argv[1:4]
read = lambda name: open(name, encoding="utf-8").read()
names = dict(zip(("en", "es", "ja"), re.findall(r'\[S_UTILITIES\]\s*=\s*"([^"]*)"', read("src/ui_strings.h"))))
apps = re.findall(r'"([^"]+\.desktop)"', re.search(r"APPS\[\] = \{(.*?)NULL", read("src/muelle.c"), re.S).group(1))
items = [{"Name": "", "Path": a} for a in apps[:4]]
items.append({"Name": names[lang], "Path": "", "Stack": [{"Name": "", "Path": a} for a in apps[4:]]})
json.dump({"Language": lang, "Edge": "top", "Appearance": theme, "ShowRunningApps": False,
           "CheckUpdates": False, "ReserveSpace": False, "Items": items}, open(path, "w"), indent=2)
EOF
		LANGUAGE=$l ./build/bin/muelle --data "$DATA" > "$DATA/run.log" 2>&1 &
		DOCK=$!
		sleep 2
		geometry
		sleep 1
		suffix=$l
		[ "$theme" = dark ] && suffix=dark_$l
		# the strip of the screen the dock is on, centred on it
		CW=900
		CX=$((X + (WIDTH - CW) / 2))
		import -window root -crop ${CW}x${HEIGHT}+${CX}+${Y} docs/images/dock_$suffix.png
		if [ "$theme" = light ]; then
			# the menu of an icon (the terminal, in the middle), and the stack open (the last icon)
			xdotool mousemove $((X + WIDTH / 2)) $((Y + 31)) sleep 0.5 click 3
			sleep 1.2
			import -window root -crop ${CW}x420+${CX}+${Y} docs/images/menu_$l.png
			xdotool key Escape
			sleep 1
			xdotool mousemove $((X + WIDTH / 2 + 90)) $((Y + 31)) sleep 1 click 1
			sleep 1.2
			import -window root -crop ${CW}x420+${CX}+${Y} docs/images/stack_$l.png
			xdotool key Escape
			xdotool mousemove $((X + WIDTH / 2)) $((Y + 500))
			sleep 0.5
		fi
		kill $DOCK
		sleep 0.5
		rm -rf "$DATA"
	done
	kill $PLAIN
	PLAIN=
	sleep 0.5
done
