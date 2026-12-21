/**
  theme.c
  Muelle for Linux: a dock, floating like the Mac's or fixed like Ubuntu's.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: November 30, 2026
  SPDX-License-Identifier: GPL-2.0-only

  Light, dark or as the desktop, and the twelve accent colours: the style sheet of Muelle's
  windows, whether the desktop prefers dark (followed while Muelle runs), and the icon of the
  windows, the ship on a tile of the accent's colour.
**/

#include "muelle.h"

#include <math.h>

#define RGB(r, g, b) (((unsigned)(r) << 16) | ((unsigned)(g) << 8) | (unsigned)(b))
#define R_(c) (((c) >> 16) & 0xFF)
#define G_(c) (((c) >> 8) & 0xFF)
#define B_(c) ((c) & 0xFF)

/* key (kept in the settings), name, the deeper tone (light windows, the icon's tile) and the
 * brighter one (on dark windows); the same colours as on Windows */
const Accent ACCENTS[ACCENT_COUNT] = {
	{ "blue",   S_COLOUR_BLUE,   0x1F5FD1, 0x6E9BFF },   /* the sea: the default */
	{ "gold",   S_COLOUR_GOLD,   0x9A6F00, 0xE2B84C },
	{ "purple", S_COLOUR_PURPLE, 0x5B2A86, 0xB392E0 },
	{ "sky",    S_COLOUR_SKY,    0x1A8CD8, 0x5CB8F0 },
	{ "ember",  S_COLOUR_EMBER,  0xD9652F, 0xF08A5D },
	{ "red",    S_COLOUR_RED,    0xC8102E, 0xF2545B },
	{ "yellow", S_COLOUR_YELLOW, 0xB88A00, 0xF5C842 },
	{ "green",  S_COLOUR_GREEN,  0x1E8A43, 0x4CC27A },
	{ "teal",   S_COLOUR_TEAL,   0x00796B, 0x4DB6AC },
	{ "pink",   S_COLOUR_PINK,   0xC2185B, 0xF06292 },
	{ "black",  S_COLOUR_BLACK,  0x1D1D1F, 0xC7C7CC },
	{ "white",  S_COLOUR_WHITE,  0x8E8E93, 0xF5F5F7 },
};

gboolean gDark;

static int gSystemDark;
static GtkCssProvider* gCss;

int accentFromKey(const char* key)
{
	for (int i = 0; key && i < ACCENT_COUNT; i++)
		if (!strcmp(key, ACCENTS[i].key)) return i;
	return 0;
}

/* ------------------------------------------------------------------ colours */

static unsigned mix(unsigned a, unsigned b, double t)
{
	return RGB(R_(a) + (R_(b) - (double)R_(a)) * t + 0.5,
	           G_(a) + (G_(b) - (double)G_(a)) * t + 0.5,
	           B_(a) + (B_(b) - (double)B_(a)) * t + 0.5);
}

static double linear(unsigned v)
{
	double s = v / 255.0;
	return s <= 0.04045 ? s / 12.92 : pow((s + 0.055) / 1.055, 2.4);
}

/* Relative luminance, 0 (black) to 1 (white), as the accessibility guidelines (WCAG 2) define it. */
static double luminance(unsigned c)
{
	return 0.2126 * linear(R_(c)) + 0.7152 * linear(G_(c)) + 0.0722 * linear(B_(c));
}

/* The text on a fill of that colour: nearly black or white, whichever has more contrast with it. */
static unsigned textOn(unsigned fill)
{
	const unsigned dark = RGB(0x11,0x11,0x11), light = RGB(0xFF,0xFF,0xFF);
	double l = luminance(fill) + 0.05;
	return l / (luminance(dark) + 0.05) > (luminance(light) + 0.05) / l ? dark : light;
}

static void hex(char* out, unsigned c)
{
	snprintf(out, 8, "#%02x%02x%02x", R_(c), G_(c), B_(c));
}

/* ------------------------------------------------------------------ the system's choice */

/* The desktop's light or dark preference, through the settings portal that GNOME, KDE,
 * Cinnamon and the other desktops provide, on Wayland and X11 alike (1 = prefer dark). */
