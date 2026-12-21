/**
  dock.c
  Muelle for Linux: a dock, floating like the Mac's or fixed like Ubuntu's.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: November 30, 2026
  SPDX-License-Identifier: GPL-2.0-only

  The dock windows: one per screen it is shown on, along one screen edge. A dock never takes
  the keyboard, stays on every workspace, and can reserve its strip of the screen so maximised
  windows leave it free. On X11 it says so to the window manager as Plank does (a window of type
  DOCK, struts, no input focus); on Wayland it is a layer-shell surface. Here too: hiding at the
  edge until the pointer comes, stepping aside for full-screen apps, and following screens that
  come and go or change their size.
**/

#include "muelle.h"
#include "x11.h"

#ifdef GDK_WINDOWING_X11
#include <X11/Xutil.h>
#include <X11/extensions/Xrandr.h>
#include <X11/extensions/shape.h>
#endif
#ifdef GDK_WINDOWING_WAYLAND
#include <gdk/wayland/gdkwayland.h>
#include "gtk4-layer-shell.h"
#endif

#define HIDE_DELAY_MS 600
#define HIDE_SECONDS  0.17                   /* how long it takes to slide to the edge, and back */
#define SHOW_SECONDS  0.11

static GPtrArray* gDocks;
static guint gRebuild;

/* ------------------------------------------------------------------ screens */

/* The screen the desktop calls primary (X11 RandR); Wayland has none, so the first. */
GdkMonitor* primaryMonitor(GdkDisplay* display)
{
	GListModel* mons = gdk_display_get_monitors(display);
	GdkMonitor* found = NULL;
#ifdef GDK_WINDOWING_X11
	if (GDK_IS_X11_DISPLAY(display))
	{
		Display* x = gdk_x11_display_get_xdisplay(GDK_X11_DISPLAY(display));
		RROutput out = XRRGetOutputPrimary(x, DefaultRootWindow(x));
		XRRScreenResources* res = out ? XRRGetScreenResourcesCurrent(x, DefaultRootWindow(x)) : NULL;
		XRROutputInfo* info = res ? XRRGetOutputInfo(x, res, out) : NULL;
		for (guint i = 0; info && i < g_list_model_get_n_items(mons) && !found; i++)
		{
			GdkMonitor* m = g_list_model_get_item(mons, i);
			if (!g_strcmp0(gdk_monitor_get_connector(m), info->name)) found = m;
			g_object_unref(m);
		}
		if (info) XRRFreeOutputInfo(info);
		if (res) XRRFreeScreenResources(res);
	}
#endif
	if (!found && g_list_model_get_n_items(mons))
	{
		found = g_list_model_get_item(mons, 0);
		g_object_unref(found);          /* the list keeps it */
	}
	return found;
}

/* The screens the dock goes on: every one, a chosen one (the primary if it is not connected),
 * or the primary. */
static GPtrArray* chosenMonitors(void)
{
	GdkDisplay* display = gdk_display_get_default();
	GListModel* mons = gdk_display_get_monitors(display);
	GPtrArray* out = g_ptr_array_new();
	GdkMonitor* chosen = gCfg.allMonitors ? NULL : monitorChosen();

	/* how the chosen screen is known now (a settings file that has no id for it gets one) */
	if (chosen && chooseMonitor(chosen)) configSaveSoon();
	for (guint i = 0; i < g_list_model_get_n_items(mons); i++)
	{
		GdkMonitor* m = g_list_model_get_item(mons, i);
		if (gCfg.allMonitors || m == chosen)
			g_ptr_array_add(out, m);
		g_object_unref(m);
	}
	if (!out->len && primaryMonitor(display)) g_ptr_array_add(out, primaryMonitor(display));
	return out;
}

/* A screen in device pixels, which X11 counts in; GDK's are scaled. */
void monitorDeviceRect(GdkMonitor* mon, GdkRectangle* out)
{
	int s = gdk_monitor_get_scale_factor(mon);
	gdk_monitor_get_geometry(mon, out);
	out->x *= s; out->y *= s; out->width *= s; out->height *= s;
}

