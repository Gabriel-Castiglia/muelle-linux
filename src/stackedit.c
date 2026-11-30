/**
  stackedit.c
  Muelle for Linux: a dock, floating like the Mac's or fixed like Ubuntu's.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: November 30, 2026
  SPDX-License-Identifier: GPL-2.0-only

  The stack editor: the name of a stack, its picture (one of its own or its first four shortcuts
  in a grid) and its shortcuts. It works on a copy: nothing changes in the dock until "Save".
  Only one editor is open at a time, and unsaved changes are never dropped without asking.
**/

#include "muelle.h"

static struct {
	GtkWindow* win;
	GPtrArray* list;                    /* the dock list the stack is in (referenced) */
	Item* original;                     /* NULL for a new stack */
	Item* work;
	gboolean dirty;
	GtkWidget *name, *preview, *rows;
	GtkWidget *labelName, *labelShortcuts, *chooseIcon, *autoIcon, *add, *remove, *up, *down, *cancel, *save;
} E;

/* ------------------------------------------------------------------ the picture and the list */

static void showPreview(void)
{
	GIcon* gi = itemGIcon(E.work);
	GtkWidget* child;

	/* its own picture, or its first four shortcuts in a grid, as the dock shows it */
	while ((child = gtk_widget_get_first_child(E.preview))) gtk_grid_remove(GTK_GRID(E.preview), child);
	if (gi)
	{
		GtkWidget* img = gtk_image_new_from_gicon(gi);
		gtk_image_set_pixel_size(GTK_IMAGE(img), 64);
		gtk_grid_attach(GTK_GRID(E.preview), img, 0, 0, 2, 2);
		g_object_unref(gi);
		return;
	}
	for (guint i = 0; i < 4 && i < E.work->stack->len; i++)
	{
		GIcon* ci = itemGIcon(E.work->stack->pdata[i]);
		GtkWidget* img = ci ? gtk_image_new_from_gicon(ci) : gtk_image_new_from_icon_name("application-x-executable");
		gtk_image_set_pixel_size(GTK_IMAGE(img), 30);
		gtk_grid_attach(GTK_GRID(E.preview), img, i % 2, i / 2, 1, 1);
		if (ci) g_object_unref(ci);
	}
}

static int selected(void)
{
	GtkListBoxRow* r = gtk_list_box_get_selected_row(GTK_LIST_BOX(E.rows));
	return r ? gtk_list_box_row_get_index(r) : -1;
}

static void fillRows(int select)
{
	GtkWidget* child;
	int n = E.work->stack->len;

	while ((child = gtk_widget_get_first_child(E.rows))) gtk_list_box_remove(GTK_LIST_BOX(E.rows), child);
	for (int i = 0; i < n; i++)
	{
		Item* it = E.work->stack->pdata[i];
		GtkWidget* row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
		GIcon* gi = itemGIcon(it);
		GtkWidget* img = gi ? gtk_image_new_from_gicon(gi) : gtk_image_new_from_icon_name("application-x-executable");
		char* name = itemName(it);
		gtk_image_set_pixel_size(GTK_IMAGE(img), 24);
		gtk_box_append(GTK_BOX(row), img);
		gtk_box_append(GTK_BOX(row), gtk_label_new(name));
		gtk_list_box_append(GTK_LIST_BOX(E.rows), row);
		if (gi) g_object_unref(gi);
		g_free(name);
	}
	if (select >= 0 && select < n)
		gtk_list_box_select_row(GTK_LIST_BOX(E.rows), gtk_list_box_get_row_at_index(GTK_LIST_BOX(E.rows), select));
	select = selected();
	gtk_widget_set_sensitive(E.remove, select >= 0);
	gtk_widget_set_sensitive(E.up, select > 0);
	gtk_widget_set_sensitive(E.down, select >= 0 && select + 1 < n);
	showPreview();
}

static void changed(void)
{
	E.dirty = TRUE;
	fillRows(selected());
}

/* ------------------------------------------------------------------ buttons */

static void onPicture(GObject* src, GAsyncResult* res, gpointer data)
{
	GFile* f = gtk_file_dialog_open_finish(GTK_FILE_DIALOG(src), res, NULL);
	(void)data;
	if (!f || !E.win) { if (f) g_object_unref(f); return; }
	g_free(E.work->icon);
	E.work->icon = g_file_get_path(f);
	g_object_unref(f);
	changed();
}

static void onChooseIcon(GtkButton* b, gpointer data)
{
	GtkFileDialog* fd = gtk_file_dialog_new();
	GtkFileFilter* pics = gtk_file_filter_new();
	GListStore* filters = g_list_store_new(GTK_TYPE_FILE_FILTER);

	(void)b; (void)data;
	gtk_file_filter_set_name(pics, T(S_PICTURES));
	gtk_file_filter_add_pixbuf_formats(pics);
	gtk_file_filter_add_suffix(pics, "svg");
	g_list_store_append(filters, pics);
	gtk_file_dialog_set_filters(fd, G_LIST_MODEL(filters));
	gtk_file_dialog_set_title(fd, T(S_STACK_ICON));
	gtk_file_dialog_open(fd, E.win, NULL, onPicture, NULL);
	g_object_unref(filters);
	g_object_unref(pics);
	g_object_unref(fd);
}

