/**
  wins.c
  Muelle for Linux: a dock, floating like the Mac's or fixed like Ubuntu's.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: November 30, 2026
  SPDX-License-Identifier: GPL-2.0-only

  The windows of the other programs: which are open, which one is in front, minimised or full
  screen, and the commands the dock gives them (bring to the front, minimise, end the task).
  On X11 through the window manager's hints (EWMH: _NET_CLIENT_LIST and friends), as every
  task bar does. On Wayland through the wlr-foreign-toplevel protocol, which sway, labwc,
  Hyprland, Wayfire and other wlroots compositors offer; a compositor without it shows no
  windows to other programs, and the dock then only starts applications.
**/

#include "muelle.h"
#include "x11.h"

#include <signal.h>
#include <unistd.h>

#ifdef GDK_WINDOWING_WAYLAND
#include <gdk/wayland/gdkwayland.h>
#include "wlr-foreign-toplevel-management-unstable-v1-client.h"
#endif

static GPtrArray* gWins;
static GdkDisplay* gDisplay;
static void (*gChanged)(void);
static guint gNotify;

static void winFree(gpointer p)
{
	Win* w = p;
	g_free(w->appId); g_free(w->instance); g_free(w->exe); g_free(w->title);
	g_free(w);
}

static gboolean notifyNow(gpointer data)
{
	(void)data;
	gNotify = 0;
	if (gChanged) gChanged();
	return G_SOURCE_REMOVE;
}

/* Many changes come at once (a window opens with its title, class and state): one refresh. */
static void notifyLater(void)
{
	if (!gNotify) gNotify = g_timeout_add(50, notifyNow, NULL);
}

GPtrArray* winsAll(void)
{
	return gWins;
}

Win* winFind(guint64 id)
{
	for (guint i = 0; gWins && i < gWins->len; i++)
		if (((Win*)gWins->pdata[i])->id == id) return gWins->pdata[i];
	return NULL;
}

/* A full-screen window in front on that screen (a video, a game): the dock steps aside. */
gboolean winsFullscreenOn(GdkMonitor* mon)
{
	for (guint i = 0; gWins && i < gWins->len; i++)
	{
		Win* w = gWins->pdata[i];
		if (w->active && w->fullscreen && !w->minimized && (!w->monitor || w->monitor == mon)) return TRUE;
	}
	return FALSE;
}

/* ================================================================== X11 */
#ifdef GDK_WINDOWING_X11

enum { A_CLIENT_LIST, A_ACTIVE, A_TYPE, A_TYPE_NORMAL, A_TYPE_DIALOG, A_STATE, A_HIDDEN, A_FULLSCREEN,
       A_SKIP_TASKBAR, A_PID, A_NAME, A_UTF8, A_WORKAREA, A_TYPE_DESKTOP, A_TYPE_DOCK, A_TYPE_TOOLBAR,
       A_TYPE_MENU, A_TYPE_UTILITY, A_TYPE_SPLASH, A_CLIENT_MACHINE, A_COUNT };
static const char* const ATOM_NAMES[A_COUNT] = {
	"_NET_CLIENT_LIST", "_NET_ACTIVE_WINDOW", "_NET_WM_WINDOW_TYPE", "_NET_WM_WINDOW_TYPE_NORMAL",
	"_NET_WM_WINDOW_TYPE_DIALOG", "_NET_WM_STATE", "_NET_WM_STATE_HIDDEN", "_NET_WM_STATE_FULLSCREEN",
	"_NET_WM_STATE_SKIP_TASKBAR", "_NET_WM_PID", "_NET_WM_NAME", "UTF8_STRING", "_NET_WORKAREA",
	"_NET_WM_WINDOW_TYPE_DESKTOP", "_NET_WM_WINDOW_TYPE_DOCK", "_NET_WM_WINDOW_TYPE_TOOLBAR",
	"_NET_WM_WINDOW_TYPE_MENU", "_NET_WM_WINDOW_TYPE_UTILITY", "_NET_WM_WINDOW_TYPE_SPLASH",
	"WM_CLIENT_MACHINE",
};
static Atom gAtom[A_COUNT];
static Display* gX;
static Window gRoot;

