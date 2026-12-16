/**
  selftest.c
  Muelle for Linux: a dock, floating like the Mac's or fixed like Ubuntu's.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: November 30, 2026
  SPDX-License-Identifier: GPL-2.0-only

  muelle --selftest=LOG: checks in a temporary folder that stands in for the user's settings, so
  a running Muelle and its settings are never touched. The interface texts (every one in the
  three languages, with the same placeholders), the settings file (what this version cannot read
  is dropped alone and kept aside, fields of newer versions survive, the copy before each save,
  which a file that cannot be read falls back on), the icons per screen, which window belongs to
  which icon, the magnification, the start with the session, versions, the signature of a release
  and how an update is installed (by root alone, from a copy in a new folder under /var/cache;
  make check builds a helper of its own for that, which runs without root). With a display,
  also that closing a dock from outside quits Muelle. --network adds the latest release on
  GitHub, whose package must carry a valid signature. The exit code is the number of failures.
**/

#include "muelle.h"

#include <glib/gstdio.h>
#include <sys/wait.h>
#include <unistd.h>

static FILE* gLog;
static int gFails, gCount;

static void check(const char* what, gboolean ok)
{
	gCount++;
	if (!ok) gFails++;
	fprintf(gLog, "%s  %s\n", ok ? "ok  " : "FAIL", what);
}

static gboolean same(const char* a, const char* b)
{
	return g_strcmp0(a, b) == 0;
}

static void texts(void)
{
	int bad = 0;
	for (int id = 0; id < S_COUNT; id++)
	{
		const char* en;
		gLang = LANG_EN;
		en = T(id);
		for (int l = 0; l < LANG_COUNT; l++)
		{
			gLang = l;
			if (!*T(id) || !placeholdersMatch(en, T(id))) { bad++; fprintf(gLog, "      text %d, language %d\n", id, l); }
		}
	}
	gLang = LANG_EN;
	check("every text in the three languages, with the same placeholders", bad == 0);
	{
		char* t = TR(S_STACK_SHORTCUTS, "3");
		check("placeholders filled in", same(t, "stack, 3 shortcuts"));
		g_free(t);
	}
}

/* ------------------------------------------------------------------ the settings file */

static int countDropped(GPtrArray* d)
{
	int n = d ? (int)d->len : -1;
	if (d) g_ptr_array_unref(d);
	return n;
}

/* How many files of the settings folder start with prefix (and hold text, unless NULL). */
static int filesWith(const char* prefix, const char* text)
{
	GDir* dir = g_dir_open(gConfigDir, 0, NULL);
	const char* name;
	int n = 0;

	while (dir && (name = g_dir_read_name(dir)))
	{
		char* path = g_build_filename(gConfigDir, name, NULL);
		char* body = NULL;
		if (g_str_has_prefix(name, prefix) && (!text || (g_file_get_contents(path, &body, NULL, NULL) && strstr(body, text)))) n++;
		g_free(body);
		g_free(path);
	}
	if (dir) g_dir_close(dir);
	return n;
}

