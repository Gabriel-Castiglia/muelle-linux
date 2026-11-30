/**
  settings.c
  Muelle for Linux: a dock, floating like the Mac's or fixed like Ubuntu's.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: November 30, 2026
  SPDX-License-Identifier: GPL-2.0-only

  The settings window: style, location, behaviour, appearance, icons, language and the list of
  the dock's applications. Every change applies at once. Options that do not apply to the chosen
  style are dimmed, and with "Lock dock" on so are the buttons that would change the icons.
**/

#include "muelle.h"

enum { APPLY_SAVE, APPLY_REFRESH, APPLY_REBUILD, APPLY_THEME };

static struct {
	GtkWindow* win;
	GtkWidget* scroll;
	GtkWidget *zoomLabel, *sizeLabel, *reserve, *screens, *perMonitor;
	GtkWidget *opacityRow, *zoomRow, *backdropRow;   /* dimmed whole, label included */
	GtkWidget *lockCheck, *list, *iconsOf, *iconsOfRow;
	GtkWidget* changers[6];             /* Add, New stack, Edit stack, Remove, Move up, Move down */
	GPtrArray* items;                   /* the list shown: the common icons or a screen's own */
	guint rebuild;
	gboolean quiet;                     /* setting widgets from the settings, not from the user */
} S;

/* ------------------------------------------------------------------ applying */

static gboolean rebuildNow(gpointer data)
{
	(void)data;
	S.rebuild = 0;
	docksRebuild();
	return G_SOURCE_REMOVE;
}

static void dimByStyle(void)
{
	gboolean dock = gCfg.style == STYLE_DOCK;
	if (!S.win) return;
	gtk_widget_set_sensitive(S.opacityRow, !dock);
	gtk_widget_set_sensitive(S.zoomRow, dock);
	gtk_widget_set_sensitive(S.backdropRow, dock);
	gtk_widget_set_sensitive(S.reserve, !gCfg.autoHide);
	gtk_widget_set_sensitive(S.screens, !gCfg.allMonitors && *gCfg.monitor);
	gtk_widget_set_visible(S.iconsOfRow, gCfg.perMonitor);
}

static void apply(int how)
{
	if (S.quiet) return;
	configSave();
	dimByStyle();
	if (how == APPLY_THEME) { refreshTheme(); docksRefresh(); }
	else if (how == APPLY_REFRESH) docksRefresh();
	else if (how == APPLY_REBUILD)
	{
		/* sliders send many values: the docks are made again once they settle */
		if (S.rebuild) g_source_remove(S.rebuild);
		S.rebuild = g_timeout_add(200, rebuildNow, NULL);
	}
}

/* ------------------------------------------------------------------ building blocks */

static GtkWidget* card(GtkWidget* page, const char* title)
{
	GtkWidget* c = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
	GtkWidget* h = gtk_label_new(title);
	gtk_widget_add_css_class(c, "card");
	gtk_widget_add_css_class(h, "heading");
	gtk_label_set_xalign(GTK_LABEL(h), 0);
	gtk_box_append(GTK_BOX(c), h);
	gtk_box_append(GTK_BOX(page), c);
	gtk_accessible_update_relation(GTK_ACCESSIBLE(c), GTK_ACCESSIBLE_RELATION_LABELLED_BY, h, NULL, -1);
	return c;
}

static GtkWidget* hint(GtkWidget* box, const char* text)
{
	GtkWidget* l = gtk_label_new(text);
	gtk_label_set_wrap(GTK_LABEL(l), TRUE);
	gtk_label_set_xalign(GTK_LABEL(l), 0);
	gtk_label_set_max_width_chars(GTK_LABEL(l), 60);
	gtk_widget_add_css_class(l, "hint");
	gtk_box_append(GTK_BOX(box), l);
	return l;
}

