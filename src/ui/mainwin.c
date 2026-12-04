/*
 * mainwin.c -- メインウィンドウ
 *
 *   上   … ヘッダー (新規・開く・保存・元に戻す・やり直す・言語)
 *   左   … プロジェクトの中身 (＋ボタンで登録)
 *   右上 … ルーチン編集画面 (editor.c)
 *   右下 … パネル (panel.c)
 *   下   … 状態表示
 *
 * Undo/Redo はプロジェクト全体を文字列 (保存形式) にして積んでおく方式。
 * 単純で、どんな変更でも同じように戻せる。
 *
 * ゲーマー式普通のプログラミングソフト1号 (Gamer's Programming Soft 1)
 * MIT License
 */
#include <stdlib.h>
#include <string.h>
#include <gtk/gtk.h>
#include "../core/util.h"
#include "../core/edit.h"
#include "../core/projfile.h"
#include "i18n.h"
#include "settings.h"
#include "ui.h"
#include "mainwin.h"

#define HISTORY_MAX 300

/* 確認のあとで何をするか */
#define AFTER_NONE   0
#define AFTER_NEW    1
#define AFTER_OPEN   2
#define AFTER_CLOSE  3
#define AFTER_BUILD  4
#define AFTER_RUN    5

static void fill_list(MainWin *w);
static void refresh_title(MainWin *w);
static void do_save_as(MainWin *w, int after);
static void do_open_dialog(MainWin *w);

/* 新規作成で選んだモード (AFTER_NEW のとき使う) */
static int g_new_mode = MODE_APP;

GtkWidget *ui_label(const char *text, const char *css_class)
{
    GtkWidget *l;

    l = gtk_label_new(text);
    gtk_label_set_xalign(GTK_LABEL(l), 0.0f);
    if (css_class != NULL) gtk_widget_add_css_class(l, css_class);
    return l;
}

/* ================================================================
 * Undo / Redo
 * ================================================================ */

static void history_push(History *h, char *text)
{
    int i;

    if (h->n >= HISTORY_MAX) {
        free(h->items[0]);
        for (i = 1; i < h->n; i++) h->items[i - 1] = h->items[i];
        h->n--;
    }
    array_reserve((void **)&h->items, &h->cap, h->n + 1, sizeof(char *));
    h->items[h->n++] = text;
}

static char *history_pop(History *h)
{
    if (h->n == 0) return NULL;
    return h->items[--h->n];
}

static void history_clear(History *h)
{
    while (h->n > 0) free(h->items[--h->n]);
}

static char *project_text(const Project *p)
{
    StrBuf sb;

    sb_init(&sb);
    project_write(p, &sb);
    return sb.buf;
}

void mw_begin_change(MainWin *w)
{
    history_push(&w->undo, project_text(w->project));
    history_clear(&w->redo);
}

void mw_cancel_change(MainWin *w)
{
    free(history_pop(&w->undo));
}

/* 文字列からプロジェクトを作り直して差し替える */
static int replace_project(MainWin *w, const char *text)
{
    Project *np;
    char err[256];

    np = project_read(text, err, (int)sizeof(err));
    if (np == NULL) {
        mw_message(w, err);
        return -1;
    }
    project_free(w->project);
    w->project = np;
    /* 無くなったものを指していたら外す */
    if (w->routine_id != NULL && project_find_routine(np, w->routine_id) == NULL)
        str_replace(&w->routine_id, NULL);
    if (w->selected_id != NULL && project_entity_kind(np, w->selected_id) == ENT_NONE)
        str_replace(&w->selected_id, NULL);
    return 0;
}

void mw_undo(MainWin *w)
{
    char *text;
    char *cur;

    text = history_pop(&w->undo);
    if (text == NULL) return;
    cur = project_text(w->project);
    if (replace_project(w, text) == 0) {
        history_push(&w->redo, cur);
    } else {
        free(cur);
    }
    free(text);
    mw_refresh(w, RF_ALL);
}

void mw_redo(MainWin *w)
{
    char *text;
    char *cur;

    text = history_pop(&w->redo);
    if (text == NULL) return;
    cur = project_text(w->project);
    if (replace_project(w, text) == 0) {
        history_push(&w->undo, cur);
    } else {
        free(cur);
    }
    free(text);
    mw_refresh(w, RF_ALL);
}

/* ================================================================
 * コピー・切り取り・貼り付け・削除 (編集画面の行)
 * ================================================================ */

static int sel_range(MainWin *w, int *lo, int *hi)
{
    Routine *r;

    r = mw_routine(w);
    if (r == NULL || w->sel_kind != SEL_ROW || r->nchips == 0) return 0;
    *lo = (w->sel_start < w->sel_end) ? w->sel_start : w->sel_end;
    *hi = (w->sel_start < w->sel_end) ? w->sel_end : w->sel_start;
    if (*hi >= r->nchips) *hi = r->nchips - 1;
    return *lo <= *hi;
}

void mw_copy(MainWin *w)
{
    int lo;
    int hi;
    StrBuf sb;

    if (!sel_range(w, &lo, &hi)) return;
    free_chip_array(w->clip, w->nclip);
    w->clip = routine_copy_chips(mw_routine(w), lo, hi - lo + 1);
    w->nclip = hi - lo + 1;
    sb_init(&sb);
    sb_printf(&sb, tr("msg.copied"), w->nclip);
    mw_message(w, sb.buf);
    sb_free(&sb);
}

void mw_delete(MainWin *w)
{
    int lo;
    int hi;

    if (!sel_range(w, &lo, &hi)) return;
    mw_begin_change(w);
    routine_delete_chips(mw_routine(w), lo, hi - lo + 1);
    w->project->dirty = 1;
    w->sel_kind = SEL_GAP;
    w->sel_gap = lo;
    mw_refresh(w, RF_EDITOR | RF_PANEL | RF_TITLE);
}

void mw_cut(MainWin *w)
{
    mw_copy(w);
    mw_delete(w);
}

