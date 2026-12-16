/**
  muelle.c
  Muelle for Linux: a dock, floating like the Mac's or fixed like Ubuntu's.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: November 30, 2026
  SPDX-License-Identifier: GPL-2.0-only

  The start: the command line, the texts in the language chosen, the folders Muelle writes to,
  its log, the single running copy (starting Muelle again only opens Settings when asked), and
  the choice between Wayland and X11: on a Wayland desktop that lets programs place a dock
  (wlr-layer-shell) Muelle is a Wayland dock; on one that does not, it runs through XWayland.
**/

#define UI_STRINGS_TABLE
#include "muelle.h"

#include <glib/gstdio.h>
#include <stdarg.h>
#include <unistd.h>
#include <wayland-client.h>

int gLang = LANG_EN;
char* gConfigDir;
gboolean gShot;
char* gStateDir;
GtkApplication* gApp;
gboolean gWayland;

/* ------------------------------------------------------------------ texts */

const char* T(int id)
{
	if (id < 0 || id >= S_COUNT) return "";
	return STRINGS[gLang][id] ? STRINGS[gLang][id] : STRINGS[LANG_EN][id];
}

char* trv(int id, const char* const* args)
{
	const char* t = T(id);
	GString* s = g_string_new(NULL);
	int count = 0;

	while (args[count]) count++;
	for (const char* p = t; *p; p++)
	{
		if (p[0] == '{' && g_ascii_isdigit(p[1]) && p[2] == '}')
		{
			int n = p[1] - '0';
			g_string_append(s, n < count ? args[n] : "");
			p += 2;
		}
		else g_string_append_c(s, *p);
	}
	return g_string_free(s, FALSE);
}

const char* itos(long v)
{
	static char buf[8][24];
	static int next;
	char* b = buf[next++ & 7];

	snprintf(b, sizeof buf[0], "%ld", v);
	return b;
}

/* The set of "{n}" a text uses, as a bit mask, so two languages can be compared. */
static unsigned placeholders(const char* t)
{
	unsigned m = 0;
	for (const char* p = t; *p; p++)
		if (p[0] == '{' && g_ascii_isdigit(p[1]) && p[2] == '}') m |= 1u << (p[1] - '0');
	return m;
}

int placeholdersMatch(const char* a, const char* b)
{
	return placeholders(a) == placeholders(b);
}

const char* const LANG_CODES[] = { [LANG_EN] = "en", [LANG_ES] = "es", [LANG_JA] = "ja", [LANG_COUNT] = NULL };

int langFromCode(const char* code)
{
	for (int i = 0; LANG_CODES[i]; i++)
		if (!g_ascii_strncasecmp(code, LANG_CODES[i], 2) && !g_ascii_isalpha(code[2])) return i;
	return -1;
}

/* The desktop's language on a first start: Spanish or Japanese if it is one of those. */
static int systemLanguage(void)
{
	for (const char* const* names = g_get_language_names(); *names; names++)
		if (langFromCode(*names) >= 0) return langFromCode(*names);
	return LANG_EN;
}

/* ------------------------------------------------------------------ folders and log */

void setDataRoot(const char* dir)
{
	char* abs = g_canonicalize_filename(dir, NULL);

	g_free(gConfigDir); g_free(gStateDir);
	gConfigDir = g_build_filename(abs, "config", NULL);
	gStateDir = g_build_filename(abs, "state", NULL);
	g_free(abs);
}

static void defaultFolders(void)
{
	gConfigDir = g_build_filename(g_get_user_config_dir(), "muelle", NULL);
	gStateDir = g_build_filename(g_get_user_state_dir(), "muelle", NULL);
}

/* A file of the program, found from where it runs: under /usr when installed, under build when it
 * runs from the build folder. */
char* programFile(const char* rel)
{
	char* exe = g_file_read_link("/proc/self/exe", NULL);
	char* bin = exe ? g_path_get_dirname(exe) : g_strdup("/usr/bin");
	char* up = g_path_get_dirname(bin);
	char* path = g_build_filename(up, rel, NULL);

	g_free(up);
	g_free(bin);
	g_free(exe);
	return path;
}