/* A property as a list of 32-bit items (atoms, windows, cardinals), for XFree; NULL if it is not there. */
unsigned long* prop32(Display* x, Window w, Atom name, Atom type, unsigned long* count)
{
	Atom got;
	int fmt;
	unsigned long n = 0, rest;
	unsigned char* data = NULL;

	*count = 0;
	if (XGetWindowProperty(x, w, name, 0, 4096, False, type, &got, &fmt, &n, &rest, &data) != Success || !data) return NULL;
	if (fmt != 32 || !n) { XFree(data); return NULL; }
	*count = n;
	return (unsigned long*)data;
}

/* A property as text, always valid UTF-8 (the old names of windows are Latin-1, of type STRING). */
static char* propText(Window w, Atom name, Atom type)
{
	Atom got;
	int fmt;
	unsigned long n = 0, rest;
	unsigned char* data = NULL;
	char* s = NULL;

	if (XGetWindowProperty(gX, w, name, 0, 1024, False, type, &got, &fmt, &n, &rest, &data) == Success && data)
	{
		if (fmt == 8 && n) s = g_strndup((char*)data, n);
		XFree(data);
	}
	if (s && !g_utf8_validate(s, -1, NULL))
	{
		char* u = got == XA_STRING ? g_convert(s, -1, "UTF-8", "ISO-8859-1", NULL, NULL, NULL) : NULL;
		if (!u) u = g_utf8_make_valid(s, -1);
		g_free(s);
		s = u;
	}
	return s;
}

static gboolean hasAtom(const unsigned long* list, unsigned long n, Atom a)
{
	for (unsigned long i = 0; list && i < n; i++)
		if (list[i] == a) return TRUE;
	return FALSE;
}

/* A window's types are in order of preference and the first one known decides (EWMH): a KDE
 * panel says DOCK, then NORMAL for window managers that do not know DOCK. Ordinary windows are
 * listed, dialogs only when they stand alone, the rest (desktop, panels, menus...) never. A
 * window whose types are all unknown is not listed. */
gboolean typesListable(const unsigned long* types, unsigned long n, unsigned long normal, unsigned long dialog,
                       const unsigned long* notListed, int nNotListed, gboolean transient)
{
	if (!types) return TRUE;
	for (unsigned long i = 0; i < n; i++)
	{
		if (types[i] == normal) return TRUE;
		if (types[i] == dialog) return !transient;
		for (int k = 0; k < nNotListed; k++)
			if (types[i] == notListed[k]) return FALSE;
	}
	return FALSE;
}

/* Only the windows a task bar shows: ordinary windows and dialogs that stand alone, not the
 * desktop, panels, menus or windows that ask not to be listed. */
static gboolean listable(Window xw)
{
	unsigned long n = 0, ns = 0;
	unsigned long* types = prop32(gX, xw, gAtom[A_TYPE], XA_ATOM, &n);
	unsigned long* state = prop32(gX, xw, gAtom[A_STATE], XA_ATOM, &ns);
	unsigned long others[] = { gAtom[A_TYPE_DESKTOP], gAtom[A_TYPE_DOCK], gAtom[A_TYPE_TOOLBAR],
	                           gAtom[A_TYPE_MENU], gAtom[A_TYPE_UTILITY], gAtom[A_TYPE_SPLASH] };
	Window owner = None;
	gboolean ok;

	ok = typesListable(types, n, gAtom[A_TYPE_NORMAL], gAtom[A_TYPE_DIALOG], others, G_N_ELEMENTS(others),
	                   XGetTransientForHint(gX, xw, &owner) && owner);
	if (hasAtom(state, ns, gAtom[A_SKIP_TASKBAR])) ok = FALSE;
	if (types) XFree(types);
	if (state) XFree(state);
	return ok;
}