/* ------------------------------------------------------------------ X11 */
#ifdef GDK_WINDOWING_X11

static Window xidOf(Dock* d)
{
	GdkSurface* s = gtk_native_get_surface(GTK_NATIVE(d->win));
	return s && GDK_IS_X11_SURFACE(s) ? gdk_x11_surface_get_xid(s) : None;
}

static Display* xOf(Dock* d)
{
	return gdk_x11_display_get_xdisplay(GDK_X11_DISPLAY(gtk_widget_get_display(GTK_WIDGET(d->win))));
}

/* The part of a monitor the work area keeps (_NET_WORKAREA: x, y, width, height per workspace),
 * or the whole monitor if the work area does not cross it. */
void workAreaClamp(const GdkRectangle* mon, const long* areas, unsigned long n, long desk, GdkRectangle* out)
{
	long ax, ay, aw, ah;
	int x0, y0, x1, y1;

	*out = *mon;
	if (!areas || n < 4) return;
	if (desk < 0 || (unsigned long)desk * 4 + 3 >= n) desk = 0;
	ax = areas[desk * 4]; ay = areas[desk * 4 + 1]; aw = areas[desk * 4 + 2]; ah = areas[desk * 4 + 3];
	x0 = MAX(mon->x, (int)ax); y0 = MAX(mon->y, (int)ay);
	x1 = MIN(mon->x + mon->width, (int)(ax + aw)); y1 = MIN(mon->y + mon->height, (int)(ay + ah));
	if (x1 > x0 && y1 > y0) *out = (GdkRectangle){ x0, y0, x1 - x0, y1 - y0 };
}

/* The monitor (device pixels) less what other panels reserve, as the window manager says. */
static void x11WorkArea(Dock* d, const GdkRectangle* g, GdkRectangle* out)
{
	Display* x = xOf(d);
	Window root = DefaultRootWindow(x);
	Atom area = XInternAtom(x, "_NET_WORKAREA", True), current = XInternAtom(x, "_NET_CURRENT_DESKTOP", True);
	unsigned long n = 0;
	unsigned long *desk = NULL, *areas = NULL;

	*out = *g;
	if (area == None) return;
	if (current != None) desk = prop32(x, root, current, XA_CARDINAL, &n);
	areas = prop32(x, root, area, XA_CARDINAL, &n);
	workAreaClamp(g, (long*)areas, n, desk ? (long)desk[0] : 0, out);
	if (desk) XFree(desk);
	if (areas) XFree(areas);
}

/* The window's place in device pixels: its screen edge, along the stretch other panels leave
 * free (a panel across the top shortens a dock on the left). Across the edge the work area is
 * not used: it already holds the dock's own reserved strip. */
static void x11Geometry(Dock* d, int* x, int* y, int* w, int* h)
{
	GdkRectangle g, a;
	int t = barThickness() * gdk_monitor_get_scale_factor(d->mon);

	monitorDeviceRect(d->mon, &g);
	x11WorkArea(d, &g, &a);
	switch (gCfg.edge)
	{
	case EDGE_BOTTOM: *x = a.x; *y = g.y + g.height - t; *w = a.width; *h = t; break;
	case EDGE_TOP: *x = a.x; *y = g.y; *w = a.width; *h = t; break;
	case EDGE_LEFT: *x = g.x; *y = a.y; *w = t; *h = a.height; break;
	default: *x = g.x + g.width - t; *y = a.y; *w = t; *h = a.height; break;
	}
}

/* The strip kept free of maximised windows, as _NET_WM_STRUT_PARTIAL wants it: distances from
 * the edges of the whole X screen, with the stretch of that edge the dock covers. */