static int readPortalDark(GDBusProxy* proxy, int* known)
{
	GVariant* r;
	GVariant* v = NULL;
	int dark = 0;

	*known = 0;
	if (!proxy) return 0;
	r = g_dbus_proxy_call_sync(proxy, "ReadOne", g_variant_new("(ss)", "org.freedesktop.appearance", "color-scheme"),
	                           G_DBUS_CALL_FLAGS_NONE, 500, NULL, NULL);
	if (r) g_variant_get(r, "(v)", &v);
	else
	{
		/* older portals have only Read, which wraps the value once more */
		r = g_dbus_proxy_call_sync(proxy, "Read", g_variant_new("(ss)", "org.freedesktop.appearance", "color-scheme"),
		                           G_DBUS_CALL_FLAGS_NONE, 500, NULL, NULL);
		if (r)
		{
			GVariant* outer = NULL;
			g_variant_get(r, "(v)", &outer);
			if (outer && g_variant_is_of_type(outer, G_VARIANT_TYPE_VARIANT)) v = g_variant_get_variant(outer);
			else if (outer) v = g_variant_ref(outer);
			if (outer) g_variant_unref(outer);
		}
	}
	if (v && g_variant_is_of_type(v, G_VARIANT_TYPE_UINT32))
	{
		dark = g_variant_get_uint32(v) == 1;
		*known = 1;
	}
	if (v) g_variant_unref(v);
	if (r) g_variant_unref(r);
	return dark;
}

/* Without a portal, a GTK theme whose name says "dark" counts as dark. */
static int themeNameDark(void)
{
	char* name = NULL;
	char* low;
	int dark;

	g_object_get(gtk_settings_get_default(), "gtk-theme-name", &name, NULL);
	low = name ? g_ascii_strdown(name, -1) : NULL;
	dark = low && g_strrstr(low, "dark");
	g_free(low);
	g_free(name);
	return dark;
}

/* The desktop changed between light and dark, or said for the first time which it prefers. */
static void setSystemDark(gboolean dark)
{
	if (gSystemDark == dark) return;
	gSystemDark = dark;
	if (gCfg.look != LOOK_SYSTEM) return;
	refreshTheme();
	docksRefresh();
}

static void onPortalSignal(GDBusProxy* proxy, const char* sender, const char* signal, GVariant* params, gpointer data)
{
	const char *ns, *key;
	GVariant* v;

	(void)proxy; (void)sender; (void)data;
	if (strcmp(signal, "SettingChanged")) return;
	g_variant_get(params, "(&s&sv)", &ns, &key, &v);
	if (!strcmp(ns, "org.freedesktop.appearance") && !strcmp(key, "color-scheme") && g_variant_is_of_type(v, G_VARIANT_TYPE_UINT32))
		setSystemDark(g_variant_get_uint32(v) == 1);
	g_variant_unref(v);
}

static void onPortal(GObject* src, GAsyncResult* res, gpointer data)
{
	GDBusProxy* proxy = g_dbus_proxy_new_for_bus_finish(res, NULL);
	char* owner = proxy ? g_dbus_proxy_get_name_owner(proxy) : NULL;
	int known, dark;

	(void)src; (void)data;
	if (!proxy) return;
	g_signal_connect(proxy, "g-signal", G_CALLBACK(onPortalSignal), NULL);      /* kept for the whole run */
	if (!owner) return;
	g_free(owner);
	dark = readPortalDark(proxy, &known);
	if (known) setSystemDark(dark);
}

/* The portal may take long to start with the session: the dock shows meanwhile by the theme's
 * name, and follows the portal once it answers. */
void themeInit(void)
{
	gSystemDark = themeNameDark();
	g_dbus_proxy_new_for_bus(G_BUS_TYPE_SESSION, G_DBUS_PROXY_FLAGS_DO_NOT_LOAD_PROPERTIES, NULL,
	                         "org.freedesktop.portal.Desktop", "/org/freedesktop/portal/desktop",
	                         "org.freedesktop.portal.Settings", NULL, onPortal, NULL);
}

/* ------------------------------------------------------------------ style sheet */

