<p align="center"><img src="assets/app-icon/256.png" width="128" alt="Muelle"></p>

<h1 align="center">Muelle for Linux</h1>
<p align="center"><b>A dock, floating like the Mac's or fixed like Ubuntu's.</b></p>

<p align="center"><b>English</b> · <a href="README.es.md">Español</a> · <a href="README.ja.md">日本語</a></p>

<p align="center"><img src="docs/images/dock_en.png" width="720" alt="The dock at the top of the screen"></p>

Gabriel Castiglia · 21 December 2026 · version 2.6.9 · GPL-2.0-only

> **Made for 64-bit Linux (x86-64) with GTK 4.14 or later**: Debian 13, Ubuntu 24.04, Linux Mint 22 or newer;
> tested on Linux Mint 22.3 and Debian 13. Desktops on X11 (tested on Cinnamon, KDE Plasma 6 and Xfce 4.20), and
> Wayland desktops that let programs place a dock (the layer-shell protocol: KDE Plasma, sway, labwc, Hyprland and
> others; tested on sway only).

Muelle is an application dock, written in C with GTK 4. It can be a floating dock with magnification under the
pointer, in the style of macOS, or a fixed panel from edge to edge, in the style of Ubuntu. Its interface is in
English, Spanish and Japanese; it starts in the language of the desktop when that is Spanish or Japanese, in English
otherwise, and can be changed at any time. It can be light, dark or follow the desktop, in one of twelve colours.
Several shortcuts can share one icon as a stack, each screen can have its own icons, and new versions install
themselves. "Muelle" is the Spanish word for a dock, the place where ships moor. Windows version:
[github.com/Gabriel-Castiglia/muelle](https://github.com/Gabriel-Castiglia/muelle).

## Download and install

- **Debian package:** `muelle_<version>_amd64.deb` from [Releases](https://github.com/Gabriel-Castiglia/muelle-linux/releases/latest).
  Open it with the software installer of your desktop, or:

  ```sh
  sudo apt install ./muelle_2.6.9_amd64.deb
  ```

  Muelle appears in the applications menu (Accessories) and as the command `muelle`. Its entry in the menu also
  offers **Settings**.
- **Start it with the session:** Settings → Behaviour → "Start Muelle when you log in" (it adds Muelle to
  `~/.config/autostart`, which every desktop reads).
- **Uninstall:** `sudo apt remove muelle`. Your settings (`~/.config/muelle`) and log (`~/.local/state/muelle`) stay;
  delete those folders to remove them too, and `~/.config/autostart/io.github.gabriel_castiglia.Muelle.desktop` if
  Muelle started with the session.
- **Other distributions:** [build it from source](https://github.com/Gabriel-Castiglia/muelle-linux#build) and
  `sudo make install`. A copy installed this way does not update itself: build the new version.
- **User guides** (PDF; Word in [`docs/`](docs)): [English](docs/muelle_guide_en.pdf) ·
  [Español](docs/muelle_guide_es.pdf) · [日本語](docs/muelle_guide_ja.pdf). The package installs them in
  `/usr/share/doc/muelle`.

Your desktop may already have a panel along one edge (Cinnamon's is at the bottom): put Muelle on another edge in
Settings → Location, so the two do not overlap.

## Using the dock

- A click on an icon opens the application or, if it is already open, brings its window to the front; with several
  windows, each click brings the next one. A click on the only window that is already in front minimises it.
  Shift+click or a middle click opens a new window.
- The icon bounces while an application starts, and a dot next to an icon marks an open application.
- An icon follows its app: when the app is installed, updated or removed, or the desktop's icon theme changes, the
  dock shows the new picture at once.
- Open applications that are not in the dock appear at its end and leave when they close. "Pin to dock" in their
  menu, or dragging them among the others, keeps them.
- Applications are added with "Add application…" in the dock menu (a list of the applications of the menus, with a
  search box; "Other file…" takes any program or file), from Settings, or by dropping on the dock a `.desktop` file
  (from the applications menu or a file manager), a program or any other file, which then opens with its usual
  application.
- Icons are reordered by dragging them along the dock and removed by dragging them out of it. "Lock dock" prevents
  both, and pinning, unpinning and renaming from the menu, to avoid accidental changes. In Settings → Dock
  applications, the buttons that would change the icons (Add…, New stack…, Edit stack…, Remove, Move up and Move
  down) are dimmed as well, and their tooltip says why; they come back as soon as the lock is turned off, from the
  dock menu or from Settings, even with the window open.
- A stack is one icon that holds several shortcuts: a click unfolds them beside it. See [Stacks](#stacks).
- An empty dock shows a "+" slot ("Drag your apps here"): drop apps on it, or click it to choose them.
- When the icons do not fit on a screen, they shrink on that screen only.
- With a full-screen application in front (a video, a game) the dock hides completely, also from the pointer at the
  screen edge, and comes back when the application leaves full screen.
- The dock never takes the keyboard, so typing always goes to the app in front; only while one of its menus is open
  does it take it, and it gives it back when the menu closes.

| Action | Result |
|---|---|
| Click | Opens the app, brings its window to the front, or shows its next window; minimises the only window in front. |
| Shift+click, or middle click | Opens a new window of the app. |
| Right click | The menu of the icon, or of the dock on an empty part of it. |
| Drag along the dock / out of it | Reorders the icon / removes it (not with "Lock dock"). |
| Drop a `.desktop` file, a program or a file | Adds it at that place. |

Right-clicking an icon opens its menu, headed by the name of the app:

- A pinned app: Open another window (or Open, when the app is closed), Rename…, Unpin from dock, and More (Open file
  location and, when the dock has stacks, Move to stack).
- An open app that is not pinned: Open another window, Pin to dock, and More (Open file location).
- A stack: Open the stack, Edit stack… and Unpin from dock.

Then come Lock dock (with a check mark while it is on), Settings… and Quit Muelle. End task comes last and apart,
only while the app is running; it ends the app at once, without asking, so unsaved work in it is lost (on Wayland,
where no program may end another, it asks the app's windows to close instead). Right-clicking an empty part of the
dock offers Add application…, New stack…, Lock dock, Settings… and Quit Muelle. With "Lock dock" on, the lines that
would change the icons are dimmed. Everything else (style, language, appearance, updates, About) is in Settings.
Closing the dock from outside (Alt+F4, or Close in a list of windows) quits Muelle too, as Quit Muelle does.

<p align="center"><img src="docs/images/menu_en.png" width="560" alt="The menu of an icon"></p>

Rename… asks for the name shown under the pointer; an empty name goes back to the application's own name. Open file
location shows the program the entry runs (or the entry itself) selected in the file manager.

## Stacks

A stack keeps several shortcuts under one icon, like the stacks of the Mac dock. A click on it unfolds its shortcuts
beside the icon, each with its own icon; a click on one opens it, or brings its window to the front if it is already
open. "Edit stack…" at the end opens the stack editor. A stack without shortcuts says "The stack is empty".

<p align="center"><img src="docs/images/stack_en.png" width="560" alt="An open stack"></p>

- "New stack…" in the dock menu, or in Settings → Dock applications, creates one.
- In the editor: the name of the stack; its icon, either a picture of its own ("Choose icon…": a PNG, SVG, ICO or
  other picture) or "Automatic icon", its first four shortcuts in a grid; and its shortcuts, with Add…, Remove, Move
  up and Move down. Nothing changes in the dock until "Save". If the stack left the dock while it was being edited
  (it was removed, or "Each screen has its own icons" was switched), "Save" says so and changes nothing.
- Only one editor is open at a time. Choosing "Edit stack…" for the stack that is already being edited brings its
  editor to the front. If the open editor has changes that were not saved, editing another stack first asks whether
  to discard them. Cancel, Esc or closing the window discards them.

<p align="center"><img src="docs/images/stack_editor_en.png" width="400" alt="The stack editor"></p>

- "Move to stack" in the menu of an icon puts that icon at the end of a stack, unless the stack already has it. If the
  editor of that stack is open, the shortcut appears there too.
- A stack is moved and removed like any other icon. An open app that is in a stack does not appear again at the end
  of the dock.

## Each screen with its own icons

With the dock on every screen, by default each copy shows the same icons. Settings → Location → "Each screen has its
own icons" gives every screen its own list. A screen seen for the first time starts with a copy of the common icons,
and from then on its icons are added, removed and reordered on its own dock, or in Settings → Dock applications,
which then has an "Icons of" list to choose the screen.

Muelle recognises a screen by its maker, its model and the connector it is plugged into (HDMI-1, DP-2…), so it keeps
its icons after a restart or when the screens are reordered; if the desktop gives no maker or model, by the connector
and the resolution. When a screen is disconnected its icons are kept in the settings and come back when it is
connected again. Turning the option off goes back to the common icons, and the icons of each screen are kept for the
next time.

## Settings

Right-click the dock → Settings…. Every change applies at once. `muelle --settings` opens the settings window (in the
Muelle already running, if there is one).

<p align="center"><img src="docs/images/settings_en.png" width="480" alt="The settings window"></p>

| Group | Options |
|---|---|
| Style | Floating dock (Mac style), centred icons that grow under the pointer, or fixed panel (Ubuntu style), an edge-to-edge bar with the icons at its start; panel opacity (0 to 100 %, fixed panel only). |
| Location | Screen edge (left, right, top or bottom); show the dock on the primary screen only, on every screen (one copy on each) or on a specific screen; each screen has its own icons. |
| Behaviour | Reserve its screen strip (maximised windows do not cover it; not while the dock hides automatically); hide automatically (it shows up when the pointer reaches the edge); also show open apps that are not pinned; lock the dock; start Muelle when you log in; look for new versions once a day. |
| Appearance | As the desktop, light or dark; one of twelve colours (also with the keyboard: Tab reaches the colours, the arrow keys move between them and Space chooses one). |
| Icons | Size (24 to 96 px); magnification under the pointer, from none up to twice the size; background of the floating dock, subtle glass or transparent (magnification and background apply to the floating dock only). |
| Language / Idioma / 言語 | Interface language: English, Español or 日本語. |
| Dock applications | The list of pinned applications and stacks, with Add…, New stack…, Edit stack… (or a double click), Remove, Move up and Move down; with its own icons per screen, "Icons of:" chooses the screen whose icons are listed. With "Lock dock" on, every button is dimmed and a double click does not open the stack editor. |

At the bottom of the window, "Open settings folder" shows `~/.config/muelle` in the file manager, "About…" opens
About Muelle, and "Close" closes the window (so does Esc). Options that do not apply to the chosen style are dimmed.

<p align="center"><img src="docs/images/settings_locked_en.png" width="480" alt="Dock applications with the dock locked"></p>

## Appearance

Muelle can be light, dark or follow the desktop's choice (through the settings portal that GNOME, KDE, Cinnamon and
the other desktops provide; tested on Cinnamon), and changes at once when the desktop changes. The floating dock
turns into frosted light glass or dark glass, and the settings, About and update windows follow. The appearance is
chosen in Settings → Appearance.

<p align="center"><img src="docs/images/dock_dark_en.png" width="720" alt="The dock, dark"></p>

<p align="center"><img src="docs/images/settings_dark_en.png" width="480" alt="The settings window, dark"></p>

There are twelve colours: Blue (the default), Gold, Purple, Sky blue, Orange, Red, Yellow, Green, Teal, Pink, Black
and White. The one chosen colours the dot next to open apps, the switches, sliders and selected items, and the icon of
Muelle's windows: the ship sails on a tile of that colour. The icon of the applications menu stays blue.

## Keyboard and screen readers

The settings, stack editor, About and update windows can be used with the keyboard alone: Tab and Shift+Tab move
between the controls, and the control that has the keyboard focus shows it with a ring in the accent colour. In
Settings → Appearance, Tab reaches the twelve colours as one group, the arrow keys move between them and Space
chooses one.

To screen readers that use the desktop's accessibility service (AT-SPI, such as Orca), Muelle presents the dock as
a tool bar named Muelle with one button per icon: each button has the name of its app or stack and says whether the
app is open or how many shortcuts the stack holds. This has not been tried with a screen reader yet.

## New versions

Once a day, Muelle asks GitHub for its latest release; "Check for updates", in About Muelle (Settings → About…),
asks at any time. If there is a newer version, a small window asks one question: Update now, What is new (the release
page) or Later. A release without a signed package for this computer offers only What is new and Later: its package is then
downloaded by hand from its page. So does a Muelle that was not installed from the Debian package (built from source,
for example), which the package would not replace. The daily check counts only when it reaches GitHub: without a
network it is tried again an hour later. While a full-screen application is in front, it waits.

<p align="center"><img src="docs/images/about_en.png" width="380" alt="About Muelle, with Check for updates"></p>

After "Update now" everything happens by itself:

1. The package of the release (`muelle_<version>_amd64.deb`) is downloaded with its signature (`.deb.sigv2`), made with
   one of the author's two keys; Muelle has the public part of both built in. The signature covers the program, the
   version and the SHA-256 of the package, so a package of another program or of another version is refused too, although
   the author signed it. A package without a valid signature is deleted and never installed; it can still be downloaded
   by hand from the release page.
2. `pkexec` asks for the administrator password, as for any installation, and runs Muelle's installer as
   administrator: it copies the package into a new folder in `/var/cache` that only the administrator can write,
   checks the signature again on that copy (and that it is Muelle's package of that version) and installs that copy
   with `apt-get`. A package changed after the download, even while the password was being asked for, is refused.
3. Muelle closes, the new version opens, with the same arguments, and it says that it was updated.

If anything fails, nothing is installed: Muelle keeps going and says what happened (for example, when the
administrator password is not given). The requests carry nothing but the program name and its version. The daily
check is turned off in Settings → Behaviour.

<p align="center"><img src="docs/images/update_en.png" width="380" alt="The question about a new version"></p>

## Wayland and X11

On **X11** (Cinnamon, MATE, Xfce, KDE Plasma on X11 and others; tested on Cinnamon, KDE Plasma 6 and Xfce 4.20),
Muelle tells the window manager it is a dock, as every task bar does: it stays on every workspace, never takes the
keyboard, and can reserve its strip of the screen. It sees the windows of every application through the window manager.
End task ends the process of the app when the window says which one it is, on this computer; a window that comes from
another computer (`ssh -X`), or does not say it, is closed instead.

On **Wayland**, a program may only place itself along a screen edge where the desktop offers the layer-shell protocol
(KDE Plasma, sway, labwc, Hyprland, Wayfire and others; tested on sway). The open windows of other applications are
seen where the desktop also offers the wlr-foreign-toplevel protocol (sway, labwc, Hyprland, Wayfire; tested on
sway); elsewhere the dock starts applications but shows no dots. On a Wayland desktop without layer-shell (GNOME,
Weston), Muelle needs XWayland: through it, it sees only the windows of applications that also run through XWayland
(not tested yet); without it, Muelle says that this desktop cannot hold a dock (tested on Weston).

## Files

| What | Where |
|---|---|
| Installed program | `/usr/bin/muelle`; the window icons in its colours in `/usr/share/muelle`; the installer of updates in `/usr/libexec/muelle` |
| Settings | `~/.config/muelle/config.json` (it can be deleted to start over); the version before the last save in `config.previous.json` |
| Settings that could not be read | An icon or setting this version cannot read is dropped alone, never the whole list: what was dropped goes to `config.dropped-<date>.json` and the whole file as it was to `config.partial-<date>.json`. A `config.json` that cannot be read at all is set aside the same way and `config.previous.json` is read instead; only when that cannot be read either does Muelle start with the usual settings of a first start. If `config.json` is there but cannot be opened (no permission, a disk error), it is left as it is until a setting is changed, and then set aside |
| Copies of the settings | The settings as they were before another version first read them, as `config.before-<version>.json` |
| Start with the session | `~/.config/autostart/io.github.gabriel_castiglia.Muelle.desktop`, while that option is on |
| Error log, if anything fails | `~/.local/state/muelle/muelle.log`, kept under 512 KB (the previous part in `muelle.old.log`) |
| Update being installed | The download in a private folder in `/tmp`, and the administrator's copy of the package in a new folder in `/var/cache`; both deleted when the update ends, whether it worked or not; the version being installed, in `~/.config/muelle/update-pending.txt` |

## Troubleshooting

| Problem | What to do |
|---|---|
| The dock is not visible | A full-screen app in front hides it; with "Hide automatically" it shows up when the pointer reaches the screen edge; check Settings → Location → "Show the dock on:". Starting Muelle again while it runs does nothing: there is only one dock. |
| The dock has a black background | The floating dock needs a desktop that draws transparent windows (a compositor); every usual desktop has one. Choose the fixed panel otherwise. |
| An app does not open | Muelle says "Could not open" with the reason. If the application was uninstalled, remove its icon and add it again. |
| An open app has no dot | Its window does not say which application it belongs to in a way Muelle recognises; pin it from its own icon at the end of the dock. On Wayland, see [Wayland and X11](#wayland-and-x11). |
| The settings look wrong | Quit Muelle and delete `~/.config/muelle/config.json` to start over, or rename `config.previous.json` to `config.json` to go back one save ("Open settings folder" in Settings opens the folder). |
| An update failed | Muelle says so and stays at its version. The package can always be downloaded from the [release page](https://github.com/Gabriel-Castiglia/muelle-linux/releases/latest) and installed by hand. |
| Something else fails | The details are in `~/.local/state/muelle/muelle.log`. |

<!-- end of the user guide -->

## Technical notes

On X11, Muelle uses what the window manager publishes (EWMH: `_NET_CLIENT_LIST`, `_NET_ACTIVE_WINDOW`,
`_NET_WM_STATE`) to follow the windows, and marks its own windows as `_NET_WM_WINDOW_TYPE_DOCK` with
`_NET_WM_STRUT_PARTIAL`, no input focus and no `WM_TAKE_FOCUS`, as [Plank](https://github.com/zquestz/plank-reloaded)
does. A window belongs to an icon when its class (`WM_CLASS`), its program (from its process) or its Wayland
`app_id` matches the entry's id, the class it declares (`StartupWMClass`) or the program it runs. Everything outside
the bar lets the pointer through (an input region), so the transparent part of the dock never blocks the windows
behind it.

On Wayland, [gtk4-layer-shell](https://github.com/wmww/gtk4-layer-shell) is built into the program
(`vendor/gtk4-layer-shell`, version 1.0.4), because Ubuntu 24.04 and Linux Mint 22 do not package it (Debian 13
does, at the same version), so one package serves them all; the wlr-foreign-toplevel protocol
(`vendor/wlr-protocols`) gives the open windows.

## Build

```sh
sudo apt install build-essential pkg-config libgtk-4-dev libjson-glib-dev libsoup-3.0-dev libgnutls28-dev \
                 libwayland-dev wayland-protocols libx11-dev libxext-dev libxrandr-dev
make                # build/bin/muelle, with its pictures in build/share/muelle and the installer of updates
                    # in build/libexec/muelle; it runs from there
make check          # the self-test and the source audit (xvfb-run make check adds a dock window); it
                    # builds a copy of the installer of its own in build/test, never installed
make deb            # out/muelle_<version>_amd64.deb
sudo make install   # or this, into /usr/local (PREFIX=... to change it)
```

The version is written only in `src/version.h`; the program, the package, the man page and the guides read it from
there. `make check` also needs `python3`. `make shots` takes the screenshots: the windows on a virtual screen, the
dock on the desktop given by `DISPLAY` (`sudo apt install xvfb xdotool imagemagick x11-utils`); `make guides` writes
the user guides (`python3-docx` and LibreOffice); `tools/check_wayland.sh` needs `sway`.

A release carries the package and two signatures of it, since the updates look for them by these names. Both are ECDSA
P-256 with SHA-256, as the base64 text of r||s (64 bytes):

- `muelle_<version>_amd64.deb.sigv2`, the one Muelle checks: the signature of the line
  `muelle-linux <version> <sha256>`, in UTF-8, with one space between its parts and no line end. `<version>` is the tag
  of the release without its `v`, and `<sha256>` the hash of the package in lowercase hexadecimal. A release without it
  is only offered as a page.
- `muelle_<version>_amd64.deb.sig`, the signature of the bytes of the package, for Muelle 2.6.6 and earlier.

Made for Debian 13, Ubuntu 24.04, Linux Mint 22 or newer; tested on Linux Mint 22.3 (kernel 6.8), GCC 13.3, GTK
4.14.5, on the Cinnamon 6.6 desktop (X11), on KDE Plasma 6 (X11), on Xfce 4.20 (X11) on Debian 13 (kernel 6.12, GTK
4.18.6), on a virtual X11 screen (Xvfb), on Wayland with sway 1.9 (layer-shell and wlr-foreign-toplevel), and on
Weston, where it says that it cannot place a dock. Other desktops, such as GNOME, KDE Plasma on Wayland and labwc, and
screen readers such as Orca, have not been tested yet.

## Checks

| Command | What it proves |
|---|---|
| `make check` | `muelle --selftest=build/selftest.log`, then `tools/audit_sources.py`. |
| `muelle --selftest=<log>` | A few seconds, throw-away data: every interface text in the three languages with the same placeholders, the settings file (read back as written, fields of newer versions kept, an icon or a setting that cannot be read dropped alone and kept aside, values out of range brought into it, the copy before each save, which a file that cannot be read at all falls back on), the icons of each screen, which window belongs to which icon, files dropped on the dock, the magnification, the start with the session, versions, the author's signature (only for this program, that version and those bytes), and the installer of updates (it turns away anyone but root; it installs its own checked copy, from a new folder in `/var/cache` deleted afterwards, and refuses a changed package, a link or another version with exit code 3; checked through `build/test/install-update`, a copy that `make check` builds for this alone and never installs, which runs without root, with a folder of the test standing in for `/` and stand-ins for `apt-get` and `dpkg-deb`). With a display (X11), also a dock window for half a second: closing it from outside quits Muelle. Exit code = failures. |
| `make check-network` | The same, plus the latest release on GitHub, whose package must carry a valid signature (`.sigv2`). |
| `tools/check_wayland.sh` | The dock in a private sway without a screen: a layer-shell surface that reserves its strip, next to an application that sway lists. It takes a picture, to check by eye that the dock shows that application with its dot. |
| `tools/audit_sources.py` | Licence headers, comments in English, line endings, the version only in `src/version.h`, every interface text in the three languages, and no dead code (every function used, every declaration defined; the check calibrates itself first). |

---

## Licence

Free software under the **GNU General Public License, version 2 only** (GPL-2.0-only), with no warranty — see
[`LICENSE`](LICENSE). © 2026 Gabriel Castiglia.

The icon is the armed three-master of Frans Huys's engraving after Pieter Bruegel the Elder (The Sailing Vessels,
c. 1561-1565), The Metropolitan Museum of Art, public domain (CC0).

| Project | Role in Muelle | Licence |
|---|---|---|
| [gtk4-layer-shell](https://github.com/wmww/gtk4-layer-shell), by Sophie Winter | The dock on Wayland, built in from `vendor/gtk4-layer-shell` | [MIT](vendor/gtk4-layer-shell/LICENSE) |
| [wlr-protocols](https://gitlab.freedesktop.org/wlroots/wlr-protocols) | The open windows on Wayland (`vendor/wlr-protocols`) | HPND (in the file) |
| [GTK 4](https://gtk.org), [libsoup](https://libsoup.org), [JSON-GLib](https://gitlab.gnome.org/GNOME/json-glib), [GnuTLS](https://gnutls.org), [Wayland](https://wayland.freedesktop.org), Xlib | Interface, network, settings, signatures, the display | LGPL / MIT |
