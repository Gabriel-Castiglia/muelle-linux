/**
  muelle.h
  Muelle for Linux: a dock, floating like the Mac's or fixed like Ubuntu's.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: November 30, 2026
  SPDX-License-Identifier: GPL-2.0-only

  What the parts of the program share: the settings, the icons of the dock, the open windows of
  other programs, and the functions each file offers to the others.
**/

#ifndef MUELLE_H
#define MUELLE_H

#include <gtk/gtk.h>
#include <json-glib/json-glib.h>
#include <string.h>

#include "ui_strings.h"
#include "version.h"

#define APP_ID       "io.github.gabriel_castiglia.Muelle"
#define GENERIC_ICON "application-x-executable"     /* for what has no icon of its own */

/* ------------------------------------------------------------------ muelle.c: start, texts, folders */

extern int gLang;
extern char* gConfigDir;                /* ~/.config/muelle: config.json and its earlier copies */
extern char* gStateDir;                 /* ~/.local/state/muelle: muelle.log */
extern GtkApplication* gApp;
extern gboolean gWayland;               /* a Wayland session where Muelle places itself with layer-shell */
extern gboolean gShot;                  /* drawing a picture (--shot): example data, nothing of this computer */

const char* T(int id);
char* trv(int id, const char* const* args);
#define TR(id, ...) trv((id), (const char* const[]){ __VA_ARGS__, NULL })
const char* itos(long v);
int placeholdersMatch(const char* a, const char* b);
extern const char* const LANG_CODES[];  /* "en", "es", "ja", in the order of LANG_EN... */
int langFromCode(const char* code);     /* "es", "es_AR.UTF-8"...; -1 for a language Muelle does not have */
void setDataRoot(const char* dir);
void logLine(const char* fmt, ...) G_GNUC_PRINTF(1, 2);
char* programFile(const char* rel);     /* rel under /usr, or under build when it runs from build/bin */
const char* shareDir(void);             /* /usr/share/muelle, or build/share/muelle next to build/bin */

/* ------------------------------------------------------------------ config.c: the settings */

enum { EDGE_LEFT, EDGE_RIGHT, EDGE_TOP, EDGE_BOTTOM };
enum { STYLE_DOCK, STYLE_PANEL };
enum { BACKDROP_GLASS, BACKDROP_TRANSPARENT };
enum { LOOK_SYSTEM, LOOK_LIGHT, LOOK_DARK };
enum { ICON_MIN = 24, ICON_MAX = 96 };

/* An icon of the dock: an application (Path is a .desktop id, a .desktop file or a program),
 * or a stack (Stack holds its shortcuts, Path is empty). */
typedef struct Item Item;
struct Item {
	char* name;                         /* "" = the application's own name */
	char* path;
	char* args;                         /* for a program; NULL for a .desktop */
	char* icon;                         /* a picture chosen for it, or NULL */
	GPtrArray* stack;                   /* of Item*, or NULL */
	JsonObject* extra;                  /* fields a newer version wrote, kept as they were */
};

/* The icons of one screen, when each screen has its own (Config.perMonitor). */
typedef struct {
	char* id;                           /* maker, model and connector */
	char* device;                       /* the connector (HDMI-1, eDP-1...) */
	int width, height;
	GPtrArray* items;
	JsonObject* extra;
} MonitorDock;

typedef struct {
	int iconSize, zoomSize, edge, style, panelOpacity, backdrop, look, accent;
	char* monitor;                      /* "" = the primary screen; otherwise its connector when last seen */
	char* monitorId;                    /* maker, model and connector of that screen ("" = not known yet) */
	int monitorWidth, monitorHeight;    /* and its size, by which it is recognised on another connector */
	char* savedBy;                      /* the version of Muelle that last wrote the file */
	gboolean allMonitors, perMonitor, reserve, autoHide, showRunning, lock, checkUpdates;
	gint64 lastUpdateCheck;
	GPtrArray* items;                   /* the common icons */
	GPtrArray* monitorDocks;            /* of MonitorDock* */
	JsonObject* extra;
} Config;

extern Config gCfg;

