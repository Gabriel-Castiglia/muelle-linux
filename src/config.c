/**
  config.c
  Muelle for Linux: a dock, floating like the Mac's or fixed like Ubuntu's.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: November 30, 2026
  SPDX-License-Identifier: GPL-2.0-only

  The settings, in ~/.config/muelle/config.json. Every save first keeps the file as it was in
  config.previous.json (if it was a settings file at all). What this version cannot read is
  dropped alone, never the whole list: an icon or a value it does not understand goes to
  config.dropped-<date>.json and the whole file as it was to config.partial-<date>.json. A file
  that is not settings at all is set aside the same way, and config.previous.json is read in
  its place; only when that one cannot be read either does Muelle start over with the factory
  settings. A file that is there but cannot be opened is left as it is until something is saved.
  When another version of Muelle reads the file for the first time (it was updated or went back),
  a copy is kept as config.before-<version>.json. Fields written by a newer version are kept and
  written back. Also the entry in
  ~/.config/autostart that starts Muelle with the session.
**/

#include "muelle.h"

#include <glib/gstdio.h>

Config gCfg;

static const char* const EDGES[] = { "left", "right", "top", "bottom", NULL };
static const char* const STYLES[] = { "dock", "panel", NULL };
static const char* const BACKDROPS[] = { "glass", "transparent", NULL };
static const char* const LOOKS[] = { "system", "light", "dark", NULL };

static gboolean gUnread;                /* config.json is there and could not be opened: not written over */
static gboolean gDropped, gPreviousKept;        /* part of it could not be read; see configSave() */
static guint gSaveTimer;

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

static GPtrArray* itemsCopy(GPtrArray* items);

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

static GPtrArray* itemsCopy(GPtrArray* items)
{
	GPtrArray* c = itemsNew();
	for (guint i = 0; items && i < items->len; i++) g_ptr_array_add(c, itemCopy(items->pdata[i]));
	return c;
}

/* Puts an icon in a list (of the dock or of a stack) at a position, or at its end (-1). One the list
 * already has, with the same arguments, is not repeated: it is freed. */
gboolean itemsAdd(GPtrArray* list, Item* it, int at)
{
	for (guint i = 0; !itemIsStack(it) && i < list->len; i++)
	{
		const Item* have = list->pdata[i];
		if (itemIsStack(have) || strcmp(have->path, it->path) || g_strcmp0(have->args, it->args)) continue;
		itemFree(it);
		return FALSE;
	}
	g_ptr_array_insert(list, at < 0 || at > (int)list->len ? -1 : at, it);
	return TRUE;
}

/* Whether a list of icons is one the docks use with the current option: a screen's own when each
 * screen has its own icons, the common one otherwise. Only the address is looked at. */