void mw_paste(MainWin *w)
{
    Routine *r;
    int gap;
    int lo;
    int hi;

    r = mw_routine(w);
    if (r == NULL || w->clip == NULL || w->nclip == 0) return;
    if (w->sel_kind == SEL_GAP) gap = w->sel_gap;
    else if (sel_range(w, &lo, &hi)) gap = hi + 1;
    else gap = r->nchips;

    mw_begin_change(w);
    r = mw_routine(w);
    routine_paste_chips(w->project, r, gap, w->clip, w->nclip);
    w->sel_kind = SEL_ROW;
    w->sel_start = gap;
    w->sel_end = gap + w->nclip - 1;
    mw_refresh(w, RF_EDITOR | RF_PANEL | RF_TITLE);
}

/* ================================================================
 * 状態
 * ================================================================ */

Routine *mw_routine(MainWin *w)
{
    if (w->routine_id == NULL) return NULL;
    return project_find_routine(w->project, w->routine_id);
}

void mw_open_routine(MainWin *w, const char *routine_id)
{
    str_replace(&w->routine_id, routine_id);
    w->sel_kind = SEL_NONE;
    mw_refresh(w, RF_EDITOR | RF_PANEL | RF_TITLE);
}

void mw_select_item(MainWin *w, const char *id)
{
    str_replace(&w->selected_id, id);
}

static gboolean clear_message(gpointer data)
{
    MainWin *w;
    GtkWidget *msg;

    w = (MainWin *)data;
    msg = (GtkWidget *)g_object_get_data(G_OBJECT(w->status), "msg");
    if (msg != NULL) gtk_label_set_text(GTK_LABEL(msg), "");
    g_object_set_data(G_OBJECT(w->status), "msg-timer", NULL);
    return G_SOURCE_REMOVE;
}

void mw_message(MainWin *w, const char *text)
{
    GtkWidget *msg;
    guint id;

    msg = (GtkWidget *)g_object_get_data(G_OBJECT(w->status), "msg");
    if (msg == NULL) return;
    gtk_label_set_text(GTK_LABEL(msg), text);
    id = GPOINTER_TO_UINT(g_object_get_data(G_OBJECT(w->status), "msg-timer"));
    if (id != 0) g_source_remove(id);
    id = g_timeout_add_seconds(8, clear_message, w);
    g_object_set_data(G_OBJECT(w->status), "msg-timer", GUINT_TO_POINTER(id));
}

static int is_dirty(MainWin *w)
{
    char *t;
    int d;

    t = project_text(w->project);
    d = (w->saved_text == NULL) || strcmp(t, w->saved_text) != 0;
    free(t);
    return d;
}

static void mark_saved(MainWin *w)
{
    free(w->saved_text);
    w->saved_text = project_text(w->project);
    w->project->dirty = 0;
}

static gboolean panel_idle_cb(gpointer data)
{
    MainWin *w;

    w = (MainWin *)data;
    w->panel_idle = 0;
    panel_rebuild(w);
    return G_SOURCE_REMOVE;
}

void mw_refresh(MainWin *w, int flags)
{
    if (flags & RF_LIST) fill_list(w);
    if (flags & RF_EDITOR) editor_rebuild(w);
    if (flags & RF_TITLE) refresh_title(w);
    if (flags & RF_PANEL) {
        /* シグナルの途中でパネルの部品を消さないよう、後で作り直す */
        if (w->panel_idle == 0) w->panel_idle = g_idle_add(panel_idle_cb, w);
    }
}

/* ================================================================
 * 左: プロジェクトの中身
 * ================================================================ */

static void add_section(MainWin *w, const char *title)
{
    GtkWidget *row;

    row = gtk_list_box_row_new();
    gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), ui_label(title, "section-title"));
    gtk_list_box_row_set_selectable(GTK_LIST_BOX_ROW(row), FALSE);
    gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), FALSE);
    gtk_widget_add_css_class(row, "section-row");
    gtk_list_box_append(GTK_LIST_BOX(w->list), row);
}

static void add_item(MainWin *w, const char *id, const char *name,
                     const char *note, int is_open)
{
    GtkWidget *row;
    GtkWidget *box;
    GtkWidget *name_label;

    box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    name_label = ui_label(name, "item-name");
    gtk_widget_set_hexpand(name_label, TRUE);
    gtk_label_set_ellipsize(GTK_LABEL(name_label), PANGO_ELLIPSIZE_END);
    gtk_box_append(GTK_BOX(box), name_label);
    if (note != NULL) gtk_box_append(GTK_BOX(box), ui_label(note, "item-note"));
    gtk_box_append(GTK_BOX(box), ui_label(id, "item-id"));

    row = gtk_list_box_row_new();
    gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), box);
    gtk_widget_add_css_class(row, "item-row");
    if (is_open) gtk_widget_add_css_class(row, "open-routine");
    g_object_set_data_full(G_OBJECT(row), "gps-id", g_strdup(id), g_free);
    gtk_list_box_append(GTK_LIST_BOX(w->list), row);

    if (w->selected_id != NULL && strcmp(w->selected_id, id) == 0)
        gtk_list_box_select_row(GTK_LIST_BOX(w->list), GTK_LIST_BOX_ROW(row));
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

static void fill_list(MainWin *w)
{
    Project *p;
    GtkWidget *child;
    int i;

    p = w->project;
    w->refreshing = 1;
    while ((child = gtk_widget_get_first_child(w->list)) != NULL)
        gtk_list_box_remove(GTK_LIST_BOX(w->list), child);

    add_section(w, tr("section.routines"));
    for (i = 0; i < p->nroutines; i++) {
        const Routine *r = p->routines[i];
        int is_entry = p->entry_id ? strcmp(p->entry_id, r->id) == 0 : i == 0;
        StrBuf note;

        sb_init(&note);
        if (is_entry && (p->mode == MODE_OS || p->output == OUT_EXEC)) sb_puts(&note, tr("list.entry"));
        if (r->scope == SCOPE_FILE) {
            if (note.len) sb_puts(&note, " ");
            sb_puts(&note, scope_text(SCOPE_FILE));
        }
        add_item(w, r->id, r->name, note.len ? note.buf : NULL,
                 w->routine_id && strcmp(w->routine_id, r->id) == 0);
        sb_free(&note);
    }

    add_section(w, tr("section.data"));
    for (i = 0; i < p->ndata; i++)
        add_item(w, p->data[i]->id, p->data[i]->name, scope_text(p->data[i]->scope), 0);

    if (p->nstructs > 0) add_section(w, tr("section.structs"));
    for (i = 0; i < p->nstructs; i++)
        add_item(w, p->structs[i]->id, p->structs[i]->name, NULL, 0);

    if (p->nexterns > 0) add_section(w, tr("section.externs"));
    for (i = 0; i < p->nexterns; i++)
        add_item(w, p->externs[i]->id, p->externs[i]->name, NULL, 0);

    add_section(w, tr("section.files"));
    for (i = 0; i < p->nmodules; i++)
        add_item(w, p->modules[i]->id, p->modules[i]->name, NULL, 0);

    w->refreshing = 0;
}

