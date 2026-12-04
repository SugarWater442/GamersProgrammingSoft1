/*
 * mainwin.c -- メインウィンドウ
 *
 * 段階 1・2 の画面:
 *   左   … プロジェクトの中身 (ファイル・構造体・データ・ルーチン・外部ルーチン)
 *   右上 … ルーチン編集画面の場所 (段階 3 で作る)
 *   右下 … 選んだものの性質 (識別ID もここで確認できる)
 *   下   … 状態表示 (モード・ターゲット)
 *
 * ゲーマー式普通のプログラミングソフト1号 (Gamer's Programming Soft 1)
 * MIT License
 */
#include <stdlib.h>
#include <string.h>
#include <gtk/gtk.h>
#include "../core/util.h"
#include "../core/projfile.h"
#include "i18n.h"
#include "settings.h"
#include "mainwin.h"

typedef struct MainWin {
    GtkWidget *window;
    GtkWidget *title;
    GtkWidget *lang_drop;
    GtkWidget *sidebar_title;
    GtkWidget *list;
    GtkWidget *editor_title;
    GtkWidget *editor_body;
    GtkWidget *prop_title;
    GtkWidget *prop_grid;
    GtkWidget *status;

    Project   *project;
    char      *path;
    char      *selected_id;   /* 選んでいるものの識別ID (無ければ NULL) */
    int        refreshing;    /* 一覧を作り直している最中は選択の通知を無視する */
} MainWin;

static void refresh_all(MainWin *w);

/* ================================================================
 * 小物
 * ================================================================ */

static GtkWidget *label_with_class(const char *text, const char *css_class)
{
    GtkWidget *l;

    l = gtk_label_new(text);
    gtk_label_set_xalign(GTK_LABEL(l), 0.0f);
    if (css_class != NULL) gtk_widget_add_css_class(l, css_class);
    return l;
}

static void remove_all_children_listbox(GtkListBox *box)
{
    GtkWidget *child;

    while ((child = gtk_widget_get_first_child(GTK_WIDGET(box))) != NULL)
        gtk_list_box_remove(box, child);
}

static void remove_all_children_grid(GtkGrid *grid)
{
    GtkWidget *child;

    while ((child = gtk_widget_get_first_child(GTK_WIDGET(grid))) != NULL)
        gtk_grid_remove(grid, child);
}

static const char *module_name(const Project *p, const char *id)
{
    const Module *m;

    m = project_find_module(p, id);
    return (m != NULL) ? m->name : "?";
}

/* 型を「u8 [20][30]」「構造体 座標 [8]」のような文字列にする */
static void describe_type(const Project *p, const TypeRef *t, StrBuf *out)
{
    const StructDef *s;
    int i;

    if (t->base == TY_STRUCT) {
        s = project_find_struct(p, t->struct_id);
        sb_printf(out, "%s %s", tr("type.struct"), s ? s->name : t->struct_id);
    } else {
        sb_printf(out, "%s%d", t->is_signed ? "s" : "u", t->bits);
        sb_printf(out, " (%s)", t->is_signed ? tr("type.signed") : tr("type.unsigned"));
    }
    for (i = 0; i < t->ndims; i++) sb_printf(out, " [%ld]", t->dims[i]);
}

static void describe_size(const Project *p, const TypeRef *t, StrBuf *out)
{
    long size;
    long align;
    char err[256];

    if (project_type_layout(p, t, &size, &align, err, (int)sizeof(err)) == 0)
        sb_printf(out, "%ld %s", size, tr("unit.bytes"));
    else
        sb_printf(out, "%s: %s", tr("error"), err);
}

static const char *scope_text(int scope)
{
    switch (scope) {
    case SCOPE_GLOBAL:  return tr("scope.global");
    case SCOPE_FILE:    return tr("scope.file");
    case SCOPE_ROUTINE: return tr("scope.routine");
    }
    return "?";
}

static const char *kind_text(int kind)
{
    switch (kind) {
    case DK_VAR:    return tr("datakind.var");
    case DK_CONST:  return tr("datakind.const");
    case DK_STRING: return tr("datakind.string");
    case DK_BYTES:  return tr("datakind.bytes");
    }
    return "?";
}