static GdkMonitor* monitorAt(int x, int y)
{
	GListModel* mons = gdk_display_get_monitors(gDisplay);
	GdkMonitor* found = NULL;

	for (guint i = 0; i < g_list_model_get_n_items(mons) && !found; i++)
	{
		GdkMonitor* m = g_list_model_get_item(mons, i);
		GdkRectangle g;
		monitorDeviceRect(m, &g);
		if (x >= g.x && x < g.x + g.width && y >= g.y && y < g.y + g.height) found = m;
		g_object_unref(m);
	}
	return found;
}

/* Whether it is minimised, in full screen, and on which screen; TRUE if any of that changed. */
static gboolean readState(Win* w)
{
	Window xw = (Window)w->id;
	unsigned long n = 0;
	unsigned long* st = prop32(gX, xw, gAtom[A_STATE], XA_ATOM, &n);
	Window child;
	int x = 0, y = 0;
	unsigned bw, depth, width = 0, height = 0;
	Window root;
	gboolean minimized = w->minimized, fullscreen = w->fullscreen;
	GdkMonitor* monitor = w->monitor;

	w->minimized = hasAtom(st, n, gAtom[A_HIDDEN]);
	w->fullscreen = hasAtom(st, n, gAtom[A_FULLSCREEN]);
	if (st) XFree(st);
	if (XGetGeometry(gX, xw, &root, &x, &y, &width, &height, &bw, &depth)
	    && XTranslateCoordinates(gX, xw, gRoot, 0, 0, &x, &y, &child))
		w->monitor = monitorAt(x + (int)width / 2, y + (int)height / 2);
	return w->minimized != minimized || w->fullscreen != fullscreen || w->monitor != monitor;
}

/* TRUE if the title changed. */
static gboolean readTitle(Win* w)
{
	char* old = w->title;
	char* t = propText((Window)w->id, gAtom[A_NAME], gAtom[A_UTF8]);
	gboolean changed;

	if (!t) t = propText((Window)w->id, XA_WM_NAME, AnyPropertyType);
	w->title = t ? t : g_strdup("");
	changed = g_strcmp0(old, w->title) != 0;
	g_free(old);
	return changed;
}

/* The program file a process runs; NULL if it is gone or belongs to another user. */
static char* programOf(guint pid)
{
	char* link = g_strdup_printf("/proc/%u/exe", pid);
	char* exe = g_file_read_link(link, NULL);
	g_free(link);
	return exe;
}

/* Whether a window belongs to a program of this computer, by the name it gives (WM_CLIENT_MACHINE,
 * which may carry the domain or not). A window that names none is of unknown origin: FALSE. */
static gboolean fromHere(Window xw)
{
	char* machine = propText(xw, gAtom[A_CLIENT_MACHINE], AnyPropertyType);
	const char* here = g_get_host_name();
	size_t n = machine ? strcspn(machine, ".") : 0;
	gboolean yes = n && n == strcspn(here, ".") && !g_ascii_strncasecmp(machine, here, n);

	g_free(machine);
	return yes;
}

static Win* readWindow(Window xw)
{
	Win* w = g_new0(Win, 1);
	XClassHint hint = { NULL, NULL };
	unsigned long n = 0;
	unsigned long* pid = prop32(gX, xw, gAtom[A_PID], XA_CARDINAL, &n);

	w->id = xw;
	if (XGetClassHint(gX, xw, &hint))
	{
		w->instance = g_strdup(hint.res_name);
		w->appId = g_strdup(hint.res_class);
		if (hint.res_name) XFree(hint.res_name);
		if (hint.res_class) XFree(hint.res_class);
	}
	/* the program declares its own process: over the network (ssh -X), that number is of another
	 * computer, and here it would be some other process */
	if (pid && fromHere(xw) && (w->exe = programOf((guint)pid[0]))) w->handle = GUINT_TO_POINTER((guint)pid[0]);
	if (pid) XFree(pid);
	readTitle(w);
	readState(w);
	return w;
}

static void readActive(void)
{
	unsigned long n = 0;
	unsigned long* a = prop32(gX, gRoot, gAtom[A_ACTIVE], XA_WINDOW, &n);
	for (guint i = 0; i < gWins->len; i++)
	{
		Win* w = gWins->pdata[i];
		w->active = a && w->id == a[0];
	}
	if (a) XFree(a);
}

