/**
  config.c
  Muelle for Linux: a dock, floating like the Mac's or fixed like Ubuntu's.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: November 30, 2026
  SPDX-License-Identifier: GPL-2.0-only

  The settings, in ~/.config/muelle/config.json. Every save first keeps the file as it was in
  config.previous.json. What this version cannot read is dropped alone, never the whole list: an
  icon or a value it does not understand goes to config.dropped-<date>.json and the whole file as
  it was to config.partial-<date>.json. Fields written by a newer version are kept and written
  back. Also the entry in ~/.config/autostart that starts Muelle with the session.
**/

#include "muelle.h"

#include <glib/gstdio.h>

Config gCfg;

static const char* const EDGES[] = { "left", "right", "top", "bottom", NULL };
static const char* const STYLES[] = { "dock", "panel", NULL };
static const char* const BACKDROPS[] = { "glass", "transparent", NULL };
static const char* const LOOKS[] = { "system", "light", "dark", NULL };
static const char* const LANGS[] = { "en", "es", "ja", NULL };

/* ------------------------------------------------------------------ icons */

Item* itemNew(const char* name, const char* path, const char* args)
{
	Item* it = g_new0(Item, 1);
	it->name = g_strdup(name ? name : "");
	it->path = g_strdup(path ? path : "");
	it->args = args && *args ? g_strdup(args) : NULL;
	return it;
}

Item* itemNewStack(const char* name)
{
	Item* it = itemNew(name, "", NULL);
	it->stack = itemsNew();
	return it;
}

void itemFree(gpointer p)
{
	Item* it = p;
	if (!it) return;
	g_free(it->name); g_free(it->path); g_free(it->args); g_free(it->icon);
	if (it->stack) g_ptr_array_unref(it->stack);
	if (it->extra) json_object_unref(it->extra);
	g_free(it);
}

Item* itemCopy(const Item* it)
{
	Item* c = itemNew(it->name, it->path, it->args);
	c->icon = g_strdup(it->icon);
	if (it->stack) c->stack = itemsCopy(it->stack);
	if (it->extra) c->extra = json_object_ref(it->extra);
	return c;
}

gboolean itemIsStack(const Item* it)
{
	return it->stack != NULL;
}

GPtrArray* itemsNew(void)
{
	return g_ptr_array_new_with_free_func(itemFree);
}

GPtrArray* itemsCopy(GPtrArray* items)
{
	GPtrArray* c = itemsNew();
	for (guint i = 0; items && i < items->len; i++) g_ptr_array_add(c, itemCopy(items->pdata[i]));
	return c;
}

static void monitorDockFree(gpointer p)
{
	MonitorDock* m = p;
	g_free(m->id); g_free(m->device);
	g_ptr_array_unref(m->items);
	if (m->extra) json_object_unref(m->extra);
	g_free(m);
}

/* ------------------------------------------------------------------ reading */

static int pick(const char* const* names, const char* s, int fallback)
{
	for (int i = 0; s && names[i]; i++)
		if (!g_ascii_strcasecmp(names[i], s)) return i;
	return fallback;
}

/* Everything in an object that this version does not read, for writing it back unchanged. */
static JsonObject* extraFields(JsonObject* o, const char* const* known)
{
	JsonObject* extra = NULL;
	GList* names = json_object_get_members(o);

	for (GList* l = names; l; l = l->next)
	{
		if (g_strv_contains(known, l->data)) continue;
		if (!extra) extra = json_object_new();
		json_object_set_member(extra, l->data, json_node_copy(json_object_get_member(o, l->data)));
	}
	g_list_free(names);
	return extra;
}

static const char* str(JsonObject* o, const char* key)
{
	JsonNode* n = json_object_get_member(o, key);
	return n && JSON_NODE_HOLDS_VALUE(n) && json_node_get_value_type(n) == G_TYPE_STRING ? json_node_get_string(n) : NULL;
}