static const char *conv_text(int conv)
{
    switch (conv) {
    case CC_UNKNOWN:  return tr("conv.unknown");
    case CC_NONE:     return tr("conv.none");
    case CC_SYSV:     return tr("conv.sysv");
    case CC_SYSCALL:  return tr("conv.syscall");
    case CC_ORIGINAL: return tr("conv.original");
    }
    return "?";
}

/* ================================================================
 * 左: プロジェクトの中身
 * ================================================================ */

static void add_section(MainWin *w, const char *title)
{
    GtkWidget *row;

    row = gtk_list_box_row_new();
    gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row),
                               label_with_class(title, "section-title"));
    gtk_list_box_row_set_selectable(GTK_LIST_BOX_ROW(row), FALSE);
    gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), FALSE);
    gtk_widget_add_css_class(row, "section-row");
    gtk_list_box_append(GTK_LIST_BOX(w->list), row);
}

static void add_item(MainWin *w, const char *id, const char *name,
                     const char *note)
{
    GtkWidget *row;
    GtkWidget *box;
    GtkWidget *name_label;

    box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    name_label = label_with_class(name, "item-name");
    gtk_widget_set_hexpand(name_label, TRUE);
    gtk_label_set_ellipsize(GTK_LABEL(name_label), PANGO_ELLIPSIZE_END);
    gtk_box_append(GTK_BOX(box), name_label);
    if (note != NULL) gtk_box_append(GTK_BOX(box), label_with_class(note, "item-note"));
    gtk_box_append(GTK_BOX(box), label_with_class(id, "item-id"));

    row = gtk_list_box_row_new();
    gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), box);
    gtk_widget_add_css_class(row, "item-row");
    g_object_set_data_full(G_OBJECT(row), "gps-id", g_strdup(id), g_free);
    gtk_list_box_append(GTK_LIST_BOX(w->list), row);

    if (w->selected_id != NULL && strcmp(w->selected_id, id) == 0)
        gtk_list_box_select_row(GTK_LIST_BOX(w->list), GTK_LIST_BOX_ROW(row));
}

static void fill_list(MainWin *w)
{
    Project *p;
    int i;

    p = w->project;
    w->refreshing = 1;
    remove_all_children_listbox(GTK_LIST_BOX(w->list));

    add_section(w, tr("section.files"));
    for (i = 0; i < p->nmodules; i++)
        add_item(w, p->modules[i]->id, p->modules[i]->name, NULL);

    if (p->nstructs > 0) add_section(w, tr("section.structs"));
    for (i = 0; i < p->nstructs; i++)
        add_item(w, p->structs[i]->id, p->structs[i]->name, NULL);

    if (p->ndata > 0) add_section(w, tr("section.data"));
    for (i = 0; i < p->ndata; i++) {
        const DataItem *d = p->data[i];
        add_item(w, d->id, d->name, scope_text(d->scope));
    }

    if (p->nroutines > 0) add_section(w, tr("section.routines"));
    for (i = 0; i < p->nroutines; i++)
        add_item(w, p->routines[i]->id, p->routines[i]->name, NULL);

    if (p->nexterns > 0) add_section(w, tr("section.externs"));
    for (i = 0; i < p->nexterns; i++)
        add_item(w, p->externs[i]->id, p->externs[i]->name, NULL);

    w->refreshing = 0;
}

/* ================================================================
 * 右下: 選んだものの性質
 * ================================================================ */

static void prop_row(MainWin *w, int *row, const char *key, const char *val)
{
    GtkWidget *k;
    GtkWidget *v;

    k = label_with_class(key, "prop-key");
    v = label_with_class(val, "prop-val");
    gtk_label_set_selectable(GTK_LABEL(v), TRUE);   /* ID などをコピーできるように */
    gtk_label_set_wrap(GTK_LABEL(v), TRUE);
    gtk_widget_set_hexpand(v, TRUE);
    gtk_grid_attach(GTK_GRID(w->prop_grid), k, 0, *row, 1, 1);
    gtk_grid_attach(GTK_GRID(w->prop_grid), v, 1, *row, 1, 1);
    (*row)++;
}

