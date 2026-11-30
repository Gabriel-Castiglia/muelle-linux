# Changelog

**English** · [Español](CHANGELOG.es.md) · [日本語](CHANGELOG.ja.md)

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
- **Updates:** the package with the author's ECDSA signature, checked before and right before
  `pkexec apt-get install`; the new version opens by itself and says so.
- **Not ported**, because Linux has no such thing: starting an app with administrator rights from its menu,
  Microsoft Store apps and shell objects, the Windows setup program and its MSI.
- A Debian package without lintian warnings, a man page, user guides in Word and PDF in the three languages, a
  self-test and a source audit.