/* The window manager's list, in the order the windows were opened. */
static void readClientList(void)
{
	unsigned long n = 0;
	unsigned long* list;
	GPtrArray* next = g_ptr_array_new_with_free_func(winFree);

	gdk_x11_display_error_trap_push(gDisplay);
	list = prop32(gX, gRoot, gAtom[A_CLIENT_LIST], XA_WINDOW, &n);
	for (unsigned long i = 0; i < n; i++)
	{
		Win* w = winFind(list[i]);
		guint at;
		if (w && g_ptr_array_find(gWins, w, &at))
		{
			/* already known: moved to the new list as it is */
			g_ptr_array_add(next, g_ptr_array_steal_index(gWins, at));
			continue;
		}
		if (!listable(list[i])) continue;
		w = readWindow(list[i]);
		if (GPOINTER_TO_UINT(w->handle) == (guint)getpid()) { winFree(w); continue; }
		/* their changes of title, state and place come to the dock from now on */
		XSelectInput(gX, list[i], PropertyChangeMask | StructureNotifyMask);
		g_ptr_array_add(next, w);
	}
	if (list) XFree(list);
	g_ptr_array_unref(gWins);
	gWins = next;
	readActive();
	gdk_x11_display_error_trap_pop_ignored(gDisplay);
	notifyLater();
}

static gboolean onXEvent(GdkX11Display* display, gpointer xevent, gpointer data)
{
	XEvent* e = xevent;
	Win* w;

	(void)display; (void)data;
	if (e->type == PropertyNotify && e->xproperty.window == gRoot)
	{
		if (e->xproperty.atom == gAtom[A_CLIENT_LIST]) readClientList();
		else if (e->xproperty.atom == gAtom[A_WORKAREA]) docksWorkAreaChanged();
		else if (e->xproperty.atom == gAtom[A_ACTIVE]) { X11_QUIETLY(gDisplay, readActive()); notifyLater(); }
	}
	else if ((e->type == PropertyNotify || e->type == ConfigureNotify) && (w = winFind(e->xany.window)))
	{
		/* a window being moved or resized sends many of these: only what the dock shows counts */
		gboolean changed = FALSE;
		X11_QUIETLY(gDisplay,
		            if (e->type == ConfigureNotify || e->xproperty.atom == gAtom[A_STATE]) changed = readState(w);
		            else if (e->xproperty.atom == gAtom[A_NAME] || e->xproperty.atom == XA_WM_NAME) changed = readTitle(w));
		if (changed) notifyLater();
	}
	return FALSE;
}

static void x11Init(void)
{
	XWindowAttributes attr;

	gX = gdk_x11_display_get_xdisplay(GDK_X11_DISPLAY(gDisplay));
	gRoot = DefaultRootWindow(gX);
	XInternAtoms(gX, (char**)ATOM_NAMES, A_COUNT, False, gAtom);
	/* GDK listens on the root window too: add to its mask, never replace it */
	XGetWindowAttributes(gX, gRoot, &attr);
	XSelectInput(gX, gRoot, attr.your_event_mask | PropertyChangeMask);
	g_signal_connect(gDisplay, "xevent", G_CALLBACK(onXEvent), NULL);
	readClientList();
}

/* Asks the window manager to bring a window to the front and give it the keyboard. */
void x11ActivateWindow(Display* x, Window w)
{
	XEvent e = { 0 };

	e.xclient.type = ClientMessage;
	e.xclient.window = w;
	e.xclient.message_type = XInternAtom(x, "_NET_ACTIVE_WINDOW", False);
	e.xclient.format = 32;
	e.xclient.data.l[0] = 2;            /* from a pager or task bar, which window managers obey */
	e.xclient.data.l[1] = CurrentTime;
	XSendEvent(x, DefaultRootWindow(x), False, SubstructureRedirectMask | SubstructureNotifyMask, &e);
	XFlush(x);
}