static void fill_props(MainWin *w)
{
    const Project *p;
    const char *id;
    int row;
    int i;
    StrBuf sb;
    const Module *m;
    const StructDef *s;
    const DataItem *d;
    const Routine *r;
    const ExtRoutine *e;

    p = w->project;
    id = w->selected_id;
    remove_all_children_grid(GTK_GRID(w->prop_grid));
    row = 0;
    sb_init(&sb);

    if (id == NULL) {
        gtk_grid_attach(GTK_GRID(w->prop_grid),
                        label_with_class(tr("props.none"), "placeholder"), 0, 0, 2, 1);
    } else if ((m = project_find_module(p, id)) != NULL) {
        int count = 0;
        prop_row(w, &row, tr("props.kind"), tr("ent.file"));
        prop_row(w, &row, tr("props.name"), m->name);
        prop_row(w, &row, tr("props.id"), m->id);
        for (i = 0; i < p->ndata; i++)
            if (strcmp(p->data[i]->module_id, id) == 0) count++;
        for (i = 0; i < p->nroutines; i++)
            if (strcmp(p->routines[i]->module_id, id) == 0) count++;
        for (i = 0; i < p->nstructs; i++)
            if (strcmp(p->structs[i]->module_id, id) == 0) count++;
        for (i = 0; i < p->nexterns; i++)
            if (strcmp(p->externs[i]->module_id, id) == 0) count++;
        sb_printf(&sb, "%d", count);
        prop_row(w, &row, tr("props.contents"), sb.buf);
    } else if ((s = project_find_struct(p, id)) != NULL) {
        TypeRef t;
        prop_row(w, &row, tr("props.kind"), tr("ent.struct"));
        prop_row(w, &row, tr("props.name"), s->name);
        prop_row(w, &row, tr("props.id"), s->id);
        prop_row(w, &row, tr("props.scope"), scope_text(s->scope));
        prop_row(w, &row, tr("props.file"), module_name(p, s->module_id));
        typeref_init(&t);
        typeref_set_struct(&t, s->id);
        describe_size(p, &t, &sb);
        typeref_free(&t);
        prop_row(w, &row, tr("props.size"), sb.buf);
        if (s->nmembers > 0) {
            gtk_grid_attach(GTK_GRID(w->prop_grid),
                            label_with_class(tr("props.members"), "prop-heading"),
                            0, row, 2, 1);
            row++;
        }
        for (i = 0; i < s->nmembers; i++) {
            long off;
            char err[256];
            sb_clear(&sb);
            describe_type(p, &s->members[i].type, &sb);
            if (project_member_offset(p, s, i, &off, err, (int)sizeof(err)) == 0)
                sb_printf(&sb, "  (+%ld)", off);
            prop_row(w, &row, s->members[i].name, sb.buf);
        }
    } else if ((d = project_find_data(p, id)) != NULL) {
        prop_row(w, &row, tr("props.kind"), kind_text(d->kind));
        prop_row(w, &row, tr("props.name"), d->name);
        prop_row(w, &row, tr("props.id"), d->id);
        prop_row(w, &row, tr("props.scope"), scope_text(d->scope));
        if (d->scope == SCOPE_ROUTINE) {
            r = project_find_routine(p, d->routine_id);
            prop_row(w, &row, tr("props.routine"), r ? r->name : "?");
        }
        prop_row(w, &row, tr("props.file"), module_name(p, d->module_id));
        describe_type(p, &d->type, &sb);
        prop_row(w, &row, tr("props.type"), sb.buf);
        sb_clear(&sb);
        describe_size(p, &d->type, &sb);
        prop_row(w, &row, tr("props.size"), sb.buf);
        if (d->init != NULL) prop_row(w, &row, tr("props.init"), d->init);
    } else if ((r = project_find_routine(p, id)) != NULL) {
        prop_row(w, &row, tr("props.kind"), tr("ent.routine"));
        prop_row(w, &row, tr("props.name"), r->name);
        prop_row(w, &row, tr("props.id"), r->id);
        prop_row(w, &row, tr("props.scope"), scope_text(r->scope));
        prop_row(w, &row, tr("props.file"), module_name(p, r->module_id));
        prop_row(w, &row, tr("props.conv"), conv_text(r->conv));
        if (r->uses != NULL) prop_row(w, &row, tr("props.uses"), r->uses);
        sb_printf(&sb, "%d", r->nchips);
        prop_row(w, &row, tr("props.lines"), sb.buf);
    } else if ((e = project_find_extern(p, id)) != NULL) {
        prop_row(w, &row, tr("props.kind"), tr("ent.extern"));
        prop_row(w, &row, tr("props.name"), e->name);
        prop_row(w, &row, tr("props.id"), e->id);
        prop_row(w, &row, tr("props.symbol"), e->symbol);
        prop_row(w, &row, tr("props.library"), e->library);
        prop_row(w, &row, tr("props.conv"), conv_text(e->conv));
    } else {
        prop_row(w, &row, "", tr("props.none"));
    }
    sb_free(&sb);
}