static void settingsFile(void)
{
	GPtrArray* dropped = NULL;
	char *json, *again, *path, *prev, *before, *text = NULL;
	gboolean ok;

	configDefaults();
	gCfg.iconSize = 48;
	gCfg.zoomSize = 90;
	gCfg.edge = EDGE_BOTTOM;
	gCfg.perMonitor = TRUE;
	g_ptr_array_add(gCfg.items, itemNew("Files", "nemo.desktop", NULL));
	{
		Item* st = itemNewStack("Tools");
		g_ptr_array_add(st->stack, itemNew("", "/usr/bin/true", "--x"));
		st->icon = g_strdup("/tmp/tools.png");
		g_ptr_array_add(gCfg.items, st);
	}
	json = configToJson();
	check("the settings read back as they were written",
	      configFromJson(json, &dropped) && countDropped(dropped) == 0 && gCfg.iconSize == 48 && gCfg.zoomSize == 90
	      && gCfg.edge == EDGE_BOTTOM && gCfg.perMonitor && gCfg.items->len == 2
	      && same(((Item*)gCfg.items->pdata[0])->name, "Files")
	      && itemIsStack(gCfg.items->pdata[1]) && ((Item*)gCfg.items->pdata[1])->stack->len == 1
	      && same(((Item*)((Item*)gCfg.items->pdata[1])->stack->pdata[0])->args, "--x")
	      && same(((Item*)gCfg.items->pdata[1])->icon, "/tmp/tools.png"));
	again = configToJson();
	check("writing them again gives the same file", same(json, again));
	g_free(again);
	g_free(json);

	check("fields of a newer version are kept, at every level",
	      configFromJson("{\"Future\": [1, 2], \"Items\": [{\"Path\": \"a.desktop\", \"Colour\": \"red\"}],"
	                     " \"MonitorDocks\": [{\"Id\": \"x\", \"Items\": [], \"Rotation\": 90}]}", &dropped)
	      && countDropped(dropped) == 0 && (json = configToJson())
	      && strstr(json, "\"Future\"") && strstr(json, "\"Colour\"") && strstr(json, "\"Rotation\""));
	g_free(json);

	check("an icon that cannot be read is dropped alone",
	      configFromJson("{\"IconSize\": 32, \"Items\": [{\"Path\": \"a.desktop\"}, {\"Name\": \"no path\"}, 7,"
	                     " {\"Stack\": [{\"Stack\": []}, {\"Path\": \"b.desktop\"}]}]}", &dropped)
	      && countDropped(dropped) == 3 && gCfg.iconSize == 32 && gCfg.items->len == 2
	      && ((Item*)gCfg.items->pdata[1])->stack->len == 1);
	check("values out of range are brought into it",
	      configFromJson("{\"IconSize\": 500, \"ZoomSize\": 5, \"PanelOpacity\": -4}", &dropped)
	      && countDropped(dropped) == 0 && gCfg.iconSize == ICON_MAX && gCfg.zoomSize == ICON_MAX
	      && gCfg.panelOpacity == 0);
	check("a setting that cannot be read (its type, or a value not known) is dropped alone, and kept with its name",
	      configFromJson("{\"Edge\": \"sideways\", \"IconSize\": \"big\", \"LockItems\": 1, \"Items\": 7, \"Accent\": \"mud\","
	                     " \"Style\": null, \"AutoHide\": true}", &dropped)
	      && dropped->len == 5 && gCfg.edge == EDGE_LEFT && gCfg.iconSize == 40 && !gCfg.lock && !gCfg.items->len
	      && gCfg.accent == 0 && gCfg.autoHide && JSON_NODE_HOLDS_OBJECT((JsonNode*)dropped->pdata[0])
	      && same(jsonText(json_node_get_object(dropped->pdata[0]), "IconSize"), "big"));
	countDropped(dropped);
	check("text that is not a settings file is refused", !configFromJson("[1, 2", &dropped) && countDropped(dropped) == 0);

	/* the files on disk: the copy before each save, and what is set aside */
	path = configPath();
	prev = g_build_filename(gConfigDir, "config.previous.json", NULL);
	configDefaults();
	configSave();
	gCfg.iconSize = 64;
	configSave();
	check("each save keeps the file before it", g_file_get_contents(prev, &text, NULL, NULL) && strstr(text, "\"IconSize\" : 40"));
	g_clear_pointer(&text, g_free);
	g_file_set_contents(path, "{\"Items\": [{\"Path\": \"a.desktop\"}, {\"Bad\": true}]}", -1, NULL);
	configLoad();
	check("what was dropped and the whole file are kept aside",
	      filesWith("config.partial-", NULL) == 1 && filesWith("config.dropped-", NULL) == 1 && gCfg.items->len == 1);
	gCfg.iconSize = 44;
	configSave();
	gCfg.iconSize = 48;
	configSave();
	check("and no save makes the earlier copy lose it before Muelle closes",
	      g_file_get_contents(prev, &text, NULL, NULL) && strstr(text, "\"Bad\""));
	g_clear_pointer(&text, g_free);

	/* the file of another version: a copy of it is kept first, once */
	before = g_build_filename(gConfigDir, "config.before-" MUELLE_VERSION_STR ".json", NULL);
	g_unlink(before);
	g_file_set_contents(path, "{\"IconSize\": 44, \"SavedBy\": \"older\"}", -1, NULL);
	configLoad();
	g_file_set_contents(path, "{\"IconSize\": 46, \"SavedBy\": \"another\"}", -1, NULL);
	configLoad();
	ok = filesWith("config.before-", NULL) == 1 && g_file_get_contents(before, &text, NULL, NULL) && strstr(text, "\"older\"");
	g_clear_pointer(&text, g_free);
	configSave();
	check("another version reading the file keeps a copy of it first, once, and the file then names this one",
	      ok && g_file_get_contents(path, &text, NULL, NULL) && strstr(text, "\"SavedBy\" : \"" MUELLE_VERSION_STR "\""));
	g_clear_pointer(&text, g_free);
	g_free(before);

	/* a file that is not settings at all: the copy before the last save, else the factory settings */
	configDefaults();
	gCfg.iconSize = 56;
	configSave();
	gCfg.iconSize = 64;
	configSave();
	g_file_set_contents(path, "{\"IconSize\": 72,", -1, NULL);
	configLoad();
	ok = gCfg.iconSize == 56 && filesWith("config.partial-", "\"IconSize\": 72,") == 1;
	g_file_set_contents(path, "not settings", -1, NULL);
	g_file_set_contents(prev, "nor this", -1, NULL);
	configLoad();
	check("a file that cannot be read at all is set aside, and the copy before the last save read instead "
	      "(the factory settings only when that one cannot be read either)", ok && gCfg.iconSize == 40);

	/* a save never puts a file that is not settings in place of the earlier copy */
	gCfg.iconSize = 56;
	configSave();
	gCfg.iconSize = 64;
	configSave();
	g_file_set_contents(path, "{\"IconSize\": 72,", -1, NULL);
	gCfg.iconSize = 80;
	configSave();
	check("a save keeps as the earlier copy only a file that reads as settings",
	      g_file_get_contents(prev, &text, NULL, NULL) && strstr(text, "\"IconSize\" : 56") && !strstr(text, "72,"));
	g_free(text);

	/* a config.json that is there but cannot be opened as a file: a folder stands in for it */
	g_unlink(path);
	ok = g_mkdir(path, 0700) == 0;
	configLoad();
	check("a file that cannot be opened is left as it is, and the copy before the last save read",
	      ok && gCfg.iconSize == 56 && g_file_test(path, G_FILE_TEST_IS_DIR));
	g_rmdir(path);
	configDefaults();
	g_free(prev);
	g_free(path);
}