Item* itemNew(const char* name, const char* path, const char* args);
Item* itemNewStack(const char* name);
Item* itemCopy(const Item* it);
void itemFree(gpointer it);
gboolean itemIsStack(const Item* it);
GPtrArray* itemsNew(void);
gboolean itemsAdd(GPtrArray* list, Item* it, int at);   /* takes it; FALSE if the list already has it */
gboolean itemsInUse(const GPtrArray* list);
const char* jsonText(JsonObject* o, const char* key);
void configLoad(void);
void configSave(void);
void configSaveSoon(void);              /* for changes in quick succession: written once they settle */
void configFlush(void);                 /* writes what configSaveSoon left pending */
char* configPath(void);
char* configToJson(void);
gboolean configFromJson(const char* json, GPtrArray** dropped);
void configDefaults(void);
MonitorDock* monitorDockFind(const char* id, const char* device, int width, int height, char** connectedIds);
GPtrArray* itemsForMonitor(GdkMonitor* mon);
int monitorMatch(guint n, char** ids, char** devices, const int* widths, const int* heights);
GdkMonitor* monitorChosen(void);
gboolean chooseMonitor(GdkMonitor* m);
gboolean autostartEnabled(void);
gboolean autostartSet(gboolean on);

/* ------------------------------------------------------------------ theme.c: appearance and colours */

#define ACCENT_COUNT 12
typedef struct { const char* key; int name; unsigned deep, bright; } Accent;
extern const Accent ACCENTS[ACCENT_COUNT];
extern gboolean gDark;

int accentFromKey(const char* key);
void themeInit(void);
void refreshTheme(void);

/* ------------------------------------------------------------------ apps.c: applications */

GAppInfo* itemAppInfo(const Item* it);
char* itemName(const Item* it);
GIcon* itemGIcon(const Item* it);
GtkWidget* itemImage(const Item* it, int size);
gboolean itemLaunch(const Item* it, GError** error);
gboolean itemMatchesApp(const Item* it, const char* appId, const char* instance, const char* exe);
Item* itemForFile(GFile* f);
Item* itemForWindow(const char* appId, const char* instance, const char* exe);
void appsChanged(void);
char* itemLocation(const Item* it);
GPtrArray* defaultItems(void);
void chooseApps(GtkWindow* parent, void (*done)(GPtrArray* items, gpointer data), gpointer data);

/* ------------------------------------------------------------------ wins.c: other programs' windows */

typedef struct {
	guint64 id;
	char* appId;                        /* WM_CLASS class or the Wayland app_id */
	char* instance;                     /* WM_CLASS instance (X11) */
	char* exe;                          /* the program's file name, from its process (X11) */
	char* title;
	gboolean active, minimized, fullscreen;
	GdkMonitor* monitor;                /* where most of it is, or NULL */
	gpointer handle;
} Win;

void winsInit(GdkDisplay* display, void (*changed)(void));
GPtrArray* winsAll(void);               /* of Win*, owned by wins.c: a window that closes is freed at once */
Win* winFind(guint64 id);               /* NULL once it has closed */
void winActivate(Win* w);
void winMinimize(Win* w);
void winKill(Win* w);
gboolean winsFullscreenOn(GdkMonitor* mon);

/* ------------------------------------------------------------------ bar.c: the icons of one dock */

#define MUELLE_TYPE_BAR (muelle_bar_get_type())
G_DECLARE_FINAL_TYPE(MuelleBar, muelle_bar, MUELLE, BAR, GtkWidget)

typedef struct Dock Dock;
GtkWidget* barNew(Dock* d);
void barRebuild(MuelleBar* bar);
void barRefresh(MuelleBar* bar);
void barRefreshRunning(MuelleBar* bar);
GtkWidget* stackPicture(Item* stack, int size);
gboolean vertical(void);                /* the dock is along the left or the right edge */
int barThickness(void);
int barReserved(void);
double zoomScale(double distance);
gboolean barMenuOpen(MuelleBar* bar);

/* ------------------------------------------------------------------ dock.c: the dock windows */