static void x11Struts(Dock* d)
{
	Display* x = xOf(d);
	Window w = xidOf(d);
	Atom partial = XInternAtom(x, "_NET_WM_STRUT_PARTIAL", False), plain = XInternAtom(x, "_NET_WM_STRUT", False);
	long st[12] = { 0 };
	GdkRectangle g;
	int r = barReserved() * gdk_monitor_get_scale_factor(d->mon);
	int rootW = DisplayWidth(x, DefaultScreen(x)), rootH = DisplayHeight(x, DefaultScreen(x));

	if (!w) return;
	monitorDeviceRect(d->mon, &g);
	if (gCfg.reserve && !gCfg.autoHide)
		switch (gCfg.edge)
		{
		case EDGE_LEFT: st[0] = g.x + r; st[4] = g.y; st[5] = g.y + g.height - 1; break;
		case EDGE_RIGHT: st[1] = rootW - (g.x + g.width) + r; st[6] = g.y; st[7] = g.y + g.height - 1; break;
		case EDGE_TOP: st[2] = g.y + r; st[8] = g.x; st[9] = g.x + g.width - 1; break;
		default: st[3] = rootH - (g.y + g.height) + r; st[10] = g.x; st[11] = g.x + g.width - 1; break;
		}
	X11_QUIETLY(gtk_widget_get_display(GTK_WIDGET(d->win)),
	            XChangeProperty(x, w, partial, XA_CARDINAL, 32, PropModeReplace, (unsigned char*)st, 12);
	            XChangeProperty(x, w, plain, XA_CARDINAL, 32, PropModeReplace, (unsigned char*)st, 4));
}

/* The window is wider than the bar it shows (room for icons that grow or bounce), and a window
 * manager that draws shadows under docks (Xfwm) draws one along that empty edge, a line apart
 * from the bar. A window with a shape of its own gets no such shadow. This shape is larger than
 * any window (X cuts it to the window's size), so it never needs redoing and cuts nothing off. */
static void x11Shape(Dock* d)
{
	XRectangle all = { 0, 0, 0xFFFF, 0xFFFF };

	X11_QUIETLY(gtk_widget_get_display(GTK_WIDGET(d->win)),
	            XShapeCombineRectangles(xOf(d), xidOf(d), ShapeBounding, 0, 0, &all, 1, ShapeSet, Unsorted));
}

static void x11Move(Dock* d)
{
	int x, y, w, h;
	Window xw = xidOf(d);
	/* its screen was disconnected: the docks are about to be made again (onMonitors) */
	if (!xw || !gdk_monitor_is_valid(d->mon)) return;
	x11Geometry(d, &x, &y, &w, &h);
	d->placed = (GdkRectangle){ x, y, w, h };
	XMoveResizeWindow(xOf(d), xw, x, y, w, h);
	x11Struts(d);
	XFlush(xOf(d));
}

/* Before the window shows: a DOCK on every workspace, out of the task bar, never given the
 * keyboard (the window manager also stops offering it WM_TAKE_FOCUS, as in Plank), and placed
 * where the dock goes. */