/* The pictures of the program. */
const char* shareDir(void)
{
	static char* dir;
	if (!dir) dir = programFile("share/muelle");
	return dir;
}

/* What went wrong, for the troubleshooting section: muelle.log, kept under 512 KB (the part
 * before in muelle.old.log). */
void logLine(const char* fmt, ...)
{
	char* path = g_build_filename(gStateDir, "muelle.log", NULL);
	GStatBuf st;
	va_list ap;
	char *msg, *stamp;
	GDateTime* now = g_date_time_new_now_local();
	FILE* f;

	va_start(ap, fmt);
	msg = g_strdup_vprintf(fmt, ap);
	va_end(ap);
	g_mkdir_with_parents(gStateDir, 0700);
	if (g_stat(path, &st) == 0 && st.st_size > 512 * 1024)
	{
		char* old = g_build_filename(gStateDir, "muelle.old.log", NULL);
		g_rename(path, old);
		g_free(old);
	}
	stamp = g_date_time_format(now, "%Y-%m-%d %H:%M:%S");
	if ((f = g_fopen(path, "a"))) { fprintf(f, "%s  %s\n", stamp, msg); fclose(f); }
	g_free(stamp);
	g_date_time_unref(now);
	g_free(msg);
	g_free(path);
}

/* ------------------------------------------------------------------ Wayland or X11 */

static void probeGlobal(void* data, struct wl_registry* r, uint32_t name, const char* iface, uint32_t v)
{
	(void)r; (void)name; (void)v;
	if (!strcmp(iface, "zwlr_layer_shell_v1")) *(gboolean*)data = TRUE;
}

static void probeRemove(void* data, struct wl_registry* r, uint32_t name)
{
	(void)data; (void)r; (void)name;
}

/* Whether the Wayland compositor lets a program be a dock (sway, labwc, Hyprland, KDE...). GNOME
 * and Weston do not; there Muelle uses XWayland. */
static gboolean compositorHasLayerShell(void)
{
	static const struct wl_registry_listener L = { probeGlobal, probeRemove };
	struct wl_display* d = wl_display_connect(NULL);
	struct wl_registry* r;
	gboolean found = FALSE;

	if (!d) return FALSE;
	r = wl_display_get_registry(d);
	wl_registry_add_listener(r, &L, &found);
	wl_display_roundtrip(d);
	wl_registry_destroy(r);
	wl_display_disconnect(d);
	return found;
}

/* FALSE when Muelle cannot be a dock here at all: Wayland without layer-shell and without
 * XWayland. */
static gboolean chooseBackend(void)
{
	const char* forced = g_getenv("GDK_BACKEND");
	const char* wayland = g_getenv("WAYLAND_DISPLAY");
	const char* x11 = g_getenv("DISPLAY");

	if (!wayland || !*wayland || (forced && !strncmp(forced, "x11", 3))) return TRUE;
	if (compositorHasLayerShell()) { gWayland = TRUE; gdk_set_allowed_backends("wayland"); return TRUE; }
	if (!x11 || !*x11) return FALSE;
	gdk_set_allowed_backends("x11");
	return TRUE;
}

/* ------------------------------------------------------------------ the command line */

typedef struct {
	const char* selftest;
	gboolean network, settings, help, version;
	const char* data;
	const char* shot;
	const char* window;
	const char* lang;
	const char* theme;
	const char* accent;
	const char* bad;
} Args;

static Args gArgs;
static gboolean gCannotDock;

