/**
  apps.c
  Muelle for Linux: a dock, floating like the Mac's or fixed like Ubuntu's.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: November 30, 2026
  SPDX-License-Identifier: GPL-2.0-only

  The applications behind the icons. An icon names a .desktop entry by its id (as the menus do),
  a .desktop file anywhere, a program, or any other file (opened with its usual application).
  Here: their names and pictures, starting them, telling which open window belongs to which icon,
  the applications of a first start, and the window that chooses applications to add.
**/

#include "muelle.h"

#include <gio/gdesktopappinfo.h>

static gboolean endsWithDesktop(const char* p)
{
	return g_str_has_suffix(p, ".desktop");
}

static gboolean isProgram(const char* p)
{
	return g_path_is_absolute(p) && g_file_test(p, G_FILE_TEST_IS_REGULAR) && g_file_test(p, G_FILE_TEST_IS_EXECUTABLE);
}

/* Reading .desktop files is slow, and windows change all the time (titles, focus): what is read is
 * kept until the applications change (appsChanged). */
static GHashTable* gInfos;              /* .desktop id -> its entry (GAppInfo*) */
static GHashTable* gKeys;               /* icon path -> its names (char**) */
static GHashTable* gEntries;            /* class|instance|program -> .desktop id, "" for none */

void appsChanged(void)
{
	g_clear_pointer(&gInfos, g_hash_table_unref);
	g_clear_pointer(&gKeys, g_hash_table_unref);
	g_clear_pointer(&gEntries, g_hash_table_unref);
}

/* The entry of the menus with that id. */
static GAppInfo* menuEntry(const char* id)
{
	GAppInfo* a;

	if (!gInfos) gInfos = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_object_unref);
	if (!(a = g_hash_table_lookup(gInfos, id)))
	{
		GDesktopAppInfo* d = g_desktop_app_info_new(id);
		if (!d) return NULL;
		a = G_APP_INFO(d);
		g_hash_table_insert(gInfos, g_strdup(id), a);
	}
	return g_object_ref(a);
}

GAppInfo* itemAppInfo(const Item* it)
{
	if (itemIsStack(it) || !*it->path) return NULL;
	if (endsWithDesktop(it->path))
	{
		GDesktopAppInfo* d;
		if (!g_path_is_absolute(it->path)) return menuEntry(it->path);
		d = g_desktop_app_info_new_from_filename(it->path);
		return d ? G_APP_INFO(d) : NULL;
	}
	if (isProgram(it->path))
	{
		char* q = g_shell_quote(it->path);
		char* cmd = it->args ? g_strconcat(q, " ", it->args, NULL) : g_strdup(q);
		char* base = g_path_get_basename(it->path);
		GAppInfo* a = g_app_info_create_from_commandline(cmd, base, G_APP_INFO_CREATE_NONE, NULL);
		g_free(base);
		g_free(cmd);
		g_free(q);
		return a;
	}
	return NULL;
}

char* itemName(const Item* it)
{
	GAppInfo* a;
	char* n;

	if (it->name && *it->name) return g_strdup(it->name);
	if (itemIsStack(it)) return g_strdup(T(S_STACK));
	if ((a = itemAppInfo(it)))
	{
		n = g_strdup(g_app_info_get_display_name(a));
		g_object_unref(a);
		return n;
	}
	return g_path_get_basename(it->path);
}

GIcon* itemGIcon(const Item* it)
{
	GAppInfo* a;
	GIcon* icon = NULL;

	if (it->icon && g_file_test(it->icon, G_FILE_TEST_IS_REGULAR))
	{
		GFile* f = g_file_new_for_path(it->icon);
		icon = g_file_icon_new(f);
		g_object_unref(f);
		return icon;
	}
	if (itemIsStack(it)) return NULL;
	if ((a = itemAppInfo(it)))
	{
		if (g_app_info_get_icon(a)) icon = g_object_ref(g_app_info_get_icon(a));
		g_object_unref(a);
	}
	if (!icon && g_file_test(it->path, G_FILE_TEST_IS_DIR)) icon = g_themed_icon_new("folder");
	else if (!icon && !endsWithDesktop(it->path) && !isProgram(it->path))
	{
		char* type = g_content_type_guess(it->path, NULL, 0, NULL);
		icon = g_content_type_get_icon(type);
		g_free(type);
	}
	if (!icon) icon = g_themed_icon_new(GENERIC_ICON);
	return icon;
}

