/**
  selftest.c
  Muelle for Linux: a dock, floating like the Mac's or fixed like Ubuntu's.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: November 30, 2026
  SPDX-License-Identifier: GPL-2.0-only

  muelle --selftest=LOG: checks without a window, in a temporary folder that stands in for the
  user's settings, so a running Muelle and its settings are never touched. The interface texts
  (every one in the three languages, with the same placeholders), the settings file (what this
  version cannot read is dropped alone and kept aside, fields of newer versions survive, the copy
  before each save), the icons per screen, which window belongs to which icon, the
  magnification, the start with the session, versions and the author's signature. --network
  adds the latest release on GitHub, whose package must carry a valid signature. The exit code
  is the number of failures.
**/

#include "muelle.h"

#include <glib/gstdio.h>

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

static void settingsFile(const char* tmp)
{
	GPtrArray* dropped = NULL;
	char *json, *again, *path, *prev, *text = NULL;
	GDir* dir;
	const char* name;
	int partial = 0, droppedFiles = 0;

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
	      configFromJson("{\"IconSize\": 500, \"ZoomSize\": 5, \"PanelOpacity\": -4, \"Edge\": \"sideways\"}", &dropped)
	      && countDropped(dropped) == 0 && gCfg.iconSize == ICON_MAX && gCfg.zoomSize == ICON_MAX
	      && gCfg.panelOpacity == 0 && gCfg.edge == EDGE_LEFT);
	check("text that is not a settings file is refused", !configFromJson("[1, 2", &dropped) && countDropped(dropped) == 0);

	/* the files on disk: the copy before each save, and what is set aside */
	path = configPath();
	prev = g_build_filename(gConfigDir, "config.previous.json", NULL);
	configDefaults();
	configSave();
	gCfg.iconSize = 64;
	configSave();
	check("each save keeps the file before it", g_file_get_contents(prev, &text, NULL, NULL) && strstr(text, "\"IconSize\" : 40"));
	g_free(text);
	g_file_set_contents(path, "{\"Items\": [{\"Path\": \"a.desktop\"}, {\"Bad\": true}]}", -1, NULL);
	configLoad();
	if ((dir = g_dir_open(gConfigDir, 0, NULL)))
	{
		while ((name = g_dir_read_name(dir)))
		{
			if (g_str_has_prefix(name, "config.partial-")) partial++;
			if (g_str_has_prefix(name, "config.dropped-")) droppedFiles++;
		}
		g_dir_close(dir);
	}
	check("what was dropped and the whole file are kept aside", partial == 1 && droppedFiles == 1 && gCfg.items->len == 1);
	g_free(prev);
	g_free(path);
	(void)tmp;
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
	check("start with the session: the entry in ~/.config/autostart", autostartSet(TRUE) && autostartEnabled());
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

static void signatures(void)
{
	/* real signatures of the same bytes by the author's two keys (the PC's and the Mac's) */
	const char* data = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789ABCDEF  Vigia-Setup-9.9.9.exe\n"
	                   "ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff *Vigia_Manual_EN.pdf\n";
	const char* pc = "rEEKYRSXLO7VKbID/El7ZkFBh1uKIPNS38KopNSZ6DEm7knfIUjxch9kmv8xfREc6bLKka+bePFZ1BKzO+15ww==";
	const char* mac = "K8+3h6FgPjn2ZyH3HsLWof4obfKfyW00p3YKE9WQFoEF+umfN6/OMxMQNrQbc3XqkKrZSz3QexCBIZEMrdrvKg==";
	char* changed = g_strdup(data);
	char* pcLine = g_strconcat(pc, "\n", NULL);
	gsize n = strlen(data);
	char* deb = debAssetName("9.9.9");

	changed[0] ^= 1;
	check("the author's signature: either key, exactly those bytes",
	      releaseSigned((const guint8*)data, n, pcLine) && releaseSigned((const guint8*)data, n, mac)
	      && !releaseSigned((const guint8*)changed, n, pc) && !releaseSigned((const guint8*)changed, n, mac));
	check("no signature, or nonsense, is refused", !releaseSigned((const guint8*)data, n, "") && !releaseSigned((const guint8*)data, n, NULL)
	      && !releaseSigned((const guint8*)data, n, "not base64!"));
	check("the package name of a version", g_str_has_prefix(deb, "muelle_9.9.9_") && g_str_has_suffix(deb, ".deb"));
	g_free(changed); g_free(pcLine); g_free(deb);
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

/* The latest release on GitHub: its package for this computer must carry a valid signature. */
static void network(const char* tmp)
{
	GError* err = NULL;
	Release* r = releaseLatest(MUELLE_REPO, &err);
	char *deb = NULL, *sigName = NULL, *path = NULL, *data = NULL;
	GBytes* sig = NULL;
	gsize len = 0;
	gboolean ok = FALSE;

	if (r)
	{
		const char* tag = r->tag[0] == 'v' ? r->tag + 1 : r->tag;
		deb = debAssetName(tag);
		sigName = g_strconcat(deb, ".sig", NULL);
		path = g_build_filename(tmp, deb, NULL);
		if (releaseAsset(r, deb) && releaseAsset(r, sigName) && (sig = netGet(releaseAsset(r, sigName), &err))
		    && netDownload(releaseAsset(r, deb), path, NULL, NULL, &err) && g_file_get_contents(path, &data, &len, NULL))
		{
			char* s = g_strndup(g_bytes_get_data(sig, NULL), g_bytes_get_size(sig));
			ok = releaseSigned((guint8*)data, len, s);
			g_free(s);
		}
	}
	check("the latest release on GitHub carries a package with a valid signature", ok);
	if (err) { fprintf(gLog, "      %s\n", err->message); g_error_free(err); }
	if (sig) g_bytes_unref(sig);
	if (r) releaseFree(r);
	g_free(data); g_free(path); g_free(sigName); g_free(deb);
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
	settingsFile(tmp);
	screens();
	windows(tmp);
	panelsAndTypes();
	magnification();
	startWithSession();
	versions();
	signatures();
	release();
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