static void x11Realize(GtkWidget* win, Dock* d)
{
	GdkSurface* surf = gtk_native_get_surface(GTK_NATIVE(win));
	Display* x = xOf(d);
	Window w = xidOf(d);
	Atom type = XInternAtom(x, "_NET_WM_WINDOW_TYPE", False), dock = XInternAtom(x, "_NET_WM_WINDOW_TYPE_DOCK", False);
	Atom desk = XInternAtom(x, "_NET_WM_DESKTOP", False), take = XInternAtom(x, "WM_TAKE_FOCUS", False);
	unsigned long all = 0xFFFFFFFF;
	XWMHints* hints = XGetWMHints(x, w);
	XSizeHints size = { 0 };
	Atom* protocols = NULL;
	int count = 0;

	gdk_x11_surface_set_skip_taskbar_hint(GDK_X11_SURFACE(surf), TRUE);
	gdk_x11_surface_set_skip_pager_hint(GDK_X11_SURFACE(surf), TRUE);
	XChangeProperty(x, w, type, XA_ATOM, 32, PropModeReplace, (unsigned char*)&dock, 1);
	XChangeProperty(x, w, desk, XA_CARDINAL, 32, PropModeReplace, (unsigned char*)&all, 1);
	if (!hints) hints = XAllocWMHints();
	hints->flags |= InputHint;
	hints->input = False;
	XSetWMHints(x, w, hints);
	XFree(hints);
	if (XGetWMProtocols(x, w, &protocols, &count))
	{
		int k = 0;
		for (int i = 0; i < count; i++)
			if (protocols[i] != take) protocols[k++] = protocols[i];
		XSetWMProtocols(x, w, protocols, k);
		XFree(protocols);
	}
	x11Geometry(d, &size.x, &size.y, &size.width, &size.height);
	size.flags = USPosition | PPosition | USSize | PSize;
	XSetWMNormalHints(x, w, &size);
	x11Shape(d);
	x11Move(d);
}

/* The dock normally never takes the keyboard; a menu or stack it opens does, while it is open. */
static void x11Focus(Dock* d, gboolean on)
{
	Display* x = xOf(d);
	Window w = xidOf(d);
	XWMHints* hints = w ? XGetWMHints(x, w) : NULL;
	GdkDisplay* gd = gtk_widget_get_display(GTK_WIDGET(d->win));

	if (!w) return;
	gdk_x11_display_error_trap_push(gd);
	if (!hints) hints = XAllocWMHints();
	hints->flags |= InputHint;
	hints->input = on;
	XSetWMHints(x, w, hints);
	XFree(hints);
	if (on) x11ActivateWindow(x, w);
	XFlush(x);
	gdk_x11_display_error_trap_pop_ignored(gd);
}

#endif

/* ------------------------------------------------------------------ Wayland */
#ifdef GDK_WINDOWING_WAYLAND

static void layerSetup(Dock* d)
{
	GtkWindow* w = d->win;
	gboolean v = vertical();

	gtk_layer_init_for_window(w);
	gtk_layer_set_namespace(w, "muelle");
	gtk_layer_set_layer(w, GTK_LAYER_SHELL_LAYER_TOP);
	gtk_layer_set_monitor(w, d->mon);
	/* menus, the rename box and stacks need the keyboard only while they are open */
	gtk_layer_set_keyboard_mode(w, GTK_LAYER_SHELL_KEYBOARD_MODE_ON_DEMAND);
	gtk_layer_set_anchor(w, GTK_LAYER_SHELL_EDGE_LEFT, gCfg.edge == EDGE_LEFT || !v);
	gtk_layer_set_anchor(w, GTK_LAYER_SHELL_EDGE_RIGHT, gCfg.edge == EDGE_RIGHT || !v);
	gtk_layer_set_anchor(w, GTK_LAYER_SHELL_EDGE_TOP, gCfg.edge == EDGE_TOP || v);
	gtk_layer_set_anchor(w, GTK_LAYER_SHELL_EDGE_BOTTOM, gCfg.edge == EDGE_BOTTOM || v);
	gtk_window_set_default_size(w, v ? barThickness() : 1, v ? 1 : barThickness());
}

#endif

/* ------------------------------------------------------------------ placing */

/* Puts a dock where it belongs and keeps (or frees) its strip of the screen. */
static void dockPlace(Dock* d)
{
#ifdef GDK_WINDOWING_X11
	if (!gWayland && gtk_widget_get_realized(GTK_WIDGET(d->win))) x11Move(d);
#endif
#ifdef GDK_WINDOWING_WAYLAND
	if (gWayland) gtk_layer_set_exclusive_zone(d->win, gCfg.reserve && !gCfg.autoHide ? barReserved() : 0);
#endif
}