static void onAutoIcon(GtkButton* b, gpointer data)
{
	(void)b; (void)data;
	g_clear_pointer(&E.work->icon, g_free);
	changed();
}

static void addShortcuts(GPtrArray* items, gpointer data)
{
	(void)data;
	if (!E.win) return;
	for (guint i = 0; i < items->len; i++)
		if (!itemIsStack(items->pdata[i])) g_ptr_array_add(E.work->stack, itemCopy(items->pdata[i]));
	changed();
}

static void onAdd(GtkButton* b, gpointer data)
{
	(void)b; (void)data;
	chooseApps(E.win, addShortcuts, NULL);
}

static void onRemove(GtkButton* b, gpointer data)
{
	int s = selected();
	(void)b; (void)data;
	if (s < 0) return;
	g_ptr_array_remove_index(E.work->stack, s);
	E.dirty = TRUE;
	fillRows(MIN(s, (int)E.work->stack->len - 1));
}

static void moveBy(int by)
{
	int s = selected(), to = s + by;
	gpointer t;
	if (s < 0 || to < 0 || to >= (int)E.work->stack->len) return;
	t = E.work->stack->pdata[s];
	E.work->stack->pdata[s] = E.work->stack->pdata[to];
	E.work->stack->pdata[to] = t;
	E.dirty = TRUE;
	fillRows(to);
}

static void onUp(GtkButton* b, gpointer data) { (void)b; (void)data; moveBy(-1); }
static void onDown(GtkButton* b, gpointer data) { (void)b; (void)data; moveBy(1); }

static void onRowSelected(GtkListBox* l, GtkListBoxRow* r, gpointer data)
{
	int s = r ? gtk_list_box_row_get_index(r) : -1;
	(void)l; (void)data;
	gtk_widget_set_sensitive(E.remove, s >= 0);
	gtk_widget_set_sensitive(E.up, s > 0);
	gtk_widget_set_sensitive(E.down, s >= 0 && s + 1 < (int)E.work->stack->len);
}

static void onNameChanged(GtkEditable* e, gpointer data)
{
	(void)data;
	g_free(E.work->name);
	E.work->name = g_strstrip(g_strdup(gtk_editable_get_text(e)));
	E.dirty = TRUE;
}

/* Save: a new stack goes to the end of the dock; an edited one replaces itself, if it is still in
 * the dock (it may have been removed, or the list of icons switched, meanwhile). */
static void onSave(GtkButton* b, gpointer data)
{
	guint at;
	(void)b; (void)data;
	if (!E.original) g_ptr_array_add(E.list, E.work);
	else if (g_ptr_array_find(E.list, E.original, &at) && itemInDock(E.original))
	{
		itemFree(E.list->pdata[at]);
		E.list->pdata[at] = E.work;
	}
	else
	{
		showMessage(E.win, T(S_STACK_GONE));
		return;
	}
	E.work = NULL;
	E.dirty = FALSE;
	gtk_window_destroy(E.win);
	configChanged();
}

/* ------------------------------------------------------------------ the window */

static void relabel(void)
{
	gtk_window_set_title(E.win, T(E.original ? S_EDIT_STACK_TITLE : S_NEW_STACK_TITLE));
	gtk_label_set_text(GTK_LABEL(E.labelName), T(S_NAME_LABEL));
	gtk_label_set_text(GTK_LABEL(E.labelShortcuts), T(S_SHORTCUTS_IN_STACK));
	gtk_button_set_label(GTK_BUTTON(E.chooseIcon), T(S_CHOOSE_ICON));
	gtk_button_set_label(GTK_BUTTON(E.autoIcon), T(S_AUTO_ICON));
	gtk_button_set_label(GTK_BUTTON(E.add), T(S_ADD_DOTS));
	gtk_button_set_label(GTK_BUTTON(E.remove), T(S_REMOVE));
	gtk_button_set_label(GTK_BUTTON(E.up), T(S_MOVE_UP));
	gtk_button_set_label(GTK_BUTTON(E.down), T(S_MOVE_DOWN));
	gtk_button_set_label(GTK_BUTTON(E.cancel), T(S_CANCEL));
	gtk_button_set_label(GTK_BUTTON(E.save), T(S_SAVE));
}

void stackEditorRelabel(void)
{
	if (E.win) relabel();
}

static void editorGone(gpointer data, GObject* where)
{
	(void)data; (void)where;
	if (E.work) itemFree(E.work);
	if (E.list) g_ptr_array_unref(E.list);
	memset(&E, 0, sizeof E);
}

static GtkWidget* button(GtkWidget* box, GCallback cb)
{
	GtkWidget* b = gtk_button_new_with_label("");
	if (cb) g_signal_connect(b, "clicked", cb, NULL);
	gtk_box_append(GTK_BOX(box), b);
	return b;
}