static void lists(void)
{
	GPtrArray *own = itemsNew(), *common;

	configDefaults();
	common = gCfg.items;
	itemsAdd(common, itemNew("", "a.desktop", NULL), -1);
	itemsAdd(common, itemNew("", "/usr/bin/true", "--x"), -1);
	check("an icon goes where it is asked to, or at the end",
	      itemsAdd(common, itemNew("", "b.desktop", NULL), 1) && itemsAdd(common, itemNewStack("S"), 99) && common->len == 4
	      && same(((Item*)common->pdata[1])->path, "b.desktop") && itemIsStack(common->pdata[3]));
	check("one the list already has is not repeated, unless its arguments differ",
	      !itemsAdd(common, itemNew("Other name", "a.desktop", NULL), 0) && !itemsAdd(common, itemNew("", "/usr/bin/true", "--x"), 0)
	      && itemsAdd(common, itemNew("", "/usr/bin/true", "--y"), 0) && common->len == 5);
	check("only the lists the docks use are in use", itemsInUse(common) && !itemsInUse(own) && !itemsInUse(NULL));
	gCfg.perMonitor = TRUE;
	check("with each screen's own icons, the common ones are not", !itemsInUse(common));
	g_ptr_array_unref(own);
	configDefaults();
}

static void languages(void)
{
	check("language codes: es, es_AR.UTF-8, JA; not another language, nor one that only starts the same",
	      langFromCode("es") == LANG_ES && langFromCode("es_AR.UTF-8") == LANG_ES && langFromCode("JA") == LANG_JA
	      && langFromCode("en") == LANG_EN && langFromCode("fr") < 0 && langFromCode("est") < 0 && langFromCode("") < 0);
}

static void screens(void)
{
	MonitorDock* a = g_new0(MonitorDock, 1);
	MonitorDock* b = g_new0(MonitorDock, 1);
	char* connected[] = { (char*)"Dell|U2720|DP-1", NULL };

	configDefaults();
	a->id = g_strdup("Dell|U2720|DP-1"); a->device = g_strdup("DP-1"); a->width = 2560; a->height = 1440; a->items = itemsNew();
	b->id = g_strdup("LG|27UL|HDMI-1"); b->device = g_strdup("HDMI-1"); b->width = 1920; b->height = 1080; b->items = itemsNew();
	g_ptr_array_add(gCfg.monitorDocks, a);
	g_ptr_array_add(gCfg.monitorDocks, b);
	check("a screen is found by its maker, model and connector", monitorDockFind("dell|u2720|DP-1", "HDMI-2", 1, 1, connected) == a);
	check("else by its connector and size, if no connected screen claims that entry",
	      monitorDockFind("Other|X|HDMI-1", "HDMI-1", 1920, 1080, connected) == b
	      && monitorDockFind("Other|X|DP-1", "DP-1", 2560, 1440, connected) == NULL
	      && monitorDockFind("Other|X|HDMI-1", "HDMI-1", 1280, 1024, connected) == NULL);

	/* the specific screen chosen for the dock */
	{
		char* ids[] = { (char*)"Dell|U2720|DP-1", (char*)"LG|27UL|HDMI-1", NULL };
		char* devices[] = { (char*)"DP-1", (char*)"HDMI-1", NULL };
		char* swappedIds[] = { (char*)"LG|27UL|HDMI-1", (char*)"Dell|U2720|DP-1", NULL };
		char* swappedDevices[] = { (char*)"HDMI-1", (char*)"DP-1", NULL };
		char* otherIds[] = { (char*)"Other|X|HDMI-1", NULL };
		char* otherDevices[] = { (char*)"HDMI-1", NULL };
		int widths[] = { 2560, 1920 }, heights[] = { 1440, 1080 }, swappedWidths[] = { 1920, 2560 }, swappedHeights[] = { 1080, 1440 };
		int smallW[] = { 1280 }, smallH[] = { 1024 }, sameW[] = { 1920 }, sameH[] = { 1080 };

		check("no specific screen is chosen at first", monitorMatch(2, ids, devices, widths, heights) == -1);
		g_free(gCfg.monitor);
		gCfg.monitor = g_strdup("HDMI-1");
		check("a settings file without the id of the chosen screen: by its connector", monitorMatch(2, ids, devices, widths, heights) == 1);
		g_free(gCfg.monitorId);
		gCfg.monitorId = g_strdup("LG|27UL|HDMI-1");
		gCfg.monitorWidth = 1920;
		gCfg.monitorHeight = 1080;
		check("the screens come in another order: the chosen one is still found",
		      monitorMatch(2, swappedIds, swappedDevices, swappedWidths, swappedHeights) == 0);
		check("disconnected: another screen on its connector, of another size, is not taken for it",
		      monitorMatch(1, otherIds, otherDevices, smallW, smallH) == -1);
		check("on its connector and of its size: by those", monitorMatch(1, otherIds, otherDevices, sameW, sameH) == 0);
	}
	configDefaults();
}