static void on_row_selected(GtkListBox *box, GtkListBoxRow *row, gpointer data)
{
    MainWin *w;
    const char *id;

    (void)box;
    w = (MainWin *)data;
    if (w->refreshing) return;
    id = (row != NULL) ? (const char *)g_object_get_data(G_OBJECT(row), "gps-id") : NULL;
    str_replace(&w->selected_id, id);
    fill_props(w);
}

/* ================================================================
 * 文字列の入れ直し (言語切り替えのとき)
 * ================================================================ */

static void refresh_status(MainWin *w)
{
    StrBuf sb;

    sb_init(&sb);
    sb_printf(&sb, "%s: %s    %s: %s",
              tr("status.mode"),
              w->project->mode == MODE_OS ? tr("mode.os") : tr("mode.app"),
              tr("status.target"),
              w->project->target == TARGET_ARM64 ? tr("target.arm64")
                                                 : tr("target.x86_64"));
    sb_printf(&sb, "    %s: %s", tr("status.project_file"),
              w->path ? w->path : tr("status.unsaved"));
    gtk_label_set_text(GTK_LABEL(w->status), sb.buf);
    sb_free(&sb);
}

static void refresh_all(MainWin *w)
{
    StrBuf sb;

    sb_init(&sb);
    sb_printf(&sb, "%s - %s", w->project->name, tr("app.title"));
    gtk_window_set_title(GTK_WINDOW(w->window), sb.buf);
    sb_free(&sb);

    gtk_label_set_text(GTK_LABEL(w->title), tr("app.title"));
    gtk_label_set_text(GTK_LABEL(w->sidebar_title), tr("sidebar.title"));
    gtk_label_set_text(GTK_LABEL(w->editor_title), tr("editor.title"));
    gtk_label_set_text(GTK_LABEL(w->editor_body), tr("editor.placeholder"));
    gtk_label_set_text(GTK_LABEL(w->prop_title), tr("props.title"));
    fill_list(w);
    fill_props(w);
    refresh_status(w);
}

static void on_language_changed(GObject *obj, GParamSpec *pspec, gpointer data)
{
    MainWin *w;
    guint sel;
    const char *lang;

    (void)pspec;
    w = (MainWin *)data;
    sel = gtk_drop_down_get_selected(GTK_DROP_DOWN(obj));
    lang = (sel == 1) ? "en" : "ja";
    if (strcmp(lang, i18n_language()) == 0) return;
    if (i18n_set_language(lang) == 0) {
        settings_set_language(lang);
        refresh_all(w);
    }
}

static void on_destroy(GtkWidget *widget, gpointer data)
{
    MainWin *w;

    (void)widget;
    w = (MainWin *)data;
    project_free(w->project);
    free(w->path);
    free(w->selected_id);
    free(w);
}

/* ================================================================
 * 組み立て
 * ================================================================ */

static GtkWidget *card(const char *css_class)
{
    GtkWidget *b;

    b = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_add_css_class(b, "card");
    if (css_class != NULL) gtk_widget_add_css_class(b, css_class);
    return b;
}