static GtkWidget* labelled(GtkWidget* box, const char* text, GtkWidget* control)
{
	GtkWidget* row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
	GtkWidget* l = gtk_label_new(text);
	gtk_label_set_xalign(GTK_LABEL(l), 0);
	gtk_widget_set_hexpand(control, TRUE);
	gtk_box_append(GTK_BOX(row), l);
	gtk_box_append(GTK_BOX(row), control);
	gtk_box_append(GTK_BOX(box), row);
	gtk_accessible_update_relation(GTK_ACCESSIBLE(control), GTK_ACCESSIBLE_RELATION_LABELLED_BY, l, NULL, -1);
	return row;
}

typedef struct { gboolean* field; int how; } Flag;

static void onFlag(GtkCheckButton* b, Flag* f)
{
	*f->field = gtk_check_button_get_active(b);
	apply(f->how);
}

static GtkWidget* check(GtkWidget* box, const char* text, gboolean* field, int how)
{
	GtkWidget* c = gtk_check_button_new_with_label(text);
	Flag* f = g_new0(Flag, 1);
	f->field = field;
	f->how = how;
	gtk_check_button_set_active(GTK_CHECK_BUTTON(c), *field);
	g_signal_connect_data(c, "toggled", G_CALLBACK(onFlag), f, (GClosureNotify)(void (*)(void))g_free, 0);
	gtk_box_append(GTK_BOX(box), c);
	return c;
}

typedef struct { int* field; int value; int how; } Choice;

static void onChoice(GtkCheckButton* b, Choice* c)
{
	if (!gtk_check_button_get_active(b)) return;
	*c->field = c->value;
	apply(c->how);
}

static GtkWidget* radio(GtkWidget* box, GtkWidget* group, const char* text, int* field, int value, int how)
{
	GtkWidget* r = gtk_check_button_new_with_label(text);
	Choice* c = g_new0(Choice, 1);
	c->field = field;
	c->value = value;
	c->how = how;
	if (group) gtk_check_button_set_group(GTK_CHECK_BUTTON(r), GTK_CHECK_BUTTON(group));
	gtk_check_button_set_active(GTK_CHECK_BUTTON(r), *field == value);
	g_signal_connect_data(r, "toggled", G_CALLBACK(onChoice), c, (GClosureNotify)(void (*)(void))g_free, 0);
	gtk_box_append(GTK_BOX(box), r);
	return r;
}

static GtkWidget* dropDown(const char* const* names, int selected)
{
	GtkWidget* d = gtk_drop_down_new_from_strings(names);
	gtk_drop_down_set_selected(GTK_DROP_DOWN(d), selected);
	return d;
}

/* ------------------------------------------------------------------ screens */

static char* screenName(GdkMonitor* m, guint n)
{
	/* a picture names the screen as a real one would be named, not the virtual screen it is drawn on */
	const char* model = gShot ? NULL : gdk_monitor_get_model(m);
	const char* conn = gShot ? "HDMI-1" : gdk_monitor_get_connector(m);
	char* base = g_strdup_printf("%s %u: %s%s%s", T(S_SCREEN), n, conn ? conn : "",
	                             model && *model ? " · " : "", model && *model ? model : "");
	char* name = m == primaryMonitor(gdk_display_get_default()) ? g_strconcat(base, T(S_PRIMARY_MARK), NULL) : g_strdup(base);
	g_free(base);
	return name;
}

static GtkWidget* screensDropDown(int* selected, const char* current)
{
	GListModel* mons = gdk_display_get_monitors(gdk_display_get_default());
	GtkStringList* names = gtk_string_list_new(NULL);
	GtkWidget* d;

	*selected = 0;
	for (guint i = 0; i < g_list_model_get_n_items(mons); i++)
	{
		GdkMonitor* m = g_list_model_get_item(mons, i);
		char* name = screenName(m, i + 1);
		gtk_string_list_append(names, name);
		if (current && !g_strcmp0(gdk_monitor_get_connector(m), current)) *selected = i;
		g_free(name);
		g_object_unref(m);
	}
	d = gtk_drop_down_new(G_LIST_MODEL(names), NULL);
	gtk_drop_down_set_selected(GTK_DROP_DOWN(d), *selected);
	return d;
}