/* ------------------------------------------------------------------ icons and windows */

static void windows(const char* tmp)
{
	char* desk = g_build_filename(tmp, "example-viewer.desktop", NULL);
	char* other = g_build_filename(tmp, "notes.txt", NULL);
	Item *d, *p, *f;
	GFile* gf;

	g_file_set_contents(desk, "[Desktop Entry]\nType=Application\nName=Example Viewer\nExec=cat %f\n"
	                          "StartupWMClass=Example-Viewer\nIcon=image-x-generic\n", -1, NULL);
	g_file_set_contents(other, "notes", -1, NULL);
	d = itemNew("", desk, NULL);
	p = itemNew("", "/usr/bin/true", NULL);
	check("a window belongs to the entry that declares its class, or runs its program",
	      itemMatchesApp(d, "example-viewer", "viewer", NULL) && itemMatchesApp(d, NULL, NULL, "/opt/x/cat")
	      && !itemMatchesApp(d, "firefox", "Navigator", "/usr/lib/firefox/firefox"));
	check("a program added by itself owns the windows of that program",
	      itemMatchesApp(p, NULL, NULL, "/usr/bin/true") && itemMatchesApp(p, "true", NULL, NULL)
	      && !itemMatchesApp(p, "false", NULL, "/usr/bin/false"));
	check("a stack owns no window by itself", !itemMatchesApp(itemNewStack("S"), "true", "true", "/usr/bin/true"));
	{
		char* n = itemName(d);
		check("the name of an entry, unless it was renamed", same(n, "Example Viewer"));
		g_free(n);
		g_free(d->name);
		d->name = g_strdup("Pictures");
		n = itemName(d);
		check("a renamed icon shows its own name", same(n, "Pictures"));
		g_free(n);
	}
	gf = g_file_new_for_path(desk);
	f = itemForFile(gf);
	check("a .desktop dropped from outside the menus is kept by its path", f && same(f->path, desk));
	itemFree(f);
	g_object_unref(gf);
	gf = g_file_new_for_path(other);
	f = itemForFile(gf);
	check("any other file dropped is kept by its path", f && same(f->path, other) && !f->args);
	itemFree(f);
	g_object_unref(gf);
	gf = g_file_new_for_path("/nonexistent/thing");
	check("a file that does not exist adds nothing", itemForFile(gf) == NULL);
	g_object_unref(gf);
	{
		char* loc = itemLocation(p);
		check("Open file location shows a program's file", same(loc, "/usr/bin/true"));
		g_free(loc);
	}
	itemFree(d);
	itemFree(p);
	g_free(desk);
	g_free(other);
}

static void panelsAndTypes(void)
{
	GdkRectangle mon = { 0, 0, 1024, 768 }, out;
	long one[] = { 0, 25, 1024, 743 }, two[] = { 0, 0, 1024, 768, 0, 30, 1024, 738 }, off[] = { 2000, 0, 800, 600 };
	unsigned long others[] = { 11, 12 };    /* DESKTOP, DOCK */
	unsigned long kdePanel[] = { 12, 99, 1 }, plain[] = { 1 }, dlg[] = { 2 }, unknown[] = { 99 };

	workAreaClamp(&mon, one, 4, 0, &out);
	check("a dock on the side stops below a panel across the top", out.y == 25 && out.height == 743 && out.width == 1024);
	workAreaClamp(&mon, two, 8, 1, &out);
	check("the work area of the current workspace is the one used", out.y == 30 && out.height == 738);
	workAreaClamp(&mon, off, 4, 0, &out);
	check("a work area that misses the screen leaves the whole screen", out.x == 0 && out.height == 768);
	workAreaClamp(&mon, NULL, 0, 0, &out);
	check("no work area at all leaves the whole screen", out.width == 1024 && out.height == 768);
	check("the first known window type decides: a panel that also says NORMAL is not listed",
	      !typesListable(kdePanel, 3, 1, 2, others, 2, FALSE));
	check("an ordinary window and a free dialog are listed, a dialog that belongs to a window is not",
	      typesListable(plain, 1, 1, 2, others, 2, FALSE) && typesListable(dlg, 1, 1, 2, others, 2, FALSE)
	      && !typesListable(dlg, 1, 1, 2, others, 2, TRUE));
	check("no type is an ordinary window; only unknown types are not",
	      typesListable(NULL, 0, 1, 2, others, 2, FALSE) && !typesListable(unknown, 1, 1, 2, others, 2, FALSE));
}