/* The picture of an icon in a list of a window; a stack without one of its own shows a plain grid. */
GtkWidget* itemImage(const Item* it, int size)
{
	GIcon* gi = itemGIcon(it);
	GtkWidget* img = gi ? gtk_image_new_from_gicon(gi) : gtk_image_new_from_icon_name("view-grid-symbolic");

	gtk_image_set_pixel_size(GTK_IMAGE(img), size);
	if (gi) g_object_unref(gi);
	return img;
}

gboolean itemLaunch(const Item* it, GError** error)
{
	GdkAppLaunchContext* ctx = gdk_display_get_app_launch_context(gdk_display_get_default());
	GAppInfo* a = itemAppInfo(it);
	gboolean ok;

	if (a) ok = g_app_info_launch(a, NULL, G_APP_LAUNCH_CONTEXT(ctx), error);
	else if (g_path_is_absolute(it->path) && g_file_test(it->path, G_FILE_TEST_EXISTS))
	{
		char* uri = g_filename_to_uri(it->path, NULL, NULL);
		ok = g_app_info_launch_default_for_uri(uri, G_APP_LAUNCH_CONTEXT(ctx), error);
		g_free(uri);
	}
	else
	{
		g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_NOT_FOUND, g_strerror(ENOENT));
		ok = FALSE;
	}
	if (a) g_object_unref(a);
	g_object_unref(ctx);
	return ok;
}

/* ------------------------------------------------------------------ which window is whose */

/* Programs that only start others: their name says nothing about the window. */
static gboolean wrapper(const char* base)
{
	static const char* const W[] = { "env", "sh", "bash", "flatpak", "snap", "python3", "python", "java", "gjs",
	                                 "electron", "mono", "perl", "wine", "sudo", "pkexec", NULL };
	return g_strv_contains(W, base);
}

static gboolean same(const char* a, const char* b)
{
	return a && b && *a && *b && !g_ascii_strcasecmp(a, b);
}

/* The names an application is known by: its .desktop id without ".desktop", the window class the
 * entry declares (StartupWMClass), and the file name of the program it runs. */
static char** appKeys(GAppInfo* a)
{
	GPtrArray* k = g_ptr_array_new();
	const char* id = g_app_info_get_id(a);
	const char* exe = g_app_info_get_executable(a);

	if (id)
	{
		char* base = g_strdup(id);
		if (endsWithDesktop(base)) base[strlen(base) - 8] = 0;
		g_ptr_array_add(k, base);
		/* org.gnome.Calculator answers to "calculator" too, as its window class often says */
		if (strrchr(base, '.')) g_ptr_array_add(k, g_strdup(strrchr(base, '.') + 1));
	}
	if (G_IS_DESKTOP_APP_INFO(a) && g_desktop_app_info_get_startup_wm_class(G_DESKTOP_APP_INFO(a)))
		g_ptr_array_add(k, g_strdup(g_desktop_app_info_get_startup_wm_class(G_DESKTOP_APP_INFO(a))));
	if (exe)
	{
		char* base = g_path_get_basename(exe);
		if (!wrapper(base)) g_ptr_array_add(k, base);
		else g_free(base);
	}
	g_ptr_array_add(k, NULL);
	return (char**)g_ptr_array_free(k, FALSE);
}

static gboolean keysMatch(char** keys, const char* appId, const char* instance, const char* exeBase)
{
	for (char** k = keys; *k; k++)
		if (same(*k, appId) || same(*k, instance) || same(*k, exeBase)) return TRUE;
	return FALSE;
}