static GdkMonitor* monitorNumber(guint i)
{
	GListModel* mons = gdk_display_get_monitors(gdk_display_get_default());
	GdkMonitor* m = i < g_list_model_get_n_items(mons) ? g_list_model_get_item(mons, i) : NULL;
	if (m) g_object_unref(m);           /* the list keeps it */
	return m;
}

static void onScreen(GtkDropDown* d, GParamSpec* p, gpointer data)
{
	GdkMonitor* m = monitorNumber(gtk_drop_down_get_selected(d));
	(void)p; (void)data;
	if (!m || S.quiet) return;
	g_free(gCfg.monitor);
	gCfg.monitor = g_strdup(gdk_monitor_get_connector(m) ? gdk_monitor_get_connector(m) : "");
	apply(APPLY_REBUILD);
}

/* "Show the dock on:": 0 the primary screen only, 1 every screen, 2 a specific screen. */
static int gWhere;

static void onWhere(GtkCheckButton* b, gpointer data)
{
	if (!gtk_check_button_get_active(b) || S.quiet) return;
	gWhere = GPOINTER_TO_INT(data);
	gCfg.allMonitors = gWhere == 1;
	g_free(gCfg.monitor);
	gCfg.monitor = g_strdup("");
	if (gWhere == 2)
	{
		GdkMonitor* m = monitorNumber(gtk_drop_down_get_selected(GTK_DROP_DOWN(S.screens)));
		if (m && gdk_monitor_get_connector(m)) { g_free(gCfg.monitor); gCfg.monitor = g_strdup(gdk_monitor_get_connector(m)); }
	}
	apply(APPLY_REBUILD);
}

/* ------------------------------------------------------------------ sliders */

static void showSizes(void)
{
	char* t = TR(S_PX, itos(gCfg.iconSize));
	int extra = gCfg.zoomSize - gCfg.iconSize;
	gtk_label_set_text(GTK_LABEL(S.sizeLabel), t);
	g_free(t);
	t = extra <= 0 ? g_strdup(T(S_NONE)) : TR(S_UP_TO_PX, itos(gCfg.zoomSize));
	gtk_label_set_text(GTK_LABEL(S.zoomLabel), t);
	g_free(t);
}

static void onSize(GtkRange* r, gpointer data)
{
	double ratio = gCfg.zoomSize / (double)gCfg.iconSize;
	(void)data;
	gCfg.iconSize = ((int)gtk_range_get_value(r) + 2) / 4 * 4;
	/* the magnification keeps its proportion */
	gCfg.zoomSize = CLAMP((int)(gCfg.iconSize * ratio + 0.5), gCfg.iconSize, 2 * gCfg.iconSize);
	showSizes();
	apply(APPLY_REBUILD);
}

static void onZoom(GtkRange* r, gpointer data)
{
	(void)data;
	gCfg.zoomSize = gCfg.iconSize + (int)(gCfg.iconSize * gtk_range_get_value(r) / 100.0 + 0.5);
	showSizes();
	apply(APPLY_REBUILD);
}

static void onOpacity(GtkRange* r, gpointer data)
{
	(void)data;
	gCfg.panelOpacity = (int)gtk_range_get_value(r);
	apply(APPLY_REFRESH);
}

static GtkWidget* slider(double lo, double hi, double step, double value, GCallback cb)
{
	GtkWidget* s = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, lo, hi, step);
	gtk_range_set_value(GTK_RANGE(s), value);
	gtk_scale_set_draw_value(GTK_SCALE(s), FALSE);
	gtk_widget_set_size_request(s, 220, -1);
	g_signal_connect(s, "value-changed", cb, NULL);
	return s;
}

/* ------------------------------------------------------------------ appearance */

static void onAccent(GtkFlowBox* box, GtkFlowBoxChild* child, gpointer data)
{
	(void)data;
	gCfg.accent = gtk_flow_box_child_get_index(child);
	for (int i = 0; i < ACCENT_COUNT; i++)
	{
		GtkWidget* c = GTK_WIDGET(gtk_flow_box_get_child_at_index(box, i));
		GtkWidget* sw = gtk_flow_box_child_get_child(GTK_FLOW_BOX_CHILD(c));
		if (i == gCfg.accent) gtk_widget_add_css_class(sw, "current");
		else gtk_widget_remove_css_class(sw, "current");
	}
	apply(APPLY_THEME);
}