static void magnification(void)
{
	gboolean falling = TRUE;
	for (double x = 0.1; x < 3; x += 0.1)
		if (zoomScale(x) > zoomScale(x - 0.1)) falling = FALSE;
	check("magnification: whole under the pointer, less on each side, none beyond the reach",
	      zoomScale(0) == 1 && falling && zoomScale(2.5) == 0 && zoomScale(4) == 0 && zoomScale(1) > 0.3);
}

static void startWithSession(void)
{
	char* path = g_build_filename(g_get_user_config_dir(), "autostart", APP_ID ".desktop", NULL);
	char* me = programFile("bin/muelle");
	char* text = NULL;
	gboolean ok = autostartSet(TRUE) && autostartEnabled() && g_file_get_contents(path, &text, NULL, NULL) && strstr(text, me);

	check("start with the session: the entry in ~/.config/autostart, with the full path of the program", ok);
	g_free(text);
	g_file_set_contents(path, "[Desktop Entry]\nType=Application\nName=Muelle\nExec=muelle\nX-GNOME-Autostart-enabled=false\n", -1, NULL);
	check("an entry the desktop turned off is off", !autostartEnabled());
	g_free(me);
	g_free(path);
	check("and its removal", autostartSet(FALSE) && !autostartEnabled() && autostartSet(FALSE));
}

/* ------------------------------------------------------------------ updates */

static void versions(void)
{
	check("version numbers compare as numbers",
	      versionCmp("2.10.0", "2.9.9") > 0 && versionCmp("2.6.0", "2.6.0") == 0 && versionCmp("1.9", "2.0") < 0);
	check("a newer tag, with or without its v",
	      versionNewer("v2.7.0", "2.6.0") && versionNewer("2.6.1", "2.6.0") && !versionNewer("v2.6.0", "2.6.0")
	      && !versionNewer("garbage", "2.6.0"));
}

/* real signatures by the first key in RELEASE_KEYS: of a text, and of the manifests of PACKAGE (a
 * stand-in for a package) as that version of this program and as that version of Muelle for Windows */
static const char TEXT[] = "release signature self-test";
static const char TEXT_SIG[] = "HaLluI+PRtEKtKsdaz1kJSJrVOsOJ60e+t56kN1xFf+7WCYqiqP9QxSjo5hc6QY8LYybYEDxsqvATYyZVw3gJQ==";
static const char PACKAGE[] = "selftest\n";
static const char PACKAGE_VERSION[] = "0.0.1";
static const char PACKAGE_SIG[] = "ZfrWt74ICx6/iSTUjrA3zlNgoDd45iG7lCJqEJxOvzooM6qeYIDBVw2aSNPWAQUVJ5u8F5WMu80i1XkD5yKy1g==";
static const char WINDOWS_SIG[] = "ZJU1R1zvvYNjLBpL+EJC/99ahemkKopNFyjmQs/XGcbIl7weeAsbajA4svnOq29ZAELTA+dlKWwu1xt8I55GBw==";

