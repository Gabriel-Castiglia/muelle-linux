/**
  bar.c
  Muelle for Linux: a dock, floating like the Mac's or fixed like Ubuntu's.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: November 30, 2026
  SPDX-License-Identifier: GPL-2.0-only

  The icons of one dock and everything done with them: the layout (centred icons that grow
  under the pointer, or a panel from edge to edge), the glass behind them, the dot of open apps,
  the bounce while an app starts, clicks, the menus, stacks, dragging to reorder or remove, and
  files dropped to add. Each icon is a widget of its own, so screen readers see a tool bar with
  one button per icon.
**/

#include "muelle.h"

#include <math.h>

enum { KIND_APP, KIND_STACK, KIND_RUNNING, KIND_ADD };

#define BOUNCE_US     (G_USEC_PER_SEC * 6)   /* the longest an icon bounces without a window */
#define BOUNCE_PERIOD 0.6                    /* seconds per bounce */
#define ZOOM_REACH    2.5                    /* icons on each side that grow with the pointer */
#define EDGE_GAP      4                      /* floating dock: space between it and the screen edge */

/* ================================================================== one icon */

#define MUELLE_TYPE_ICON (muelle_icon_get_type())
G_DECLARE_FINAL_TYPE(MuelleIcon, muelle_icon, MUELLE, ICON, GtkWidget)

struct _MuelleIcon {
	GtkWidget parent;
	int kind;
	Item* item;                         /* in the dock's list, or owned for a running app */
	char* key;                          /* its path, kept apart: the item may go before the icon does */
	GArray* wins;                       /* the ids of its open windows (guint64), resolved with openWindows() */
	char* title;                        /* a running app without a .desktop entry: its window title */
	GdkPaintable* paint;
	GdkPaintable* grid[4];              /* a stack without its own picture: its first four shortcuts */
	gint64 bounceStart;
	guint cycle;                        /* which of its windows the next click brings */
	double along, size;                 /* where the bar placed it */
};

G_DEFINE_FINAL_TYPE(MuelleIcon, muelle_icon, GTK_TYPE_WIDGET)

static void iconDispose(GObject* o)
{
	MuelleIcon* ic = MUELLE_ICON(o);
	g_clear_object(&ic->paint);
	for (int i = 0; i < 4; i++) g_clear_object(&ic->grid[i]);
	if (ic->kind == KIND_RUNNING && ic->item) itemFree(ic->item);
	ic->item = NULL;
	g_clear_pointer(&ic->wins, g_array_unref);
	g_clear_pointer(&ic->key, g_free);
	g_clear_pointer(&ic->title, g_free);
	G_OBJECT_CLASS(muelle_icon_parent_class)->dispose(o);
}

static double bounceOffset(MuelleIcon* ic)
{
	double t;
	if (!ic->bounceStart) return 0;
	t = (g_get_monotonic_time() - ic->bounceStart) / (double)G_USEC_PER_SEC;
	return fabs(sin(t * G_PI / BOUNCE_PERIOD)) * ic->size * 0.3;
}

/* A rounded square of light or dark glass behind a stack's grid. */
static void stackTile(GtkSnapshot* s, double size)
{
	GskRoundedRect rr;
	graphene_rect_t r = GRAPHENE_RECT_INIT(0, 0, size, size);
	GdkRGBA bg = gDark ? (GdkRGBA){ 1, 1, 1, 0.16 } : (GdkRGBA){ 0, 0, 0, 0.12 };

	gsk_rounded_rect_init_from_rect(&rr, &r, size * 0.2);
	gtk_snapshot_push_rounded_clip(s, &rr);
	gtk_snapshot_append_color(s, &bg, &r);
	gtk_snapshot_pop(s);
}

static void iconSnapshot(GtkWidget* w, GtkSnapshot* s)
{
	MuelleIcon* ic = MUELLE_ICON(w);
	double size = gtk_widget_get_width(w);
	double off = bounceOffset(ic);
	graphene_point_t p;

	/* the bounce moves away from the screen edge */
	switch (gCfg.edge)
	{
	case EDGE_BOTTOM: p = GRAPHENE_POINT_INIT(0, -off); break;
	case EDGE_TOP: p = GRAPHENE_POINT_INIT(0, off); break;
	case EDGE_LEFT: p = GRAPHENE_POINT_INIT(off, 0); break;
	default: p = GRAPHENE_POINT_INIT(-off, 0); break;
	}
	gtk_snapshot_save(s);
	gtk_snapshot_translate(s, &p);
	if (ic->kind == KIND_ADD)
	{
		GdkRGBA c = gDark ? (GdkRGBA){ 1, 1, 1, 0.75 } : (GdkRGBA){ 0, 0, 0, 0.6 };
		graphene_rect_t h = GRAPHENE_RECT_INIT(size * 0.25, size * 0.47, size * 0.5, size * 0.06);
		graphene_rect_t v = GRAPHENE_RECT_INIT(size * 0.47, size * 0.25, size * 0.06, size * 0.5);
		stackTile(s, size);
		gtk_snapshot_append_color(s, &c, &h);
		gtk_snapshot_append_color(s, &c, &v);
	}
	else if (ic->paint) gdk_paintable_snapshot(ic->paint, s, size, size);
	else if (ic->kind == KIND_STACK)
	{
		double cell = size * 0.38, gap = size * 0.08;
		stackTile(s, size);
		for (int i = 0; i < 4; i++)
		{
			if (!ic->grid[i]) continue;
			gtk_snapshot_save(s);
			gtk_snapshot_translate(s, &GRAPHENE_POINT_INIT(gap + (i % 2) * (cell + gap), gap + (i / 2) * (cell + gap)));
			gdk_paintable_snapshot(ic->grid[i], s, cell, cell);
			gtk_snapshot_restore(s);
		}
	}
	gtk_snapshot_restore(s);
}

static void muelle_icon_class_init(MuelleIconClass* k)
{
	G_OBJECT_CLASS(k)->dispose = iconDispose;
	GTK_WIDGET_CLASS(k)->snapshot = iconSnapshot;
	gtk_widget_class_set_accessible_role(GTK_WIDGET_CLASS(k), GTK_ACCESSIBLE_ROLE_BUTTON);
}

static void muelle_icon_init(MuelleIcon* ic)
{
	(void)ic;
}

/* A picture for a GIcon at the size the icon reaches when it grows the most. */
static GdkPaintable* paintableFor(GtkWidget* w, GIcon* icon, int size)
{
	GtkIconTheme* theme = gtk_icon_theme_get_for_display(gtk_widget_get_display(w));
	GtkIconPaintable* p;

	if (!icon) return NULL;
	p = gtk_icon_theme_lookup_by_gicon(theme, icon, size, gtk_widget_get_scale_factor(w),
	                                   gtk_widget_get_direction(w), 0);
	return p ? GDK_PAINTABLE(p) : NULL;
}

static char* iconName(MuelleIcon* ic)
{
	if (ic->kind == KIND_ADD) return g_strdup(T(S_DRAG_APPS_HERE));
	if (ic->title) return g_strdup(ic->title);
	return itemName(ic->item);
}