static void x11Minimize(Win* w)
{
	X11_QUIETLY(gDisplay, XIconifyWindow(gX, (Window)w->id, DefaultScreen(gX)); XFlush(gX));
}

/* End task: the process at once, as on Windows, if it is known for sure (readWindow) and still runs
 * the same program; otherwise the window is cut off from the display, which ends most programs. */
static void x11Kill(Win* w)
{
	guint pid = GPOINTER_TO_UINT(w->handle);
	char* exe = pid > 1 && pid != (guint)getpid() ? programOf(pid) : NULL;
	gboolean killed = exe && !g_strcmp0(exe, w->exe) && kill((pid_t)pid, SIGKILL) == 0;

	g_free(exe);
	if (!killed) X11_QUIETLY(gDisplay, XKillClient(gX, (Window)w->id); XFlush(gX));
}

#endif

/* ================================================================== Wayland */
#ifdef GDK_WINDOWING_WAYLAND

static struct zwlr_foreign_toplevel_manager_v1* gManager;
static struct wl_seat* gSeat;

static GdkMonitor* monitorFor(struct wl_output* out)
{
	GListModel* mons = gdk_display_get_monitors(gDisplay);
	GdkMonitor* found = NULL;

	for (guint i = 0; i < g_list_model_get_n_items(mons) && !found; i++)
	{
		GdkMonitor* m = g_list_model_get_item(mons, i);
		if (gdk_wayland_monitor_get_wl_output(m) == out) found = m;
		g_object_unref(m);
	}
	return found;
}

static void onTitle(void* data, struct zwlr_foreign_toplevel_handle_v1* h, const char* title)
{
	Win* w = data;
	(void)h;
	g_free(w->title);
	w->title = g_strdup(title);
}

static void onAppId(void* data, struct zwlr_foreign_toplevel_handle_v1* h, const char* id)
{
	Win* w = data;
	(void)h;
	g_free(w->appId);
	w->appId = g_strdup(id);
}

static void onOutputEnter(void* data, struct zwlr_foreign_toplevel_handle_v1* h, struct wl_output* out)
{
	Win* w = data;
	(void)h;
	w->monitor = monitorFor(out);
}

static void onOutputLeave(void* data, struct zwlr_foreign_toplevel_handle_v1* h, struct wl_output* out)
{
	Win* w = data;
	(void)h;
	if (w->monitor == monitorFor(out)) w->monitor = NULL;
}

static void onState(void* data, struct zwlr_foreign_toplevel_handle_v1* h, struct wl_array* st)
{
	Win* w = data;
	uint32_t* s;

	(void)h;
	w->active = w->minimized = w->fullscreen = FALSE;
	wl_array_for_each(s, st)
	{
		if (*s == ZWLR_FOREIGN_TOPLEVEL_HANDLE_V1_STATE_ACTIVATED) w->active = TRUE;
		else if (*s == ZWLR_FOREIGN_TOPLEVEL_HANDLE_V1_STATE_MINIMIZED) w->minimized = TRUE;
		else if (*s == ZWLR_FOREIGN_TOPLEVEL_HANDLE_V1_STATE_FULLSCREEN) w->fullscreen = TRUE;
	}
}

static void onDone(void* data, struct zwlr_foreign_toplevel_handle_v1* h)
{
	Win* w = data;
	(void)h;
	/* Muelle's own settings windows are not apps in the dock */
	if (!g_ptr_array_find(gWins, w, NULL) && g_strcmp0(w->appId, APP_ID)) g_ptr_array_add(gWins, w);
	notifyLater();
}

static void onClosed(void* data, struct zwlr_foreign_toplevel_handle_v1* h)
{
	Win* w = data;
	if (!g_ptr_array_remove(gWins, w)) winFree(w);
	zwlr_foreign_toplevel_handle_v1_destroy(h);
	notifyLater();
}

static void onParent(void* data, struct zwlr_foreign_toplevel_handle_v1* h, struct zwlr_foreign_toplevel_handle_v1* p)
{
	(void)data; (void)h; (void)p;
}

