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

#include <signal.h>
#include <unistd.h>

#ifdef GDK_WINDOWING_X11
#include <gdk/x11/gdkx.h>
#include <X11/Xatom.h>
#endif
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
       A_TYPE_MENU, A_TYPE_UTILITY, A_TYPE_SPLASH, A_COUNT };
static const char* const ATOM_NAMES[A_COUNT] = {
	"_NET_CLIENT_LIST", "_NET_ACTIVE_WINDOW", "_NET_WM_WINDOW_TYPE", "_NET_WM_WINDOW_TYPE_NORMAL",
	"_NET_WM_WINDOW_TYPE_DIALOG", "_NET_WM_STATE", "_NET_WM_STATE_HIDDEN", "_NET_WM_STATE_FULLSCREEN",
	"_NET_WM_STATE_SKIP_TASKBAR", "_NET_WM_PID", "_NET_WM_NAME", "UTF8_STRING", "_NET_WORKAREA",
	"_NET_WM_WINDOW_TYPE_DESKTOP", "_NET_WM_WINDOW_TYPE_DOCK", "_NET_WM_WINDOW_TYPE_TOOLBAR",
	"_NET_WM_WINDOW_TYPE_MENU", "_NET_WM_WINDOW_TYPE_UTILITY", "_NET_WM_WINDOW_TYPE_SPLASH",
};
static Atom gAtom[A_COUNT];
static Display* gX;
static Window gRoot;

/* A property as a list of 32-bit items (atoms, windows, cardinals); NULL if it is not there. */
static unsigned long* prop32(Window w, Atom name, Atom type, unsigned long* count)
{
	Atom got;
	int fmt;
	unsigned long n = 0, rest;
	unsigned char* data = NULL;

	*count = 0;
	if (XGetWindowProperty(gX, w, name, 0, 4096, False, type, &got, &fmt, &n, &rest, &data) != Success || !data) return NULL;
	if (fmt != 32 || !n) { XFree(data); return NULL; }
	*count = n;
	return (unsigned long*)data;
}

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
	unsigned long* types = prop32(xw, gAtom[A_TYPE], XA_ATOM, &n);
	unsigned long* state = prop32(xw, gAtom[A_STATE], XA_ATOM, &ns);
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
		int s = gdk_monitor_get_scale_factor(m);
		gdk_monitor_get_geometry(m, &g);
		/* X11 coordinates are device pixels, GDK's are scaled */
		if (x >= g.x * s && x < (g.x + g.width) * s && y >= g.y * s && y < (g.y + g.height) * s) found = m;
		g_object_unref(m);
	}
	return found;
}

static void readState(Win* w)
{
	Window xw = (Window)w->id;
	unsigned long n = 0;
	unsigned long* st = prop32(xw, gAtom[A_STATE], XA_ATOM, &n);
	Window child;
	int x = 0, y = 0;
	unsigned bw, depth, width = 0, height = 0;
	Window root;

	w->minimized = hasAtom(st, n, gAtom[A_HIDDEN]);
	w->fullscreen = hasAtom(st, n, gAtom[A_FULLSCREEN]);
	if (st) XFree(st);
	if (XGetGeometry(gX, xw, &root, &x, &y, &width, &height, &bw, &depth)
	    && XTranslateCoordinates(gX, xw, gRoot, 0, 0, &x, &y, &child))
		w->monitor = monitorAt(x + (int)width / 2, y + (int)height / 2);
}

static void readTitle(Win* w)
{
	char* t = propText((Window)w->id, gAtom[A_NAME], gAtom[A_UTF8]);
	if (!t) t = propText((Window)w->id, XA_WM_NAME, AnyPropertyType);
	g_free(w->title);
	w->title = t ? t : g_strdup("");
}

static Win* readWindow(Window xw)
{
	Win* w = g_new0(Win, 1);
	XClassHint hint = { NULL, NULL };
	unsigned long n = 0;
	unsigned long* pid = prop32(xw, gAtom[A_PID], XA_CARDINAL, &n);

	w->id = xw;
	if (XGetClassHint(gX, xw, &hint))
	{
		w->instance = g_strdup(hint.res_name);
		w->appId = g_strdup(hint.res_class);
		if (hint.res_name) XFree(hint.res_name);
		if (hint.res_class) XFree(hint.res_class);
	}
	if (pid)
	{
		char proc[64];
		w->handle = GUINT_TO_POINTER((guint)pid[0]);
		snprintf(proc, sizeof proc, "/proc/%lu/exe", pid[0]);
		w->exe = g_file_read_link(proc, NULL);
		XFree(pid);
	}
	readTitle(w);
	readState(w);
	return w;
}

static Win* findWin(guint64 id)
{
	for (guint i = 0; i < gWins->len; i++)
		if (((Win*)gWins->pdata[i])->id == id) return gWins->pdata[i];
	return NULL;
}

static void readActive(void)
{
	unsigned long n = 0;
	unsigned long* a = prop32(gRoot, gAtom[A_ACTIVE], XA_WINDOW, &n);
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
	list = prop32(gRoot, gAtom[A_CLIENT_LIST], XA_WINDOW, &n);
	for (unsigned long i = 0; i < n; i++)
	{
		Win* w = findWin(list[i]);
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
		else if (e->xproperty.atom == gAtom[A_ACTIVE]) { gdk_x11_display_error_trap_push(gDisplay); readActive(); gdk_x11_display_error_trap_pop_ignored(gDisplay); notifyLater(); }
	}
	else if ((e->type == PropertyNotify || e->type == ConfigureNotify) && (w = findWin(e->xany.window)))
	{
		gdk_x11_display_error_trap_push(gDisplay);
		if (e->type == ConfigureNotify || e->xproperty.atom == gAtom[A_STATE]) readState(w);
		else if (e->xproperty.atom == gAtom[A_NAME] || e->xproperty.atom == XA_WM_NAME) readTitle(w);
		gdk_x11_display_error_trap_pop_ignored(gDisplay);
		notifyLater();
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

static void x11Activate(Win* w)
{
	XEvent e = { 0 };

	e.xclient.type = ClientMessage;
	e.xclient.window = (Window)w->id;
	e.xclient.message_type = gAtom[A_ACTIVE];
	e.xclient.format = 32;
	e.xclient.data.l[0] = 2;            /* from a pager or task bar, which window managers obey */
	e.xclient.data.l[1] = CurrentTime;
	gdk_x11_display_error_trap_push(gDisplay);
	XSendEvent(gX, gRoot, False, SubstructureRedirectMask | SubstructureNotifyMask, &e);
	XFlush(gX);
	gdk_x11_display_error_trap_pop_ignored(gDisplay);
}

static void x11Minimize(Win* w)
{
	gdk_x11_display_error_trap_push(gDisplay);
	XIconifyWindow(gX, (Window)w->id, DefaultScreen(gX));
	XFlush(gX);
	gdk_x11_display_error_trap_pop_ignored(gDisplay);
}

/* End task: the process at once, as on Windows; a window without a process id is cut off from
 * the display instead, which ends most programs. */
static void x11Kill(Win* w)
{
	guint pid = GPOINTER_TO_UINT(w->handle);
	if (pid > 1 && pid != (guint)getpid()) { kill((pid_t)pid, SIGKILL); return; }
	gdk_x11_display_error_trap_push(gDisplay);
	XKillClient(gX, (Window)w->id);
	XFlush(gX);
	gdk_x11_display_error_trap_pop_ignored(gDisplay);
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
	if (GDK_IS_X11_DISPLAY(gDisplay)) x11Activate(w);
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