/* Twelve colours as one group: Tab reaches it, the arrows move inside it, Space chooses. */
static GtkWidget* swatches(void)
{
	GtkWidget* box = gtk_flow_box_new();
	gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(box), GTK_SELECTION_NONE);
	gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(box), 12);
	gtk_flow_box_set_min_children_per_line(GTK_FLOW_BOX(box), 6);
	gtk_flow_box_set_activate_on_single_click(GTK_FLOW_BOX(box), TRUE);
	gtk_accessible_update_property(GTK_ACCESSIBLE(box), GTK_ACCESSIBLE_PROPERTY_LABEL, T(S_COLOUR), -1);
	for (int i = 0; i < ACCENT_COUNT; i++)
	{
		GtkWidget* sw = gtk_button_new();
		char css[24];
		snprintf(css, sizeof css, "swatch-%d", i);
		gtk_widget_add_css_class(sw, "swatch");
		gtk_widget_add_css_class(sw, css);
		if (i == gCfg.accent) gtk_widget_add_css_class(sw, "current");
		gtk_widget_set_can_focus(sw, FALSE);
		gtk_widget_set_can_target(sw, FALSE);
		gtk_flow_box_append(GTK_FLOW_BOX(box), sw);
		gtk_widget_set_tooltip_text(GTK_WIDGET(gtk_flow_box_get_child_at_index(GTK_FLOW_BOX(box), i)), T(ACCENTS[i].name));
		gtk_accessible_update_property(GTK_ACCESSIBLE(gtk_flow_box_get_child_at_index(GTK_FLOW_BOX(box), i)),
		                               GTK_ACCESSIBLE_PROPERTY_LABEL, T(ACCENTS[i].name), -1);
	}
	g_signal_connect(box, "child-activated", G_CALLBACK(onAccent), NULL);
	return box;
}

/* ------------------------------------------------------------------ language */

static void buildContent(void);

static void onLanguage(GtkDropDown* d, GParamSpec* p, gpointer data)
{
	(void)p; (void)data;
	if (S.quiet || (int)gtk_drop_down_get_selected(d) == gLang) return;
	gLang = gtk_drop_down_get_selected(d);
	configSave();
	docksRefresh();
	/* every open window in the new language */
	g_idle_add_once((GSourceOnceFunc)buildContent, NULL);
	aboutRelabel();
	stackEditorRelabel();
}

static void onEdge(GtkDropDown* d, GParamSpec* p, gpointer data)
{
	(void)p; (void)data;
	gCfg.edge = gtk_drop_down_get_selected(d);
	apply(APPLY_REBUILD);
}

static void onAutostart(GtkCheckButton* b, gpointer data)
{
	(void)data;
	if (!S.quiet) autostartSet(gtk_check_button_get_active(b));
}

static void onLock(GtkCheckButton* b, gpointer data)
{
	(void)data;
	if (S.quiet) return;
	gCfg.lock = gtk_check_button_get_active(b);
	lockChanged();
}

/* ------------------------------------------------------------------ the dock's applications */

static int selectedIndex(void)
{
	GtkListBoxRow* r = gtk_list_box_get_selected_row(GTK_LIST_BOX(S.list));
	return r ? gtk_list_box_row_get_index(r) : -1;
}

static void dimChangers(void)
{
	int sel = selectedIndex();
	gboolean stack = sel >= 0 && itemIsStack(S.items->pdata[sel]);
	gboolean can[6] = { TRUE, TRUE, stack, sel >= 0, sel > 0, sel >= 0 && sel + 1 < (int)S.items->len };

	for (int i = 0; i < 6; i++)
	{
		gtk_widget_set_sensitive(S.changers[i], !gCfg.lock && can[i]);
		gtk_widget_set_tooltip_text(S.changers[i], gCfg.lock ? T(S_DOCK_LOCKED) : NULL);
	}
}