static const struct zwlr_foreign_toplevel_handle_v1_listener HANDLE_LISTENER = {
	onTitle, onAppId, onOutputEnter, onOutputLeave, onState, onDone, onClosed, onParent,
};

static void onToplevel(void* data, struct zwlr_foreign_toplevel_manager_v1* m, struct zwlr_foreign_toplevel_handle_v1* h)
{
	Win* w = g_new0(Win, 1);
	static guint64 next = 1;

	(void)data; (void)m;
	w->id = next++;
	w->handle = h;
	w->title = g_strdup("");
	zwlr_foreign_toplevel_handle_v1_add_listener(h, &HANDLE_LISTENER, w);
}

static void onFinished(void* data, struct zwlr_foreign_toplevel_manager_v1* m)
{
	(void)data;
	zwlr_foreign_toplevel_manager_v1_destroy(m);
	gManager = NULL;
}

static const struct zwlr_foreign_toplevel_manager_v1_listener MANAGER_LISTENER = { onToplevel, onFinished };

static void onGlobal(void* data, struct wl_registry* r, uint32_t name, const char* iface, uint32_t version)
{
	(void)data;
	if (strcmp(iface, zwlr_foreign_toplevel_manager_v1_interface.name)) return;
	gManager = wl_registry_bind(r, name, &zwlr_foreign_toplevel_manager_v1_interface, MIN(version, 3u));
	zwlr_foreign_toplevel_manager_v1_add_listener(gManager, &MANAGER_LISTENER, NULL);
}

static void onGlobalRemove(void* data, struct wl_registry* r, uint32_t name)
{
	(void)data; (void)r; (void)name;
}

static const struct wl_registry_listener REGISTRY_LISTENER = { onGlobal, onGlobalRemove };

static void waylandInit(void)
{
	struct wl_display* wd = gdk_wayland_display_get_wl_display(GDK_WAYLAND_DISPLAY(gDisplay));
	struct wl_registry* r = wl_display_get_registry(wd);

	/* the events come through GDK's own dispatching of the display */
	wl_registry_add_listener(r, &REGISTRY_LISTENER, NULL);
	gSeat = gdk_wayland_seat_get_wl_seat(gdk_display_get_default_seat(gDisplay));
}

#endif

/* ================================================================== both */

void winsInit(GdkDisplay* display, void (*changed)(void))
{
	gDisplay = display;
	gChanged = changed;
	gWins = g_ptr_array_new_with_free_func(winFree);
#ifdef GDK_WINDOWING_X11
	if (GDK_IS_X11_DISPLAY(display)) x11Init();
#endif
#ifdef GDK_WINDOWING_WAYLAND
	if (GDK_IS_WAYLAND_DISPLAY(display)) waylandInit();
#endif
}

void winActivate(Win* w)
{
#ifdef GDK_WINDOWING_X11
	if (GDK_IS_X11_DISPLAY(gDisplay)) X11_QUIETLY(gDisplay, x11ActivateWindow(gX, (Window)w->id));
#endif
#ifdef GDK_WINDOWING_WAYLAND
	if (GDK_IS_WAYLAND_DISPLAY(gDisplay) && gSeat) zwlr_foreign_toplevel_handle_v1_activate(w->handle, gSeat);
#endif
}

void winMinimize(Win* w)
{
#ifdef GDK_WINDOWING_X11
	if (GDK_IS_X11_DISPLAY(gDisplay)) x11Minimize(w);
#endif
#ifdef GDK_WINDOWING_WAYLAND
	if (GDK_IS_WAYLAND_DISPLAY(gDisplay)) zwlr_foreign_toplevel_handle_v1_set_minimized(w->handle);
#endif
}

/* On Wayland no program learns another's process: End task asks the window to close. */
void winKill(Win* w)
{
#ifdef GDK_WINDOWING_X11
	if (GDK_IS_X11_DISPLAY(gDisplay)) x11Kill(w);
#endif
#ifdef GDK_WINDOWING_WAYLAND
	if (GDK_IS_WAYLAND_DISPLAY(gDisplay)) zwlr_foreign_toplevel_handle_v1_close(w->handle);
#endif
}