static void signatures(void)
{
	const guint8 *text = (const guint8*)TEXT, *package = (const guint8*)PACKAGE;
	gsize n = strlen(TEXT), pn = strlen(PACKAGE);
	char *changedText = g_strdup(TEXT), *changed = g_strdup(PACKAGE);
	char* sigLine = g_strconcat(TEXT_SIG, "\n", NULL);
	char* manifest = releaseManifest(PACKAGE_VERSION, package, pn);
	char *shortSig = g_strndup(PACKAGE_SIG, strlen(PACKAGE_SIG) - 4), *twice = g_strconcat(PACKAGE_SIG, PACKAGE_SIG, NULL);
	char *deb = debAssetName("9.9.9"), *sig = sigAssetName("9.9.9");

	changedText[0] ^= 1;
	changed[0] ^= 1;
	check("the signature of a release: exactly those bytes",
	      releaseSigned(text, n, sigLine) && !releaseSigned((const guint8*)changedText, n, TEXT_SIG));
	check("no signature, or nonsense, is refused", !releaseSigned(text, n, "") && !releaseSigned(text, n, NULL)
	      && !releaseSigned(text, n, "not base64!"));
	check("what is signed of a package: the program, the version and its hash, in one line",
	      same(manifest, "muelle-linux 0.0.1 107b87b724478f9e49e8d27cb81c2df60c5d1390730529ce1352d88216ffaedd"));
	check("the signature of a package is valid for its program, version and hash", packageSigned(PACKAGE_VERSION, package, pn, PACKAGE_SIG));
	check("and for no other program, version or hash",
	      !packageSigned(PACKAGE_VERSION, package, pn, WINDOWS_SIG) && !packageSigned("0.0.2", package, pn, PACKAGE_SIG)
	      && !packageSigned(PACKAGE_VERSION, (const guint8*)changed, pn, PACKAGE_SIG));
	check("a signature that is missing, empty or malformed is refused",
	      !packageSigned(PACKAGE_VERSION, package, pn, NULL) && !packageSigned(PACKAGE_VERSION, package, pn, "")
	      && !packageSigned(PACKAGE_VERSION, package, pn, "\r\n") && !packageSigned(PACKAGE_VERSION, package, pn, "not base64!")
	      && !packageSigned(PACKAGE_VERSION, package, pn, shortSig) && !packageSigned(PACKAGE_VERSION, package, pn, twice));
	check("the package name of a version, and the one of its signature",
	      same(deb, "muelle_9.9.9_amd64.deb")
	      && g_str_has_prefix(sig, deb) && same(sig + strlen(deb), ".sigv2"));
	g_free(changedText); g_free(changed); g_free(sigLine); g_free(manifest); g_free(shortSig); g_free(twice);
	g_free(deb); g_free(sig);
}

/* Stand-ins in bin for dpkg-deb (which reads every package as Muelle "says") and for apt-get,
 * which writes to log what it was handed: "<which> <sha256> <mode of its folder> <path>". */
static void standIns(const char* bin, const char* which, const char* says, const char* log)
{
	char* apt = g_build_filename(bin, "apt-get", NULL);
	char* dpkg = g_build_filename(bin, "dpkg-deb", NULL);
	char* script = g_strdup_printf("#!/bin/sh\nfor f; do :; done\n"
	                               "echo \"%s $(sha256sum < \"$f\" | cut -c1-64) $(stat -c %%a \"$(dirname \"$f\")\") $f\" > '%s'\n",
	                               which, log);
	char* fields = g_strdup_printf("#!/bin/sh\nprintf 'Package: muelle\\nVersion: %s\\n'\n", says);

	g_mkdir_with_parents(bin, 0700);
	g_file_set_contents(apt, script, -1, NULL);
	g_file_set_contents(dpkg, fields, -1, NULL);
	g_chmod(apt, 0755);
	g_chmod(dpkg, 0755);
	g_free(fields); g_free(script); g_free(dpkg); g_free(apt);
}

/* helper, run in tmp, installing deb as version, when the package itself says it is "says": the
 * stand-ins of its test-root ("root") there, and others ("path") first in the PATH; *status is
 * its exit status. What apt-get was handed (standIns), or NULL when none was run. */
static char* install(const char* tmp, const char* helper, const char* deb, const char* version, const char* says, int* status)
{
	char* root = g_build_filename(tmp, "test-root", "usr", "bin", NULL);
	char* cache = g_build_filename(tmp, "test-root", "var", "cache", NULL);
	char* inPath = g_build_filename(tmp, "stand-ins", NULL);
	char* log = g_build_filename(tmp, "apt-get.log", NULL);
	char* path = g_strconcat(inPath, ":", g_getenv("PATH"), NULL);
	char** env = g_environ_setenv(g_get_environ(), "PATH", path, TRUE);
	const char* argv[] = { helper, deb, version, PACKAGE_SIG, NULL };
	char* got = NULL;

	standIns(root, "root", says, log);
	standIns(inPath, "path", says, log);
	g_mkdir_with_parents(cache, 0755);
	g_unlink(log);
	*status = -1;
	g_spawn_sync(tmp, (char**)argv, env, G_SPAWN_STDOUT_TO_DEV_NULL | G_SPAWN_STDERR_TO_DEV_NULL, NULL, NULL, NULL, NULL,
	             status, NULL);
	if (g_file_get_contents(log, &got, NULL, NULL)) g_strstrip(got);
	g_strfreev(env);
	g_free(path); g_free(log); g_free(inPath); g_free(cache); g_free(root);
	return got;
}

static gboolean exitedWith(int status, int code)
{
	return WIFEXITED(status) && WEXITSTATUS(status) == code;
}

/* Whether nothing is left in the stand-in /var/cache. */
static gboolean cacheEmpty(const char* tmp)
{
	char* cache = g_build_filename(tmp, "test-root", "var", "cache", NULL);
	GDir* dir = g_dir_open(cache, 0, NULL);
	gboolean empty = dir && !g_dir_read_name(dir);

	if (dir) g_dir_close(dir);
	g_free(cache);
	return empty;
}