/* What screen readers say: the name, then whether it is open or how many shortcuts it holds. */
static void iconDescribe(MuelleIcon* ic)
{
	char* name = iconName(ic);
	char* desc;

	if (ic->kind == KIND_STACK)
		desc = ic->item->stack->len == 1 ? g_strdup(T(S_STACK_ONE_SHORTCUT)) : TR(S_STACK_SHORTCUTS, itos(ic->item->stack->len));
	else if (ic->kind == KIND_ADD) desc = g_strdup(T(S_ADD_TO_DOCK));
	else desc = g_strdup(ic->wins && ic->wins->len ? T(S_OPEN_STATE) : T(S_OPENS_THE_APP));
	gtk_widget_set_tooltip_text(GTK_WIDGET(ic), name);
	gtk_accessible_update_property(GTK_ACCESSIBLE(ic), GTK_ACCESSIBLE_PROPERTY_LABEL, name,
	                               GTK_ACCESSIBLE_PROPERTY_DESCRIPTION, desc, -1);
	g_free(desc);
	g_free(name);
}

static void iconLoad(MuelleIcon* ic)
{
	int px = MAX(gCfg.zoomSize, gCfg.iconSize);
	GIcon* gi;

	g_clear_object(&ic->paint);
	for (int i = 0; i < 4; i++) g_clear_object(&ic->grid[i]);
	if (ic->kind == KIND_ADD) return;
	gi = ic->item ? itemGIcon(ic->item) : NULL;
	if (!gi && ic->kind == KIND_RUNNING) gi = g_themed_icon_new(GENERIC_ICON);
	ic->paint = paintableFor(GTK_WIDGET(ic), gi, px);
	if (gi) g_object_unref(gi);
	if (!ic->paint && ic->kind == KIND_STACK)
		for (guint i = 0; i < 4 && i < ic->item->stack->len; i++)
		{
			GIcon* ci = itemGIcon(ic->item->stack->pdata[i]);
			ic->grid[i] = paintableFor(GTK_WIDGET(ic), ci, px / 2);
			if (ci) g_object_unref(ci);
		}
}

/* A stack as the dock shows it (its own picture, or its first four shortcuts on the tile), for its
 * editor. The item is only read here. */
GtkWidget* stackPicture(Item* stack, int size)
{
	MuelleIcon* ic = g_object_new(MUELLE_TYPE_ICON, "accessible-role", GTK_ACCESSIBLE_ROLE_PRESENTATION, NULL);

	ic->kind = KIND_STACK;
	ic->item = stack;
	iconLoad(ic);
	ic->item = NULL;
	gtk_widget_set_size_request(GTK_WIDGET(ic), size, size);
	gtk_widget_set_halign(GTK_WIDGET(ic), GTK_ALIGN_CENTER);
	gtk_widget_set_valign(GTK_WIDGET(ic), GTK_ALIGN_CENTER);
	return GTK_WIDGET(ic);
}

/* ================================================================== the bar */

struct _MuelleBar {
	GtkWidget parent;
	Dock* d;
	GPtrArray* icons;                   /* of MuelleIcon*, in dock order */
	double ptr;                         /* the pointer along the bar */
	gboolean inside;
	double zoom;                        /* 0 to 1: how far the magnification has grown in */
	guint tick;
	gint64 frame;                       /* the last frame of the animation (frameSeconds) */
	MuelleIcon* drag;
	gboolean dragging;
	gboolean stale;                     /* windows changed while a menu or a drag was in the way */
	gboolean changed;                   /* and so did the icons themselves: all are made again */
	double dragX, dragY, startX, startY;
	GtkWidget* popup;
	double lo, hi;                      /* the icons' extent along the bar, set by the layout */
	double icon;                        /* the icon size on this screen (smaller when they do not fit) */
};

G_DEFINE_FINAL_TYPE(MuelleBar, muelle_bar, GTK_TYPE_WIDGET)

static double padding(double icon)
{
	return MAX(6, icon / 6);
}

static double gapFor(double icon)
{
	return MAX(4, icon / 8);
}

/* The strip the background covers, across the bar from the screen edge. */
static double background(double icon)
{
	return icon + 2 * padding(icon);
}

int barThickness(void)
{
	double s = gCfg.iconSize, p = padding(s);
	if (gCfg.style == STYLE_PANEL) return (int)(background(s) + s * 0.35);
	return (int)(EDGE_GAP + p + MAX(gCfg.zoomSize, s * 1.35) + p);
}

/* What the dock keeps for itself when it reserves its screen strip. */
int barReserved(void)
{
	double s = gCfg.iconSize;
	return (int)(gCfg.style == STYLE_PANEL ? background(s) : EDGE_GAP + background(s));
}

/* How much an icon grows at a distance (in icon slots) from the pointer: 1 under it, 0 beyond
 * the reach. A smooth bell, so the neighbours grow a little less each. */
double zoomScale(double distance)
{
	double c;
	if (distance >= ZOOM_REACH) return 0;
	c = cos(distance / ZOOM_REACH * G_PI / 2);
	return c * c;
}

gboolean vertical(void)
{
	return gCfg.edge == EDGE_LEFT || gCfg.edge == EDGE_RIGHT;
}

static double length(MuelleBar* b)
{
	return vertical() ? gtk_widget_get_height(GTK_WIDGET(b)) : gtk_widget_get_width(GTK_WIDGET(b));
}

/* A rectangle given along the bar and across it (measured from the screen edge), in the
 * widget's coordinates. While the dock hides, everything slides towards the edge. */
static graphene_rect_t place(MuelleBar* b, double a, double c, double alen, double clen)
{
	double W = gtk_widget_get_width(GTK_WIDGET(b)), H = gtk_widget_get_height(GTK_WIDGET(b));
	c -= b->d->hide * (barReserved() + 2);
	switch (gCfg.edge)
	{
	case EDGE_BOTTOM: return GRAPHENE_RECT_INIT(a, H - c - clen, alen, clen);
	case EDGE_TOP: return GRAPHENE_RECT_INIT(a, c, alen, clen);
	case EDGE_LEFT: return GRAPHENE_RECT_INIT(c, a, clen, alen);
	default: return GRAPHENE_RECT_INIT(W - c - clen, a, clen, alen);
	}
}

static double along(double x, double y)
{
	return vertical() ? y : x;
}

static double across(MuelleBar* b, double x, double y)
{
	double W = gtk_widget_get_width(GTK_WIDGET(b)), H = gtk_widget_get_height(GTK_WIDGET(b));
	switch (gCfg.edge)
	{
	case EDGE_BOTTOM: return H - y;
	case EDGE_TOP: return y;
	case EDGE_LEFT: return x;
	default: return W - x;
	}
}

/* The layout: where each icon goes along the bar and how big it is. Floating: centred, growing
 * under the pointer while keeping the spot under the pointer in place. Panel: from the start. */
static void layout(MuelleBar* b)
{
	guint n = b->icons->len;
	double L = length(b), s = gCfg.iconSize, g, p, z, start0, extraBefore = 0, pos;

	/* icons that do not fit shrink, on this screen only */
	p = padding(s);
	if (n && n * (s + gapFor(s)) + 2 * p > L - 16) s = MAX(12, (L - 16 - 2 * p) / n - gapFor(s));
	b->icon = s;
	g = gapFor(s);
	p = padding(s);
	z = gCfg.style == STYLE_PANEL ? s : s * gCfg.zoomSize / (double)gCfg.iconSize;
	start0 = gCfg.style == STYLE_PANEL ? p : (L - (n * s + (n ? n - 1 : 0) * g)) / 2;

	for (guint i = 0; i < n; i++)
	{
		MuelleIcon* ic = b->icons->pdata[i];
		double a0 = start0 + i * (s + g);
		double grow = b->zoom * zoomScale(fabs(a0 + s / 2 - b->ptr) / (s + g));
		ic->size = s + (z - s) * grow;
		/* the part of the growth that lies before the pointer pushes the start back */
		extraBefore += (ic->size - s) * CLAMP((b->ptr - a0) / s, 0, 1);
	}
	pos = start0 - extraBefore;
	for (guint i = 0; i < n; i++)
	{
		MuelleIcon* ic = b->icons->pdata[i];
		ic->along = pos;
		pos += ic->size + g;
	}
	b->lo = n ? ((MuelleIcon*)b->icons->pdata[0])->along : L / 2;
	b->hi = n ? pos - g : L / 2;
}