static gboolean list_idle_cb(gpointer data)
{
    fill_list((MainWin *)data);
    return G_SOURCE_REMOVE;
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
    if (id != NULL && project_find_routine(w->project, id) != NULL) {
        /* ルーチンを選んだら編集画面に出す */
        if (w->routine_id == NULL || strcmp(w->routine_id, id) != 0) {
            str_replace(&w->routine_id, id);
            w->sel_kind = SEL_NONE;
            mw_refresh(w, RF_EDITOR | RF_TITLE);
            /* 一覧の印 (開いているルーチン) を付け直す (シグナルの後で) */
            g_idle_add(list_idle_cb, w);
        }
    }
    w->sel_kind = SEL_NONE;
    editor_update_selection(w);
    mw_refresh(w, RF_PANEL);
}

/* ---- ＋ (登録) ---- */

static const char *default_module(MainWin *w)
{
    Routine *r;

    r = mw_routine(w);
    if (r != NULL) return r->module_id;
    if (w->project->nmodules > 0) return w->project->modules[0]->id;
    return NULL;
}

static void after_add(MainWin *w, const char *id)
{
    gtk_menu_button_popdown(GTK_MENU_BUTTON(w->add_menu));
    str_replace(&w->selected_id, id);
    w->sel_kind = SEL_NONE;
    w->project->dirty = 1;
    mw_refresh(w, RF_ALL);
}

static void on_add_data(GtkButton *b, gpointer data)
{
    MainWin *w;
    DataItem *d;
    TypeRef t;

    (void)b;
    w = (MainWin *)data;
    if (default_module(w) == NULL) return;
    mw_begin_change(w);
    typeref_init(&t);
    d = project_add_data(w->project, tr("default.data"), default_module(w),
                         SCOPE_GLOBAL, NULL, DK_VAR, &t);
    typeref_free(&t);
    after_add(w, d->id);
}

static void on_add_routine(GtkButton *b, gpointer data)
{
    MainWin *w;
    Routine *r;

    (void)b;
    w = (MainWin *)data;
    if (default_module(w) == NULL) return;
    mw_begin_change(w);
    r = project_add_routine(w->project, tr("default.routine"), default_module(w),
                            SCOPE_GLOBAL,
                            w->project->mode == MODE_OS ? CC_ORIGINAL : CC_NONE);
    if (w->project->mode == MODE_OS) r->bits = 16;
    str_replace(&w->routine_id, r->id);
    after_add(w, r->id);
}

static void on_add_extern(GtkButton *b, gpointer data)
{
    MainWin *w;
    ExtRoutine *e;

    (void)b;
    w = (MainWin *)data;
    if (default_module(w) == NULL) return;
    mw_begin_change(w);
    e = project_add_extern(w->project, tr("default.extern"), default_module(w),
                           "", "libc.so.6", CC_SYSV);
    after_add(w, e->id);
}

static void on_add_struct(GtkButton *b, gpointer data)
{
    MainWin *w;
    StructDef *st;
    TypeRef t;
    StrBuf name;

    (void)b;
    w = (MainWin *)data;
    if (default_module(w) == NULL) return;
    mw_begin_change(w);
    st = project_add_struct(w->project, tr("default.struct"), default_module(w), SCOPE_GLOBAL);
    typeref_init(&t);
    typeref_set_prim(&t, 32, 1);
    sb_init(&name);
    sb_printf(&name, tr("default.member"), 1);
    struct_add_member(st, name.buf, &t);
    sb_free(&name);
    typeref_free(&t);
    after_add(w, st->id);
}

static void on_add_file(GtkButton *b, gpointer data)
{
    MainWin *w;
    Module *m;

    (void)b;
    w = (MainWin *)data;
    mw_begin_change(w);
    m = project_add_module(w->project, tr("default.file"));
    after_add(w, m->id);
}

/* ================================================================
 * タイトル・状態表示
 * ================================================================ */

static void refresh_title(MainWin *w)
{
    StrBuf sb;
    Routine *r;
    GtkWidget *info;

    sb_init(&sb);
    sb_printf(&sb, "%s%s - %s", is_dirty(w) ? "* " : "", w->project->name,
              tr("app.title"));
    gtk_window_set_title(GTK_WINDOW(w->window), sb.buf);
    gtk_label_set_text(GTK_LABEL(w->title), sb.buf);

    sb_clear(&sb);
    r = mw_routine(w);
    if (r != NULL) sb_printf(&sb, "%s — %s", tr("editor.title"), r->name);
    else sb_puts(&sb, tr("editor.title"));
    gtk_label_set_text(GTK_LABEL(w->editor_title), sb.buf);

    sb_clear(&sb);
    sb_printf(&sb, "%s: %s    %s: %s    %s: %s",
              tr("status.mode"),
              w->project->mode == MODE_OS ? tr("mode.os") : tr("mode.app"),
              tr("status.target"),
              w->project->target == TARGET_ARM64 ? tr("target.arm64") : tr("target.x86_64"),
              tr("status.project_file"),
              w->path ? w->path : tr("status.unsaved"));
    info = (GtkWidget *)g_object_get_data(G_OBJECT(w->status), "info");
    gtk_label_set_text(GTK_LABEL(info), sb.buf);
    sb_free(&sb);

    gtk_widget_set_sensitive(w->btn_undo, w->undo.n > 0);
    gtk_widget_set_sensitive(w->btn_redo, w->redo.n > 0);
    gtk_widget_set_sensitive(w->btn_run, w->project->mode == MODE_APP
                             && w->project->output == OUT_EXEC && !w->out_running);
    gtk_widget_set_sensitive(w->btn_build, !w->out_running);
    gtk_widget_set_tooltip_text(w->btn_run, w->project->mode != MODE_APP ? tr("btn.run_os_tip")
                                : w->project->output != OUT_EXEC ? tr("btn.run_lib_tip")
                                : tr("btn.run_tip"));
}