static void usage(FILE* f)
{
	/* the same forms and texts as the man page (data/muelle.1.in) */
	fprintf(f,
		"Usage: muelle [--settings] [--data DIR]\n"
		"       muelle --selftest=LOG [--network]\n"
		"       muelle --shot=FILE.png [--window=WINDOW] [--lang=LANG] [--theme=THEME] [--accent=NAME]\n"
		"       muelle --version | -h | --help\n"
		"A dock, floating like the Mac's or fixed like Ubuntu's.\n\n"
		"  --settings          open the settings window, in the Muelle already running if there is one\n"
		"  --data DIR          keep the settings and the log in DIR instead of the user's folders, to try\n"
		"                      Muelle with throw-away data; such a Muelle does not take over the running one\n"
		"  --selftest=LOG      check with throw-away data the interface texts, the settings file, the icons of\n"
		"                      each screen, which window belongs to which icon, the files dropped on the\n"
		"                      dock, the magnification, the start with the session, the versions, the\n"
		"                      signatures and the installer of updates (with an X11 display, also that\n"
		"                      closing a dock quits Muelle), and write the result to LOG\n"
		"  --network           with --selftest: also the latest release on GitHub, whose package must carry\n"
		"                      a valid signature\n"
		"  --shot=FILE.png     draw a window with example icons into a picture and exit, without reading or\n"
		"                      writing the settings\n"
		"  --window=WINDOW     with --shot: settings, locked, stack, about or update\n"
		"  --lang=LANG         with --shot: en, es or ja\n"
		"  --theme=THEME       with --shot: system, light or dark\n"
		"  --accent=NAME       with --shot: blue, gold, purple, sky, ember, red, yellow, green, teal, pink,\n"
		"                      black or white\n"
		"  --version           print the version\n"
		"  -h, --help          print this help\n\n"
		"Exit status: 0 when all is well; 2 for an unknown option; with --selftest, the number of failures;\n"
		"1 when the new version could not be started after an update or, with --shot, the picture could not\n"
		"be written.\n");
}

static const char* value(const char* arg, const char* name)
{
	size_t n = strlen(name);
	return !strncmp(arg, name, n) && arg[n] == '=' ? arg + n + 1 : NULL;
}

static void parseArgs(int argc, char** argv)
{
	for (int i = 1; i < argc; i++)
	{
		const char* a = argv[i];
		const char* v;

		if (!strcmp(a, "--help") || !strcmp(a, "-h")) gArgs.help = TRUE;
		else if (!strcmp(a, "--version")) gArgs.version = TRUE;
		else if (!strcmp(a, "--settings")) gArgs.settings = TRUE;
		else if (!strcmp(a, "--network")) gArgs.network = TRUE;
		else if (!strcmp(a, "--data") && i + 1 < argc) gArgs.data = argv[++i];
		else if ((v = value(a, "--data"))) gArgs.data = v;
		else if ((v = value(a, "--selftest"))) gArgs.selftest = v;
		else if ((v = value(a, "--shot"))) gArgs.shot = v;
		else if ((v = value(a, "--window"))) gArgs.window = v;
		else if ((v = value(a, "--lang"))) gArgs.lang = v;
		else if ((v = value(a, "--theme"))) gArgs.theme = v;
		else if ((v = value(a, "--accent"))) gArgs.accent = v;
		else if (!gArgs.bad) gArgs.bad = a;
	}
}

/* ------------------------------------------------------------------ screenshots */

static gboolean gShotDone;             /* the picture was written: otherwise --shot ends with 1 */

static gboolean takeShot(gpointer data)
{
	GtkWidget* w = data;
	int width = gtk_widget_get_width(w), height = gtk_widget_get_height(w);
	int scale = gtk_widget_get_scale_factor(w);
	GdkPaintable* p = gtk_widget_paintable_new(w);
	GtkSnapshot* s = gtk_snapshot_new();
	GskRenderNode* node;
	GdkTexture* tex = NULL;
	int ok = 0;

	gtk_snapshot_scale(s, scale, scale);
	gdk_paintable_snapshot(p, s, width, height);
	node = gtk_snapshot_free_to_node(s);
	if (node)
	{
		GskRenderer* r = gtk_native_get_renderer(GTK_NATIVE(w));
		tex = gsk_renderer_render_texture(r, node, &GRAPHENE_RECT_INIT(0, 0, width * scale, height * scale));
		gsk_render_node_unref(node);
	}
	if (tex) { ok = gdk_texture_save_to_png(tex, gArgs.shot); g_object_unref(tex); }
	g_object_unref(p);
	if (!ok) fprintf(stderr, "muelle: could not write %s\n", gArgs.shot);
	gShotDone = ok;
	g_application_quit(G_APPLICATION(gApp));
	return G_SOURCE_REMOVE;
}

