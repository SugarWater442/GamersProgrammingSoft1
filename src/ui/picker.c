/*
 * picker.c -- 検索付きの一覧 (データ・ルーチン・命令などを選ぶ)
 *
 * 検索欄に文字を打つと、その文字で始まるもの → 含むもの の順に絞り込まれる。
 * ↑↓ で選び、Enter で決定、Esc で閉じる。
 *
 * ゲーマー式普通のプログラミングソフト1号 (Gamer's Programming Soft 1)
 * MIT License
 */
#include <stdlib.h>
#include <string.h>
#include <gtk/gtk.h>
#include "../core/util.h"
#include "i18n.h"
#include "ui.h"

typedef struct Picker {
    MainWin    *w;
    GtkWidget  *popover;
    GtkWidget  *entry;
    GtkWidget  *list;
    PickFill    fill;
    PickChosen  chosen;
    void       *ctx;
    PickList    items;
    int         done;
} Picker;

void picklist_add(PickList *l, const char *title, const char *note,
                  const char *id, int kind, long long value)
{
    PickItem *it;

    array_reserve((void **)&l->items, &l->cap, l->n + 1, sizeof(PickItem));
    it = &l->items[l->n++];
    it->title = xstrdup(title);
    it->note = xstrdup_or_null(note);
    it->id = xstrdup_or_null(id);
    it->kind = kind;
    it->value = value;
}

static void picklist_clear(PickList *l)
{
    int i;

    for (i = 0; i < l->n; i++) {
        free(l->items[i].title);
        free(l->items[i].note);
        free(l->items[i].id);
    }
    l->n = 0;
}

static void fill_rows(Picker *pk)
{
    GtkWidget *child;
    GtkWidget *row;
    GtkWidget *box;
    GtkWidget *t;
    const char *q;
    int i;

    while ((child = gtk_widget_get_first_child(pk->list)) != NULL)
        gtk_list_box_remove(GTK_LIST_BOX(pk->list), child);

    picklist_clear(&pk->items);
    q = gtk_editable_get_text(GTK_EDITABLE(pk->entry));
    pk->fill(pk->w, pk->ctx, q, &pk->items);

    for (i = 0; i < pk->items.n; i++) {
        box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
        t = ui_label(pk->items.items[i].title, "pick-title");
        gtk_widget_set_hexpand(t, TRUE);
        gtk_label_set_ellipsize(GTK_LABEL(t), PANGO_ELLIPSIZE_END);
        gtk_box_append(GTK_BOX(box), t);
        if (pk->items.items[i].note != NULL)
            gtk_box_append(GTK_BOX(box), ui_label(pk->items.items[i].note, "pick-note"));
        row = gtk_list_box_row_new();
        gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), box);
        gtk_widget_add_css_class(row, "pick-row");
        g_object_set_data(G_OBJECT(row), "pick-index", GINT_TO_POINTER(i));
        gtk_list_box_append(GTK_LIST_BOX(pk->list), row);
    }
    if (pk->items.n == 0) {
        row = gtk_list_box_row_new();
        gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row),
                                   ui_label(tr("pick.nothing"), "placeholder"));
        gtk_list_box_row_set_selectable(GTK_LIST_BOX_ROW(row), FALSE);
        gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), FALSE);
        gtk_list_box_append(GTK_LIST_BOX(pk->list), row);
    } else {
        gtk_list_box_select_row(GTK_LIST_BOX(pk->list),
                                gtk_list_box_get_row_at_index(GTK_LIST_BOX(pk->list), 0));
    }
}

static void choose(Picker *pk, int index)
{
    PickItem item;

    if (pk->done || index < 0 || index >= pk->items.n) return;
    pk->done = 1;
    /* 閉じると Picker が消えるので、先に複製しておく */
    item = pk->items.items[index];
    item.title = xstrdup(item.title);
    item.note = xstrdup_or_null(item.note);
    item.id = xstrdup_or_null(item.id);
    {
        MainWin *w = pk->w;
        PickChosen cb = pk->chosen;
        void *ctx = pk->ctx;
        pk->ctx = NULL;            /* ctx は呼び出しの後で解放する */
        gtk_popover_popdown(GTK_POPOVER(pk->popover));
        cb(w, ctx, &item);
        g_free(ctx);
    }
    free(item.title);
    free(item.note);
    free(item.id);
}

static void on_search_changed(GtkSearchEntry *e, gpointer data)
{
    (void)e;
    fill_rows((Picker *)data);
}