static void refresh_static_texts(MainWin *w)
{
    GtkWidget *c;
    static const char *const keys[] = { "add.routine", "add.data", "add.extern", "add.struct", "add.file" };
    int i;

    gtk_label_set_text(GTK_LABEL(w->sidebar_title), tr("sidebar.title"));
    gtk_button_set_label(GTK_BUTTON(w->btn_open), tr("btn.open"));
    gtk_button_set_label(GTK_BUTTON(w->btn_save), tr("btn.save"));
    gtk_menu_button_set_label(GTK_MENU_BUTTON(w->btn_new), tr("btn.new"));
    gtk_widget_set_tooltip_text(w->btn_save_as, tr("btn.save_as"));
    gtk_widget_set_tooltip_text(w->btn_undo, tr("btn.undo"));
    gtk_widget_set_tooltip_text(w->btn_redo, tr("btn.redo"));
    gtk_widget_set_tooltip_text(w->add_menu, tr("add.tooltip"));
    gtk_button_set_label(GTK_BUTTON(w->btn_build), tr("btn.build"));
    gtk_button_set_label(GTK_BUTTON(w->btn_run), tr("btn.run"));
    gtk_button_set_label(GTK_BUTTON(w->btn_output), tr("btn.output"));
    gtk_widget_set_tooltip_text(w->btn_build, tr("btn.build_tip"));
    gtk_widget_set_tooltip_text(w->btn_output, tr("btn.output_tip"));
    /* 出力ウィンドウは次に開くときに新しい言語で作り直す */
    if (w->out_win != NULL) gtk_window_destroy(GTK_WINDOW(w->out_win));

    i = 0;
    for (c = gtk_widget_get_first_child(w->add_popover_box); c != NULL;
         c = gtk_widget_get_next_sibling(c)) {
        if (i < 5) gtk_button_set_label(GTK_BUTTON(c), tr(keys[i]));
        i++;
    }
    c = (GtkWidget *)g_object_get_data(G_OBJECT(w->btn_new), "app");
    if (c != NULL) gtk_button_set_label(GTK_BUTTON(c), tr("new.app"));
    c = (GtkWidget *)g_object_get_data(G_OBJECT(w->btn_new), "os");
    if (c != NULL) gtk_button_set_label(GTK_BUTTON(c), tr("new.os"));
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
        refresh_static_texts(w);
        mw_refresh(w, RF_ALL);
    }
}

/* ================================================================
 * 新規・開く・保存
 * ================================================================ */

static void set_project(MainWin *w, Project *p, const char *path)
{
    project_free(w->project);
    w->project = p;
    str_replace(&w->path, path);
    str_replace(&w->routine_id, NULL);
    str_replace(&w->selected_id, NULL);
    w->sel_kind = SEL_NONE;
    history_clear(&w->undo);
    history_clear(&w->redo);
    if (p->nroutines > 0) str_replace(&w->routine_id, p->routines[0]->id);
    mark_saved(w);
    mw_refresh(w, RF_ALL);
}

static Project *make_new_project(int mode)
{
    Project *p;
    Module *m;

    p = project_new(tr("default.project"), mode, TARGET_X86_64);
    m = project_add_module(p, tr("default.module"));
    {
        Routine *r = project_add_routine(p, tr("default.main_routine"), m->id, SCOPE_GLOBAL,
                                         mode == MODE_OS ? CC_ORIGINAL : CC_SYSV);
        if (mode == MODE_OS) r->bits = 16;
    }
    if (mode == MODE_OS) p->boot = 1;
    p->dirty = 0;
    return p;
}

static void load_path(MainWin *w, const char *path)
{
    Project *p;
    char err[512];
    StrBuf sb;

    p = project_load(path, err, (int)sizeof(err));
    if (p == NULL) {
        sb_init(&sb);
        sb_printf(&sb, "%s: %s", tr("error.open"), err);
        mw_message(w, sb.buf);
        sb_free(&sb);
        return;
    }
    set_project(w, p, path);
}

static int save_to(MainWin *w, const char *path)
{
    char err[512];
    StrBuf sb;

    if (project_save(w->project, path, err, (int)sizeof(err)) != 0) {
        sb_init(&sb);
        sb_printf(&sb, "%s: %s", tr("error.save"), err);
        mw_message(w, sb.buf);
        sb_free(&sb);
        return -1;
    }
    str_replace(&w->path, path);
    mark_saved(w);
    mw_message(w, tr("msg.saved"));
    mw_refresh(w, RF_TITLE);
    return 0;
}

static void run_after(MainWin *w, int after)
{
    switch (after) {
    case AFTER_NEW:
        set_project(w, make_new_project(g_new_mode), NULL);
        break;
    case AFTER_OPEN:
        do_open_dialog(w);
        break;
    case AFTER_CLOSE:
        g_object_set_data(G_OBJECT(w->window), "closing-ok", GINT_TO_POINTER(1));
        gtk_window_destroy(GTK_WINDOW(w->window));
        break;
    case AFTER_BUILD:
        build_now(w, 0);
        break;
    case AFTER_RUN:
        build_now(w, 1);
        break;
    default:
        break;
    }
}

/* 保存してから after を行う (保存先が無ければ聞く) */
static void save_then(MainWin *w, int after)
{
    if (w->path == NULL) {
        do_save_as(w, after);
        return;
    }
    if (save_to(w, w->path) == 0) run_after(w, after);
}

#if GTK_CHECK_VERSION(4, 10, 0)

static GtkFileFilter *project_filter(void)
{
    GtkFileFilter *f;

    f = gtk_file_filter_new();
    gtk_file_filter_set_name(f, tr("file.filter"));
    gtk_file_filter_add_pattern(f, "*" PROJFILE_EXTENSION);
    return f;
}

static void set_filters(GtkFileDialog *dlg)
{
    GListStore *store;
    GtkFileFilter *f;

    f = project_filter();
    store = g_list_store_new(GTK_TYPE_FILE_FILTER);
    g_list_store_append(store, f);
    gtk_file_dialog_set_filters(dlg, G_LIST_MODEL(store));
    gtk_file_dialog_set_default_filter(dlg, f);
    g_object_unref(store);
    g_object_unref(f);
}