/* The example icons of the pictures: the same applications whatever this computer prefers (the
 * file manager, a web browser, a terminal, a text editor) and a stack of utilities; those that are
 * not installed are left out. */
static void exampleIcons(void)
{
	static const char* const APPS[] = { "nemo.desktop", "firefox.desktop", "org.gnome.Terminal.desktop",
		"org.x.editor.desktop", "org.gnome.Calculator.desktop", "cinnamon-settings-themes.desktop",
		"org.gnome.Screenshot.desktop", NULL };
	Item* stack = itemNewStack(T(S_UTILITIES));

	g_ptr_array_unref(gCfg.items);
	gCfg.items = itemsNew();
	for (int i = 0; APPS[i]; i++)
	{
		Item* it = itemNew("", APPS[i], NULL);
		GAppInfo* a = itemAppInfo(it);
		if (!a) { itemFree(it); continue; }
		g_object_unref(a);
		g_ptr_array_add(i < 4 ? gCfg.items : stack->stack, it);
	}
	g_ptr_array_add(gCfg.items, stack);
}

static void answerNothing(int choice, gpointer data)
{
	(void)choice; (void)data;
}

static gboolean openForShot(gpointer data)
{
	const char* w = gArgs.window ? gArgs.window : "settings";
	GtkWindow* win;
	GList* before = gtk_application_get_windows(gApp);
	guint n = g_list_length(before);

	(void)data;
	if (!strcmp(w, "about")) aboutOpen(NULL);
	else if (!strcmp(w, "stack")) stackEditorOpen(gCfg.items, gCfg.items->pdata[gCfg.items->len - 1], FALSE, -1);
	else if (!strcmp(w, "update"))
	{
		const char* buttons[] = { T(S_LATER), T(S_WHAT_IS_NEW), T(S_UPDATE_NOW), NULL };
		int major = 0, minor = 0;
		char *next, *text;
		sscanf(MUELLE_VERSION_STR, "%d.%d", &major, &minor);
		next = g_strdup_printf("%d.%d.0", major, minor + 1);    /* the next version, for the picture */
		text = TR(S_UPDATE_OFFER, next, MUELLE_VERSION_STR);
		g_free(next);
		ask(NULL, text, buttons, 2, answerNothing, NULL);
		g_free(text);
	}
	else
	{
		gCfg.lock = !strcmp(w, "locked");
		settingsOpen();
	}
	/* the window just opened is the first of the application's list */
	win = g_list_length(gtk_application_get_windows(gApp)) > n ? gtk_application_get_windows(gApp)->data : NULL;
	if (!win) { fprintf(stderr, "muelle: no window %s\n", w); g_application_quit(G_APPLICATION(gApp)); return G_SOURCE_REMOVE; }
	if (!strcmp(w, "locked")) g_timeout_add_once(600, (GSourceOnceFunc)settingsShowApps, NULL);
	g_timeout_add(900, takeShot, win);
	return G_SOURCE_REMOVE;
}

/* ------------------------------------------------------------------ the application */

static gboolean gStarted;

static void onWindowsChanged(void)
{
	docksRunningChanged();
}

static void onAppsChanged(GAppInfoMonitor* m, gpointer data)
{
	(void)m; (void)data;
	appsChanged();
	docksRefresh();
}

static void onIconTheme(GtkIconTheme* t, gpointer data)
{
	(void)t; (void)data;
	docksRefresh();
}