static void fillList(int select)
{
	GtkWidget* child;

	if (!S.win) return;
	while ((child = gtk_widget_get_first_child(S.list))) gtk_list_box_remove(GTK_LIST_BOX(S.list), child);
	for (guint i = 0; i < S.items->len; i++)
	{
		Item* it = S.items->pdata[i];
		GtkWidget* row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
		GIcon* gi = itemGIcon(it);
		GtkWidget* img = gi ? gtk_image_new_from_gicon(gi) : gtk_image_new_from_icon_name("view-grid-symbolic");
		char* name = itemName(it);
		char* text = itemIsStack(it) ? TR(S_STACK_ROW, name, itos(it->stack->len)) : g_strdup(name);

		gtk_image_set_pixel_size(GTK_IMAGE(img), 24);
		gtk_box_append(GTK_BOX(row), img);
		gtk_box_append(GTK_BOX(row), gtk_label_new(text));
		gtk_widget_set_margin_top(row, 2);
		gtk_widget_set_margin_bottom(row, 2);
		gtk_list_box_append(GTK_LIST_BOX(S.list), row);
		if (gi) g_object_unref(gi);
		g_free(text);
		g_free(name);
	}
	if (select >= 0 && select < (int)S.items->len)
		gtk_list_box_select_row(GTK_LIST_BOX(S.list), gtk_list_box_get_row_at_index(GTK_LIST_BOX(S.list), select));
	dimChangers();
}

static void addToList(GPtrArray* items, gpointer data)
{
	(void)data;
	if (gCfg.lock) return;
	for (guint i = 0; i < items->len; i++) g_ptr_array_add(S.items, itemCopy(items->pdata[i]));
	configChanged();
}

static void onAddApps(GtkButton* b, gpointer data)
{
	(void)b; (void)data;
	chooseApps(S.win, addToList, NULL);
}

static void onNewStack(GtkButton* b, gpointer data)
{
	(void)b; (void)data;
	stackEditorOpen(S.items, NULL, TRUE);
}

static void onEditStack(GtkButton* b, gpointer data)
{
	int sel = selectedIndex();
	(void)b; (void)data;
	if (sel >= 0 && itemIsStack(S.items->pdata[sel]) && !gCfg.lock) stackEditorOpen(S.items, S.items->pdata[sel], FALSE);
}

static void onRemove(GtkButton* b, gpointer data)
{
	int sel = selectedIndex();
	(void)b; (void)data;
	if (sel < 0 || gCfg.lock) return;
	g_ptr_array_remove_index(S.items, sel);
	configChanged();
	fillList(MIN(sel, (int)S.items->len - 1));
}

static void move(int by)
{
	int sel = selectedIndex(), to = sel + by;
	gpointer it;
	if (sel < 0 || to < 0 || to >= (int)S.items->len || gCfg.lock) return;
	it = S.items->pdata[sel];
	S.items->pdata[sel] = S.items->pdata[to];
	S.items->pdata[to] = it;
	configChanged();
	fillList(to);
}

static void onUp(GtkButton* b, gpointer data) { (void)b; (void)data; move(-1); }
static void onDown(GtkButton* b, gpointer data) { (void)b; (void)data; move(1); }

static void onRowActivated(GtkListBox* l, GtkListBoxRow* r, gpointer data)
{
	(void)l; (void)r;
	onEditStack(NULL, data);
}

static void onIconsOf(GtkDropDown* d, GParamSpec* p, gpointer data)
{
	GdkMonitor* m = monitorNumber(gtk_drop_down_get_selected(d));
	(void)p; (void)data;
	S.items = m ? itemsForMonitor(m) : gCfg.items;
	fillList(-1);
}

static void onPerMonitor(GtkCheckButton* b, gpointer data)
{
	(void)data;
	if (S.quiet) return;
	gCfg.perMonitor = gtk_check_button_get_active(b);
	S.items = gCfg.perMonitor ? itemsForMonitor(monitorNumber(gtk_drop_down_get_selected(GTK_DROP_DOWN(S.iconsOf)))) : gCfg.items;
	fillList(-1);
	apply(APPLY_REBUILD);
}

/* ------------------------------------------------------------------ the window */

