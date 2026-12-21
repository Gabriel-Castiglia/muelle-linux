/**
  dialogs.c
  Muelle for Linux: a dock, floating like the Mac's or fixed like Ubuntu's.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: November 30, 2026
  SPDX-License-Identifier: GPL-2.0-only

  The small windows: a message, a question with buttons, the name of an icon (Rename...) and
  About Muelle, with its check for updates.
**/

#include "muelle.h"

static GtkWindow* gAbout;
static GtkWidget* gAboutNote;

GtkWidget* gtkBox(GtkOrientation o, int spacing, int margin)
{
	GtkWidget* b = gtk_box_new(o, spacing);
	gtk_widget_set_margin_start(b, margin);
	gtk_widget_set_margin_end(b, margin);
	gtk_widget_set_margin_top(b, margin);
	gtk_widget_set_margin_bottom(b, margin);
	return b;
}

GtkWindow* dialogWindow(GtkWindow* parent, const char* title)
{
	GtkWindow* w = GTK_WINDOW(gtk_window_new());
	gtk_widget_add_css_class(GTK_WIDGET(w), "muelle-dialog");
	gtk_window_set_title(w, title);
	gtk_window_set_resizable(w, FALSE);
	gtk_application_add_window(gApp, w);
	if (parent) { gtk_window_set_transient_for(w, parent); gtk_window_set_modal(w, TRUE); }
	/* Esc closes it, as in the other windows of the desktop */
	gtk_window_set_hide_on_close(w, FALSE);
	{
		GtkShortcutController* sc = GTK_SHORTCUT_CONTROLLER(gtk_shortcut_controller_new());
		gtk_shortcut_controller_add_shortcut(sc, gtk_shortcut_new(gtk_keyval_trigger_new(GDK_KEY_Escape, 0),
		                                                          gtk_named_action_new("window.close")));
		gtk_widget_add_controller(GTK_WIDGET(w), GTK_EVENT_CONTROLLER(sc));
	}
	return w;
}

void openUri(const char* uri)
{
	GdkAppLaunchContext* ctx = gdk_display_get_app_launch_context(gdk_display_get_default());
	g_app_info_launch_default_for_uri(uri, G_APP_LAUNCH_CONTEXT(ctx), NULL);
	g_object_unref(ctx);
}

/* ------------------------------------------------------------------ questions */

typedef struct {
	void (*done)(int, gpointer);
	gpointer data;
	int choice;
} Asked;

static void askedGone(gpointer p, GObject* where)
{
	Asked* a = p;
	(void)where;
	if (a->done) a->done(a->choice, a->data);
	g_free(a);
}

static void onAnswer(GtkButton* b, Asked* a)
{
	a->choice = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b), "choice"));
	gtk_window_destroy(GTK_WINDOW(gtk_widget_get_root(GTK_WIDGET(b))));
}

/* A text and a row of buttons; done gets the index of the one pressed (0, the first, when the
 * window is closed otherwise). */
void ask(GtkWindow* parent, const char* text, const char* const* buttons, int def,
         void (*done)(int choice, gpointer data), gpointer data)
{
	GtkWindow* w = dialogWindow(parent, "Muelle");
	GtkWidget* box = gtkBox(GTK_ORIENTATION_VERTICAL, 14, 18);
	GtkWidget* top = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 14);
	GtkWidget* label = gtk_label_new(text);
	GtkWidget* row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	Asked* a = g_new0(Asked, 1);

	a->done = done;
	a->data = data;
	gtk_label_set_wrap(GTK_LABEL(label), TRUE);
	gtk_label_set_max_width_chars(GTK_LABEL(label), 52);
	gtk_label_set_xalign(GTK_LABEL(label), 0);
	gtk_box_append(GTK_BOX(top), accentIcon(48));
	gtk_box_append(GTK_BOX(top), label);
	gtk_box_append(GTK_BOX(box), top);
	gtk_widget_set_halign(row, GTK_ALIGN_END);
	for (int i = 0; buttons[i]; i++)
	{
		GtkWidget* b = gtk_button_new_with_label(buttons[i]);
		g_object_set_data(G_OBJECT(b), "choice", GINT_TO_POINTER(i));
		g_signal_connect(b, "clicked", G_CALLBACK(onAnswer), a);
		if (i == def) { gtk_widget_add_css_class(b, "accent-button"); gtk_window_set_default_widget(w, b); }
		gtk_box_append(GTK_BOX(row), b);
	}
	gtk_box_append(GTK_BOX(box), row);
	gtk_window_set_child(w, box);
	g_object_weak_ref(G_OBJECT(w), askedGone, a);
	gtk_window_present(w);
}