void mainwin_open(GtkApplication *app, Project *project, const char *path)
{
    MainWin *w;
    GtkWidget *header;
    GtkWidget *paned;
    GtkWidget *side;
    GtkWidget *scroll;
    GtkWidget *right;
    GtkWidget *editor;
    GtkWidget *props;
    GtkWidget *outer;
    /* 言語名はどちらの言語でもその言語自身の名前で出す */
    static const char *const langs[] = { "日本語", "English", NULL };

    w = (MainWin *)xcalloc(1, sizeof(MainWin));
    w->project = project;
    w->path = xstrdup_or_null(path);

    w->window = gtk_application_window_new(app);
    gtk_window_set_default_size(GTK_WINDOW(w->window), 1100, 720);
    gtk_widget_add_css_class(w->window, "gps-window");
    g_signal_connect(w->window, "destroy", G_CALLBACK(on_destroy), w);

    /* ---- 上: ヘッダーバー ---- */
    header = gtk_header_bar_new();
    w->title = label_with_class("", "app-title");
    gtk_header_bar_set_title_widget(GTK_HEADER_BAR(header), w->title);
    w->lang_drop = gtk_drop_down_new_from_strings(langs);
    gtk_drop_down_set_selected(GTK_DROP_DOWN(w->lang_drop),
                               strcmp(i18n_language(), "en") == 0 ? 1 : 0);
    g_signal_connect(w->lang_drop, "notify::selected",
                     G_CALLBACK(on_language_changed), w);
    gtk_header_bar_pack_end(GTK_HEADER_BAR(header), w->lang_drop);
    gtk_window_set_titlebar(GTK_WINDOW(w->window), header);

    /* ---- 左: プロジェクトの中身 ---- */
    side = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_add_css_class(side, "sidebar");
    w->sidebar_title = label_with_class("", "pane-title");
    gtk_box_append(GTK_BOX(side), w->sidebar_title);
    w->list = gtk_list_box_new();
    gtk_widget_add_css_class(w->list, "project-list");
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(w->list), GTK_SELECTION_SINGLE);
    g_signal_connect(w->list, "row-selected", G_CALLBACK(on_row_selected), w);
    scroll = gtk_scrolled_window_new();
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), w->list);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll),
                                   GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_widget_set_vexpand(scroll, TRUE);
    gtk_box_append(GTK_BOX(side), scroll);

    /* ---- 右: 編集画面 (段階 3) と性質 ---- */
    right = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_add_css_class(right, "main-area");

    editor = card("editor-card");
    gtk_widget_set_vexpand(editor, TRUE);
    w->editor_title = label_with_class("", "pane-title");
    w->editor_body = label_with_class("", "placeholder");
    gtk_label_set_wrap(GTK_LABEL(w->editor_body), TRUE);
    gtk_label_set_xalign(GTK_LABEL(w->editor_body), 0.5f);
    gtk_label_set_justify(GTK_LABEL(w->editor_body), GTK_JUSTIFY_CENTER);
    gtk_widget_set_vexpand(w->editor_body, TRUE);
    gtk_box_append(GTK_BOX(editor), w->editor_title);
    gtk_box_append(GTK_BOX(editor), w->editor_body);
    gtk_box_append(GTK_BOX(right), editor);

    props = card("props-card");
    w->prop_title = label_with_class("", "pane-title");
    w->prop_grid = gtk_grid_new();
    gtk_grid_set_column_spacing(GTK_GRID(w->prop_grid), 16);
    gtk_grid_set_row_spacing(GTK_GRID(w->prop_grid), 4);
    gtk_box_append(GTK_BOX(props), w->prop_title);
    gtk_box_append(GTK_BOX(props), w->prop_grid);
    gtk_box_append(GTK_BOX(right), props);

    paned = gtk_paned_new(GTK_ORIENTATION_HORIZONTAL);
    gtk_paned_set_start_child(GTK_PANED(paned), side);
    gtk_paned_set_end_child(GTK_PANED(paned), right);
    gtk_paned_set_resize_start_child(GTK_PANED(paned), FALSE);
    gtk_paned_set_shrink_start_child(GTK_PANED(paned), FALSE);
    gtk_paned_set_position(GTK_PANED(paned), 320);
    gtk_widget_set_vexpand(paned, TRUE);

    /* ---- 下: 状態表示 ---- */
    w->status = label_with_class("", "statusbar");

    outer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_box_append(GTK_BOX(outer), paned);
    gtk_box_append(GTK_BOX(outer), w->status);
    gtk_window_set_child(GTK_WINDOW(w->window), outer);

    refresh_all(w);
    gtk_window_present(GTK_WINDOW(w->window));
}