static void build(GPtrArray* list, Item* stack)
{
	GtkWidget *box, *top, *pic, *col, *row, *scroll, *bottom;
	char* name;

	E.list = g_ptr_array_ref(list);
	E.original = stack;
	E.work = stack ? itemCopy(stack) : itemNewStack(T(S_STACK));
	E.win = dialogWindow(NULL, "");
	gtk_window_set_resizable(E.win, TRUE);
	gtk_window_set_default_size(E.win, 460, 520);
	g_object_weak_ref(G_OBJECT(E.win), editorGone, NULL);

	box = gtkBox(GTK_ORIENTATION_VERTICAL, 10, 16);
	E.labelName = gtk_label_new("");
	gtk_label_set_xalign(GTK_LABEL(E.labelName), 0);
	gtk_box_append(GTK_BOX(box), E.labelName);
	E.name = gtk_entry_new();
	name = itemName(E.work);
	gtk_editable_set_text(GTK_EDITABLE(E.name), name);
	g_free(name);
	gtk_label_set_mnemonic_widget(GTK_LABEL(E.labelName), E.name);
	g_signal_connect(E.name, "changed", G_CALLBACK(onNameChanged), NULL);
	gtk_box_append(GTK_BOX(box), E.name);

	top = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
	E.preview = gtk_grid_new();
	gtk_grid_set_row_spacing(GTK_GRID(E.preview), 4);
	gtk_grid_set_column_spacing(GTK_GRID(E.preview), 4);
	gtk_widget_set_size_request(E.preview, 64, 64);
	gtk_widget_set_valign(E.preview, GTK_ALIGN_CENTER);
	gtk_box_append(GTK_BOX(top), E.preview);
	pic = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
	gtk_widget_set_valign(pic, GTK_ALIGN_CENTER);
	E.chooseIcon = button(pic, G_CALLBACK(onChooseIcon));
	E.autoIcon = button(pic, G_CALLBACK(onAutoIcon));
	gtk_box_append(GTK_BOX(top), pic);
	gtk_box_append(GTK_BOX(box), top);

	E.labelShortcuts = gtk_label_new("");
	gtk_label_set_xalign(GTK_LABEL(E.labelShortcuts), 0);
	gtk_box_append(GTK_BOX(box), E.labelShortcuts);
	row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	E.rows = gtk_list_box_new();
	gtk_accessible_update_relation(GTK_ACCESSIBLE(E.rows), GTK_ACCESSIBLE_RELATION_LABELLED_BY, E.labelShortcuts, NULL, -1);
	g_signal_connect(E.rows, "row-selected", G_CALLBACK(onRowSelected), NULL);
	scroll = gtk_scrolled_window_new();
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), E.rows);
	gtk_widget_set_hexpand(scroll, TRUE);
	gtk_widget_set_vexpand(scroll, TRUE);
	gtk_box_append(GTK_BOX(row), scroll);
	col = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
	E.add = button(col, G_CALLBACK(onAdd));
	E.remove = button(col, G_CALLBACK(onRemove));
	E.up = button(col, G_CALLBACK(onUp));
	E.down = button(col, G_CALLBACK(onDown));
	gtk_box_append(GTK_BOX(row), col);
	gtk_box_append(GTK_BOX(box), row);

	bottom = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	gtk_widget_set_halign(bottom, GTK_ALIGN_END);
	E.cancel = button(bottom, NULL);
	g_signal_connect_swapped(E.cancel, "clicked", G_CALLBACK(gtk_window_destroy), E.win);
	E.save = button(bottom, G_CALLBACK(onSave));
	gtk_widget_add_css_class(E.save, "accent-button");
	gtk_box_append(GTK_BOX(box), bottom);

	gtk_window_set_child(E.win, box);
	relabel();
	fillRows(-1);
	E.dirty = FALSE;
	gtk_window_present(E.win);
}

typedef struct { GPtrArray* list; Item* stack; } Next;

static void onDiscard(int choice, gpointer data)
{
	Next* n = data;
	if (choice == 1)
	{
		E.dirty = FALSE;
		gtk_window_destroy(E.win);
		build(n->list, n->stack);
	}
	else if (E.win) gtk_window_present(E.win);
	g_ptr_array_unref(n->list);
	g_free(n);
}

void stackEditorOpen(GPtrArray* list, Item* stack, gboolean isNew)
{
	if (!isNew && !stack) return;
	if (E.win)
	{
		Next* n;
		char* msg;
		const char* buttons[] = { T(S_CANCEL), T(S_DISCARD), NULL };

		/* the same stack: its editor comes to the front */
		if (!isNew && E.original == stack) { gtk_window_present(E.win); return; }
		if (!E.dirty) { gtk_window_destroy(E.win); build(list, isNew ? NULL : stack); return; }
		n = g_new0(Next, 1);
		n->list = g_ptr_array_ref(list);
		n->stack = isNew ? NULL : stack;
		{
			char* current = itemName(E.work);
			msg = TR(S_DISCARD_CHANGES, current);
			g_free(current);
		}
		ask(E.win, msg, buttons, 0, onDiscard, n);
		g_free(msg);
		return;
	}
	build(list, isNew ? NULL : stack);
}