static void cannotDockClosed(int choice, gpointer data)
{
	(void)choice; (void)data;
	g_application_release(G_APPLICATION(gApp));
}

static void start(void)
{
	GdkDisplay* display = gdk_display_get_default();

	gStarted = TRUE;
	g_application_hold(G_APPLICATION(gApp));   /* the dock lives until "Quit Muelle" */
	themeInit();
	refreshTheme();
	if (gArgs.shot)
	{
		exampleIcons();
		g_timeout_add(300, openForShot, NULL);
		return;
	}
	if (gCannotDock)
	{
		const char* ok[] = { T(S_CLOSE), NULL };
		ask(NULL, T(S_CANNOT_DOCK), ok, 0, cannotDockClosed, NULL);
		return;
	}
	winsInit(display, onWindowsChanged);
	docksInit();
	/* icons follow their apps: installed, updated or removed, and a new icon theme */
	g_signal_connect(g_app_info_monitor_get(), "changed", G_CALLBACK(onAppsChanged), NULL);
	g_signal_connect(gtk_icon_theme_get_for_display(display), "changed", G_CALLBACK(onIconTheme), NULL);
	updateInit();
}

/* The first muelle and every later one come here, in the running copy. */
static int onCommandLine(GApplication* app, GApplicationCommandLine* cl, gpointer data)
{
	int argc;
	char** argv = g_application_command_line_get_arguments(cl, &argc);
	gboolean settings = FALSE;

	(void)app; (void)data;
	for (int i = 1; i < argc; i++)
		if (!strcmp(argv[i], "--settings")) settings = TRUE;
	if (!gStarted) start();
	if (settings && !gArgs.shot && !gCannotDock) settingsOpen();
	g_strfreev(argv);
	return 0;
}

int main(int argc, char** argv)
{
	GApplicationFlags flags = G_APPLICATION_HANDLES_COMMAND_LINE;
	int rc;

	parseArgs(argc, argv);
	if (gArgs.help) { usage(stdout); return 0; }
	if (gArgs.version) { printf("muelle %s\n", MUELLE_VERSION_STR); return 0; }
	if (gArgs.bad) { fprintf(stderr, "muelle: unknown option %s\n", gArgs.bad); usage(stderr); return 2; }

	if (gArgs.selftest) return selfTest(gArgs.selftest, gArgs.network);
	defaultFolders();
	if (gArgs.data) setDataRoot(gArgs.data);

	gLang = systemLanguage();
	if (gArgs.shot)
	{
		/* the pictures use the default settings and example icons: nothing of this computer */
		configDefaults();
		gShot = TRUE;
		if (gArgs.lang) gLang = MAX(LANG_EN, langFromCode(gArgs.lang));
		if (gArgs.theme) gCfg.look = !strcmp(gArgs.theme, "dark") ? LOOK_DARK : !strcmp(gArgs.theme, "light") ? LOOK_LIGHT : LOOK_SYSTEM;
		if (gArgs.accent) gCfg.accent = accentFromKey(gArgs.accent);
		gConfigDir = g_dir_make_tmp("muelle-shot-XXXXXX", NULL);
		flags |= G_APPLICATION_NON_UNIQUE;
	}
	else
	{
		gCannotDock = !chooseBackend();
		configLoad();
	}
	/* a copy with throw-away data never takes over the user's running Muelle */
	if (gArgs.data) flags |= G_APPLICATION_NON_UNIQUE;

	netSetAgent();
	gApp = gtk_application_new(APP_ID, flags);
	g_signal_connect(gApp, "command-line", G_CALLBACK(onCommandLine), NULL);
	rc = g_application_run(G_APPLICATION(gApp), argc, argv);
	g_object_unref(gApp);
	if (gArgs.shot) { g_rmdir(gConfigDir); return gShotDone ? rc : 1; }
	configFlush();
	if (rc == 0 && updateRelaunch(argv)) return 1;   /* reached only when starting the new Muelle failed */
	return rc;
}