static void barInputRect(MuelleBar* b, GdkRectangle* out);

static void barSizeAllocate(GtkWidget* w, int width, int height, int baseline)
{
	MuelleBar* b = MUELLE_BAR(w);
	double base = (gCfg.style == STYLE_PANEL ? 0 : EDGE_GAP) + padding(gCfg.iconSize);
	GdkRectangle in;

	(void)width; (void)height; (void)baseline;
	layout(b);
	for (guint i = 0; i < b->icons->len; i++)
	{
		MuelleIcon* ic = b->icons->pdata[i];
		double a = ic->along;
		graphene_rect_t r;
		if (b->dragging && ic == b->drag) a = along(b->dragX, b->dragY) - ic->size / 2;
		r = place(b, a, base + (padding(gCfg.iconSize) - padding(b->icon)), ic->size, ic->size);
		gtk_widget_size_allocate(GTK_WIDGET(ic), &(GtkAllocation){ (int)r.origin.x, (int)r.origin.y,
		                                                          (int)ceil(r.size.width), (int)ceil(r.size.height) }, -1);
	}
	if (b->popup) gtk_popover_present(GTK_POPOVER(b->popup));
	barInputRect(b, &in);
	dockSetInput(b->d, &in);
}

/* Where the dock takes the pointer: the bar (taller while icons grow), or a thin strip at the
 * screen edge while it is hidden. Everything else lets clicks through to the windows behind. */
static void barInputRect(MuelleBar* b, GdkRectangle* out)
{
	double L = length(b), lo, hi, depth;
	graphene_rect_t r;

	if (b->d->hide >= 1)
	{
		double c = b->d->hide * (barReserved() + 2);    /* undo the slide of place() */
		r = place(b, 0, c, L, 2);
	}
	else
	{
		if (gCfg.style == STYLE_PANEL) { lo = 0; hi = L; depth = background(gCfg.iconSize); }
		else
		{
			lo = b->lo - padding(b->icon);
			hi = b->hi + padding(b->icon);
			depth = b->inside || b->dragging ? barThickness() : EDGE_GAP + background(gCfg.iconSize);
			if (!b->icons->len) { lo = L / 2 - 30; hi = L / 2 + 30; }
		}
		r = place(b, lo, 0, hi - lo, depth);
	}
	*out = (GdkRectangle){ (int)floor(r.origin.x), (int)floor(r.origin.y), (int)ceil(r.size.width), (int)ceil(r.size.height) };
}

static GdkRGBA accentColour(void)
{
	unsigned c = gDark ? ACCENTS[gCfg.accent].bright : ACCENTS[gCfg.accent].deep;
	return (GdkRGBA){ ((c >> 16) & 0xFF) / 255.0, ((c >> 8) & 0xFF) / 255.0, (c & 0xFF) / 255.0, 1 };
}

static void barSnapshot(GtkWidget* w, GtkSnapshot* s)
{
	MuelleBar* b = MUELLE_BAR(w);
	double bg = background(gCfg.iconSize);
	GdkRGBA dot = accentColour();

	if (gCfg.style == STYLE_PANEL)
	{
		double a = gCfg.panelOpacity / 100.0;
		GdkRGBA c = gDark ? (GdkRGBA){ 0.12, 0.12, 0.13, a } : (GdkRGBA){ 0.95, 0.95, 0.96, a };
		graphene_rect_t r = place(b, 0, 0, length(b), bg);
		gtk_snapshot_append_color(s, &c, &r);
	}
	else if (gCfg.backdrop == BACKDROP_GLASS)
	{
		double p = padding(b->icon);
		graphene_rect_t r = place(b, b->lo - p, EDGE_GAP, (b->hi - b->lo) + 2 * p, bg);
		GskRoundedRect rr;
		GdkRGBA fill = gDark ? (GdkRGBA){ 0.11, 0.11, 0.12, 0.72 } : (GdkRGBA){ 0.97, 0.97, 0.98, 0.72 };
		GdkRGBA line = gDark ? (GdkRGBA){ 1, 1, 1, 0.14 } : (GdkRGBA){ 0, 0, 0, 0.12 };
		float bw[4] = { 1, 1, 1, 1 };
		GdkRGBA bc[4] = { line, line, line, line };

		if (!b->icons->len) r = place(b, length(b) / 2 - 30, EDGE_GAP, 60, bg);
		gsk_rounded_rect_init_from_rect(&rr, &r, 14);
		gtk_snapshot_push_rounded_clip(s, &rr);
		gtk_snapshot_append_color(s, &fill, &r);
		gtk_snapshot_pop(s);
		gtk_snapshot_append_border(s, &rr, bw, bc);
	}

	for (guint i = 0; i < b->icons->len; i++)
	{
		MuelleIcon* ic = b->icons->pdata[i];
		gtk_widget_snapshot_child(w, GTK_WIDGET(ic), s);
		if (ic->wins && ic->wins->len && !(b->dragging && ic == b->drag))
		{
			/* the dot of an open app, between the icon and the screen edge */
			double rad = MAX(2, gCfg.iconSize / 16.0);
			double c = (gCfg.style == STYLE_PANEL ? 0 : EDGE_GAP) + padding(gCfg.iconSize) / 2 - rad;
			graphene_rect_t r = place(b, ic->along + ic->size / 2 - rad, c, 2 * rad, 2 * rad);
			GskRoundedRect rr;
			gsk_rounded_rect_init_from_rect(&rr, &r, rad);
			gtk_snapshot_push_rounded_clip(s, &rr);
			gtk_snapshot_append_color(s, &dot, &r);
			gtk_snapshot_pop(s);
		}
	}
}

static void barDispose(GObject* o)
{
	MuelleBar* b = MUELLE_BAR(o);
	GtkWidget* child;
	if (b->tick) { gtk_widget_remove_tick_callback(GTK_WIDGET(b), b->tick); b->tick = 0; }
	b->popup = NULL;
	/* the icons and any popup still closing */
	while ((child = gtk_widget_get_first_child(GTK_WIDGET(b)))) gtk_widget_unparent(child);
	g_clear_pointer(&b->icons, g_ptr_array_unref);
	G_OBJECT_CLASS(muelle_bar_parent_class)->dispose(o);
}

static void muelle_bar_class_init(MuelleBarClass* k)
{
	G_OBJECT_CLASS(k)->dispose = barDispose;
	GTK_WIDGET_CLASS(k)->size_allocate = barSizeAllocate;
	GTK_WIDGET_CLASS(k)->snapshot = barSnapshot;
	gtk_widget_class_set_accessible_role(GTK_WIDGET_CLASS(k), GTK_ACCESSIBLE_ROLE_TOOLBAR);
}

static void muelle_bar_init(MuelleBar* b)
{
	b->icons = g_ptr_array_new();
}

/* ------------------------------------------------------------------ animation */

static gboolean bouncing(MuelleIcon* ic)
{
	if (!ic->bounceStart) return FALSE;
	/* it stops once the app shows a window, or after a while if it never does */
	if (ic->wins->len || g_get_monotonic_time() - ic->bounceStart > BOUNCE_US)
	{
		gint64 t = g_get_monotonic_time() - ic->bounceStart;
		double phase = fmod(t / (double)G_USEC_PER_SEC, BOUNCE_PERIOD);
		/* finish the bounce in the air rather than snapping down */
		if (phase < 0.05 || phase > BOUNCE_PERIOD - 0.05) { ic->bounceStart = 0; return FALSE; }
	}
	return TRUE;
}