static gboolean num(JsonObject* o, const char* key, gint64* out)
{
	JsonNode* n = json_object_get_member(o, key);
	if (!n || !JSON_NODE_HOLDS_VALUE(n) || json_node_get_value_type(n) != G_TYPE_INT64) return FALSE;
	*out = json_node_get_int(n);
	return TRUE;
}

static gboolean flag(JsonObject* o, const char* key, gboolean* out)
{
	JsonNode* n = json_object_get_member(o, key);
	if (!n || !JSON_NODE_HOLDS_VALUE(n) || json_node_get_value_type(n) != G_TYPE_BOOLEAN) return FALSE;
	*out = json_node_get_boolean(n);
	return TRUE;
}

static const char* const ITEM_KEYS[] = { "Name", "Path", "Arguments", "Icon", "Stack", NULL };

/* One icon, or NULL when it cannot be read (it then goes to the dropped list). A stack holds no
 * stacks. */
static Item* readItem(JsonNode* n, gboolean inStack, GPtrArray* dropped)
{
	JsonObject* o;
	JsonNode* st;
	const char *name, *path;
	Item* it;

	if (!JSON_NODE_HOLDS_OBJECT(n)) return NULL;
	o = json_node_get_object(n);
	name = str(o, "Name");
	path = str(o, "Path");
	st = json_object_get_member(o, "Stack");
	if (st && !JSON_NODE_HOLDS_NULL(st))
	{
		JsonArray* a;
		if (inStack || !JSON_NODE_HOLDS_ARRAY(st)) return NULL;
		it = itemNewStack(name);
		a = json_node_get_array(st);
		for (guint i = 0; i < json_array_get_length(a); i++)
		{
			JsonNode* cn = json_array_get_element(a, i);
			Item* c = readItem(cn, TRUE, dropped);
			if (c) g_ptr_array_add(it->stack, c);
			else g_ptr_array_add(dropped, json_node_copy(cn));
		}
	}
	else
	{
		if (!path || !*path) return NULL;
		it = itemNew(name, path, str(o, "Arguments"));
	}
	it->icon = str(o, "Icon") && *str(o, "Icon") ? g_strdup(str(o, "Icon")) : NULL;
	it->extra = extraFields(o, ITEM_KEYS);
	return it;
}

static GPtrArray* readItems(JsonNode* n, GPtrArray* dropped)
{
	GPtrArray* items = itemsNew();
	JsonArray* a;

	if (!n || !JSON_NODE_HOLDS_ARRAY(n)) return items;
	a = json_node_get_array(n);
	for (guint i = 0; i < json_array_get_length(a); i++)
	{
		JsonNode* e = json_array_get_element(a, i);
		Item* it = readItem(e, FALSE, dropped);
		if (it) g_ptr_array_add(items, it);
		else g_ptr_array_add(dropped, json_node_copy(e));
	}
	return items;
}

static const char* const MONITOR_KEYS[] = { "Id", "Device", "Width", "Height", "Items", NULL };
static const char* const CONFIG_KEYS[] = {
	"Language", "IconSize", "ZoomSize", "Edge", "Monitor", "AllMonitors", "Style", "PanelOpacity", "ReserveSpace",
	"AutoHide", "ShowRunningApps", "LockItems", "Backdrop", "Appearance", "Accent", "CheckUpdates",
	"LastUpdateCheck", "Items", "PerMonitor", "MonitorDocks", NULL
};

void configDefaults(void)
{
	if (gCfg.items) g_ptr_array_unref(gCfg.items);
	if (gCfg.monitorDocks) g_ptr_array_unref(gCfg.monitorDocks);
	if (gCfg.extra) json_object_unref(gCfg.extra);
	g_free(gCfg.monitor);
	memset(&gCfg, 0, sizeof gCfg);
	gCfg.iconSize = 40;
	gCfg.zoomSize = 80;
	gCfg.edge = EDGE_LEFT;
	gCfg.style = STYLE_DOCK;
	gCfg.panelOpacity = 55;
	gCfg.reserve = TRUE;
	gCfg.showRunning = TRUE;
	gCfg.checkUpdates = TRUE;
	gCfg.monitor = g_strdup("");
	gCfg.items = itemsNew();
	gCfg.monitorDocks = g_ptr_array_new_with_free_func(monitorDockFree);
}