static char** keysFor(const Item* it)
{
	char** keys;
	GAppInfo* a;

	if (!gKeys) gKeys = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, (GDestroyNotify)g_strfreev);
	if ((keys = g_hash_table_lookup(gKeys, it->path))) return keys;
	/* a program added by itself answers to its file name; an entry to its names; any other file
	 * to nothing */
	a = endsWithDesktop(it->path) ? itemAppInfo(it) : NULL;
	if (a) keys = appKeys(a);
	else
	{
		keys = g_new0(char*, 2);
		if (isProgram(it->path)) keys[0] = g_path_get_basename(it->path);
	}
	if (a) g_object_unref(a);
	g_hash_table_insert(gKeys, g_strdup(it->path), keys);
	return keys;
}

gboolean itemMatchesApp(const Item* it, const char* appId, const char* instance, const char* exe)
{
	char* exeBase;
	gboolean m;

	if (itemIsStack(it) || !*it->path) return FALSE;
	if (exe && !strcmp(exe, it->path)) return TRUE;
	exeBase = exe ? g_path_get_basename(exe) : NULL;
	m = keysMatch(keysFor(it), appId, instance, exeBase);
	g_free(exeBase);
	return m;
}

static char* findEntry(const char* appId, const char* instance, const char* exe)
{
	const char* tries[] = { appId, instance };
	char* exeBase = exe ? g_path_get_basename(exe) : NULL;
	char* found = NULL;
	GList* all;

	for (unsigned i = 0; i < G_N_ELEMENTS(tries) && !found; i++)
	{
		char *id, *low;
		GDesktopAppInfo* d;
		if (!tries[i] || !*tries[i]) continue;
		id = g_strconcat(tries[i], ".desktop", NULL);
		low = g_ascii_strdown(id, -1);
		d = g_desktop_app_info_new(id);
		if (!d) d = g_desktop_app_info_new(low);
		if (d)
		{
			found = g_strdup(g_app_info_get_id(G_APP_INFO(d)));
			g_object_unref(d);
		}
		g_free(low);
		g_free(id);
	}
	if (!found)
	{
		all = g_app_info_get_all();
		for (GList* l = all; l && !found; l = l->next)
		{
			char** keys;
			if (!G_IS_DESKTOP_APP_INFO(l->data) || !g_app_info_should_show(l->data)) continue;
			keys = appKeys(l->data);
			if (keysMatch(keys, appId, instance, exeBase)) found = g_strdup(g_app_info_get_id(l->data));
			g_strfreev(keys);
		}
		g_list_free_full(all, g_object_unref);
	}
	g_free(exeBase);
	return found ? found : g_strdup("");
}

/* The .desktop entry of an open window that is not in the dock: the entry named like the window
 * class, else the one that declares that class or runs that program. NULL if none. */
Item* itemForWindow(const char* appId, const char* instance, const char* exe)
{
	char* key = g_strdup_printf("%s|%s|%s", appId ? appId : "", instance ? instance : "", exe ? exe : "");
	const char* id;

	if (!gEntries) gEntries = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
	if (!(id = g_hash_table_lookup(gEntries, key)))
	{
		id = findEntry(appId, instance, exe);
		g_hash_table_insert(gEntries, g_strdup(key), (char*)id);
	}
	g_free(key);
	return *id ? itemNew("", id, NULL) : NULL;
}

/* What "Open file location" shows: the program an entry runs, or the file itself. */
char* itemLocation(const Item* it)
{
	GAppInfo* a = endsWithDesktop(it->path) ? itemAppInfo(it) : NULL;
	char* p = NULL;

	if (a)
	{
		const char* exe = g_app_info_get_executable(a);
		char* base = exe ? g_path_get_basename(exe) : NULL;
		if (exe && !wrapper(base)) p = g_find_program_in_path(exe);
		if (!p) p = g_strdup(g_desktop_app_info_get_filename(G_DESKTOP_APP_INFO(a)));
		g_free(base);
	}
	else if (*it->path) p = g_strdup(it->path);
	if (a) g_object_unref(a);
	return p;
}