static void open_done(GObject *src, GAsyncResult *res, gpointer data)
{
    MainWin *w;
    GFile *file;
    char *path;

    w = (MainWin *)data;
    file = gtk_file_dialog_open_finish(GTK_FILE_DIALOG(src), res, NULL);
    if (file == NULL) return;
    path = g_file_get_path(file);
    if (path != NULL) load_path(w, path);
    g_free(path);
    g_object_unref(file);
}

static void do_open_dialog(MainWin *w)
{
    GtkFileDialog *dlg;

    dlg = gtk_file_dialog_new();
    gtk_file_dialog_set_title(dlg, tr("btn.open"));
    set_filters(dlg);
    gtk_file_dialog_open(dlg, GTK_WINDOW(w->window), NULL, open_done, w);
    g_object_unref(dlg);
}

static void save_done(GObject *src, GAsyncResult *res, gpointer data)
{
    MainWin *w;
    GFile *file;
    char *path;
    int after;
    StrBuf sb;

    w = (MainWin *)data;
    after = GPOINTER_TO_INT(g_object_get_data(src, "after"));
    file = gtk_file_dialog_save_finish(GTK_FILE_DIALOG(src), res, NULL);
    if (file == NULL) return;
    path = g_file_get_path(file);
    g_object_unref(file);
    if (path == NULL) return;
    sb_init(&sb);
    sb_puts(&sb, path);
    /* 拡張子が無ければ付ける */
    if (sb.len < strlen(PROJFILE_EXTENSION)
        || strcmp(sb.buf + sb.len - strlen(PROJFILE_EXTENSION), PROJFILE_EXTENSION) != 0)
        sb_puts(&sb, PROJFILE_EXTENSION);
    if (save_to(w, sb.buf) == 0) run_after(w, after);
    sb_free(&sb);
    g_free(path);
}

static void do_save_as(MainWin *w, int after)
{
    GtkFileDialog *dlg;
    StrBuf name;

    dlg = gtk_file_dialog_new();
    gtk_file_dialog_set_title(dlg, tr("btn.save_as"));
    set_filters(dlg);
    sb_init(&name);
    sb_printf(&name, "%s%s", w->project->name, PROJFILE_EXTENSION);
    gtk_file_dialog_set_initial_name(dlg, name.buf);
    sb_free(&name);
    g_object_set_data(G_OBJECT(dlg), "after", GINT_TO_POINTER(after));
    gtk_file_dialog_save(dlg, GTK_WINDOW(w->window), NULL, save_done, w);
    g_object_unref(dlg);
}

/* 変更が保存されていないとき: 保存する / 保存しない / やめる */
static void confirm_done(GObject *src, GAsyncResult *res, gpointer data)
{
    MainWin *w;
    int after;
    int button;

    w = (MainWin *)data;
    after = GPOINTER_TO_INT(g_object_get_data(src, "after"));
    button = gtk_alert_dialog_choose_finish(GTK_ALERT_DIALOG(src), res, NULL);
    if (button == 0) save_then(w, after);
    else if (button == 1) run_after(w, after);
}

static void confirm_discard(MainWin *w, int after)
{
    GtkAlertDialog *dlg;
    const char *buttons[4];

    if (!is_dirty(w)) {
        run_after(w, after);
        return;
    }
    buttons[0] = tr("confirm.save");
    buttons[1] = tr("confirm.discard");
    buttons[2] = tr("confirm.cancel");
    buttons[3] = NULL;
    dlg = gtk_alert_dialog_new("%s", tr("confirm.message"));
    gtk_alert_dialog_set_buttons(dlg, buttons);
    gtk_alert_dialog_set_cancel_button(dlg, 2);
    gtk_alert_dialog_set_default_button(dlg, 0);
    g_object_set_data(G_OBJECT(dlg), "after", GINT_TO_POINTER(after));
    gtk_alert_dialog_choose(dlg, GTK_WINDOW(w->window), NULL, confirm_done, w);
    g_object_unref(dlg);
}

#else  /* GTK 4.10 より前: GtkFileChooserNative を使う */

G_GNUC_BEGIN_IGNORE_DEPRECATIONS

static void native_response(GtkNativeDialog *dlg, int response, gpointer data)
{
    MainWin *w;
    GFile *file;
    char *path;
    int saving;
    int after;
    StrBuf sb;

    w = (MainWin *)data;
    saving = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(dlg), "saving"));
    after = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(dlg), "after"));
    if (response == GTK_RESPONSE_ACCEPT) {
        file = gtk_file_chooser_get_file(GTK_FILE_CHOOSER(dlg));
        path = file ? g_file_get_path(file) : NULL;
        if (path != NULL) {
            if (saving) {
                sb_init(&sb);
                sb_puts(&sb, path);
                if (strstr(path, PROJFILE_EXTENSION) == NULL) sb_puts(&sb, PROJFILE_EXTENSION);
                if (save_to(w, sb.buf) == 0) run_after(w, after);
                sb_free(&sb);
            } else {
                load_path(w, path);
            }
        }
        g_free(path);
        if (file) g_object_unref(file);
    }
    g_object_unref(dlg);
}

static void do_open_dialog(MainWin *w)
{
    GtkFileChooserNative *dlg;

    dlg = gtk_file_chooser_native_new(tr("btn.open"), GTK_WINDOW(w->window),
                                      GTK_FILE_CHOOSER_ACTION_OPEN, NULL, NULL);
    g_signal_connect(dlg, "response", G_CALLBACK(native_response), w);
    gtk_native_dialog_show(GTK_NATIVE_DIALOG(dlg));
}

static void do_save_as(MainWin *w, int after)
{
    GtkFileChooserNative *dlg;

    dlg = gtk_file_chooser_native_new(tr("btn.save_as"), GTK_WINDOW(w->window),
                                      GTK_FILE_CHOOSER_ACTION_SAVE, NULL, NULL);
    g_object_set_data(G_OBJECT(dlg), "saving", GINT_TO_POINTER(1));
    g_object_set_data(G_OBJECT(dlg), "after", GINT_TO_POINTER(after));
    g_signal_connect(dlg, "response", G_CALLBACK(native_response), w);
    gtk_native_dialog_show(GTK_NATIVE_DIALOG(dlg));
}