/* Reads the settings from text. FALSE when it is not a JSON object at all. What could not be
 * read is added to *dropped (as JSON nodes), which the caller frees. */
gboolean configFromJson(const char* json, GPtrArray** dropped)
{
	JsonParser* p = json_parser_new();
	JsonObject* o;
	JsonNode* n;
	const char* s;
	gint64 v;

	*dropped = g_ptr_array_new_with_free_func((GDestroyNotify)json_node_unref);
	configDefaults();
	if (!json_parser_load_from_data(p, json, -1, NULL) || !JSON_NODE_HOLDS_OBJECT(json_parser_get_root(p)))
	{
		g_object_unref(p);
		return FALSE;
	}
	o = json_node_get_object(json_parser_get_root(p));
	if ((s = str(o, "Language"))) gLang = pick(LANGS, s, gLang);
	if (num(o, "IconSize", &v)) gCfg.iconSize = CLAMP(v, ICON_MIN, ICON_MAX);
	if (num(o, "ZoomSize", &v)) gCfg.zoomSize = CLAMP(v, gCfg.iconSize, 2 * gCfg.iconSize);
	gCfg.zoomSize = CLAMP(gCfg.zoomSize, gCfg.iconSize, 2 * gCfg.iconSize);
	gCfg.edge = pick(EDGES, str(o, "Edge"), gCfg.edge);
	if ((s = str(o, "Monitor"))) { g_free(gCfg.monitor); gCfg.monitor = g_strdup(s); }
	flag(o, "AllMonitors", &gCfg.allMonitors);
	gCfg.style = pick(STYLES, str(o, "Style"), gCfg.style);
	if (num(o, "PanelOpacity", &v)) gCfg.panelOpacity = CLAMP(v, 0, 100);
	flag(o, "ReserveSpace", &gCfg.reserve);
	flag(o, "AutoHide", &gCfg.autoHide);
	flag(o, "ShowRunningApps", &gCfg.showRunning);
	flag(o, "LockItems", &gCfg.lock);
	gCfg.backdrop = pick(BACKDROPS, str(o, "Backdrop"), gCfg.backdrop);
	gCfg.look = pick(LOOKS, str(o, "Appearance"), gCfg.look);
	gCfg.accent = accentFromKey(str(o, "Accent"));
	flag(o, "CheckUpdates", &gCfg.checkUpdates);
	if (num(o, "LastUpdateCheck", &v)) gCfg.lastUpdateCheck = v;
	flag(o, "PerMonitor", &gCfg.perMonitor);
	g_ptr_array_unref(gCfg.items);
	gCfg.items = readItems(json_object_get_member(o, "Items"), *dropped);
	n = json_object_get_member(o, "MonitorDocks");
	if (n && JSON_NODE_HOLDS_ARRAY(n))
	{
		JsonArray* a = json_node_get_array(n);
		for (guint i = 0; i < json_array_get_length(a); i++)
		{
			JsonNode* e = json_array_get_element(a, i);
			JsonObject* mo = JSON_NODE_HOLDS_OBJECT(e) ? json_node_get_object(e) : NULL;
			MonitorDock* m;
			gint64 w = 0, h = 0;

			if (!mo || !str(mo, "Id")) { g_ptr_array_add(*dropped, json_node_copy(e)); continue; }
			m = g_new0(MonitorDock, 1);
			m->id = g_strdup(str(mo, "Id"));
			m->device = g_strdup(str(mo, "Device") ? str(mo, "Device") : "");
			num(mo, "Width", &w);
			num(mo, "Height", &h);
			m->width = w;
			m->height = h;
			m->items = readItems(json_object_get_member(mo, "Items"), *dropped);
			m->extra = extraFields(mo, MONITOR_KEYS);
			g_ptr_array_add(gCfg.monitorDocks, m);
		}
	}
	gCfg.extra = extraFields(o, CONFIG_KEYS);
	g_object_unref(p);
	return TRUE;
}