static void onOpenFolder(GtkButton* b, gpointer data)
{
	char* uri = g_filename_to_uri(gConfigDir, NULL, NULL);
	(void)b; (void)data;
	g_mkdir_with_parents(gConfigDir, 0700);
	openUri(uri);
	g_free(uri);
}

static void onAbout(GtkButton* b, gpointer data)
{
	(void)b; (void)data;
	aboutOpen(S.win);
}

static void onListSelected(GtkListBox* l, GtkListBoxRow* r, gpointer data)
{
	(void)l; (void)r; (void)data;
	dimChangers();
}

static void buildContent(void)
{
	GtkWidget *page, *scroll, *outer, *c, *g, *row, *bottom, *b, *where[3], *listScroll;
	const char* edgeNames[] = { T(S_LEFT), T(S_RIGHT), T(S_TOP), T(S_BOTTOM), NULL };
	const char* langNames[] = { T(S_LANG_EN), T(S_LANG_ES), T(S_LANG_JA), NULL };
	int sel;

	if (!S.win) return;
	S.quiet = TRUE;
	gtk_window_set_title(S.win, T(S_SETTINGS_TITLE));
	page = gtkBox(GTK_ORIENTATION_VERTICAL, 12, 16);

	/* style */
	c = card(page, T(S_STYLE));
	g = radio(c, NULL, T(S_FLOATING), &gCfg.style, STYLE_DOCK, APPLY_REBUILD);
	hint(c, T(S_FLOATING_HINT));
	radio(c, g, T(S_PANEL), &gCfg.style, STYLE_PANEL, APPLY_REBUILD);
	hint(c, T(S_PANEL_HINT));
	S.opacityRow = labelled(c, T(S_PANEL_OPACITY), slider(0, 100, 5, gCfg.panelOpacity, G_CALLBACK(onOpacity)));

	/* location */
	c = card(page, T(S_LOCATION));
	g = dropDown(edgeNames, gCfg.edge);
	labelled(c, T(S_SCREEN_EDGE), g);
	g_signal_connect(g, "notify::selected", G_CALLBACK(onEdge), NULL);
	{
		GtkWidget* l = gtk_label_new(T(S_SHOW_ON));
		gtk_label_set_xalign(GTK_LABEL(l), 0);
		gtk_box_append(GTK_BOX(c), l);
	}
	gWhere = gCfg.allMonitors ? 1 : *gCfg.monitor ? 2 : 0;
	where[0] = gtk_check_button_new_with_label(T(S_PRIMARY_ONLY));
	where[1] = gtk_check_button_new_with_label(T(S_EVERY_SCREEN));
	where[2] = gtk_check_button_new_with_label(T(S_SPECIFIC_SCREEN));
	for (int i = 0; i < 3; i++)
	{
		if (i) gtk_check_button_set_group(GTK_CHECK_BUTTON(where[i]), GTK_CHECK_BUTTON(where[0]));
		gtk_check_button_set_active(GTK_CHECK_BUTTON(where[i]), gWhere == i);
		g_signal_connect(where[i], "toggled", G_CALLBACK(onWhere), GINT_TO_POINTER(i));
		if (i < 2) gtk_box_append(GTK_BOX(c), where[i]);
	}
	S.screens = screensDropDown(&sel, gCfg.monitor);
	row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
	gtk_box_append(GTK_BOX(row), where[2]);
	gtk_box_append(GTK_BOX(row), S.screens);
	gtk_box_append(GTK_BOX(c), row);
	g_signal_connect(S.screens, "notify::selected", G_CALLBACK(onScreen), NULL);
	S.perMonitor = gtk_check_button_new_with_label(T(S_OWN_ICONS));
	gtk_check_button_set_active(GTK_CHECK_BUTTON(S.perMonitor), gCfg.perMonitor);
	g_signal_connect(S.perMonitor, "toggled", G_CALLBACK(onPerMonitor), NULL);
	gtk_box_append(GTK_BOX(c), S.perMonitor);
	hint(c, T(S_OWN_ICONS_HINT));

	/* behaviour */
	c = card(page, T(S_BEHAVIOUR));
	S.reserve = check(c, T(S_RESERVE), &gCfg.reserve, APPLY_REBUILD);
	check(c, T(S_AUTOHIDE), &gCfg.autoHide, APPLY_REBUILD);
	check(c, T(S_SHOW_RUNNING), &gCfg.showRunning, APPLY_REFRESH);
	S.lockCheck = gtk_check_button_new_with_label(T(S_LOCK_HELP));
	gtk_check_button_set_active(GTK_CHECK_BUTTON(S.lockCheck), gCfg.lock);
	g_signal_connect(S.lockCheck, "toggled", G_CALLBACK(onLock), NULL);
	gtk_box_append(GTK_BOX(c), S.lockCheck);
	b = gtk_check_button_new_with_label(T(S_START_AT_LOGIN));
	gtk_check_button_set_active(GTK_CHECK_BUTTON(b), autostartEnabled());
	g_signal_connect(b, "toggled", G_CALLBACK(onAutostart), NULL);
	gtk_box_append(GTK_BOX(c), b);
	check(c, T(S_CHECK_DAILY), &gCfg.checkUpdates, APPLY_SAVE);

	/* appearance */
	c = card(page, T(S_APPEARANCE));
	row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
	g = radio(row, NULL, T(S_AS_DESKTOP), &gCfg.look, LOOK_SYSTEM, APPLY_THEME);
	radio(row, g, T(S_LIGHT), &gCfg.look, LOOK_LIGHT, APPLY_THEME);
	radio(row, g, T(S_DARK), &gCfg.look, LOOK_DARK, APPLY_THEME);
	gtk_box_append(GTK_BOX(c), row);
	labelled(c, T(S_COLOUR_LABEL), swatches());
	hint(c, T(S_COLOUR_HINT));

	/* icons */
	c = card(page, T(S_ICONS));
	S.sizeLabel = gtk_label_new("");
	row = labelled(c, T(S_SIZE), slider(ICON_MIN, ICON_MAX, 4, gCfg.iconSize, G_CALLBACK(onSize)));
	gtk_box_append(GTK_BOX(row), S.sizeLabel);
	S.zoomLabel = gtk_label_new("");
	S.zoomRow = labelled(c, T(S_MAGNIFICATION),
	                     slider(0, 100, 5, (gCfg.zoomSize - gCfg.iconSize) * 100.0 / gCfg.iconSize, G_CALLBACK(onZoom)));
	gtk_box_append(GTK_BOX(S.zoomRow), S.zoomLabel);
	showSizes();
	S.backdropRow = row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
	gtk_box_append(GTK_BOX(row), gtk_label_new(T(S_BACKGROUND)));
	g = radio(row, NULL, T(S_GLASS), &gCfg.backdrop, BACKDROP_GLASS, APPLY_REFRESH);
	radio(row, g, T(S_TRANSPARENT), &gCfg.backdrop, BACKDROP_TRANSPARENT, APPLY_REFRESH);
	gtk_box_append(GTK_BOX(c), row);

	/* language, named in the three languages so it can be found from any of them */
	c = card(page, T(S_LANGUAGE_HEADING));
	g = dropDown(langNames, gLang);
	labelled(c, T(S_INTERFACE_LANGUAGE), g);
	g_signal_connect(g, "notify::selected", G_CALLBACK(onLanguage), NULL);

	/* the dock's applications */
	c = card(page, T(S_DOCK_APPS));
	hint(c, T(S_DOCK_APPS_HINT));
	S.iconsOf = screensDropDown(&sel, NULL);
	S.iconsOfRow = labelled(c, T(S_ICONS_OF), S.iconsOf);
	g_signal_connect(S.iconsOf, "notify::selected", G_CALLBACK(onIconsOf), NULL);
	S.items = gCfg.perMonitor ? itemsForMonitor(monitorNumber(0)) : gCfg.items;
	S.list = gtk_list_box_new();
	gtk_accessible_update_property(GTK_ACCESSIBLE(S.list), GTK_ACCESSIBLE_PROPERTY_LABEL, T(S_DOCK_APPS), -1);
	g_signal_connect(S.list, "row-selected", G_CALLBACK(onListSelected), NULL);
	g_signal_connect(S.list, "row-activated", G_CALLBACK(onRowActivated), NULL);
	listScroll = gtk_scrolled_window_new();
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(listScroll), S.list);
	gtk_scrolled_window_set_min_content_height(GTK_SCROLLED_WINDOW(listScroll), 180);
	gtk_box_append(GTK_BOX(c), listScroll);
	row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
	{
		const int names[6] = { S_ADD_DOTS, S_NEW_STACK, S_EDIT_STACK, S_REMOVE, S_MOVE_UP, S_MOVE_DOWN };
		const GCallback cbs[6] = { G_CALLBACK(onAddApps), G_CALLBACK(onNewStack), G_CALLBACK(onEditStack),
		                           G_CALLBACK(onRemove), G_CALLBACK(onUp), G_CALLBACK(onDown) };
		for (int i = 0; i < 6; i++)
		{
			S.changers[i] = gtk_button_new_with_label(T(names[i]));
			g_signal_connect(S.changers[i], "clicked", cbs[i], NULL);
			gtk_box_append(GTK_BOX(row), S.changers[i]);
		}
	}
	gtk_box_append(GTK_BOX(c), row);

	S.scroll = scroll = gtk_scrolled_window_new();
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), page);
	gtk_widget_set_vexpand(scroll, TRUE);

	bottom = gtkBox(GTK_ORIENTATION_HORIZONTAL, 8, 12);
	b = gtk_button_new_with_label(T(S_OPEN_SETTINGS_FOLDER));
	g_signal_connect(b, "clicked", G_CALLBACK(onOpenFolder), NULL);
	gtk_box_append(GTK_BOX(bottom), b);
	b = gtk_button_new_with_label(T(S_ABOUT_DOTS));
	g_signal_connect(b, "clicked", G_CALLBACK(onAbout), NULL);
	gtk_widget_set_hexpand(b, TRUE);
	gtk_widget_set_halign(b, GTK_ALIGN_START);
	gtk_box_append(GTK_BOX(bottom), b);
	b = gtk_button_new_with_label(T(S_CLOSE));
	gtk_widget_add_css_class(b, "accent-button");
	g_signal_connect_swapped(b, "clicked", G_CALLBACK(gtk_window_destroy), S.win);
	gtk_box_append(GTK_BOX(bottom), b);

	outer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	gtk_box_append(GTK_BOX(outer), scroll);
	gtk_box_append(GTK_BOX(outer), bottom);
	gtk_window_set_child(S.win, outer);
	fillList(-1);
	dimByStyle();
	S.quiet = FALSE;
}