struct Dock {
	GtkWindow* win;
	GtkWidget* bar;
	GdkMonitor* mon;                    /* referenced: it may be disconnected while the dock is still there */
	GPtrArray* items;                   /* gCfg.items or the screen's own list */
	double hide, hideTarget;            /* 0 = shown, 1 = hidden at the edge */
	gboolean hovered;
	gboolean aside;                     /* not drawn and not taking the pointer: a full-screen app is in front */
	guint hideTimer, anim;
	gint64 frame;                       /* the last frame of the animation (frameSeconds) */
	GdkRectangle input;                 /* the part that takes the pointer, as last set */
	guint64 before;                     /* the window in front before a menu opened */
	GdkRectangle placed;                /* X11: the window's last place, in device pixels */
};

void docksInit(void);
void docksRebuild(void);
void docksRefresh(void);
void docksRunningChanged(void);
void docksWorkAreaChanged(void);
void workAreaClamp(const GdkRectangle* mon, const long* areas, unsigned long n, long desk, GdkRectangle* out);
gboolean typesListable(const unsigned long* types, unsigned long n, unsigned long normal, unsigned long dialog,
                       const unsigned long* notListed, int nNotListed, gboolean transient);
void monitorDeviceRect(GdkMonitor* mon, GdkRectangle* out);
double frameSeconds(GdkFrameClock* clock, gint64* last);
gboolean docksAside(void);
void addChosen(GPtrArray* items, gpointer list);
void dockHover(Dock* d, gboolean inside);
void dockSetInput(Dock* d, const GdkRectangle* r);
void dockFocus(Dock* d, gboolean on);
void configChanged(void);
void lockChanged(void);
void quitMuelle(void);

/* ------------------------------------------------------------------ windows: settings, stacks, about */

void settingsOpen(void);
void settingsLockChanged(void);
void settingsShowApps(void);
void settingsScreensChanged(void);
void stackEditorOpen(GPtrArray* list, Item* stack, gboolean isNew, int at);
void stackEditorAdd(const Item* stack, const Item* it);
void stackEditorLockChanged(void);
void stackEditorRelabel(void);
void aboutRelabel(void);
gboolean itemInDock(const Item* it);
GtkWidget* gtkBox(GtkOrientation o, int spacing, int margin);
GtkWindow* dialogWindow(GtkWindow* parent, const char* title);
GdkMonitor* primaryMonitor(GdkDisplay* display);
void renameOpen(GtkWindow* parent, Item* it);
void aboutOpen(GtkWindow* parent);
void refreshOpenWindows(void);
void showMessage(GtkWindow* parent, const char* text);
void ask(GtkWindow* parent, const char* text, const char* const* buttons, int def,
         void (*done)(int choice, gpointer data), gpointer data);
void openUri(const char* uri);
GtkWidget* accentIcon(int size);

/* ------------------------------------------------------------------ update.c, net.c: new versions */

typedef void (*Progress)(int pct, gpointer data);
typedef struct { char* tag; char* page; GHashTable* assets; } Release;

void netSetAgent(void);
GBytes* netGet(const char* url, GError** error);
gboolean netDownload(const char* url, const char* path, Progress p, gpointer data, GError** error);
Release* releaseParse(const char* json, GError** error);
Release* releaseLatest(const char* repo, GError** error);
const char* releaseAsset(Release* r, const char* name);
void releaseFree(Release* r);
gboolean versionValid(const char* s);
int versionCmp(const char* a, const char* b);
gboolean versionNewer(const char* tag, const char* mine);

#define PACKAGE_REFUSED 3               /* install-update's exit status for a package it would not install */

#define RELEASE_ID "muelle-linux"       /* this program in the manifest of a release (signature.c) */

extern const char* const RELEASE_KEYS[2];
gboolean releaseSigned(const guint8* data, gsize len, const char* sigBase64);
char* releaseManifest(const char* version, const guint8* data, gsize len);
gboolean packageSigned(const char* version, const guint8* data, gsize len, const char* sigBase64);
gboolean fileSigned(const char* path, const char* version, const char* sigBase64);
char* sigAssetName(const char* version);
char* debAssetName(const char* version);
char** installCommand(const char* deb, const char* version, const char* sigBase64);
void updateCheck(gboolean interactive, void (*note)(const char* text));
void updateInit(void);
gboolean updateRelaunch(char** argv);

/* ------------------------------------------------------------------ selftest.c */

int selfTest(const char* logPath, gboolean network);

#endif