/* ------------------------------------------------------------------ writing */

static void addExtra(JsonBuilder* b, JsonObject* extra)
{
	GList* names;
	if (!extra) return;
	names = json_object_get_members(extra);
	for (GList* l = names; l; l = l->next)
	{
		json_builder_set_member_name(b, l->data);
		json_builder_add_value(b, json_node_copy(json_object_get_member(extra, l->data)));
	}
	g_list_free(names);
}

static void writeItems(JsonBuilder* b, GPtrArray* items)
{
	json_builder_begin_array(b);
	for (guint i = 0; i < items->len; i++)
	{
		Item* it = items->pdata[i];
		json_builder_begin_object(b);
		json_builder_set_member_name(b, "Name");
		json_builder_add_string_value(b, it->name);
		json_builder_set_member_name(b, "Path");
		json_builder_add_string_value(b, it->path);
		if (it->args) { json_builder_set_member_name(b, "Arguments"); json_builder_add_string_value(b, it->args); }
		if (it->icon) { json_builder_set_member_name(b, "Icon"); json_builder_add_string_value(b, it->icon); }
		if (it->stack) { json_builder_set_member_name(b, "Stack"); writeItems(b, it->stack); }
		addExtra(b, it->extra);
		json_builder_end_object(b);
	}
	json_builder_end_array(b);
}

#define SET_STR(k, v)  (json_builder_set_member_name(b, k), json_builder_add_string_value(b, v))
#define SET_INT(k, v)  (json_builder_set_member_name(b, k), json_builder_add_int_value(b, v))
#define SET_BOOL(k, v) (json_builder_set_member_name(b, k), json_builder_add_boolean_value(b, v))

char* configToJson(void)
{
	JsonBuilder* b = json_builder_new();
	JsonGenerator* g;
	JsonNode* root;
	char* text;

	json_builder_begin_object(b);
	SET_STR("Language", LANGS[gLang]);
	SET_INT("IconSize", gCfg.iconSize);
	SET_INT("ZoomSize", gCfg.zoomSize);
	SET_STR("Edge", EDGES[gCfg.edge]);
	SET_STR("Monitor", gCfg.monitor);
	SET_BOOL("AllMonitors", gCfg.allMonitors);
	SET_STR("Style", STYLES[gCfg.style]);
	SET_INT("PanelOpacity", gCfg.panelOpacity);
	SET_BOOL("ReserveSpace", gCfg.reserve);
	SET_BOOL("AutoHide", gCfg.autoHide);
	SET_BOOL("ShowRunningApps", gCfg.showRunning);
	SET_BOOL("LockItems", gCfg.lock);
	SET_STR("Backdrop", BACKDROPS[gCfg.backdrop]);
	SET_STR("Appearance", LOOKS[gCfg.look]);
	SET_STR("Accent", ACCENTS[gCfg.accent].key);
	SET_BOOL("CheckUpdates", gCfg.checkUpdates);
	SET_INT("LastUpdateCheck", gCfg.lastUpdateCheck);
	json_builder_set_member_name(b, "Items");
	writeItems(b, gCfg.items);
	SET_BOOL("PerMonitor", gCfg.perMonitor);
	json_builder_set_member_name(b, "MonitorDocks");
	json_builder_begin_array(b);
	for (guint i = 0; i < gCfg.monitorDocks->len; i++)
	{
		MonitorDock* m = gCfg.monitorDocks->pdata[i];
		json_builder_begin_object(b);
		SET_STR("Id", m->id);
		SET_STR("Device", m->device);
		SET_INT("Width", m->width);
		SET_INT("Height", m->height);
		json_builder_set_member_name(b, "Items");
		writeItems(b, m->items);
		addExtra(b, m->extra);
		json_builder_end_object(b);
	}
	json_builder_end_array(b);
	addExtra(b, gCfg.extra);
	json_builder_end_object(b);

	root = json_builder_get_root(b);
	g = json_generator_new();
	json_generator_set_pretty(g, TRUE);
	json_generator_set_indent(g, 2);
	json_generator_set_root(g, root);
	text = json_generator_to_data(g, NULL);
	json_node_unref(root);
	g_object_unref(g);
	g_object_unref(b);
	return text;
}