static void on_activate_entry(GtkSearchEntry *e, gpointer data)
{
    Picker *pk;
    GtkListBoxRow *row;

    (void)e;
    pk = (Picker *)data;
    row = gtk_list_box_get_selected_row(GTK_LIST_BOX(pk->list));
    if (row != NULL)
        choose(pk, GPOINTER_TO_INT(g_object_get_data(G_OBJECT(row), "pick-index")));
}

static void on_row_activated(GtkListBox *box, GtkListBoxRow *row, gpointer data)
{
    (void)box;
    choose((Picker *)data,
           GPOINTER_TO_INT(g_object_get_data(G_OBJECT(row), "pick-index")));
}

/* 検索欄で ↑↓ を押したら一覧の選択を動かす */
static gboolean on_key(GtkEventControllerKey *c, guint keyval, guint keycode,
                       GdkModifierType state, gpointer data)
{
    Picker *pk;
    GtkListBoxRow *row;
    int idx;
    int n;

    (void)c; (void)keycode; (void)state;
    pk = (Picker *)data;
    if (keyval != GDK_KEY_Down && keyval != GDK_KEY_Up) return FALSE;
    n = pk->items.n;
    if (n == 0) return TRUE;
    row = gtk_list_box_get_selected_row(GTK_LIST_BOX(pk->list));
    idx = (row != NULL) ? gtk_list_box_row_get_index(row) : -1;
    idx += (keyval == GDK_KEY_Down) ? 1 : -1;
    if (idx < 0) idx = 0;
    if (idx >= n) idx = n - 1;
    row = gtk_list_box_get_row_at_index(GTK_LIST_BOX(pk->list), idx);
    gtk_list_box_select_row(GTK_LIST_BOX(pk->list), row);
    gtk_widget_grab_focus(pk->entry);
    return TRUE;
}

static gboolean unparent_idle(gpointer data)
{
    GtkWidget *pop;

    pop = GTK_WIDGET(data);
    if (gtk_widget_get_parent(pop) != NULL) gtk_widget_unparent(pop);
    g_object_unref(pop);
    return G_SOURCE_REMOVE;
}

static void on_closed(GtkPopover *pop, gpointer data)
{
    (void)data;
    /* 閉じた後で片付ける (シグナルの中で自分を消さないように) */
    g_object_ref(pop);
    g_idle_add(unparent_idle, pop);
}

static void picker_free(gpointer data)
{
    Picker *pk;

    pk = (Picker *)data;
    picklist_clear(&pk->items);
    free(pk->items.items);
    g_free(pk->ctx);
    free(pk);
}

void picker_popup(MainWin *w, GtkWidget *anchor, const char *placeholder,
                  PickFill fill, PickChosen chosen, void *ctx)
{
    Picker *pk;
    GtkWidget *box;
    GtkWidget *scroll;
    GtkEventController *key;

    pk = (Picker *)xcalloc(1, sizeof(Picker));
    pk->w = w;
    pk->fill = fill;
    pk->chosen = chosen;
    pk->ctx = ctx;

    pk->popover = gtk_popover_new();
    gtk_widget_add_css_class(pk->popover, "picker");
    gtk_widget_set_parent(pk->popover, anchor);
    g_object_set_data_full(G_OBJECT(pk->popover), "picker", pk, picker_free);

    box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    pk->entry = gtk_search_entry_new();
    g_object_set(pk->entry, "placeholder-text", placeholder, NULL);
    gtk_box_append(GTK_BOX(box), pk->entry);

    pk->list = gtk_list_box_new();
    gtk_widget_add_css_class(pk->list, "pick-list");
    scroll = gtk_scrolled_window_new();
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), pk->list);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll),
                                   GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_min_content_height(GTK_SCROLLED_WINDOW(scroll), 260);
    gtk_scrolled_window_set_min_content_width(GTK_SCROLLED_WINDOW(scroll), 340);
    gtk_box_append(GTK_BOX(box), scroll);
    gtk_popover_set_child(GTK_POPOVER(pk->popover), box);

    g_signal_connect(pk->entry, "search-changed", G_CALLBACK(on_search_changed), pk);
    g_signal_connect(pk->entry, "activate", G_CALLBACK(on_activate_entry), pk);
    g_signal_connect(pk->list, "row-activated", G_CALLBACK(on_row_activated), pk);
    g_signal_connect(pk->popover, "closed", G_CALLBACK(on_closed), pk);
    key = gtk_event_controller_key_new();
    gtk_event_controller_set_propagation_phase(key, GTK_PHASE_CAPTURE);
    g_signal_connect(key, "key-pressed", G_CALLBACK(on_key), pk);
    gtk_widget_add_controller(pk->entry, key);

    fill_rows(pk);
    gtk_popover_popup(GTK_POPOVER(pk->popover));
    gtk_widget_grab_focus(pk->entry);
}