G_GNUC_END_IGNORE_DEPRECATIONS

static void confirm_discard(MainWin *w, int after)
{
    /* 古い GTK では確認を出さずに進む (保存されていない変更は捨てられる) */
    run_after(w, after);
}

#endif

/* ================================================================
 * 操作 (ボタン・ショートカット)
 * ================================================================ */

/* 入力欄で文字を編集中なら、Ctrl+C などはその入力欄に任せる */
static GtkWidget *focused_text(MainWin *w)
{
    GtkWidget *f;

    f = gtk_root_get_focus(GTK_ROOT(w->window));
    if (f != NULL && GTK_IS_EDITABLE(f)) return f;
    return NULL;
}

static void act_undo(GSimpleAction *a, GVariant *v, gpointer data)
{
    MainWin *w = (MainWin *)data;
    GtkWidget *t;

    (void)a; (void)v;
    if ((t = focused_text(w)) != NULL) {
        gtk_widget_activate_action(t, "text.undo", NULL);
        return;
    }
    mw_undo(w);
}

static void act_redo(GSimpleAction *a, GVariant *v, gpointer data)
{
    MainWin *w = (MainWin *)data;
    GtkWidget *t;

    (void)a; (void)v;
    if ((t = focused_text(w)) != NULL) {
        gtk_widget_activate_action(t, "text.redo", NULL);
        return;
    }
    mw_redo(w);
}

static void act_copy(GSimpleAction *a, GVariant *v, gpointer data)
{
    MainWin *w = (MainWin *)data;
    GtkWidget *t;

    (void)a; (void)v;
    if ((t = focused_text(w)) != NULL) {
        gtk_widget_activate_action(t, "clipboard.copy", NULL);
        return;
    }
    mw_copy(w);
}

static void act_cut(GSimpleAction *a, GVariant *v, gpointer data)
{
    MainWin *w = (MainWin *)data;
    GtkWidget *t;

    (void)a; (void)v;
    if ((t = focused_text(w)) != NULL) {
        gtk_widget_activate_action(t, "clipboard.cut", NULL);
        return;
    }
    mw_cut(w);
}

static void act_paste(GSimpleAction *a, GVariant *v, gpointer data)
{
    MainWin *w = (MainWin *)data;
    GtkWidget *t;

    (void)a; (void)v;
    if ((t = focused_text(w)) != NULL) {
        gtk_widget_activate_action(t, "clipboard.paste", NULL);
        return;
    }
    mw_paste(w);
}

static void act_save(GSimpleAction *a, GVariant *v, gpointer data)
{
    (void)a; (void)v;
    save_then((MainWin *)data, AFTER_NONE);
}

static void act_save_as(GSimpleAction *a, GVariant *v, gpointer data)
{
    (void)a; (void)v;
    do_save_as((MainWin *)data, AFTER_NONE);
}

static void act_open(GSimpleAction *a, GVariant *v, gpointer data)
{
    (void)a; (void)v;
    confirm_discard((MainWin *)data, AFTER_OPEN);
}

/* ビルド・実行: 変更があれば先に保存する */
static void build_or_run(MainWin *w, int after)
{
    if (w->out_running) return;
    if (w->path == NULL || is_dirty(w)) {
        save_then(w, after);
        return;
    }
    run_after(w, after);
}

static void act_build(GSimpleAction *a, GVariant *v, gpointer data)
{
    (void)a; (void)v;
    build_or_run((MainWin *)data, AFTER_BUILD);
}

static void act_run(GSimpleAction *a, GVariant *v, gpointer data)
{
    MainWin *w = (MainWin *)data;

    (void)a; (void)v;
    if (w->project->mode != MODE_APP) {
        mw_message(w, tr("btn.run_os_tip"));
        return;
    }
    build_or_run(w, AFTER_RUN);
}

static void act_output(GSimpleAction *a, GVariant *v, gpointer data)
{
    (void)a; (void)v;
    mw_view_output((MainWin *)data);
}

static void new_with_mode(MainWin *w, int mode)
{
    gtk_menu_button_popdown(GTK_MENU_BUTTON(w->btn_new));
    g_new_mode = mode;
    confirm_discard(w, AFTER_NEW);
}

static void on_new_app(GtkButton *b, gpointer data)
{
    (void)b;
    new_with_mode((MainWin *)data, MODE_APP);
}

static void on_new_os(GtkButton *b, gpointer data)
{
    (void)b;
    new_with_mode((MainWin *)data, MODE_OS);
}

static gboolean on_close_request(GtkWindow *win, gpointer data)
{
    MainWin *w;

    w = (MainWin *)data;
    if (g_object_get_data(G_OBJECT(win), "closing-ok") != NULL) return FALSE;
    if (!is_dirty(w)) return FALSE;
    confirm_discard(w, AFTER_CLOSE);
    return TRUE;   /* 確認が終わるまで閉じない */
}