char* configPath(void)
{
	return g_build_filename(gConfigDir, "config.json", NULL);
}

static char* datedName(const char* kind)
{
	GDateTime* now = g_date_time_new_now_local();
	char* stamp = g_date_time_format(now, "%Y%m%d-%H%M%S");
	char* name = g_strdup_printf("config.%s-%s.json", kind, stamp);
	char* path = g_build_filename(gConfigDir, name, NULL);
	g_free(stamp);
	g_free(name);
	g_date_time_unref(now);
	return path;
}

void configSave(void)
{
	char* path = configPath();
	char* prev = g_build_filename(gConfigDir, "config.previous.json", NULL);
	char* old = NULL;
	char* text = configToJson();
	GError* err = NULL;

	g_mkdir_with_parents(gConfigDir, 0700);
	/* the version before this save, so a bad change can be undone by hand */
	if (g_file_get_contents(path, &old, NULL, NULL) && strcmp(old, text)) g_file_set_contents(prev, old, -1, NULL);
	if (!old || strcmp(old, text))
		if (!g_file_set_contents(path, text, -1, &err))
		{
			logLine("config.json could not be written: %s", err->message);
			g_error_free(err);
		}
	g_free(old);
	g_free(text);
	g_free(prev);
	g_free(path);
}

static void writeDropped(const char* whole, GPtrArray* dropped)
{
	JsonArray* a = json_array_new();
	JsonNode* root = json_node_new(JSON_NODE_ARRAY);
	char *dpath = datedName("dropped"), *ppath = datedName("partial"), *text;

	for (guint i = 0; i < dropped->len; i++) json_array_add_element(a, json_node_copy(dropped->pdata[i]));
	json_node_take_array(root, a);
	text = json_to_string(root, TRUE);
	g_file_set_contents(dpath, text, -1, NULL);
	g_file_set_contents(ppath, whole, -1, NULL);
	logLine("%u part(s) of config.json could not be read: kept in %s", dropped->len, dpath);
	g_free(text);
	json_node_unref(root);
	g_free(dpath);
	g_free(ppath);
}

void configLoad(void)
{
	char* path = configPath();
	char* text = NULL;
	GPtrArray* dropped = NULL;

	if (!g_file_get_contents(path, &text, NULL, NULL))
	{
		/* the first start: the usual applications of this computer */
		configDefaults();
		g_ptr_array_unref(gCfg.items);
		gCfg.items = defaultItems();
		configSave();
	}
	else if (!configFromJson(text, &dropped))
	{
		char* partial = datedName("partial");
		g_rename(path, partial);
		logLine("config.json could not be read at all: set aside as %s", partial);
		g_free(partial);
		configDefaults();
		g_ptr_array_unref(gCfg.items);
		gCfg.items = defaultItems();
		configSave();
	}
	else if (dropped->len)
	{
		writeDropped(text, dropped);
		configSave();
	}
	if (dropped) g_ptr_array_unref(dropped);
	g_free(text);
	g_free(path);
}

/* ------------------------------------------------------------------ screens */

/* A screen as Muelle recognises it after a restart or a change of order: who made it, its model
 * and the connector it is plugged into. */
char* monitorId(GdkMonitor* mon)
{
	const char* maker = gdk_monitor_get_manufacturer(mon);
	const char* model = gdk_monitor_get_model(mon);
	const char* conn = gdk_monitor_get_connector(mon);
	return g_strdup_printf("%s|%s|%s", maker ? maker : "", model ? model : "", conn ? conn : "");
}

