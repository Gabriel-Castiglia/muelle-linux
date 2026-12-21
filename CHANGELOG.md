# Changelog

**English** · [Español](CHANGELOG.es.md) · [日本語](CHANGELOG.ja.md)

## 2.6.9 — 2026-12-21

Fixed:

- When a screen changes its resolution or its scale, the dock is made again for the new size; it kept the old one, and
  could stop short of the end of the screen.

## 2.6.8 — 2026-12-16

Changed:

- A running application dropped right after the last pinned icon is pinned, as in Muelle for Windows.
- The daily check for updates counts only when it reached GitHub: without a network it is tried again an hour later.
- The screen chosen for the dock is recognised by its maker, model and connector, and by its size: another screen
  plugged into the same connector is not taken for it.
- When another version of Muelle first reads the settings, they are kept as they were in `config.before-<version>.json`.
- Updates always offer the amd64 package, the only one published.
- The pictures of the dock in the README and the guides are taken over a plain background.

## 2.6.7 — 2026-12-16

Changed:

- The signature of an update now covers the program and the version besides the package (`.deb.sigv2`, which takes the
  place of `.deb.sig`): a package of another program or of another version is refused, although the author signed it. A
  release without that signature is only offered as a page. Releases carry both, so Muelle 2.6.6 and earlier keep
  updating by themselves.

## 2.6.6 — 2026-12-16

Fixed:

- A double click or Enter on an application of the list "Add application…" closed Muelle.
- Removing an icon while it was still bouncing could close Muelle.
- "End task" no longer ends a process of this computer for a window that comes from another one (`ssh -X`), nor uses a
  window that closed while the menu was open.
- Disconnecting a screen no longer leaves the dock using it for a moment, and an open settings window lists the screens
  again.
- A drag that is interrupted puts the icons back; it could move the icon, or take it out of the dock.
- With "About Muelle" open from Settings, the dock answers as always.
- An icon bounces for 6 seconds at most, whatever the other windows do.
- The dock keeps its strip of the screen while a full-screen application is in front, so the maximised windows no longer
  move, and it stays on every workspace.
- Moving or resizing a window, or a title that changes, no longer makes the dock build all its icons again.
- A `config.json` that is there but cannot be opened is no longer replaced with the settings of a first start. A setting
  that cannot be read goes to `config.dropped-<date>.json`, as an icon does, and the file that still has what could not be
  read stays as `config.previous.json` until Muelle closes.
- Moving a slider in Settings writes the file once, so `config.previous.json` is the one from before the change.
- Moving an icon to a stack that was being edited lost it when the editor was saved; the editor now gets it too. With
  "Lock dock" on, an editor that was already open no longer saves. The same application is not added twice to the dock or to
  a stack, and a new stack goes where the menu was opened.
- "Update now" is offered only to the Muelle the Debian package installed, the only one it replaces; the new version
  starts with the arguments Muelle had. The daily question waits while a full-screen application is in front.
- The dock shows at once when the session starts, even if the desktop's settings portal takes long to answer.
- "Start Muelle when you log in" uses the full path of the program, shows an entry the desktop turned off as off, and goes
  back if it cannot be changed.
- Old window titles with accents show well, the animations last the same at any refresh rate, and a stack taller than the
  screen scrolls.
- `make CFLAGS=…` builds, `muelle --shot` ends with 1 when there is no picture, and `make check` passes with files that are
  not part of the program next to it.

Changed:

- Accessibility: the text on the accent colour is black or white, whichever has more contrast; a stack with one shortcut
  is read as "1 shortcut".
- The stack editor shows the picture of the stack as the dock does, with its tile.

## 2.6.5 — 2026-12-13

- Updates install exactly the package whose signature was checked. The package waits in the user's own folder while
  the administrator password is asked for, and another program of the user could replace it there before
  `apt-get` read it. Now `pkexec` runs Muelle's own installer (`/usr/libexec/muelle/install-update`), which copies
  the package into a new folder in `/var/cache` that only the administrator can write, checks the signature on that
  copy (and that it is Muelle's package of the version offered, not an older one) and installs that copy with the
  system's own `apt-get`; anything else is refused. The folder is deleted at the end, whether the update worked or
  not. The installer runs only as the administrator, and nothing in its environment changes where the copy goes or
  which keys it trusts.
- A `config.json` that cannot be read at all no longer brings back the settings of a first start: it is set aside
  as before, and `config.previous.json` (the settings before the last save) is read in its place. A save keeps as
  `config.previous.json` only a file that reads as settings.
- Closing the dock from outside (Alt+F4, or Close in a list of windows) quits Muelle cleanly, as Quit Muelle does; until
  now Muelle crashed then.

## 2.6.4 — 2026-12-10

- On desktops whose window manager draws shadows under docks (Xfce), no stray dark line runs down the screen a
  little away from the fixed panel or the floating dock: the shadow followed the edge of the dock's window, which is
  wider than the bar to leave room for icons that grow or bounce. The dock's window no longer gets that shadow.
- Tested on Xfce 4.20 (X11) on Debian 13.

## 2.6.3 — 2026-12-10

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