static gboolean onTick(GtkWidget* w, GdkFrameClock* clock, gpointer data)
{
	MuelleBar* b = MUELLE_BAR(w);
	double target = b->inside && gCfg.style == STYLE_DOCK && !b->dragging && !b->popup ? 1 : 0;
	double step = frameSeconds(clock, &b->frame) / 0.15;     /* the zoom takes 150 ms at any frame rate */
	gboolean busy = FALSE;

	(void)data;
	if (b->zoom != target)
	{
		b->zoom = target > b->zoom ? MIN(target, b->zoom + step) : MAX(target, b->zoom - step);
		busy = TRUE;
	}
	for (guint i = 0; i < b->icons->len; i++)
		if (bouncing(b->icons->pdata[i])) { busy = TRUE; gtk_widget_queue_draw(b->icons->pdata[i]); }
	gtk_widget_queue_allocate(w);
	if (!busy) { b->tick = 0; return G_SOURCE_REMOVE; }
	return G_SOURCE_CONTINUE;
}

static void animate(MuelleBar* b)
{
	if (b->tick) return;
	b->frame = 0;
	b->tick = gtk_widget_add_tick_callback(GTK_WIDGET(b), onTick, NULL, NULL);
}

static void barUpdateZoom(MuelleBar* b, double pos, gboolean inside)
{
	b->ptr = pos;
	if (b->inside != inside) { b->inside = inside; dockHover(b->d, inside); }
	animate(b);
	gtk_widget_queue_allocate(GTK_WIDGET(b));
}

gboolean barMenuOpen(MuelleBar* b)
{
	return b->popup != NULL || b->dragging;
}

/* ------------------------------------------------------------------ contents */

/* What the bar should show, one entry per icon: what it stands for and its open windows. */
typedef struct {
	int kind;
	Item* item;                         /* as in MuelleIcon: owned for a running app */
	char* key;                          /* its path, or the class of a window without an entry */
	char* title;
	GArray* wins;
} Want;

static void wantFree(gpointer p)
{
	Want* w = p;
	if (w->kind == KIND_RUNNING && w->item) itemFree(w->item);
	if (w->wins) g_array_unref(w->wins);
	g_free(w->key);
	g_free(w->title);
	g_free(w);
}

static Want* wantNew(GPtrArray* wants, int kind, Item* item, const char* key)
{
	Want* w = g_new0(Want, 1);
	w->kind = kind;
	w->item = item;
	w->key = g_strdup(key);
	w->wins = g_array_new(FALSE, FALSE, sizeof(guint64));
	g_ptr_array_add(wants, w);
	return w;
}

/* The windows of an icon; for a stack, the windows of its shortcuts (for its dot). */
static void collectWins(Item* it, GArray* out, GHashTable* taken)
{
	GPtrArray* all = winsAll();
	if (itemIsStack(it))
	{
		for (guint i = 0; i < it->stack->len; i++) collectWins(it->stack->pdata[i], out, taken);
		return;
	}
	for (guint i = 0; all && i < all->len; i++)
	{
		Win* w = all->pdata[i];
		if (itemMatchesApp(it, w->appId, w->instance, w->exe))
		{
			g_array_append_val(out, w->id);
			if (taken) g_hash_table_add(taken, w);
		}
	}
}

/* Those of an icon's windows that are still open: one may have closed since the icon was drawn,
 * or while its menu was open. */
static GPtrArray* openWindows(const GArray* ids)
{
	GPtrArray* out = g_ptr_array_new();
	for (guint i = 0; i < ids->len; i++)
	{
		Win* w = winFind(g_array_index(ids, guint64, i));
		if (w) g_ptr_array_add(out, w);
	}
	return out;
}

static gboolean hasApp(const Item* it)
{
	GAppInfo* a = it ? itemAppInfo(it) : NULL;
	if (a) g_object_unref(a);
	return a != NULL;
}

/* Open apps that are not in the dock, one icon per app, at its end. */
static void wantRunning(GPtrArray* wants, GHashTable* taken)
{
	GPtrArray* all = winsAll();
	GHashTable* byKey = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);

	for (guint i = 0; all && i < all->len; i++)
	{
		Win* w = all->pdata[i];
		Item* it;
		char* key;
		Want* app;

		if (g_hash_table_contains(taken, w)) continue;
		it = itemForWindow(w->appId, w->instance, w->exe);
		key = it ? g_strdup(it->path) : g_strdup_printf("class:%s", w->appId ? w->appId : w->title);
		if ((app = g_hash_table_lookup(byKey, key)))
		{
			g_array_append_val(app->wins, w->id);
			if (it) itemFree(it);
			g_free(key);
			continue;
		}
		/* without an entry: the program's own file, so it can still be pinned */
		if (!it && w->exe) { it = itemNew("", w->exe, NULL); }
		app = wantNew(wants, KIND_RUNNING, it, key);
		if (!hasApp(it)) app->title = g_strdup(w->title && *w->title ? w->title : w->appId);
		g_array_append_val(app->wins, w->id);
		g_hash_table_insert(byKey, key, app);
	}
	g_hash_table_unref(byKey);
}

static GPtrArray* wantedIcons(MuelleBar* b)
{
	GPtrArray* wants = g_ptr_array_new_with_free_func(wantFree);
	GHashTable* taken = g_hash_table_new(NULL, NULL);

	for (guint i = 0; i < b->d->items->len; i++)
	{
		Item* it = b->d->items->pdata[i];
		collectWins(it, wantNew(wants, itemIsStack(it) ? KIND_STACK : KIND_APP, it, it->path)->wins, taken);
	}
	if (gCfg.showRunning) wantRunning(wants, taken);
	if (!wants->len) wantNew(wants, KIND_ADD, NULL, "");
	g_hash_table_unref(taken);
	return wants;
}

/* The icon of an entry, which it empties. */
static void addIcon(MuelleBar* b, Want* w, GHashTable* bounce)
{
	MuelleIcon* ic = g_object_new(MUELLE_TYPE_ICON, NULL);
	const gint64* start;

	ic->kind = w->kind;
	ic->item = g_steal_pointer(&w->item);
	ic->key = g_steal_pointer(&w->key);
	ic->title = g_steal_pointer(&w->title);
	ic->wins = g_steal_pointer(&w->wins);
	if (ic->kind == KIND_APP && (start = g_hash_table_lookup(bounce, ic->key))) ic->bounceStart = *start;
	gtk_widget_set_parent(GTK_WIDGET(ic), GTK_WIDGET(b));
	g_ptr_array_add(b->icons, ic);
	iconLoad(ic);
	iconDescribe(ic);
}

/* Every icon made again. */
static void putIcons(MuelleBar* b, GPtrArray* wants)
{
	GHashTable* bounce = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);

	/* the icons are about to go: a drag in progress must not keep (and later put back) one */
	b->drag = NULL;
	b->dragging = FALSE;

	/* an icon that is bouncing goes on from where it was, so the limit of its bounce still counts
	 * from the start. Its item may have been removed from the dock and freed: only the key is read */
	for (guint i = 0; i < b->icons->len; i++)
	{
		MuelleIcon* ic = b->icons->pdata[i];
		if (ic->bounceStart && ic->key)
			g_hash_table_insert(bounce, g_strdup(ic->key), g_memdup2(&ic->bounceStart, sizeof ic->bounceStart));
		gtk_widget_unparent(GTK_WIDGET(ic));
	}
	g_ptr_array_set_size(b->icons, 0);
	if (b->popup) { gtk_popover_popdown(GTK_POPOVER(b->popup)); }

	for (guint i = 0; i < wants->len; i++) addIcon(b, wants->pdata[i], bounce);
	gtk_accessible_update_property(GTK_ACCESSIBLE(b), GTK_ACCESSIBLE_PROPERTY_LABEL, "Muelle", -1);
	g_hash_table_unref(bounce);
	animate(b);
	gtk_widget_queue_allocate(GTK_WIDGET(b));
}