/* The part of the window that takes the pointer: r, or none while the dock is aside. */
void dockSetInput(Dock* d, const GdkRectangle* r)
{
	static const GdkRectangle NOWHERE = { 0, 0, 0, 0 };
	GdkSurface* s = gtk_native_get_surface(GTK_NATIVE(d->win));
	cairo_region_t* region;

	if (d->aside) r = &NOWHERE;
	if (!s || !memcmp(r, &d->input, sizeof *r)) return;
	d->input = *r;
	region = cairo_region_create_rectangle((cairo_rectangle_int_t*)r);
	gdk_surface_set_input_region(s, region);
	cairo_region_destroy(region);
}

/* On, while a menu is open: the dock takes the keyboard. Off: the window that had it before gets
 * it back, unless the menu brought another one to the front. */
void dockFocus(Dock* d, gboolean on)
{
	GPtrArray* wins = winsAll();

	if (on)
	{
		d->before = 0;
		for (guint i = 0; wins && i < wins->len; i++)
			if (((Win*)wins->pdata[i])->active) d->before = ((Win*)wins->pdata[i])->id;
	}
#ifdef GDK_WINDOWING_X11
	if (!gWayland) x11Focus(d, on);
#endif
	if (!on && d->before && gtk_window_is_active(d->win))
		for (guint i = 0; wins && i < wins->len; i++)
			if (((Win*)wins->pdata[i])->id == d->before) winActivate(wins->pdata[i]);
}

static void onMap(GtkWidget* w, Dock* d)
{
	(void)w;
	d->input = (GdkRectangle){ 0, 0, -1, -1 };      /* none set yet on this surface */
	dockPlace(d);
	gtk_widget_queue_allocate(d->bar);
}

/* ------------------------------------------------------------------ hiding */

/* Seconds since the last frame of an animation, so that it lasts the same at any frame rate; a
 * sixtieth for its first one (*last = 0). */
double frameSeconds(GdkFrameClock* clock, gint64* last)
{
	gint64 now = gdk_frame_clock_get_frame_time(clock);
	double dt = *last ? (now - *last) / (double)G_USEC_PER_SEC : 1 / 60.0;

	*last = now;
	return CLAMP(dt, 0, 0.1);
}

static gboolean hideTick(GtkWidget* w, GdkFrameClock* clock, gpointer data)
{
	Dock* d = data;
	double target = d->hideTarget, dt = frameSeconds(clock, &d->frame);

	(void)w;
	d->hide = target > d->hide ? MIN(target, d->hide + dt / HIDE_SECONDS) : MAX(target, d->hide - dt / SHOW_SECONDS);
	gtk_widget_queue_allocate(d->bar);
	gtk_widget_queue_draw(d->bar);
	if (d->hide == target) { d->anim = 0; return G_SOURCE_REMOVE; }
	return G_SOURCE_CONTINUE;
}

static void slideTo(Dock* d, double target)
{
	d->hideTarget = target;
	if (d->hide == target || d->anim) return;
	d->frame = 0;
	d->anim = gtk_widget_add_tick_callback(GTK_WIDGET(d->win), hideTick, d, NULL);
}

static gboolean hideNow(gpointer data)
{
	Dock* d = data;
	d->hideTimer = 0;
	if (gCfg.autoHide && !d->hovered && !barMenuOpen(MUELLE_BAR(d->bar))) slideTo(d, 1);
	return G_SOURCE_REMOVE;
}

/* The pointer came to the dock or left it: with "Hide automatically", it slides out at once
 * and back to the edge a moment after the pointer leaves (never while a menu is open). */
void dockHover(Dock* d, gboolean inside)
{
	d->hovered = inside;
	if (d->hideTimer) { g_source_remove(d->hideTimer); d->hideTimer = 0; }
	if (!gCfg.autoHide) { slideTo(d, 0); return; }
	if (inside || barMenuOpen(MUELLE_BAR(d->bar))) slideTo(d, 0);
	else d->hideTimer = g_timeout_add(HIDE_DELAY_MS, hideNow, d);
}

