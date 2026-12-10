# Changelog

**English** · [Español](CHANGELOG.es.md) · [日本語](CHANGELOG.ja.md)

## 2.6.4 — 2026-12-10

- On desktops whose window manager draws shadows under docks (Xfce), no stray dark line runs down the screen a
  little away from the fixed panel or the floating dock: the shadow followed the edge of the dock's window, which is
  wider than the bar to leave room for icons that grow or bounce. The dock's window no longer gets that shadow.
- Tested on Xfce 4.20 (X11) on Debian 13.

## 2.6.3 — 2026-12-09

- Muelle no longer closes by itself when apps are installed or removed (or the icon theme changes) while a
  menu of the dock is open or an icon is being dragged: the dock waited for the menu or the drag only when
  windows opened or closed, not then, and an icon it had already removed could come back and be drawn.

## 2.6.2 — 2026-12-09

Fixes found running Muelle on KDE Plasma 6 (X11).

- The fixed panel stays inside the space other panels leave free: on the left or right it starts below a panel
  across the top and ends above one across the bottom (and the same across, for a panel at the top or bottom).
  It follows those panels when they appear, go or change size.
- The window of a desktop panel is no longer shown in the dock as an open app: a window's types are read in
  order and the first one Muelle knows decides, as the EWMH standard says (a KDE panel says it is a dock and,
  for window managers that do not know docks, also an ordinary window).

## 2.6.1 — 2026-11-30

Documentation, man page and guides.

- The man page and `muelle --help` give the same forms, options and texts, with the exit status and every file.
- The user guides carry every list, heading and picture of the README: numbered steps stay numbered, the lines under
  a list item stay in it, and the links that pointed outside the guide lead to the README on GitHub.
- What has not been tested yet (other desktops, screen readers, XWayland) is marked as such; the requirements say
  what Muelle is made for and where it was tested.
- New screenshots, the dark dock among them; in Settings, the label of an option that does not apply to the chosen
  style is dimmed with it.

## 2.6.0 — 2026-11-30

The first version for Linux, with the features of Muelle 2.6.0 for Windows that apply to Linux.

- **GTK 4**, written in C. A floating dock with magnification under the pointer, or a fixed panel from edge to edge,
  on any screen edge; on the primary screen, on every screen or on a chosen one, with the same icons or each screen
  with its own. Hide automatically, reserve the screen strip, step aside for full-screen apps.
- **X11 and Wayland:** on X11 a window of type DOCK with its strut, as Plank does, and the open windows from the
  window manager (EWMH); on Wayland a layer-shell surface (gtk4-layer-shell, built in) and the open windows from
  wlr-foreign-toplevel. On a Wayland desktop without layer-shell, it runs through XWayland.
- **Icons:** applications of the menus by their `.desktop` id (they follow updates of the app and of the icon theme),
  any `.desktop` file, program or file; the window of each app recognised by its class, its program or its
  `app_id`; open apps that are not pinned at the end; bounce while starting, a dot for open apps.
- **Stacks**, the stack editor (one at a time, never dropping unsaved changes), Rename…, Lock dock (which dims the
  buttons of Settings too), End task, Open file location (in the file manager).
- **Settings in `~/.config/muelle/config.json`:** the copy before each save, and what cannot be read dropped alone and
  kept aside; start with the session through `~/.config/autostart`.
- **Appearance:** light, dark or as the desktop (the settings portal), twelve colours, the ship of the icon on a tile
  of the chosen colour; English, Spanish and Japanese.
- **Updates:** the package with the author's ECDSA signature, checked after the download and again right before
  `pkexec apt-get install`; the new version opens by itself and says so.
- **Not ported**, because Linux has no such thing: starting an app with administrator rights from its menu,
  Microsoft Store apps and shell objects, the Windows setup program and its MSI.
- A Debian package without lintian warnings, a man page, user guides in Word and PDF in the three languages, a
  self-test and a source audit.