void barRebuild(MuelleBar* b)
{
	GPtrArray* wants = wantedIcons(b);
	putIcons(b, wants);
	g_ptr_array_unref(wants);
}

/* Whether the bar already has the icons it should, in their order: only their windows differ. */
static gboolean sameIcons(MuelleBar* b, GPtrArray* wants)
{
	if (wants->len != b->icons->len) return FALSE;
	for (guint i = 0; i < wants->len; i++)
	{
		MuelleIcon* ic = b->icons->pdata[i];
		Want* w = wants->pdata[i];
		if (ic->kind != w->kind || g_strcmp0(ic->key, w->key) || g_strcmp0(ic->title, w->title)) return FALSE;
		if (w->kind != KIND_RUNNING && ic->item != w->item) return FALSE;
	}
	return TRUE;
}

/* The icons changed (added, removed, renamed, a new theme or language): all are made again, but
 * not under an open menu or a drag, which hold icons: once they end. */
void barRefresh(MuelleBar* b)
{
	if (b->dragging || b->popup) { b->stale = b->changed = TRUE; return; }
	b->stale = b->changed = FALSE;
	barRebuild(b);
}

/* Windows opened, closed or changed, which happens all the time: the icons that stay are kept, and
 * only their windows and dots follow. */
void barRefreshRunning(MuelleBar* b)
{
	GPtrArray* wants;

	if (b->dragging || b->popup) { b->stale = TRUE; return; }
	b->stale = FALSE;
	wants = wantedIcons(b);
	if (!sameIcons(b, wants)) putIcons(b, wants);
	else
		for (guint i = 0; i < wants->len; i++)
		{
			MuelleIcon* ic = b->icons->pdata[i];
			Want* w = wants->pdata[i];
			gboolean dot = ic->wins->len > 0;
			GArray* old = ic->wins;

			ic->wins = w->wins;
			w->wins = old;
			if (dot == (ic->wins->len > 0)) continue;
			iconDescribe(ic);
			gtk_widget_queue_draw(GTK_WIDGET(b));
		}
	g_ptr_array_unref(wants);
}

/* ------------------------------------------------------------------ clicks */

/* The icon at a point, by the layout for the pointer where it is now: the icons on screen may
 * still show the frame before, when the pointer jumped. */
static MuelleIcon* iconAt(MuelleBar* b, double x, double y)
{
	double a = along(x, y), c = across(b, x, y);

	if (c < 0 || c > barThickness()) return NULL;
	b->ptr = a;
	layout(b);
	for (guint i = 0; i < b->icons->len; i++)
	{
		MuelleIcon* ic = b->icons->pdata[i];
		if (a >= ic->along && a < ic->along + ic->size) return ic;
	}
	return NULL;
}

static void launch(MuelleBar* b, MuelleIcon* ic, Item* it)
{
	GError* err = NULL;
	if (!itemLaunch(it, &err))
	{
		char* name = itemName(it);
		char* msg = TR(S_COULD_NOT_OPEN, name, err ? err->message : "");
		showMessage(NULL, msg);
		g_free(msg);
		g_free(name);
		g_clear_error(&err);
		return;
	}
	if (ic && !ic->wins->len) { ic->bounceStart = g_get_monotonic_time(); animate(b); }
}

/* A click on an app: open it, bring its window, show the next of its windows, or minimise the
 * only window when it is already in front. */
static void activateApp(MuelleBar* b, MuelleIcon* ic, Item* it, const GArray* ids, gboolean newWindow)
{
	GPtrArray* wins = openWindows(ids);

	if (!wins->len || newWindow) { if (it) launch(b, ic, it); }
	else if (wins->len == 1)
	{
		Win* w = wins->pdata[0];
		if (w->active && !w->minimized) winMinimize(w);
		else winActivate(w);
	}
	else
	{
		for (guint i = 0; i < wins->len; i++)
			if (((Win*)wins->pdata[i])->active) { ic->cycle = i + 1; break; }
		winActivate(wins->pdata[ic->cycle % wins->len]);
		ic->cycle++;
	}
	g_ptr_array_unref(wins);
}

static void openStack(MuelleBar* b, MuelleIcon* ic);
static void openMenu(MuelleBar* b, MuelleIcon* ic, double x, double y);

static void onClick(GtkGestureClick* g, int n, double x, double y, MuelleBar* b)
{
	guint button = gtk_gesture_single_get_current_button(GTK_GESTURE_SINGLE(g));
	GdkModifierType mods = gtk_event_controller_get_current_event_state(GTK_EVENT_CONTROLLER(g));
	MuelleIcon* ic = iconAt(b, x, y);

	(void)n;
	if (b->dragging) return;
	if (button == GDK_BUTTON_SECONDARY) { openMenu(b, ic, x, y); return; }
	if (!ic) return;
	if (ic->kind == KIND_ADD) { if (!gCfg.lock) chooseApps(NULL, addChosen, b->d->items); return; }
	if (ic->kind == KIND_STACK) { if (button == GDK_BUTTON_PRIMARY) openStack(b, ic); return; }
	activateApp(b, ic, ic->item, ic->wins, button == GDK_BUTTON_MIDDLE || (mods & GDK_SHIFT_MASK));
}

/* ------------------------------------------------------------------ dragging */

static void onDragBegin(GtkGestureDrag* g, double x, double y, MuelleBar* b)
{
	(void)g;
	b->drag = iconAt(b, x, y);
	b->startX = b->dragX = x;
	b->startY = b->dragY = y;
}

static gboolean pinned(const MuelleIcon* ic)
{
	return ic->kind == KIND_APP || ic->kind == KIND_STACK;
}

/* How many icons lie before a point along the bar, the one being dragged apart: all of them, or
 * only the pinned ones (then it is a position in the dock's list). */
static guint iconsBefore(MuelleBar* b, double a, gboolean onlyPinned)
{
	guint at = 0;
	for (guint i = 0; i < b->icons->len; i++)
	{
		MuelleIcon* ic = b->icons->pdata[i];
		if (ic == b->drag || (onlyPinned && !pinned(ic))) continue;
		if (a > ic->along + ic->size / 2) at++;
	}
	return at;
}

static void onDragUpdate(GtkGestureDrag* g, double dx, double dy, MuelleBar* b)
{
	(void)g;
	b->dragX = b->startX + dx;
	b->dragY = b->startY + dy;
	if (!b->dragging)
	{
		if (!b->drag || b->drag->kind == KIND_ADD || gCfg.lock || hypot(dx, dy) < 8) return;
		b->dragging = TRUE;
		gtk_gesture_set_state(GTK_GESTURE(g), GTK_EVENT_SEQUENCE_CLAIMED);
	}
	/* the others make room as it passes them */
	g_ptr_array_remove(b->icons, b->drag);
	g_ptr_array_insert(b->icons, iconsBefore(b, along(b->dragX, b->dragY), FALSE), b->drag);
	gtk_widget_queue_allocate(GTK_WIDGET(b));
}

/* The order on screen becomes the order of the dock: a running app dropped among the pinned
 * ones, or right after the last of them, becomes pinned; dropped out of the dock, a pinned icon
 * leaves it. */