/* ------------------------------------------------------------------ adding */

/* An icon for a file dropped on the dock or chosen: a .desktop from the menus by its id (so it
 * follows updates of the application), any other by its path. */
Item* itemForFile(GFile* f)
{
	char* path = g_file_get_path(f);
	Item* it = NULL;

	if (!path) return NULL;
	if (endsWithDesktop(path))
	{
		char* base = g_path_get_basename(path);
		GDesktopAppInfo* d = g_desktop_app_info_new(base);
		GDesktopAppInfo* byFile = NULL;
		if (d && !g_strcmp0(g_desktop_app_info_get_filename(d), path)) it = itemNew("", base, NULL);
		else if ((byFile = g_desktop_app_info_new_from_filename(path))) it = itemNew("", path, NULL);
		if (byFile) g_object_unref(byFile);
		if (d) g_object_unref(d);
		g_free(base);
	}
	else if (g_file_test(path, G_FILE_TEST_EXISTS)) it = itemNew("", path, NULL);
	g_free(path);
	return it;
}

static void addDefault(GPtrArray* items, GAppInfo* a)
{
	const char* id;
	if (!a) return;
	id = g_app_info_get_id(a);
	if (id)
	{
		for (guint i = 0; i < items->len; i++)
			if (!strcmp(((Item*)items->pdata[i])->path, id)) { g_object_unref(a); return; }
		g_ptr_array_add(items, itemNew("", id, NULL));
	}
	g_object_unref(a);
}

static GAppInfo* firstOf(const char* const* ids)
{
	for (; *ids; ids++)
	{
		GDesktopAppInfo* d = g_desktop_app_info_new(*ids);
		if (d) return G_APP_INFO(d);
	}
	return NULL;
}

/* The first start: the file manager, the web browser, a terminal, the text editor, the calculator
 * and the system settings this computer has. */
GPtrArray* defaultItems(void)
{
	static const char* const TERMINALS[] = { "org.gnome.Terminal.desktop", "org.gnome.Console.desktop",
		"org.kde.konsole.desktop", "xfce4-terminal.desktop", "mate-terminal.desktop", "xterm.desktop", NULL };
	static const char* const CALCULATORS[] = { "org.gnome.Calculator.desktop", "gnome-calculator.desktop",
		"org.kde.kcalc.desktop", "mate-calc.desktop", "galculator.desktop", NULL };
	static const char* const SETTINGS[] = { "cinnamon-settings.desktop", "org.gnome.Settings.desktop",
		"gnome-control-center.desktop", "systemsettings.desktop", "xfce-settings-manager.desktop",
		"mate-control-center.desktop", NULL };
	GPtrArray* items = itemsNew();

	addDefault(items, g_app_info_get_default_for_type("inode/directory", FALSE));
	addDefault(items, g_app_info_get_default_for_uri_scheme("https"));
	addDefault(items, firstOf(TERMINALS));
	addDefault(items, g_app_info_get_default_for_type("text/plain", FALSE));
	addDefault(items, firstOf(CALCULATORS));
	addDefault(items, firstOf(SETTINGS));
	return items;
}

/* ------------------------------------------------------------------ the window that adds apps */

typedef struct {
	GtkWindow* win;
	GtkWidget* list;
	GtkWidget* search;
	void (*done)(GPtrArray*, gpointer);
	gpointer data;
} Chooser;

static int byName(gconstpointer a, gconstpointer b)
{
	return g_utf8_collate(g_app_info_get_display_name(*(GAppInfo**)a), g_app_info_get_display_name(*(GAppInfo**)b));
}