static void on_destroy(GtkWidget *widget, gpointer data)
{
    MainWin *w;

    (void)widget;
    w = (MainWin *)data;
    if (w->panel_idle != 0) g_source_remove(w->panel_idle);
    {
        guint id = GPOINTER_TO_UINT(g_object_get_data(G_OBJECT(w->status), "msg-timer"));
        if (id != 0) g_source_remove(id);
    }
    build_cleanup(w);
    project_free(w->project);
    free(w->path);
    free(w->saved_text);
    free(w->selected_id);
    free(w->routine_id);
    free(w->row_widgets);
    free(w->gap_widgets);
    history_clear(&w->undo);
    history_clear(&w->redo);
    free(w->undo.items);
    free(w->redo.items);
    free_chip_array(w->clip, w->nclip);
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

static GtkWidget *icon_button(const char *icon, const char *action)
{
    GtkWidget *b;

    b = gtk_button_new_from_icon_name(icon);
    gtk_actionable_set_action_name(GTK_ACTIONABLE(b), action);
    gtk_widget_add_css_class(b, "header-button");
    return b;
}

static void setup_actions(MainWin *w)
{
    static const GActionEntry entries[] = {
        { "undo",    act_undo,    NULL, NULL, NULL, { 0 } },
        { "redo",    act_redo,    NULL, NULL, NULL, { 0 } },
        { "copy",    act_copy,    NULL, NULL, NULL, { 0 } },
        { "cut",     act_cut,     NULL, NULL, NULL, { 0 } },
        { "paste",   act_paste,   NULL, NULL, NULL, { 0 } },
        { "save",    act_save,    NULL, NULL, NULL, { 0 } },
        { "save-as", act_save_as, NULL, NULL, NULL, { 0 } },
        { "open",    act_open,    NULL, NULL, NULL, { 0 } },
        { "build",   act_build,   NULL, NULL, NULL, { 0 } },
        { "run",     act_run,     NULL, NULL, NULL, { 0 } },
        { "output",  act_output,  NULL, NULL, NULL, { 0 } }
    };
    static const char *const build_keys[] = { "F7", "<Control>b", NULL };
    static const char *const run_keys[]   = { "F5", NULL };
    static const char *const undo_keys[]  = { "<Control>z", NULL };
    static const char *const redo_keys[]  = { "<Control>y", "<Control><Shift>z", NULL };
    static const char *const copy_keys[]  = { "<Control>c", NULL };
    static const char *const cut_keys[]   = { "<Control>x", NULL };
    static const char *const paste_keys[] = { "<Control>v", NULL };
    static const char *const save_keys[]  = { "<Control>s", NULL };
    static const char *const saveas_keys[] = { "<Control><Shift>s", NULL };
    static const char *const open_keys[]  = { "<Control>o", NULL };

    g_action_map_add_action_entries(G_ACTION_MAP(w->window), entries,
                                    (int)G_N_ELEMENTS(entries), w);
    gtk_application_set_accels_for_action(w->app, "win.undo", undo_keys);
    gtk_application_set_accels_for_action(w->app, "win.redo", redo_keys);
    gtk_application_set_accels_for_action(w->app, "win.copy", copy_keys);
    gtk_application_set_accels_for_action(w->app, "win.cut", cut_keys);
    gtk_application_set_accels_for_action(w->app, "win.paste", paste_keys);
    gtk_application_set_accels_for_action(w->app, "win.save", save_keys);
    gtk_application_set_accels_for_action(w->app, "win.save-as", saveas_keys);
    gtk_application_set_accels_for_action(w->app, "win.open", open_keys);
    gtk_application_set_accels_for_action(w->app, "win.build", build_keys);
    gtk_application_set_accels_for_action(w->app, "win.run", run_keys);
}

static GtkWidget *popover_with_buttons(MainWin *w, GtkWidget **box_out,
                                       const char *const *labels,
                                       const GCallback *cbs, int n)
{
    GtkWidget *pop;
    GtkWidget *box;
    GtkWidget *b;
    int i;

    pop = gtk_popover_new();
    box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    for (i = 0; i < n; i++) {
        b = gtk_button_new_with_label(labels[i]);
        gtk_widget_add_css_class(b, "flat");
        gtk_widget_add_css_class(b, "menu-item");
        g_signal_connect(b, "clicked", cbs[i], w);
        gtk_box_append(GTK_BOX(box), b);
    }
    gtk_popover_set_child(GTK_POPOVER(pop), box);
    if (box_out != NULL) *box_out = box;
    return pop;
}

void mainwin_open(GtkApplication *app, Project *project, const char *path)
{
    MainWin *w;
    GtkWidget *header;
    GtkWidget *paned;
    GtkWidget *side;
    GtkWidget *side_head;
    GtkWidget *scroll;
    GtkWidget *right;
    GtkWidget *editor;
    GtkWidget *panel;
    GtkWidget *panel_scroll;
    GtkWidget *outer;
    GtkWidget *vpaned;
    GtkWidget *pop;
    GtkWidget *box;
    GtkWidget *info;
    GtkWidget *msg;
    static const char *const langs[] = { "日本語", "English", NULL };
    const char *add_labels[5];
    GCallback add_cbs[5];
    const char *new_labels[2];
    GCallback new_cbs[2];

    w = (MainWin *)xcalloc(1, sizeof(MainWin));
    diag_init(&w->out_diags);
    w->app = app;
    w->project = project;
    w->path = xstrdup_or_null(path);
    if (project->nroutines > 0) w->routine_id = xstrdup(project->routines[0]->id);

    w->window = gtk_application_window_new(app);
    gtk_window_set_default_size(GTK_WINDOW(w->window), 1180, 780);
    gtk_widget_add_css_class(w->window, "gps-window");
    g_signal_connect(w->window, "destroy", G_CALLBACK(on_destroy), w);
    g_signal_connect(w->window, "close-request", G_CALLBACK(on_close_request), w);
    setup_actions(w);

    /* ---- 上: ヘッダーバー ---- */
    header = gtk_header_bar_new();
    w->title = ui_label("", "app-title");
    gtk_header_bar_set_title_widget(GTK_HEADER_BAR(header), w->title);

    w->btn_new = gtk_menu_button_new();
    new_labels[0] = tr("new.app");
    new_labels[1] = tr("new.os");
    new_cbs[0] = G_CALLBACK(on_new_app);
    new_cbs[1] = G_CALLBACK(on_new_os);
    pop = popover_with_buttons(w, &box, new_labels, new_cbs, 2);
    g_object_set_data(G_OBJECT(w->btn_new), "app", gtk_widget_get_first_child(box));
    g_object_set_data(G_OBJECT(w->btn_new), "os", gtk_widget_get_last_child(box));
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(w->btn_new), pop);
    gtk_widget_add_css_class(w->btn_new, "header-button");
    gtk_header_bar_pack_start(GTK_HEADER_BAR(header), w->btn_new);

    w->btn_open = gtk_button_new_with_label("");
    gtk_actionable_set_action_name(GTK_ACTIONABLE(w->btn_open), "win.open");
    gtk_widget_add_css_class(w->btn_open, "header-button");
    gtk_header_bar_pack_start(GTK_HEADER_BAR(header), w->btn_open);

    w->btn_save = gtk_button_new_with_label("");
    gtk_actionable_set_action_name(GTK_ACTIONABLE(w->btn_save), "win.save");
    gtk_widget_add_css_class(w->btn_save, "header-button");
    gtk_header_bar_pack_start(GTK_HEADER_BAR(header), w->btn_save);

    w->btn_save_as = icon_button("document-save-as-symbolic", "win.save-as");
    gtk_header_bar_pack_start(GTK_HEADER_BAR(header), w->btn_save_as);

    w->btn_undo = icon_button("edit-undo-symbolic", "win.undo");
    w->btn_redo = icon_button("edit-redo-symbolic", "win.redo");
    gtk_header_bar_pack_start(GTK_HEADER_BAR(header), w->btn_undo);
    gtk_header_bar_pack_start(GTK_HEADER_BAR(header), w->btn_redo);

    w->lang_drop = gtk_drop_down_new_from_strings(langs);
    gtk_drop_down_set_selected(GTK_DROP_DOWN(w->lang_drop),
                               strcmp(i18n_language(), "en") == 0 ? 1 : 0);
    g_signal_connect(w->lang_drop, "notify::selected",
                     G_CALLBACK(on_language_changed), w);
    gtk_header_bar_pack_end(GTK_HEADER_BAR(header), w->lang_drop);

    /* ビルド・実行・出力を見る (pack_end は右から並ぶ) */
    w->btn_output = gtk_button_new_with_label("");
    gtk_actionable_set_action_name(GTK_ACTIONABLE(w->btn_output), "win.output");
    gtk_widget_add_css_class(w->btn_output, "header-button");
    w->btn_run = gtk_button_new_with_label("");
    gtk_actionable_set_action_name(GTK_ACTIONABLE(w->btn_run), "win.run");
    gtk_widget_add_css_class(w->btn_run, "header-button");
    gtk_widget_add_css_class(w->btn_run, "run-button");
    w->btn_build = gtk_button_new_with_label("");
    gtk_actionable_set_action_name(GTK_ACTIONABLE(w->btn_build), "win.build");
    gtk_widget_add_css_class(w->btn_build, "header-button");
    gtk_widget_add_css_class(w->btn_build, "build-button");
    gtk_header_bar_pack_end(GTK_HEADER_BAR(header), w->btn_output);
    gtk_header_bar_pack_end(GTK_HEADER_BAR(header), w->btn_run);
    gtk_header_bar_pack_end(GTK_HEADER_BAR(header), w->btn_build);
    gtk_window_set_titlebar(GTK_WINDOW(w->window), header);

    /* ---- 左: プロジェクトの中身 ---- */
    side = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_add_css_class(side, "sidebar");
    side_head = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    w->sidebar_title = ui_label("", "pane-title");
    gtk_widget_set_hexpand(w->sidebar_title, TRUE);
    gtk_box_append(GTK_BOX(side_head), w->sidebar_title);
    w->add_menu = gtk_menu_button_new();
    gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(w->add_menu), "list-add-symbolic");
    gtk_widget_add_css_class(w->add_menu, "add-button");
    add_labels[0] = tr("add.routine");
    add_labels[1] = tr("add.data");
    add_labels[2] = tr("add.extern");
    add_labels[3] = tr("add.struct");
    add_labels[4] = tr("add.file");
    add_cbs[0] = G_CALLBACK(on_add_routine);
    add_cbs[1] = G_CALLBACK(on_add_data);
    add_cbs[2] = G_CALLBACK(on_add_extern);
    add_cbs[3] = G_CALLBACK(on_add_struct);
    add_cbs[4] = G_CALLBACK(on_add_file);
    pop = popover_with_buttons(w, &w->add_popover_box, add_labels, add_cbs, 5);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(w->add_menu), pop);
    gtk_box_append(GTK_BOX(side_head), w->add_menu);
    gtk_box_append(GTK_BOX(side), side_head);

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

    /* ---- 右: 編集画面とパネル ---- */
    right = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_add_css_class(right, "main-area");

    editor = card("editor-card");
    w->editor_title = ui_label("", "pane-title");
    gtk_box_append(GTK_BOX(editor), w->editor_title);
    gtk_box_append(GTK_BOX(editor), editor_create(w));

    panel = card("panel-card");
    w->panel_title = ui_label("", "pane-title");
    w->panel_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_box_append(GTK_BOX(panel), w->panel_title);
    panel_scroll = gtk_scrolled_window_new();
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(panel_scroll), w->panel_box);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(panel_scroll),
                                   GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_widget_set_vexpand(panel_scroll, TRUE);
    gtk_box_append(GTK_BOX(panel), panel_scroll);

    vpaned = gtk_paned_new(GTK_ORIENTATION_VERTICAL);
    gtk_paned_set_start_child(GTK_PANED(vpaned), editor);
    gtk_paned_set_end_child(GTK_PANED(vpaned), panel);
    gtk_paned_set_shrink_end_child(GTK_PANED(vpaned), FALSE);
    gtk_paned_set_position(GTK_PANED(vpaned), 420);
    gtk_widget_set_vexpand(vpaned, TRUE);
    gtk_box_append(GTK_BOX(right), vpaned);

    paned = gtk_paned_new(GTK_ORIENTATION_HORIZONTAL);
    gtk_paned_set_start_child(GTK_PANED(paned), side);
    gtk_paned_set_end_child(GTK_PANED(paned), right);
    gtk_paned_set_resize_start_child(GTK_PANED(paned), FALSE);
    gtk_paned_set_shrink_start_child(GTK_PANED(paned), FALSE);
    gtk_paned_set_position(GTK_PANED(paned), 300);
    gtk_widget_set_vexpand(paned, TRUE);

    /* ---- 下: 状態表示 ---- */
    w->status = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_widget_add_css_class(w->status, "statusbar");
    info = ui_label("", NULL);
    gtk_widget_set_hexpand(info, TRUE);
    gtk_label_set_ellipsize(GTK_LABEL(info), PANGO_ELLIPSIZE_MIDDLE);
    msg = ui_label("", "status-message");
    gtk_box_append(GTK_BOX(w->status), info);
    gtk_box_append(GTK_BOX(w->status), msg);
    g_object_set_data(G_OBJECT(w->status), "info", info);
    g_object_set_data(G_OBJECT(w->status), "msg", msg);

    outer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_box_append(GTK_BOX(outer), paned);
    gtk_box_append(GTK_BOX(outer), w->status);
    gtk_window_set_child(GTK_WINDOW(w->window), outer);

    mark_saved(w);
    refresh_static_texts(w);
    mw_refresh(w, RF_ALL);
    gtk_window_present(GTK_WINDOW(w->window));
}