static void onDragEnd(GtkGestureDrag* g, double dx, double dy, MuelleBar* b)
{
	MuelleIcon* ic = b->drag;
	gboolean out;
	guint pinnedBefore = 0, runningBefore = 0;

	(void)g; (void)dx; (void)dy;
	b->drag = NULL;
	if (!b->dragging) return;
	b->dragging = FALSE;
	out = across(b, b->dragX, b->dragY) > barThickness() + 24 || across(b, b->dragX, b->dragY) < -24;
	if (out && ic->kind != KIND_RUNNING) g_ptr_array_remove(b->d->items, ic->item);
	else if (!out && ic->kind == KIND_RUNNING)
	{
		/* with no other running app before it, it is among the pinned ones or right after them: it is kept */
		for (guint i = 0; i < b->icons->len && b->icons->pdata[i] != ic; i++)
		{
			if (pinned(b->icons->pdata[i])) pinnedBefore++;
			else if (((MuelleIcon*)b->icons->pdata[i])->kind == KIND_RUNNING) runningBefore++;
		}
		if (ic->item && !runningBefore && pinnedBefore <= b->d->items->len) itemsAdd(b->d->items, itemCopy(ic->item), pinnedBefore);
	}
	else if (!out)
	{
		/* the pinned icons are the dock's list, one for one: they take their order on screen */
		guint k = 0;
		for (guint i = 0; i < b->icons->len; i++)
		{
			MuelleIcon* o = b->icons->pdata[i];
			if (pinned(o)) b->d->items->pdata[k++] = o->item;
		}
	}
	configChanged();
}

static void refreshLater(gpointer data);

/* The drag was interrupted (another program took the pointer, the screen was locked): nothing was
 * dropped, so the icons go back to their order. GTK ends a cancelled gesture right after this, and
 * onDragEnd() then has nothing to do. */
static void onDragCancel(GtkGesture* g, GdkEventSequence* s, MuelleBar* b)
{
	(void)g; (void)s;
	b->drag = NULL;
	if (!b->dragging || !b->icons) return;
	b->dragging = FALSE;
	b->stale = b->changed = TRUE;
	g_idle_add_once(refreshLater, g_object_ref(b));
}

/* ------------------------------------------------------------------ dropping files */

static gboolean onDrop(GtkDropTarget* t, const GValue* value, double x, double y, MuelleBar* b)
{
	GSList* files;
	guint at = iconsBefore(b, along(x, y), TRUE);

	(void)t;
	if (gCfg.lock || !G_VALUE_HOLDS(value, GDK_TYPE_FILE_LIST)) return FALSE;
	files = gdk_file_list_get_files(g_value_get_boxed(value));
	for (GSList* l = files; l; l = l->next)
	{
		Item* it = itemForFile(l->data);
		if (it && itemsAdd(b->d->items, it, at)) at++;
	}
	g_slist_free(files);
	configChanged();
	return TRUE;
}

/* ------------------------------------------------------------------ pointer */

static void onMotion(GtkEventControllerMotion* m, double x, double y, MuelleBar* b)
{
	(void)m;
	barUpdateZoom(b, along(x, y), TRUE);
}

static void onLeave(GtkEventControllerMotion* m, MuelleBar* b)
{
	(void)m;
	barUpdateZoom(b, b->ptr, FALSE);
}

GtkWidget* barNew(Dock* d)
{
	MuelleBar* b = g_object_new(MUELLE_TYPE_BAR, NULL);
	GtkGesture* click = gtk_gesture_click_new();
	GtkGesture* drag = gtk_gesture_drag_new();
	GtkEventController* motion = gtk_event_controller_motion_new();
	GtkDropTarget* drop = gtk_drop_target_new(GDK_TYPE_FILE_LIST, GDK_ACTION_COPY);

	b->d = d;
	gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(click), 0);
	g_signal_connect(click, "released", G_CALLBACK(onClick), b);
	gtk_widget_add_controller(GTK_WIDGET(b), GTK_EVENT_CONTROLLER(click));
	g_signal_connect(drag, "drag-begin", G_CALLBACK(onDragBegin), b);
	g_signal_connect(drag, "drag-update", G_CALLBACK(onDragUpdate), b);
	g_signal_connect(drag, "drag-end", G_CALLBACK(onDragEnd), b);
	g_signal_connect(drag, "cancel", G_CALLBACK(onDragCancel), b);
	gtk_widget_add_controller(GTK_WIDGET(b), GTK_EVENT_CONTROLLER(drag));
	g_signal_connect(motion, "enter", G_CALLBACK(onMotion), b);
	g_signal_connect(motion, "motion", G_CALLBACK(onMotion), b);
	g_signal_connect(motion, "leave", G_CALLBACK(onLeave), b);
	gtk_widget_add_controller(GTK_WIDGET(b), motion);
	g_signal_connect(drop, "drop", G_CALLBACK(onDrop), b);
	gtk_widget_add_controller(GTK_WIDGET(b), GTK_EVENT_CONTROLLER(drop));
	gtk_widget_set_hexpand(GTK_WIDGET(b), TRUE);
	gtk_widget_set_vexpand(GTK_WIDGET(b), TRUE);
	return GTK_WIDGET(b);
}

/* ================================================================== popups */

static void dropPopup(gpointer data)
{
	GtkWidget* pop = data;
	if (gtk_widget_get_parent(pop)) gtk_widget_unparent(pop);
	g_object_unref(pop);
}

/* What had to wait for a menu or a drag, done later, holding the bar so that it cannot go away
 * before. */
static void refreshLater(gpointer data)
{
	MuelleBar* b = data;
	if (b->icons && b->changed) barRefresh(b);
	else if (b->icons) barRefreshRunning(b);
	g_object_unref(b);
}

static void popupClosed(GtkPopover* p, MuelleBar* b)
{
	/* unparented after the menu has run its action */
	g_idle_add_once(dropPopup, g_object_ref(p));
	if (b->popup == GTK_WIDGET(p)) b->popup = NULL;
	dockFocus(b->d, FALSE);
	dockHover(b->d, b->inside);
	if (b->stale) g_idle_add_once(refreshLater, g_object_ref(b));
}

static gboolean popupNow(gpointer data)
{
	GtkWidget* pop = data;
	if (gtk_widget_get_parent(pop)) gtk_popover_popup(GTK_POPOVER(pop));
	g_object_unref(pop);
	return G_SOURCE_REMOVE;
}

static void showPopup(MuelleBar* b, GtkWidget* pop, double x, double y)
{
	static const GtkPositionType SIDE[] = { GTK_POS_RIGHT, GTK_POS_LEFT, GTK_POS_BOTTOM, GTK_POS_TOP };
	if (b->popup) gtk_popover_popdown(GTK_POPOVER(b->popup));
	b->popup = pop;
	gtk_widget_set_parent(pop, GTK_WIDGET(b));
	gtk_popover_set_pointing_to(GTK_POPOVER(pop), &(GdkRectangle){ (int)x, (int)y, 1, 1 });
	gtk_popover_set_position(GTK_POPOVER(pop), SIDE[gCfg.edge]);
	g_signal_connect(pop, "closed", G_CALLBACK(popupClosed), b);
	/* a menu needs the keyboard and a pointer grab: the dock takes the focus while it is open,
	 * and the popup opens once the window manager has given it */
	dockFocus(b->d, TRUE);
	g_timeout_add(80, popupNow, g_object_ref(pop));
}

static void iconCentre(MuelleBar* b, MuelleIcon* ic, double* x, double* y)
{
	graphene_rect_t r;
	if (!gtk_widget_compute_bounds(GTK_WIDGET(ic), GTK_WIDGET(b), &r)) { *x = *y = 0; return; }
	*x = r.origin.x + r.size.width / 2;
	*y = r.origin.y + r.size.height / 2;
}