static gboolean rowVisible(GtkListBoxRow* row, gpointer data)
{
	Chooser* c = data;
	const char* q = gtk_editable_get_text(GTK_EDITABLE(c->search));
	char *name, *qf;
	gboolean show;

	if (!*q) return TRUE;
	name = g_utf8_casefold(g_object_get_data(G_OBJECT(row), "name"), -1);
	qf = g_utf8_casefold(q, -1);
	show = strstr(name, qf) != NULL;
	g_free(qf);
	g_free(name);
	return show;
}

static void finishChooser(Chooser* c, GPtrArray* items)
{
	void (*done)(GPtrArray*, gpointer) = c->done;
	gpointer data = c->data;

	c->done = NULL;
	gtk_window_destroy(c->win);
	if (items && items->len) done(items, data);
	if (items) g_ptr_array_unref(items);
}

static void onAdd(GtkButton* b, Chooser* c)
{
	GPtrArray* items = itemsNew();
	GList* rows = gtk_list_box_get_selected_rows(GTK_LIST_BOX(c->list));

	(void)b;
	for (GList* l = rows; l; l = l->next) g_ptr_array_add(items, itemNew("", g_object_get_data(l->data, "id"), NULL));
	g_list_free(rows);
	finishChooser(c, items);
}

/* Enter or a double click on an application adds it, as the button does. */
static void onRowActivated(GtkListBox* l, GtkListBoxRow* r, gpointer data)
{
	(void)l; (void)r;
	onAdd(NULL, data);
}

static void onFilesChosen(GObject* src, GAsyncResult* res, gpointer data)
{
	Chooser* c = data;
	GListModel* files = gtk_file_dialog_open_multiple_finish(GTK_FILE_DIALOG(src), res, NULL);
	GPtrArray* items;

	if (!files) return;
	items = itemsNew();
	for (guint i = 0; i < g_list_model_get_n_items(files); i++)
	{
		GFile* f = g_list_model_get_item(files, i);
		Item* it = itemForFile(f);
		if (it) g_ptr_array_add(items, it);
		g_object_unref(f);
	}
	g_object_unref(files);
	finishChooser(c, items);
}

static void onOther(GtkButton* b, Chooser* c)
{
	GtkFileDialog* fd = gtk_file_dialog_new();
	(void)b;
	gtk_file_dialog_set_title(fd, T(S_ADD_TO_DOCK));
	gtk_file_dialog_open_multiple(fd, c->win, NULL, onFilesChosen, c);
	g_object_unref(fd);
}

static void chooserGone(gpointer data, GObject* where)
{
	(void)where;
	g_free(data);
}

static gboolean onKey(GtkEventControllerKey* k, guint key, guint code, GdkModifierType mods, Chooser* c)
{
	(void)k; (void)code; (void)mods;
	if (key != GDK_KEY_Escape) return FALSE;
	finishChooser(c, NULL);
	return TRUE;
}

/* Lists the applications of the menus, with a search box; several can be chosen at once.
 * "Other file..." takes any program or file instead. */