/* The entry of a screen: the one with the same id, or else one with the same connector and size
 * that no connected screen claims by its id. */
MonitorDock* monitorDockFind(const char* id, const char* device, int width, int height, char** connectedIds)
{
	for (guint i = 0; i < gCfg.monitorDocks->len; i++)
	{
		MonitorDock* m = gCfg.monitorDocks->pdata[i];
		if (id && *id && !g_ascii_strcasecmp(m->id, id)) return m;
	}
	for (guint i = 0; i < gCfg.monitorDocks->len; i++)
	{
		MonitorDock* m = gCfg.monitorDocks->pdata[i];
		if (!g_ascii_strcasecmp(m->device, device ? device : "") && m->width == width && m->height == height
		    && (!connectedIds || !g_strv_contains((const char* const*)connectedIds, m->id)))
			return m;
	}
	return NULL;
}

static char** connectedIds(void)
{
	GListModel* mons = gdk_display_get_monitors(gdk_display_get_default());
	guint n = g_list_model_get_n_items(mons);
	char** ids = g_new0(char*, n + 1);

	for (guint i = 0; i < n; i++)
	{
		GdkMonitor* m = g_list_model_get_item(mons, i);
		ids[i] = monitorId(m);
		g_object_unref(m);
	}
	return ids;
}

/* The icons a screen shows: the common ones, or its own (a screen seen for the first time
 * starts with a copy of the common ones). */
GPtrArray* itemsForMonitor(GdkMonitor* mon)
{
	GdkRectangle g;
	char *id, **ids;
	const char* conn;
	MonitorDock* m;

	if (!gCfg.perMonitor || !mon) return gCfg.items;
	gdk_monitor_get_geometry(mon, &g);
	id = monitorId(mon);
	conn = gdk_monitor_get_connector(mon);
	ids = connectedIds();
	m = monitorDockFind(id, conn, g.width, g.height, ids);
	if (!m)
	{
		m = g_new0(MonitorDock, 1);
		m->items = itemsCopy(gCfg.items);
		g_ptr_array_add(gCfg.monitorDocks, m);
	}
	/* what it is called now, for the next time */
	g_free(m->id); m->id = g_strdup(id);
	g_free(m->device); m->device = g_strdup(conn ? conn : "");
	m->width = g.width;
	m->height = g.height;
	g_strfreev(ids);
	g_free(id);
	return m->items;
}

/* ------------------------------------------------------------------ start with the session */

static char* autostartPath(void)
{
	return g_build_filename(g_get_user_config_dir(), "autostart", APP_ID ".desktop", NULL);
}

gboolean autostartEnabled(void)
{
	char* p = autostartPath();
	GKeyFile* k = g_key_file_new();
	gboolean on = g_key_file_load_from_file(k, p, G_KEY_FILE_NONE, NULL)
	              && !g_key_file_get_boolean(k, G_KEY_FILE_DESKTOP_GROUP, G_KEY_FILE_DESKTOP_KEY_HIDDEN, NULL);
	g_key_file_free(k);
	g_free(p);
	return on;
}

/* The desktop starts what ~/.config/autostart lists (the XDG rule all desktops follow). */
gboolean autostartSet(gboolean on)
{
	char* p = autostartPath();
	gboolean ok;

	if (!on) ok = g_unlink(p) == 0 || !g_file_test(p, G_FILE_TEST_EXISTS);
	else
	{
		char* dir = g_path_get_dirname(p);
		const char* text =
			"[Desktop Entry]\n"
			"Type=Application\n"
			"Name=Muelle\n"
			"Exec=muelle\n"
			"Icon=" APP_ID "\n"
			"X-GNOME-Autostart-enabled=true\n"
			"NoDisplay=true\n";
		g_mkdir_with_parents(dir, 0700);
		ok = g_file_set_contents(p, text, -1, NULL);
		g_free(dir);
	}
	g_free(p);
	return ok;
}