/* A full-screen app in front hides the dock of its screen completely, pointer strip included. The
 * window stays where it is, with nothing drawn and no part that takes the pointer: withdrawn, the
 * window manager would free its strip, move the maximised windows and forget its workspaces. */
static void followFullscreen(Dock* d)
{
	gboolean aside = winsFullscreenOn(d->mon);

	if (d->aside == aside) return;
	d->aside = aside;
	gtk_widget_set_opacity(d->bar, aside ? 0 : 1);
	gtk_widget_queue_allocate(d->bar);      /* which sets the input region */
}

/* Whether a full-screen app is in front on the screen of some dock. */
gboolean docksAside(void)
{
	for (guint i = 0; gDocks && i < gDocks->len; i++)
		if (((Dock*)gDocks->pdata[i])->aside) return TRUE;
	return FALSE;
}

/* ------------------------------------------------------------------ the docks */

static void dockFree(gpointer p)
{
	Dock* d = p;
	if (d->hideTimer) g_source_remove(d->hideTimer);
	gtk_window_destroy(d->win);
	g_object_unref(d->mon);
	g_free(d);
}

/* Alt+F4 or Close in a window list: a dock window is never destroyed alone, because Muelle still
 * holds it; Muelle quits instead, as with Quit Muelle. */
static gboolean onCloseRequest(GtkWindow* win, gpointer data)
{
	(void)win; (void)data;
	quitMuelle();
	return TRUE;
}

static Dock* dockNew(GdkMonitor* mon)
{
	static GtkWindowGroup* group;
	Dock* d = g_new0(Dock, 1);

	d->mon = g_object_ref(mon);
	d->items = itemsForMonitor(mon);
	d->win = GTK_WINDOW(gtk_window_new());
	gtk_window_set_title(d->win, "Muelle");
	gtk_window_set_decorated(d->win, FALSE);
	/* on Wayland the compositor gives the length of the edge; a fixed-size window would ignore it */
	gtk_window_set_resizable(d->win, gWayland);
	gtk_widget_add_css_class(GTK_WIDGET(d->win), "muelle-dock");
	gtk_application_add_window(gApp, d->win);
	/* a group of their own: a modal window (the list of applications over Settings) blocks only the
	 * windows of its group, not the docks */
	if (!group) group = gtk_window_group_new();
	gtk_window_group_add_window(group, d->win);
	d->bar = barNew(d);
	gtk_window_set_child(d->win, d->bar);
#ifdef GDK_WINDOWING_WAYLAND
	if (gWayland) layerSetup(d);
#endif
#ifdef GDK_WINDOWING_X11
	if (!gWayland)
	{
		GdkRectangle g;
		gboolean v = vertical();
		gdk_monitor_get_geometry(mon, &g);
		gtk_window_set_default_size(d->win, v ? barThickness() : g.width, v ? g.height : barThickness());
		g_signal_connect(d->win, "realize", G_CALLBACK(x11Realize), d);
	}
#endif
	g_signal_connect(d->win, "map", G_CALLBACK(onMap), d);
	g_signal_connect(d->win, "close-request", G_CALLBACK(onCloseRequest), NULL);
	barRebuild(MUELLE_BAR(d->bar));
	d->hide = d->hideTarget = gCfg.autoHide ? 1 : 0;
	gtk_window_present(d->win);
	followFullscreen(d);
	return d;
}

/* Every dock again, for a new edge, size, style or choice of screens. */
void docksRebuild(void)
{
	GPtrArray* mons;

	if (gRebuild) { g_source_remove(gRebuild); gRebuild = 0; }
	if (!gDocks) gDocks = g_ptr_array_new_with_free_func(dockFree);
	g_ptr_array_set_size(gDocks, 0);
	mons = chosenMonitors();
	for (guint i = 0; i < mons->len; i++) g_ptr_array_add(gDocks, dockNew(mons->pdata[i]));
	g_ptr_array_unref(mons);
}