void showMessage(GtkWindow* parent, const char* text)
{
	const char* ok[] = { T(S_CLOSE), NULL };
	ask(parent, text, ok, 0, NULL, NULL);
}

/* ------------------------------------------------------------------ Rename... */

/* Whether an icon is still in one of the dock's lists (it may have been removed meanwhile). */
gboolean itemInDock(const Item* it)
{
	if (g_ptr_array_find(gCfg.items, it, NULL)) return TRUE;
	for (guint i = 0; i < gCfg.monitorDocks->len; i++)
		if (g_ptr_array_find(((MonitorDock*)gCfg.monitorDocks->pdata[i])->items, it, NULL)) return TRUE;
	return FALSE;
}

typedef struct { Item* it; GtkWidget* entry; } Renaming;

static void onRenameSave(GtkButton* b, Renaming* r)
{
	(void)b;
	if (itemInDock(r->it))
	{
		g_free(r->it->name);
		r->it->name = g_strstrip(g_strdup(gtk_editable_get_text(GTK_EDITABLE(r->entry))));
		configChanged();
	}
	gtk_window_destroy(GTK_WINDOW(gtk_widget_get_root(r->entry)));
}

void renameOpen(GtkWindow* parent, Item* it)
{
	GtkWindow* w = dialogWindow(parent, T(S_RENAME_TITLE));
	GtkWidget* box = gtkBox(GTK_ORIENTATION_VERTICAL, 8, 16);
	GtkWidget* hint = gtk_label_new(T(S_RENAME_HINT));
	GtkWidget* row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	GtkWidget* cancel = gtk_button_new_with_label(T(S_CANCEL));
	GtkWidget* save = gtk_button_new_with_label(T(S_SAVE));
	GtkWidget* label = gtk_label_new(T(S_NAME_LABEL));
	Renaming* r = g_new0(Renaming, 1);
	char* name = itemName(it);

	r->it = it;
	r->entry = gtk_entry_new();
	gtk_editable_set_text(GTK_EDITABLE(r->entry), name);
	gtk_entry_set_activates_default(GTK_ENTRY(r->entry), TRUE);
	gtk_widget_set_size_request(r->entry, 320, -1);
	gtk_label_set_xalign(GTK_LABEL(label), 0);
	gtk_label_set_mnemonic_widget(GTK_LABEL(label), r->entry);
	gtk_label_set_xalign(GTK_LABEL(hint), 0);
	gtk_widget_add_css_class(hint, "hint");
	gtk_box_append(GTK_BOX(box), label);
	gtk_box_append(GTK_BOX(box), r->entry);
	gtk_box_append(GTK_BOX(box), hint);
	gtk_widget_set_halign(row, GTK_ALIGN_END);
	gtk_widget_add_css_class(save, "accent-button");
	gtk_box_append(GTK_BOX(row), cancel);
	gtk_box_append(GTK_BOX(row), save);
	gtk_box_append(GTK_BOX(box), row);
	gtk_window_set_default_widget(w, save);
	g_signal_connect_swapped(cancel, "clicked", G_CALLBACK(gtk_window_destroy), w);
	g_signal_connect_data(save, "clicked", G_CALLBACK(onRenameSave), r, (GClosureNotify)(void (*)(void))g_free, 0);
	gtk_window_set_child(w, box);
	gtk_window_present(w);
	g_free(name);
}

/* ------------------------------------------------------------------ About Muelle */

static void aboutNote(const char* text)
{
	if (gAboutNote) gtk_label_set_text(GTK_LABEL(gAboutNote), text ? text : "");
}

static void onCheck(GtkButton* b, gpointer data)
{
	(void)b; (void)data;
	updateCheck(TRUE, aboutNote);
}