/* The helper pkexec runs turns away anyone but root, before it copies or runs anything. */
static void rootOnly(const char* tmp)
{
	char* deb = g_build_filename(tmp, "muelle_0.0.1_amd64.deb", NULL);
	char** cmd = installCommand(deb, PACKAGE_VERSION, PACKAGE_SIG);
	char* got;
	int status;

	if (geteuid() == 0) fprintf(gLog, "      run as root: turning away anyone else is not checked\n");
	else
	{
		g_file_set_contents(deb, PACKAGE, -1, NULL);
		got = install(tmp, cmd[1], deb, PACKAGE_VERSION, PACKAGE_VERSION, &status);
		check("only root may run what installs an update: anyone else is turned away (2), nothing is installed",
		      same(cmd[0], "pkexec") && exitedWith(status, 2) && !got);
		g_free(got);
	}
	g_strfreev(cmd);
	g_free(deb);
}

/* What runs as root installs the bytes that were signed: a copy it made where only root can
 * write, checked there. A package changed after Muelle checked it (while the password is asked
 * for) is refused. Run through make check's own helper (TEST_ROOT in install-update.c), which
 * the installed program does not have. */
static void installing(const char* tmp)
{
	char* helper = programFile("test/install-update");
	char *deb, *signedDeb, *link, *hash, *changed, *got, **parts;
	int status;
	gboolean refused;

	if (!g_file_test(helper, G_FILE_TEST_IS_EXECUTABLE))
	{
		fprintf(gLog, "      no build/test/install-update (make check builds it): installing is not checked\n");
		g_free(helper);
		return;
	}
	deb = g_build_filename(tmp, "muelle_0.0.1_amd64.deb", NULL);
	signedDeb = g_build_filename(tmp, "signed.deb", NULL);
	link = g_build_filename(tmp, "link.deb", NULL);
	hash = g_compute_checksum_for_string(G_CHECKSUM_SHA256, PACKAGE, -1);
	changed = g_strdup(PACKAGE);
	g_file_set_contents(deb, PACKAGE, -1, NULL);
	got = install(tmp, helper, deb, PACKAGE_VERSION, PACKAGE_VERSION, &status);
	parts = got ? g_strsplit(got, " ", 4) : NULL;
	check("an update is installed from a copy of its own, in a new folder under /var/cache only root can write, "
	      "deleted afterwards, by /usr/bin/apt-get (never one found in the PATH)",
	      exitedWith(status, 0) && parts && g_strv_length(parts) == 4 && same(parts[0], "root") && same(parts[1], hash)
	      && same(parts[2], "700") && g_str_has_prefix(parts[3], "test-root/var/cache/muelle-update-") && cacheEmpty(tmp));
	g_strfreev(parts);
	g_free(got);

	changed[0] ^= 1;
	g_file_set_contents(deb, changed, -1, NULL);
	got = install(tmp, helper, deb, PACKAGE_VERSION, PACKAGE_VERSION, &status);
	refused = !got && exitedWith(status, PACKAGE_REFUSED);
	g_free(got);
	g_file_set_contents(signedDeb, PACKAGE, -1, NULL);
	refused = refused && symlink(signedDeb, link) == 0;
	got = install(tmp, helper, link, PACKAGE_VERSION, PACKAGE_VERSION, &status);
	refused = refused && !got && exitedWith(status, PACKAGE_REFUSED);
	g_free(got);
	/* signed too, but as another version than the one asked for: an older one put in its place */
	got = install(tmp, helper, signedDeb, "0.0.2", "0.0.2", &status);
	refused = refused && !got && exitedWith(status, PACKAGE_REFUSED);
	g_free(got);
	/* signed as the version asked for, but the package itself says another */
	got = install(tmp, helper, signedDeb, PACKAGE_VERSION, "0.0.2", &status);
	refused = refused && !got && exitedWith(status, PACKAGE_REFUSED);
	check("a package changed after Muelle checked it, a link or another signed version put in its place, is "
	      "refused (3): nothing is installed, and the folder of the copy is deleted", refused && cacheEmpty(tmp));
	g_free(got);
	g_free(changed); g_free(hash); g_free(link); g_free(signedDeb); g_free(deb); g_free(helper);
}

static void release(void)
{
	const char* json = "{\"tag_name\": \"v2.7.0\", \"html_url\": \"https://example.org/r\", \"assets\": ["
	                   "{\"name\": \"muelle_2.7.0_amd64.deb\", \"browser_download_url\": \"https://example.org/d\"}]}";
	Release* r = releaseParse(json, NULL);
	check("a release from GitHub: its tag, page and files",
	      r && same(r->tag, "v2.7.0") && same(r->page, "https://example.org/r")
	      && same(releaseAsset(r, "muelle_2.7.0_amd64.deb"), "https://example.org/d") && !releaseAsset(r, "other"));
	if (r) releaseFree(r);
}

/* ------------------------------------------------------------------ the dock windows */