/* ------------------------------------------------------------------ a stack, unfolded */

typedef struct { MuelleBar* b; MuelleIcon* ic; Item* it; } StackPick;

static void onStackPick(GtkButton* btn, StackPick* sp)
{
	GArray* wins = g_array_new(FALSE, FALSE, sizeof(guint64));
	MuelleBar* b = sp->b;

	(void)btn;
	collectWins(sp->it, wins, NULL);
	if (b->popup) gtk_popover_popdown(GTK_POPOVER(b->popup));
	activateApp(b, sp->ic, sp->it, wins, FALSE);
	g_array_unref(wins);
}

static void onStackEdit(GtkButton* btn, StackPick* sp)
{
	(void)btn;
	if (sp->b->popup) gtk_popover_popdown(GTK_POPOVER(sp->b->popup));
	stackEditorOpen(sp->b->d->items, sp->ic->item, FALSE, -1);
}

static void openStack(MuelleBar* b, MuelleIcon* ic)
{
	GtkWidget* pop = gtk_popover_new();
	GtkWidget* box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
	GtkWidget* grid = gtk_flow_box_new();
	GPtrArray* stack = ic->item->stack;
	GtkWidget* edit;
	StackPick* editPick = g_new0(StackPick, 1);
	int perLine = stack->len > 9 ? 4 : 3;
	double x, y;

	gtk_widget_add_css_class(pop, "muelle-stack");
	gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(grid), GTK_SELECTION_NONE);
	gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(grid), perLine);
	gtk_flow_box_set_homogeneous(GTK_FLOW_BOX(grid), TRUE);
	if (!stack->len) gtk_box_append(GTK_BOX(box), gtk_label_new(T(S_STACK_EMPTY)));
	for (guint i = 0; i < stack->len; i++)
	{
		Item* it = stack->pdata[i];
		StackPick* sp = g_new0(StackPick, 1);
		GtkWidget* btn = gtk_button_new();
		GtkWidget* v = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
		char* name = itemName(it);
		GtkWidget* label = gtk_label_new(name);

		gtk_label_set_ellipsize(GTK_LABEL(label), PANGO_ELLIPSIZE_END);
		gtk_label_set_max_width_chars(GTK_LABEL(label), 12);
		gtk_box_append(GTK_BOX(v), itemImage(it, 48));
		gtk_box_append(GTK_BOX(v), label);
		gtk_button_set_child(GTK_BUTTON(btn), v);
		gtk_widget_add_css_class(btn, "flat");
		sp->b = b; sp->ic = ic; sp->it = it;
		g_signal_connect_data(btn, "clicked", G_CALLBACK(onStackPick), sp, (GClosureNotify)(void (*)(void))g_free, 0);
		gtk_flow_box_append(GTK_FLOW_BOX(grid), btn);
		g_free(name);
	}
	if (stack->len)
	{
		/* a stack taller than the screen scrolls (a row of icons with their names takes about 100 px) */
		GdkRectangle screen;
		int rows = (stack->len + perLine - 1) / perLine, most;
		gdk_monitor_get_geometry(b->d->mon, &screen);
		most = MAX(200, screen.height * 2 / 3);
		if (rows * 100 > most)
		{
			GtkWidget* scroll = gtk_scrolled_window_new();
			gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
			gtk_scrolled_window_set_min_content_height(GTK_SCROLLED_WINDOW(scroll), most);
			gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), grid);
			grid = scroll;
		}
		gtk_box_append(GTK_BOX(box), grid);
	}
	else g_object_unref(g_object_ref_sink(grid));
	edit = gtk_button_new_with_label(T(S_EDIT_STACK));
	gtk_widget_add_css_class(edit, "flat");
	gtk_widget_set_sensitive(edit, !gCfg.lock);
	if (gCfg.lock) gtk_widget_set_tooltip_text(edit, T(S_DOCK_LOCKED));
	editPick->b = b; editPick->ic = ic;
	g_signal_connect_data(edit, "clicked", G_CALLBACK(onStackEdit), editPick, (GClosureNotify)(void (*)(void))g_free, 0);
	gtk_box_append(GTK_BOX(box), edit);
	gtk_popover_set_child(GTK_POPOVER(pop), box);
	iconCentre(b, ic, &x, &y);
	showPopup(b, pop, x, y);
}

/* ------------------------------------------------------------------ menus */

/* What an open menu is about: the icon (NULL for an empty part of the dock) and the place among
 * the pinned icons where it was opened. */
typedef struct { MuelleBar* b; MuelleIcon* ic; int at; } Ctx;

static void showInFolder(const char* path)
{
	GDBusConnection* bus = g_bus_get_sync(G_BUS_TYPE_SESSION, NULL, NULL);
	char* uri = g_filename_to_uri(path, NULL, NULL);
	const char* uris[] = { uri, NULL };
	GVariant* r = NULL;

	/* the file manager shows the file selected; without that service, its folder opens */
	if (bus && uri)
		r = g_dbus_connection_call_sync(bus, "org.freedesktop.FileManager1", "/org/freedesktop/FileManager1",
		                                "org.freedesktop.FileManager1", "ShowItems", g_variant_new("(^ass)", uris, ""),
		                                NULL, G_DBUS_CALL_FLAGS_NONE, 3000, NULL, NULL);
	if (r) g_variant_unref(r);
	else
	{
		char* dir = g_path_get_dirname(path);
		char* duri = g_filename_to_uri(dir, NULL, NULL);
		openUri(duri);
		g_free(duri);
		g_free(dir);
	}
	g_free(uri);
	if (bus) g_object_unref(bus);
}

static void aOpen(GSimpleAction* a, GVariant* p, gpointer data)
{
	Ctx* c = data;
	(void)a; (void)p;
	launch(c->b, c->ic, c->ic->item);
}

static void aRename(GSimpleAction* a, GVariant* p, gpointer data)
{
	Ctx* c = data;
	(void)a; (void)p;
	renameOpen(NULL, c->ic->item);
}

static void aUnpin(GSimpleAction* a, GVariant* p, gpointer data)
{
	Ctx* c = data;
	(void)a; (void)p;
	g_ptr_array_remove(c->b->d->items, c->ic->item);
	configChanged();
}

static void aPin(GSimpleAction* a, GVariant* p, gpointer data)
{
	Ctx* c = data;
	(void)a; (void)p;
	if (c->ic->item) itemsAdd(c->b->d->items, itemCopy(c->ic->item), -1);
	configChanged();
}

static void aLocation(GSimpleAction* a, GVariant* p, gpointer data)
{
	Ctx* c = data;
	char* where = itemLocation(c->ic->item);
	(void)a; (void)p;
	if (where) showInFolder(where);
	g_free(where);
}

static void aToStack(GSimpleAction* a, GVariant* p, gpointer data)
{
	Ctx* c = data;
	GPtrArray* items = c->b->d->items;
	int at = g_variant_get_int32(p);
	Item* stack = at >= 0 && at < (int)items->len ? items->pdata[at] : NULL;
	Item* it = c->ic->item;

	(void)a;
	/* the list may have changed since the menu opened */
	if (!stack || !itemIsStack(stack) || !g_ptr_array_find(items, it, NULL)) return;
	itemsAdd(stack->stack, itemCopy(it), -1);
	stackEditorAdd(stack, it);
	g_ptr_array_remove(items, it);
	configChanged();
}

static void aOpenStack(GSimpleAction* a, GVariant* p, gpointer data)
{
	Ctx* c = data;
	(void)a; (void)p;
	openStack(c->b, c->ic);
}