static void buildCss(void)
{
	const Accent* a = &ACCENTS[gCfg.accent];
	unsigned page = gDark ? RGB(0x20,0x20,0x20) : RGB(0xF3,0xF3,0xF3);
	unsigned card = gDark ? RGB(0x2B,0x2B,0x2B) : RGB(0xFF,0xFF,0xFF);
	unsigned border = gDark ? RGB(0x3A,0x3A,0x3A) : RGB(0xE3,0xE3,0xE3);
	unsigned text = gDark ? RGB(0xF2,0xF2,0xF2) : RGB(0x1B,0x1B,0x1B);
	unsigned hint = gDark ? RGB(0xA8,0xA8,0xA8) : RGB(0x5F,0x5F,0x5F);
	unsigned accent = gDark ? a->bright : a->deep;
	unsigned onDeep = textOn(a->deep);
	unsigned soft = mix(card, accent, gDark ? 0.22 : 0.12);
	unsigned hover = mix(a->deep, gDark ? RGB(255,255,255) : RGB(0,0,0), 0.10);
	char cPage[8], cCard[8], cBorder[8], cText[8], cHint[8], cAcc[8], cDeep[8], cOn[8], cSoft[8], cHover[8];
	GString* css = g_string_new(NULL);

	hex(cPage, page); hex(cCard, card); hex(cBorder, border); hex(cText, text); hex(cHint, hint);
	hex(cAcc, accent); hex(cDeep, a->deep); hex(cOn, onDeep); hex(cSoft, soft); hex(cHover, hover);

	g_string_append_printf(css,
		"window.muelle-dock, window.muelle-dock > * { background: none; box-shadow: none; }\n"
		"window.muelle-dialog { background: %s; color: %s; }\n"
		".muelle-dialog .card { background: %s; border: 1px solid %s; border-radius: 10px; padding: 10px 14px; }\n"
		".muelle-dialog label.heading { font-weight: 700; }\n"
		".muelle-dialog label.title { font-size: 18pt; font-weight: 700; }\n"
		".muelle-dialog label.hint { color: %s; font-size: 9pt; }\n"
		"button.accent-button { background: %s; color: %s; border: none; border-radius: 6px; padding: 6px 18px;"
		" box-shadow: none; font-weight: 700; }\n"
		"button.accent-button:hover { background: %s; }\n"
		".muelle-dialog checkbutton check:checked, .muelle-dialog checkbutton radio:checked"
		" { background: %s; color: %s; border-color: %s; }\n"
		".muelle-dialog switch:checked { background: %s; }\n"
		".muelle-dialog scale highlight { background: %s; }\n"
		".muelle-dialog list > row:selected { background: %s; color: %s; }\n"
		".muelle-dialog *:focus-visible { outline: 2px solid %s; outline-offset: 1px; }\n"
		".muelle-dialog a, .muelle-dialog link { color: %s; }\n"
		"button.swatch { border-radius: 999px; min-width: 30px; min-height: 30px; padding: 0; border: 2px solid %s; }\n"
		"button.swatch.current { border: 3px solid %s; }\n",
		cPage, cText,
		cCard, cBorder,
		cHint,
		cDeep, cOn,
		cHover,
		cDeep, cOn, cDeep,
		cDeep,
		cAcc,
		cSoft, cText,
		cAcc,
		cAcc,
		cBorder, cText);
	/* the colour buttons of Settings → Appearance */
	for (int i = 0; i < ACCENT_COUNT; i++)
	{
		char c[8];
		hex(c, gDark ? ACCENTS[i].bright : ACCENTS[i].deep);
		g_string_append_printf(css, "button.swatch.swatch-%d { background: %s; }\n", i, c);
	}
	if (!gCss)
	{
		gCss = gtk_css_provider_new();
		gtk_style_context_add_provider_for_display(gdk_display_get_default(), GTK_STYLE_PROVIDER(gCss),
		                                           GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
	}
	gtk_css_provider_load_from_string(gCss, css->str);
	g_string_free(css, TRUE);
}

/* ------------------------------------------------------------------ the icon, in the accent */

/* Muelle's windows carry the ship on a tile of the chosen colour; the twelve pictures are
 * installed under shareDir()/icons with the names muelle-<colour>. */
static void setWindowIcon(void)
{
	static gboolean added;
	char* name = g_strconcat("muelle-", ACCENTS[gCfg.accent].key, NULL);

	if (!added)
	{
		char* dir = g_build_filename(shareDir(), "icons", NULL);
		gtk_icon_theme_add_search_path(gtk_icon_theme_get_for_display(gdk_display_get_default()), dir);
		g_free(dir);
		added = TRUE;
	}
	gtk_window_set_default_icon_name(name);
	g_free(name);
}

GtkWidget* accentIcon(int size)
{
	char* name = g_strconcat("muelle-", ACCENTS[gCfg.accent].key, NULL);
	GtkWidget* img = gtk_image_new_from_icon_name(name);
	gtk_image_set_pixel_size(GTK_IMAGE(img), size);
	g_free(name);
	return img;
}

void refreshTheme(void)
{
	gDark = gCfg.look == LOOK_DARK || (gCfg.look == LOOK_SYSTEM && gSystemDark);
	/* menus, popups and file dialogs follow the same choice */
	g_object_set(gtk_settings_get_default(), "gtk-application-prefer-dark-theme", gDark, NULL);
	buildCss();
	setWindowIcon();
}