/* The same docks with their icons read again (a change of icons, theme or language). */
void docksRefresh(void)
{
	for (guint i = 0; gDocks && i < gDocks->len; i++)
	{
		Dock* d = gDocks->pdata[i];
		d->items = itemsForMonitor(d->mon);
		barRefresh(MUELLE_BAR(d->bar));
		dockPlace(d);
		dockHover(d, d->hovered);
		gtk_widget_queue_draw(d->bar);
	}
}

/* A panel came, went or changed size: move the docks whose place that changes. Only those, so
 * that a dock's own strut (which changes the work area too) does not set it off again. */
void docksWorkAreaChanged(void)
{
#ifdef GDK_WINDOWING_X11
	for (guint i = 0; !gWayland && gDocks && i < gDocks->len; i++)
	{
		Dock* d = gDocks->pdata[i];
		int x, y, w, h;
		if (!gtk_widget_get_realized(GTK_WIDGET(d->win)) || !gdk_monitor_is_valid(d->mon)) continue;
		x11Geometry(d, &x, &y, &w, &h);
		if (x != d->placed.x || y != d->placed.y || w != d->placed.width || h != d->placed.height) x11Move(d);
	}
#endif
}

void docksRunningChanged(void)
{
	for (guint i = 0; gDocks && i < gDocks->len; i++)
	{
		Dock* d = gDocks->pdata[i];
		barRefreshRunning(MUELLE_BAR(d->bar));
		followFullscreen(d);
	}
}

static gboolean rebuildNow(gpointer data)
{
	(void)data;
	gRebuild = 0;
	docksRebuild();
	settingsScreensChanged();
	return G_SOURCE_REMOVE;
}

/* The docks are made again once the screens settle (a change comes in several steps). */
static void rebuildSoon(void)
{
	if (gRebuild) g_source_remove(gRebuild);
	gRebuild = g_timeout_add(500, rebuildNow, NULL);
}

/* A screen that stays connected but changes its size or scale (a new resolution): the dock
 * was sized for the old one. */
static void onMonitorResized(GObject* mon, GParamSpec* pspec, gpointer data)
{
	(void)mon; (void)pspec; (void)data;
	rebuildSoon();
}

static void watchMonitors(GListModel* list, guint pos, guint added)
{
	for (guint i = pos; i < pos + added; i++)
	{
		GdkMonitor* m = g_list_model_get_item(list, i);
		g_signal_connect(m, "notify::geometry", G_CALLBACK(onMonitorResized), NULL);
		g_signal_connect(m, "notify::scale-factor", G_CALLBACK(onMonitorResized), NULL);
		g_object_unref(m);
	}
}

/* A screen connected or disconnected: the docks follow once things settle. */
static void onMonitors(GListModel* list, guint pos, guint removed, guint added, gpointer data)
{
	(void)removed; (void)data;
	watchMonitors(list, pos, added);
	rebuildSoon();
}

void docksInit(void)
{
	GListModel* mons = gdk_display_get_monitors(gdk_display_get_default());

	g_signal_connect(mons, "items-changed", G_CALLBACK(onMonitors), NULL);
	watchMonitors(mons, 0, g_list_model_get_n_items(mons));
	docksRebuild();
}

/* The icons changed (added, removed, reordered, renamed, a stack edited): saved, and shown. */
void configChanged(void)
{
	configSave();
	docksRefresh();
	refreshOpenWindows();
}

/* The applications chosen for a list of icons, which may no longer be one the docks use by then. */
void addChosen(GPtrArray* items, gpointer list)
{
	if (gCfg.lock || !itemsInUse(list)) return;
	for (guint i = 0; i < items->len; i++) itemsAdd(list, itemCopy(items->pdata[i]), -1);
	configChanged();
}

void lockChanged(void)
{
	configSave();
	settingsLockChanged();
	stackEditorLockChanged();
}

void quitMuelle(void)
{
	g_application_quit(G_APPLICATION(gApp));
}