typedef struct { gboolean stayed, gaveUp; guint limit; } Closing;

/* What Alt+F4 or Close in a window list comes to: the window is asked to close. */
static void closeDock(gpointer data)
{
	Closing* c = data;
	GList* wins = gtk_application_get_windows(gApp);

	if (!wins) return;
	gtk_window_close(wins->data);
	c->stayed = g_list_find(gtk_application_get_windows(gApp), wins->data) != NULL;
}

static gboolean giveUp(gpointer data)
{
	Closing* c = data;
	c->gaveUp = TRUE;
	c->limit = 0;
	g_application_quit(G_APPLICATION(gApp));
	return G_SOURCE_REMOVE;
}

static void docksStart(GApplication* app, gpointer data)
{
	Closing* c = data;

	g_application_hold(app);   /* as at the real start: the dock lives until Muelle quits */
	themeInit();
	refreshTheme();
	docksRebuild();
	g_timeout_add_once(500, closeDock, c);
	c->limit = g_timeout_add_seconds(5, giveUp, c);
}

/* A dock closed from outside quits Muelle, instead of leaving it running without its dock. It
 * needs a display (X11, which every desktop can show); without one it is left out. */
static void dockWindows(void)
{
	Closing c = { FALSE, FALSE, 0 };

	gdk_set_allowed_backends("x11");
	if (!gtk_init_check()) { fprintf(gLog, "      no display: closing a dock is not checked\n"); return; }
	configDefaults();
	gApp = gtk_application_new(APP_ID ".SelfTest", G_APPLICATION_NON_UNIQUE);
	g_signal_connect(gApp, "activate", G_CALLBACK(docksStart), &c);
	g_application_run(G_APPLICATION(gApp), 0, NULL);
	if (c.limit) g_source_remove(c.limit);
	check("a dock window closed from outside (Alt+F4) quits Muelle, and stays until then", c.stayed && !c.gaveUp);
	g_clear_object(&gApp);
}

/* The latest release on GitHub: its package for this computer must carry a valid signature. */
static void network(const char* tmp)
{
	GError* err = NULL;
	Release* r = releaseLatest(MUELLE_REPO, &err);
	char *deb = NULL, *sigName = NULL, *path = NULL;
	GBytes* sig = NULL;
	gboolean ok = FALSE;

	if (r)
	{
		const char* tag = r->tag[0] == 'v' || r->tag[0] == 'V' ? r->tag + 1 : r->tag;
		deb = debAssetName(tag);
		sigName = sigAssetName(tag);
		path = g_build_filename(tmp, deb, NULL);
		if (releaseAsset(r, deb) && releaseAsset(r, sigName) && (sig = netGet(releaseAsset(r, sigName), &err))
		    && netDownload(releaseAsset(r, deb), path, NULL, NULL, &err))
		{
			char* s = g_strndup(g_bytes_get_data(sig, NULL), g_bytes_get_size(sig));
			ok = fileSigned(path, tag, s);
			g_free(s);
		}
	}
	check("the latest release on GitHub carries a package with a valid signature", ok);
	if (err) { fprintf(gLog, "      %s\n", err->message); g_error_free(err); }
	if (sig) g_bytes_unref(sig);
	if (r) releaseFree(r);
	g_free(path); g_free(sigName); g_free(deb);
}

int selfTest(const char* logPath, gboolean net)
{
	char* tmp = g_dir_make_tmp("muelle-selftest-XXXXXX", NULL);
	char* home;

	gLog = fopen(logPath, "w");
	if (!gLog || !tmp) { fprintf(stderr, "muelle: cannot write %s\n", logPath); return 1; }
	/* every folder of the user's, in the temporary one (before GLib reads them once and keeps them) */
	home = g_build_filename(tmp, "xdg-config", NULL);
	g_setenv("XDG_CONFIG_HOME", home, TRUE);
	g_free(home);
	home = g_build_filename(tmp, "xdg-state", NULL);
	g_setenv("XDG_STATE_HOME", home, TRUE);
	g_free(home);
	setDataRoot(tmp);
	g_mkdir_with_parents(gConfigDir, 0700);
	g_mkdir_with_parents(gStateDir, 0700);
	netSetAgent();
	fprintf(gLog, "Muelle %s self-test\n", MUELLE_VERSION_STR);
	texts();
	languages();
	settingsFile();
	lists();
	screens();
	windows(tmp);
	panelsAndTypes();
	magnification();
	startWithSession();
	versions();
	signatures();
	rootOnly(tmp);
	installing(tmp);
	release();
	dockWindows();
	if (net) network(tmp);
	fprintf(gLog, "%d checks, %d failed\n", gCount, gFails);
	fclose(gLog);
	{
		char* cmd[] = { (char*)"rm", (char*)"-rf", tmp, NULL };
		g_spawn_sync(NULL, cmd, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL, NULL, NULL);
	}
	g_free(tmp);
	return gFails;
}