gboolean itemsInUse(const GPtrArray* list)
{
	if (!gCfg.perMonitor) return list && list == gCfg.items;
	for (guint i = 0; i < gCfg.monitorDocks->len; i++)
		if (((MonitorDock*)gCfg.monitorDocks->pdata[i])->items == list) return TRUE;
	return FALSE;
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

/* The text of a member, or NULL if it is not there or is not text. */
const char* jsonText(JsonObject* o, const char* key)
{
	JsonNode* n = json_object_get_member(o, key);
	return n && JSON_NODE_HOLDS_VALUE(n) && json_node_get_value_type(n) == G_TYPE_STRING ? json_node_get_string(n) : NULL;
}

/* A setting that is there but cannot be read (of another type, or a value this version does not
 * know) goes to the dropped list with its name. */
static void dropMember(JsonObject* o, const char* key, GPtrArray* dropped)
{
	JsonNode* n = json_object_get_member(o, key);
	JsonNode* whole;
	JsonObject* m;

	if (!n || JSON_NODE_HOLDS_NULL(n)) return;
	m = json_object_new();
	json_object_set_member(m, key, json_node_copy(n));
	whole = json_node_new(JSON_NODE_OBJECT);
	json_node_take_object(whole, m);
	g_ptr_array_add(dropped, whole);
}

/* Each of these leaves the value as it was when the setting is missing or cannot be read. */
static void readPick(JsonObject* o, const char* key, const char* const* names, int* out, GPtrArray* dropped)
{
	const char* s = jsonText(o, key);
	for (int i = 0; s && names[i]; i++)
		if (!g_ascii_strcasecmp(names[i], s)) { *out = i; return; }
	dropMember(o, key, dropped);
}

static gboolean num(JsonObject* o, const char* key, gint64* out)
{
	JsonNode* n = json_object_get_member(o, key);
	if (!n || !JSON_NODE_HOLDS_VALUE(n) || json_node_get_value_type(n) != G_TYPE_INT64) return FALSE;
	*out = json_node_get_int(n);
	return TRUE;
}

static void readNum(JsonObject* o, const char* key, int lo, int hi, int* out, GPtrArray* dropped)
{
	gint64 v;
	if (num(o, key, &v)) *out = CLAMP(v, lo, hi);
	else dropMember(o, key, dropped);
}

static void readFlag(JsonObject* o, const char* key, gboolean* out, GPtrArray* dropped)
{
	JsonNode* n = json_object_get_member(o, key);
	if (n && JSON_NODE_HOLDS_VALUE(n) && json_node_get_value_type(n) == G_TYPE_BOOLEAN) *out = json_node_get_boolean(n);
	else dropMember(o, key, dropped);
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

static const char* const ITEM_KEYS[] = { "Name", "Path", "Arguments", "Icon", "Stack", NULL };

/* One icon, or NULL when it cannot be read (it then goes to the dropped list). A stack holds no
 * stacks. */
static Item* readItem(JsonNode* n, gboolean inStack, GPtrArray* dropped)
{
	JsonObject* o;
	JsonNode* st;
	const char *name, *path, *icon;
	Item* it;

	if (!JSON_NODE_HOLDS_OBJECT(n)) return NULL;
	o = json_node_get_object(n);
	name = jsonText(o, "Name");
	path = jsonText(o, "Path");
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
		it = itemNew(name, path, jsonText(o, "Arguments"));
	}
	icon = jsonText(o, "Icon");
	it->icon = icon && *icon ? g_strdup(icon) : NULL;
	it->extra = extraFields(o, ITEM_KEYS);
	return it;
}

/* The "Items" of the settings or of a screen. */
static GPtrArray* readItems(JsonObject* o, GPtrArray* dropped)
{
	JsonNode* n = json_object_get_member(o, "Items");
	GPtrArray* items = itemsNew();
	JsonArray* a;

	if (!n || !JSON_NODE_HOLDS_ARRAY(n)) { dropMember(o, "Items", dropped); return items; }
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
	"Language", "IconSize", "ZoomSize", "Edge", "Monitor", "MonitorId", "MonitorWidth", "MonitorHeight", "AllMonitors",
	"Style", "PanelOpacity", "ReserveSpace", "AutoHide", "ShowRunningApps", "LockItems", "Backdrop", "Appearance",
	"Accent", "CheckUpdates", "LastUpdateCheck", "Items", "PerMonitor", "MonitorDocks", "SavedBy", NULL
};

void configDefaults(void)
{
	if (gCfg.items) g_ptr_array_unref(gCfg.items);
	if (gCfg.monitorDocks) g_ptr_array_unref(gCfg.monitorDocks);
	if (gCfg.extra) json_object_unref(gCfg.extra);
	g_free(gCfg.monitor);
	g_free(gCfg.monitorId);
	g_free(gCfg.savedBy);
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
	gCfg.monitorId = g_strdup("");
	gCfg.items = itemsNew();
	gCfg.monitorDocks = g_ptr_array_new_with_free_func(monitorDockFree);
	gUnread = gDropped = gPreviousKept = FALSE;
}

/* The text parsed, or NULL when it is not a JSON object at all (not a settings file). */
static JsonParser* parseSettings(const char* json)
{
	JsonParser* p = json_parser_new();
	if (json_parser_load_from_data(p, json, -1, NULL) && JSON_NODE_HOLDS_OBJECT(json_parser_get_root(p))) return p;
	g_object_unref(p);
	return NULL;
}

/* Reads the settings from text. FALSE when it is not a JSON object at all. What could not be
 * read is added to *dropped (as JSON nodes), which the caller frees. */
gboolean configFromJson(const char* json, GPtrArray** dropped)
{
	JsonParser* p;
	JsonObject* o;
	JsonNode* n;
	const char* s;
	gint64 v;

	*dropped = g_ptr_array_new_with_free_func((GDestroyNotify)json_node_unref);
	configDefaults();
	if (!(p = parseSettings(json))) return FALSE;
	o = json_node_get_object(json_parser_get_root(p));
	readPick(o, "Language", LANG_CODES, &gLang, *dropped);
	readNum(o, "IconSize", ICON_MIN, ICON_MAX, &gCfg.iconSize, *dropped);
	readNum(o, "ZoomSize", 0, 2 * ICON_MAX, &gCfg.zoomSize, *dropped);
	gCfg.zoomSize = CLAMP(gCfg.zoomSize, gCfg.iconSize, 2 * gCfg.iconSize);
	readPick(o, "Edge", EDGES, &gCfg.edge, *dropped);
	if ((s = jsonText(o, "Monitor"))) { g_free(gCfg.monitor); gCfg.monitor = g_strdup(s); }
	else dropMember(o, "Monitor", *dropped);
	if ((s = jsonText(o, "MonitorId"))) { g_free(gCfg.monitorId); gCfg.monitorId = g_strdup(s); }
	else dropMember(o, "MonitorId", *dropped);
	readNum(o, "MonitorWidth", 0, G_MAXINT, &gCfg.monitorWidth, *dropped);
	readNum(o, "MonitorHeight", 0, G_MAXINT, &gCfg.monitorHeight, *dropped);
	readFlag(o, "AllMonitors", &gCfg.allMonitors, *dropped);
	readPick(o, "Style", STYLES, &gCfg.style, *dropped);
	readNum(o, "PanelOpacity", 0, 100, &gCfg.panelOpacity, *dropped);
	readFlag(o, "ReserveSpace", &gCfg.reserve, *dropped);
	readFlag(o, "AutoHide", &gCfg.autoHide, *dropped);
	readFlag(o, "ShowRunningApps", &gCfg.showRunning, *dropped);
	readFlag(o, "LockItems", &gCfg.lock, *dropped);
	readPick(o, "Backdrop", BACKDROPS, &gCfg.backdrop, *dropped);
	readPick(o, "Appearance", LOOKS, &gCfg.look, *dropped);
	s = jsonText(o, "Accent");
	gCfg.accent = accentFromKey(s);
	if (g_strcmp0(s, ACCENTS[gCfg.accent].key)) dropMember(o, "Accent", *dropped);
	readFlag(o, "CheckUpdates", &gCfg.checkUpdates, *dropped);
	if (num(o, "LastUpdateCheck", &v)) gCfg.lastUpdateCheck = v;
	else dropMember(o, "LastUpdateCheck", *dropped);
	if ((s = jsonText(o, "SavedBy"))) gCfg.savedBy = g_strdup(s);
	readFlag(o, "PerMonitor", &gCfg.perMonitor, *dropped);
	g_ptr_array_unref(gCfg.items);
	gCfg.items = readItems(o, *dropped);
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

			if (!mo || !jsonText(mo, "Id")) { g_ptr_array_add(*dropped, json_node_copy(e)); continue; }
			m = g_new0(MonitorDock, 1);
			m->id = g_strdup(jsonText(mo, "Id"));
			m->device = g_strdup(jsonText(mo, "Device") ? jsonText(mo, "Device") : "");
			num(mo, "Width", &w);
			num(mo, "Height", &h);
			m->width = w;
			m->height = h;
			m->items = readItems(mo, *dropped);
			m->extra = extraFields(mo, MONITOR_KEYS);
			g_ptr_array_add(gCfg.monitorDocks, m);
		}
	}
	else dropMember(o, "MonitorDocks", *dropped);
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
	SET_STR("Language", LANG_CODES[gLang]);
	SET_INT("IconSize", gCfg.iconSize);
	SET_INT("ZoomSize", gCfg.zoomSize);
	SET_STR("Edge", EDGES[gCfg.edge]);
	SET_STR("Monitor", gCfg.monitor);
	SET_STR("MonitorId", gCfg.monitorId);
	SET_INT("MonitorWidth", gCfg.monitorWidth);
	SET_INT("MonitorHeight", gCfg.monitorHeight);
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
	SET_STR("SavedBy", MUELLE_VERSION_STR);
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