static void settingsGone(gpointer data, GObject* where)
{
	(void)data; (void)where;
	memset(&S, 0, sizeof S);
}

void settingsOpen(void)
{
	if (S.win) { gtk_window_present(S.win); return; }
	S.win = dialogWindow(NULL, T(S_SETTINGS_TITLE));
	gtk_window_set_resizable(S.win, TRUE);
	gtk_window_set_default_size(S.win, 620, 760);
	g_object_weak_ref(G_OBJECT(S.win), settingsGone, NULL);
	buildContent();
	gtk_window_present(S.win);
}

/* The icons changed somewhere else (the dock, the stack editor): the list follows. */
void refreshOpenWindows(void)
{
	int sel;
	if (!S.win) return;
	sel = selectedIndex();
	fillList(sel);
}

/* The end of the window, where the dock's applications are (for the picture of the lock). */
void settingsShowApps(void)
{
	GtkAdjustment* a;
	if (!S.win) return;
	a = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(S.scroll));
	gtk_adjustment_set_value(a, gtk_adjustment_get_upper(a));
}

/* "Lock dock" changed from the dock's menu while the window is open. */
void settingsLockChanged(void)
{
	if (!S.win) return;
	S.quiet = TRUE;
	gtk_check_button_set_active(GTK_CHECK_BUTTON(S.lockCheck), gCfg.lock);
	S.quiet = FALSE;
	dimChangers();
}