static void onLicence(GtkButton* b, gpointer data)
{
	const char* local = "/usr/share/common-licenses/GPL-2";
	(void)b; (void)data;
	if (g_file_test(local, G_FILE_TEST_EXISTS)) { char* u = g_filename_to_uri(local, NULL, NULL); openUri(u); g_free(u); }
	else openUri("https://www.gnu.org/licenses/old-licenses/gpl-2.0.html");
}

static void aboutGone(gpointer data, GObject* where)
{
	(void)data; (void)where;
	gAbout = NULL;
	gAboutNote = NULL;
}

static GtkWidget* wrapped(const char* text, const char* css)
{
	GtkWidget* l = gtk_label_new(text);
	gtk_label_set_wrap(GTK_LABEL(l), TRUE);
	gtk_label_set_max_width_chars(GTK_LABEL(l), 56);
	gtk_label_set_justify(GTK_LABEL(l), GTK_JUSTIFY_CENTER);
	if (css) gtk_widget_add_css_class(l, css);
	return l;
}

void aboutOpen(GtkWindow* parent)
{
	GtkWidget *box, *row, *check, *licence, *close, *source;
	char *line, *src;

	if (gAbout) { gtk_window_present(gAbout); return; }
	gAbout = dialogWindow(parent, T(S_ABOUT_MUELLE));
	gtk_window_set_modal(gAbout, FALSE);        /* nothing waits for it: the other windows stay in use */
	g_object_weak_ref(G_OBJECT(gAbout), aboutGone, NULL);
	box = gtkBox(GTK_ORIENTATION_VERTICAL, 10, 22);
	gtk_box_append(GTK_BOX(box), accentIcon(96));
	gtk_box_append(GTK_BOX(box), wrapped("Muelle", "title"));
	line = TR(S_ABOUT_LINE, MUELLE_VERSION_STR);
	gtk_box_append(GTK_BOX(box), wrapped(line, NULL));
	gtk_box_append(GTK_BOX(box), wrapped("© 2026 Gabriel Castiglia", "hint"));
	gtk_box_append(GTK_BOX(box), wrapped(T(S_ABOUT_NAME), NULL));
	gtk_box_append(GTK_BOX(box), wrapped(T(S_ABOUT_ICON), "hint"));
	src = g_strdup_printf("<a href=\"https://%s\">%s</a>", MUELLE_REPO_STR, MUELLE_REPO_STR);
	source = gtk_label_new(NULL);
	{
		char* lead = g_markup_escape_text(T(S_SOURCE_CODE), -1);
		char* markup = g_strconcat(lead, src, NULL);
		gtk_label_set_markup(GTK_LABEL(source), markup);
		g_free(markup);
		g_free(lead);
	}
	gtk_box_append(GTK_BOX(box), source);
	gtk_box_append(GTK_BOX(box), wrapped(T(S_LICENCE_LINE), "hint"));
	gAboutNote = wrapped("", "hint");
	gtk_box_append(GTK_BOX(box), gAboutNote);
	row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	gtk_widget_set_halign(row, GTK_ALIGN_CENTER);
	check = gtk_button_new_with_label(T(S_CHECK_UPDATES));
	licence = gtk_button_new_with_label(T(S_VIEW_LICENCE));
	close = gtk_button_new_with_label(T(S_CLOSE));
	gtk_widget_add_css_class(close, "accent-button");
	gtk_box_append(GTK_BOX(row), check);
	gtk_box_append(GTK_BOX(row), licence);
	gtk_box_append(GTK_BOX(row), close);
	gtk_box_append(GTK_BOX(box), row);
	g_signal_connect(check, "clicked", G_CALLBACK(onCheck), NULL);
	g_signal_connect(licence, "clicked", G_CALLBACK(onLicence), NULL);
	g_signal_connect_swapped(close, "clicked", G_CALLBACK(gtk_window_destroy), gAbout);
	gtk_window_set_child(gAbout, box);
	gtk_window_set_default_widget(gAbout, close);
	gtk_window_present(gAbout);
	g_free(src);
	g_free(line);
}

/* A new language: About is opened again in it, if it is open. */
void aboutRelabel(void)
{
	GtkWindow* parent;
	if (!gAbout) return;
	parent = gtk_window_get_transient_for(gAbout);
	gtk_window_destroy(gAbout);
	aboutOpen(parent);
}