static void aEditStack(GSimpleAction* a, GVariant* p, gpointer data)
{
	Ctx* c = data;
	(void)a; (void)p;
	stackEditorOpen(c->b->d->items, c->ic->item, FALSE, -1);
}

static void aLock(GSimpleAction* a, GVariant* p, gpointer data)
{
	(void)a; (void)p; (void)data;
	gCfg.lock = !gCfg.lock;
	lockChanged();
}

static void aSettings(GSimpleAction* a, GVariant* p, gpointer data)
{
	(void)a; (void)p; (void)data;
	settingsOpen();
}

static void aQuit(GSimpleAction* a, GVariant* p, gpointer data)
{
	(void)a; (void)p; (void)data;
	quitMuelle();
}

static void aEndTask(GSimpleAction* a, GVariant* p, gpointer data)
{
	Ctx* c = data;
	GPtrArray* wins = openWindows(c->ic->wins);

	(void)a; (void)p;
	for (guint i = 0; i < wins->len; i++) winKill(wins->pdata[i]);
	g_ptr_array_unref(wins);
}

static void aAddApp(GSimpleAction* a, GVariant* p, gpointer data)
{
	Ctx* c = data;
	(void)a; (void)p;
	chooseApps(NULL, addChosen, c->b->d->items);
}

static void aNewStack(GSimpleAction* a, GVariant* p, gpointer data)
{
	Ctx* c = data;
	(void)a; (void)p;
	stackEditorOpen(c->b->d->items, NULL, TRUE, c->at);
}

static const GActionEntry ACTIONS[] = {
	{ "open", aOpen, NULL, NULL, NULL, { 0 } },
	{ "rename", aRename, NULL, NULL, NULL, { 0 } },
	{ "unpin", aUnpin, NULL, NULL, NULL, { 0 } },
	{ "pin", aPin, NULL, NULL, NULL, { 0 } },
	{ "location", aLocation, NULL, NULL, NULL, { 0 } },
	{ "tostack", aToStack, "i", NULL, NULL, { 0 } },
	{ "openstack", aOpenStack, NULL, NULL, NULL, { 0 } },
	{ "editstack", aEditStack, NULL, NULL, NULL, { 0 } },
	{ "lock", aLock, NULL, "false", NULL, { 0 } },
	{ "settings", aSettings, NULL, NULL, NULL, { 0 } },
	{ "quit", aQuit, NULL, NULL, NULL, { 0 } },
	{ "endtask", aEndTask, NULL, NULL, NULL, { 0 } },
	{ "addapp", aAddApp, NULL, NULL, NULL, { 0 } },
	{ "newstack", aNewStack, NULL, NULL, NULL, { 0 } },
};

/* The lines that would change the icons are dimmed while the dock is locked. */
static const char* const CHANGES[] = { "rename", "unpin", "pin", "tostack", "editstack", "addapp", "newstack", NULL };

static void openMenu(MuelleBar* b, MuelleIcon* ic, double x, double y)
{
	GMenu* menu = g_menu_new();
	GMenu* top = g_menu_new();
	GMenu* dock = g_menu_new();
	GSimpleActionGroup* group = g_simple_action_group_new();
	Ctx* c = g_new0(Ctx, 1);
	GtkWidget* pop;
	gboolean hasStacks = FALSE;

	c->b = b;
	c->ic = ic && ic->kind != KIND_ADD ? ic : NULL;
	c->at = iconsBefore(b, along(x, y), TRUE);
	g_action_map_add_action_entries(G_ACTION_MAP(group), ACTIONS, G_N_ELEMENTS(ACTIONS), c);
	g_simple_action_set_state(G_SIMPLE_ACTION(g_action_map_lookup_action(G_ACTION_MAP(group), "lock")),
	                          g_variant_new_boolean(gCfg.lock));
	for (int i = 0; CHANGES[i]; i++)
		g_simple_action_set_enabled(G_SIMPLE_ACTION(g_action_map_lookup_action(G_ACTION_MAP(group), CHANGES[i])), !gCfg.lock);

	if (c->ic)
	{
		char* name = iconName(ic);
		GMenu* more = g_menu_new();
		gboolean running = ic->wins->len > 0;

		for (guint i = 0; i < b->d->items->len; i++)
			if (itemIsStack(b->d->items->pdata[i])) hasStacks = TRUE;
		if (ic->kind == KIND_STACK)
		{
			g_menu_append(top, T(S_OPEN_THE_STACK), "m.openstack");
			g_menu_append(top, T(S_EDIT_STACK), "m.editstack");
			g_menu_append(top, T(S_UNPIN), "m.unpin");
		}
		else
		{
			if (hasApp(ic->item))
				g_menu_append(top, running ? T(S_OPEN_ANOTHER_WINDOW) : T(S_OPEN), "m.open");
			if (ic->kind == KIND_APP)
			{
				g_menu_append(top, T(S_RENAME), "m.rename");
				g_menu_append(top, T(S_UNPIN), "m.unpin");
			}
			else if (ic->item) g_menu_append(top, T(S_PIN), "m.pin");
			if (ic->item) g_menu_append(more, T(S_OPEN_FILE_LOCATION), "m.location");
			if (ic->kind == KIND_APP && hasStacks)
			{
				GMenu* stacks = g_menu_new();
				for (guint i = 0; i < b->d->items->len; i++)
				{
					Item* st = b->d->items->pdata[i];
					char* sn;
					GMenuItem* mi;
					if (!itemIsStack(st)) continue;
					sn = itemName(st);
					mi = g_menu_item_new(sn, NULL);
					g_menu_item_set_action_and_target_value(mi, "m.tostack", g_variant_new_int32(i));
					g_menu_append_item(stacks, mi);
					g_object_unref(mi);
					g_free(sn);
				}
				g_menu_append_submenu(more, T(S_MOVE_TO_STACK), G_MENU_MODEL(stacks));
				g_object_unref(stacks);
			}
			if (g_menu_model_get_n_items(G_MENU_MODEL(more))) g_menu_append_submenu(top, T(S_MORE), G_MENU_MODEL(more));
		}
		g_menu_append_section(menu, name, G_MENU_MODEL(top));
		g_object_unref(more);
		g_free(name);
	}
	else
	{
		g_menu_append(top, T(S_ADD_APPLICATION), "m.addapp");
		g_menu_append(top, T(S_NEW_STACK), "m.newstack");
		g_menu_append_section(menu, NULL, G_MENU_MODEL(top));
	}
	g_menu_append(dock, T(S_LOCK_DOCK), "m.lock");
	g_menu_append(dock, T(S_SETTINGS_DOTS), "m.settings");
	g_menu_append(dock, T(S_QUIT_MUELLE), "m.quit");
	g_menu_append_section(menu, NULL, G_MENU_MODEL(dock));
	if (c->ic && ic->wins->len)
	{
		/* apart, at the end: it closes the app without asking */
		GMenu* end = g_menu_new();
		g_menu_append(end, T(S_END_TASK), "m.endtask");
		g_menu_append_section(menu, NULL, G_MENU_MODEL(end));
		g_object_unref(end);
	}

	pop = gtk_popover_menu_new_from_model(G_MENU_MODEL(menu));
	gtk_widget_insert_action_group(pop, "m", G_ACTION_GROUP(group));
	g_object_set_data_full(G_OBJECT(pop), "ctx", c, g_free);
	if (c->ic) iconCentre(b, ic, &x, &y);
	showPopup(b, pop, x, y);
	g_object_unref(group);
	g_object_unref(menu);
	g_object_unref(top);
	g_object_unref(dock);
}