static char* previousPath(void)
{
	return g_build_filename(gConfigDir, "config.previous.json", NULL);
}

/* Whether text is a settings file at all, which a copy must be worth keeping. */
static gboolean settingsText(const char* text)
{
	JsonParser* p = parseSettings(text);
	if (p) g_object_unref(p);
	return p != NULL;
}

/* config.json put aside whole, as config.partial-<date>.json, whose path is returned. */
static char* setAside(const char* path)
{
	char* partial = datedName("partial");
	g_rename(path, partial);
	return partial;
}

void configSave(void)
{
	char* path = configPath();
	char* prev = previousPath();
	char* old = NULL;
	char* text = configToJson();
	GError* err = NULL;

	if (gSaveTimer) { g_source_remove(gSaveTimer); gSaveTimer = 0; }
	g_mkdir_with_parents(gConfigDir, 0700);
	if (gUnread)
	{
		char* aside = setAside(path);
		logLine("config.json, which could not be opened, set aside as %s", aside);
		g_free(aside);
		gUnread = FALSE;
	}
	/* the version before this save, so a bad change can be undone by hand (and the start can fall
	 * back on it); a file that is not settings at all never replaces it, and when part of the file
	 * could not be read at the start, the one that still has it stays until Muelle closes */
	if (g_file_get_contents(path, &old, NULL, NULL) && strcmp(old, text) && settingsText(old) && !(gDropped && gPreviousKept))
		gPreviousKept = g_file_set_contents(prev, old, -1, NULL);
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

static gboolean saveNow(gpointer data)
{
	(void)data;
	gSaveTimer = 0;
	configSave();
	return G_SOURCE_REMOVE;
}

/* A slider sends many values: they are written once, and config.previous.json is the file from
 * before all of them. */
void configSaveSoon(void)
{
	if (gSaveTimer) g_source_remove(gSaveTimer);
	gSaveTimer = g_timeout_add(500, saveNow, NULL);
}

void configFlush(void)
{
	if (gSaveTimer) configSave();
}

/* What could not be read, and the whole file it came from (NULL: none to keep). */
static void writeDropped(const char* whole, GPtrArray* dropped)
{
	JsonArray* a = json_array_new();
	JsonNode* root = json_node_new(JSON_NODE_ARRAY);
	char *dpath = datedName("dropped"), *ppath = datedName("partial"), *text;

	for (guint i = 0; i < dropped->len; i++) json_array_add_element(a, json_node_copy(dropped->pdata[i]));
	json_node_take_array(root, a);
	text = json_to_string(root, TRUE);
	g_file_set_contents(dpath, text, -1, NULL);
	if (whole) g_file_set_contents(ppath, whole, -1, NULL);
	logLine("%u part(s) of config.json could not be read: kept in %s", dropped->len, dpath);
	g_free(text);
	json_node_unref(root);
	g_free(dpath);
	g_free(ppath);
}

/* When another version of Muelle reads the settings for the first time, the text it read is kept
 * first as config.before-<version>.json (once for each version). */
static void keepBeforeVersion(const char* text)
{
	char* name;
	char* path;

	if (!g_strcmp0(gCfg.savedBy, MUELLE_VERSION_STR)) return;
	name = g_strdup_printf("config.before-%s.json", MUELLE_VERSION_STR);
	path = g_build_filename(gConfigDir, name, NULL);
	g_mkdir_with_parents(gConfigDir, 0700);
	if (!g_file_test(path, G_FILE_TEST_EXISTS) && !g_file_set_contents(path, text, -1, NULL))
		logLine("config.json could not be kept as %s", name);
	g_free(path);
	g_free(name);
}

/* The settings of a first start: the usual applications of this computer. */
static void factorySettings(void)
{
	configDefaults();
	g_ptr_array_unref(gCfg.items);
	gCfg.items = defaultItems();
}

/* The copy before the last save in place of config.json, if that one reads; the factory settings
 * when it does not. Returns what was done, for the log. */
static const char* readEarlier(void)
{
	char* prev = previousPath();
	char* text = NULL;
	GPtrArray* dropped = NULL;
	gboolean read = g_file_get_contents(prev, &text, NULL, NULL) && configFromJson(text, &dropped);

	if (!read) factorySettings();
	else keepBeforeVersion(text);
	/* what the earlier copy could not give is kept as well (that copy stays whole until a later save) */
	if (read && dropped->len) writeDropped(NULL, dropped);
	if (dropped) g_ptr_array_unref(dropped);
	g_free(text);
	g_free(prev);
	return read ? "config.previous.json read instead" : "back to the factory settings";
}

/* config.json is not settings at all: it is set aside whole, and the earlier copy read. */
static void recover(const char* path)
{
	char* partial = setAside(path);
	logLine("config.json could not be read at all: set aside as %s; %s", partial, readEarlier());
	configSave();
	g_free(partial);
}

void configLoad(void)
{
	char* path = configPath();
	char* text = NULL;
	GPtrArray* dropped = NULL;
	GError* err = NULL;

	if (!g_file_get_contents(path, &text, NULL, &err))
	{
		if (g_error_matches(err, G_FILE_ERROR, G_FILE_ERROR_NOENT))
		{
			factorySettings();
			configSave();
		}
		else
		{
			/* it is there (no permission, a disk or network error): nothing is written over it */
			logLine("config.json could not be opened (%s): %s", err->message, readEarlier());
			gUnread = TRUE;
		}
		g_error_free(err);
	}
	else if (!configFromJson(text, &dropped)) recover(path);
	else
	{
		keepBeforeVersion(text);
		if (dropped->len)
		{
			writeDropped(text, dropped);
			gDropped = TRUE;
			configSave();
		}
	}
	if (dropped) g_ptr_array_unref(dropped);
	g_free(text);
	g_free(path);
}

/* ------------------------------------------------------------------ screens */

/* A screen as Muelle recognises it after a restart or a change of order: who made it, its model
 * and the connector it is plugged into. */
static char* monitorId(GdkMonitor* mon)
{
	const char* maker = gdk_monitor_get_manufacturer(mon);
	const char* model = gdk_monitor_get_model(mon);
	const char* conn = gdk_monitor_get_connector(mon);
	return g_strdup_printf("%s|%s|%s", maker ? maker : "", model ? model : "", conn ? conn : "");
}

/* The chosen screen of the settings among n screens (their ids, connectors and sizes): the one
 * with its id, or else one on the same connector and, if the id is known, of the same size
 * (another screen may be on that connector now). -1 if there is none, or if the settings choose
 * no specific screen. */
int monitorMatch(guint n, char** ids, char** devices, const int* widths, const int* heights)
{
	gboolean known = gCfg.monitorId && *gCfg.monitorId;

	if (!*gCfg.monitor) return -1;
	for (guint i = 0; known && i < n; i++)
		if (!g_ascii_strcasecmp(ids[i], gCfg.monitorId)) return (int)i;
	for (guint i = 0; i < n; i++)
		if (!g_ascii_strcasecmp(devices[i], gCfg.monitor) && (!known || (widths[i] == gCfg.monitorWidth && heights[i] == gCfg.monitorHeight)))
			return (int)i;
	return -1;
}

/* The screen chosen in the settings if it is connected, else NULL (the display's list keeps it). */
GdkMonitor* monitorChosen(void)
{
	GListModel* mons = gdk_display_get_monitors(gdk_display_get_default());
	guint n = g_list_model_get_n_items(mons);
	char** ids = g_new0(char*, n + 1);
	char** devices = g_new0(char*, n + 1);
	int* widths = g_new0(int, n + 1);
	int* heights = g_new0(int, n + 1);
	GdkMonitor* found = NULL;
	int k;

	for (guint i = 0; i < n; i++)
	{
		GdkMonitor* m = g_list_model_get_item(mons, i);
		const char* conn = gdk_monitor_get_connector(m);
		GdkRectangle g;
		gdk_monitor_get_geometry(m, &g);
		ids[i] = monitorId(m);
		devices[i] = g_strdup(conn ? conn : "");
		widths[i] = g.width;
		heights[i] = g.height;
		g_object_unref(m);
	}
	if ((k = monitorMatch(n, ids, devices, widths, heights)) >= 0)
	{
		found = g_list_model_get_item(mons, (guint)k);
		g_object_unref(found);
	}
	g_strfreev(ids);
	g_strfreev(devices);
	g_free(widths);
	g_free(heights);
	return found;
}

/* Notes the specific screen that shows the dock (NULL: the primary one). Returns whether anything
 * changed. */
gboolean chooseMonitor(GdkMonitor* m)
{
	GdkRectangle g = { 0, 0, 0, 0 };
	const char* conn = m ? gdk_monitor_get_connector(m) : NULL;
	char* id = m ? monitorId(m) : g_strdup("");
	gboolean changed;

	if (m) gdk_monitor_get_geometry(m, &g);
	if (!conn) conn = "";
	changed = strcmp(gCfg.monitor, conn) || strcmp(gCfg.monitorId, id) || gCfg.monitorWidth != g.width || gCfg.monitorHeight != g.height;
	if (changed)
	{
		g_free(gCfg.monitor);
		gCfg.monitor = g_strdup(conn);
		g_free(gCfg.monitorId);
		gCfg.monitorId = id;
		id = NULL;
		gCfg.monitorWidth = g.width;
		gCfg.monitorHeight = g.height;
	}
	g_free(id);
	return changed;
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

/* Whether the entry is there and neither of the two ways desktops have of turning it off is used. */
gboolean autostartEnabled(void)
{
	static const char GNOME_ENABLED[] = "X-GNOME-Autostart-enabled";
	char* p = autostartPath();
	GKeyFile* k = g_key_file_new();
	gboolean on = g_key_file_load_from_file(k, p, G_KEY_FILE_NONE, NULL)
	              && !g_key_file_get_boolean(k, G_KEY_FILE_DESKTOP_GROUP, G_KEY_FILE_DESKTOP_KEY_HIDDEN, NULL)
	              && (!g_key_file_has_key(k, G_KEY_FILE_DESKTOP_GROUP, GNOME_ENABLED, NULL)
	                  || g_key_file_get_boolean(k, G_KEY_FILE_DESKTOP_GROUP, GNOME_ENABLED, NULL));
	g_key_file_free(k);
	g_free(p);
	return on;
}

/* This program as the Exec of a desktop entry: its full path, which does not depend on the PATH of
 * the session, in quotes, with the characters that mean something there escaped. */
static char* execLine(void)
{
	char* me = programFile("bin/muelle");
	GString* s = g_string_new("\"");

	for (const char* c = me; *c; c++)
	{
		if (strchr("\"`$\\", *c)) g_string_append_c(s, '\\');
		if (*c == '%') g_string_append_c(s, '%');
		g_string_append_c(s, *c);
	}
	g_string_append_c(s, '"');
	g_free(me);
	return g_string_free(s, FALSE);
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
		char* exec = execLine();
		GKeyFile* k = g_key_file_new();

		g_key_file_set_string(k, G_KEY_FILE_DESKTOP_GROUP, G_KEY_FILE_DESKTOP_KEY_TYPE, "Application");
		g_key_file_set_string(k, G_KEY_FILE_DESKTOP_GROUP, G_KEY_FILE_DESKTOP_KEY_NAME, "Muelle");
		g_key_file_set_string(k, G_KEY_FILE_DESKTOP_GROUP, G_KEY_FILE_DESKTOP_KEY_EXEC, exec);
		g_key_file_set_string(k, G_KEY_FILE_DESKTOP_GROUP, G_KEY_FILE_DESKTOP_KEY_ICON, APP_ID);
		g_key_file_set_boolean(k, G_KEY_FILE_DESKTOP_GROUP, "X-GNOME-Autostart-enabled", TRUE);
		g_key_file_set_boolean(k, G_KEY_FILE_DESKTOP_GROUP, G_KEY_FILE_DESKTOP_KEY_NO_DISPLAY, TRUE);
		g_mkdir_with_parents(dir, 0700);
		ok = g_key_file_save_to_file(k, p, NULL);
		g_key_file_free(k);
		g_free(exec);
		g_free(dir);
	}
	g_free(p);
	return ok;
}