void chooseApps(GtkWindow* parent, void (*done)(GPtrArray* items, gpointer data), gpointer data)
{
	Chooser* c = g_new0(Chooser, 1);
	GtkWidget *box, *scroll, *buttons, *other, *cancel, *add;
	GPtrArray* apps = g_ptr_array_new_with_free_func(g_object_unref);
	GList* all = g_app_info_get_all();
	GtkEventController* keys;

	c->done = done;
	c->data = data;
	for (GList* l = all; l; l = l->next)
		if (g_app_info_should_show(l->data) && g_app_info_get_id(l->data)) g_ptr_array_add(apps, g_object_ref(l->data));
	g_list_free_full(all, g_object_unref);
	g_ptr_array_sort(apps, byName);

	c->win = GTK_WINDOW(gtk_window_new());
	gtk_widget_add_css_class(GTK_WIDGET(c->win), "muelle-dialog");
	gtk_window_set_title(c->win, T(S_ADD_TO_DOCK));
	gtk_window_set_default_size(c->win, 420, 520);
	gtk_application_add_window(gApp, c->win);
	gtk_window_set_modal(c->win, parent != NULL);
	if (parent) gtk_window_set_transient_for(c->win, parent);
	g_object_weak_ref(G_OBJECT(c->win), chooserGone, c);

	box = gtkBox(GTK_ORIENTATION_VERTICAL, 8, 12);
	c->search = gtk_search_entry_new();
	gtk_search_entry_set_placeholder_text(GTK_SEARCH_ENTRY(c->search), T(S_SEARCH));
	gtk_box_append(GTK_BOX(box), c->search);

	c->list = gtk_list_box_new();
	gtk_list_box_set_selection_mode(GTK_LIST_BOX(c->list), GTK_SELECTION_MULTIPLE);
	gtk_list_box_set_activate_on_single_click(GTK_LIST_BOX(c->list), FALSE);
	gtk_accessible_update_property(GTK_ACCESSIBLE(c->list), GTK_ACCESSIBLE_PROPERTY_LABEL, T(S_ADD_TO_DOCK), -1);
	for (guint i = 0; i < apps->len; i++)
	{
		GAppInfo* a = apps->pdata[i];
		GtkWidget* row = gtk_list_box_row_new();
		GtkWidget* line = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
		GtkWidget* img = g_app_info_get_icon(a) ? gtk_image_new_from_gicon(g_app_info_get_icon(a))
		                                         : gtk_image_new_from_icon_name(GENERIC_ICON);
		gtk_image_set_pixel_size(GTK_IMAGE(img), 32);
		gtk_box_append(GTK_BOX(line), img);
		gtk_box_append(GTK_BOX(line), gtk_label_new(g_app_info_get_display_name(a)));
		gtk_widget_set_margin_top(line, 3);
		gtk_widget_set_margin_bottom(line, 3);
		gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), line);
		g_object_set_data_full(G_OBJECT(row), "id", g_strdup(g_app_info_get_id(a)), g_free);
		g_object_set_data_full(G_OBJECT(row), "name", g_strdup(g_app_info_get_display_name(a)), g_free);
		gtk_list_box_append(GTK_LIST_BOX(c->list), row);
	}
	g_ptr_array_unref(apps);
	gtk_list_box_set_filter_func(GTK_LIST_BOX(c->list), rowVisible, c, NULL);
	g_signal_connect_swapped(c->search, "search-changed", G_CALLBACK(gtk_list_box_invalidate_filter), c->list);

	scroll = gtk_scrolled_window_new();
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), c->list);
	gtk_widget_set_vexpand(scroll, TRUE);
	gtk_box_append(GTK_BOX(box), scroll);

	buttons = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	other = gtk_button_new_with_label(T(S_OTHER_FILE));
	cancel = gtk_button_new_with_label(T(S_CANCEL));
	add = gtk_button_new_with_label(T(S_ADD));
	gtk_widget_add_css_class(add, "accent-button");
	gtk_widget_set_hexpand(other, TRUE);
	gtk_widget_set_halign(other, GTK_ALIGN_START);
	gtk_box_append(GTK_BOX(buttons), other);
	gtk_box_append(GTK_BOX(buttons), cancel);
	gtk_box_append(GTK_BOX(buttons), add);
	gtk_box_append(GTK_BOX(box), buttons);
	g_signal_connect(other, "clicked", G_CALLBACK(onOther), c);
	g_signal_connect_swapped(cancel, "clicked", G_CALLBACK(gtk_window_destroy), c->win);
	g_signal_connect(add, "clicked", G_CALLBACK(onAdd), c);
	g_signal_connect(c->list, "row-activated", G_CALLBACK(onRowActivated), c);

	keys = gtk_event_controller_key_new();
	g_signal_connect(keys, "key-pressed", G_CALLBACK(onKey), c);
	gtk_widget_add_controller(GTK_WIDGET(c->win), keys);
	gtk_window_set_child(c->win, box);
	gtk_window_present(c->win);
}
