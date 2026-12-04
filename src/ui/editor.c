/*
 * editor.c -- ルーチン編集画面 (行の一覧)
 *
 * 行 (プログラムチップ) と行の間 (行間) を交互に縦に並べる:
 *
 *     行間 0
 *     行 0      x += 5
 *     行間 1
 *     行 1      呼び出し: ウィンドウを開く
 *     行間 2
 *
 * - 行をクリック        … その行を選ぶ (Shift で範囲を広げる)
 * - 行間をクリック      … そこに新しい行を入れる場所を選ぶ
 *   モードの切り替えは無い。行間は少し広めにしてあり、マウスを乗せると
 *   だんだん色が付き、離すとだんだん消える (data/theme/green.css)。
 * - 行をドラッグして行間に落とすと並べ替え
 * - ↑↓ で選択を動かす、Delete で削除
 *
 * ゲーマー式普通のプログラミングソフト1号 (Gamer's Programming Soft 1)
 * MIT License
 */
#include <stdlib.h>
#include <string.h>
#include <gtk/gtk.h>
#include "../core/util.h"
#include "../core/edit.h"
#include "i18n.h"
#include "chiptext.h"
#include "ui.h"

/* ================================================================
 * 選択
 * ================================================================ */

static void set_class(GtkWidget *wd, const char *cls, int on)
{
    if (on) gtk_widget_add_css_class(wd, cls);
    else gtk_widget_remove_css_class(wd, cls);
}

void editor_update_selection(MainWin *w)
{
    int i;
    int lo;
    int hi;

    lo = (w->sel_start < w->sel_end) ? w->sel_start : w->sel_end;
    hi = (w->sel_start < w->sel_end) ? w->sel_end : w->sel_start;
    for (i = 0; i < w->nrows; i++)
        set_class(w->row_widgets[i], "selected",
                  w->sel_kind == SEL_ROW && i >= lo && i <= hi);
    for (i = 0; i <= w->nrows && w->gap_widgets != NULL; i++)
        set_class(w->gap_widgets[i], "selected",
                  w->sel_kind == SEL_GAP && i == w->sel_gap);
}

static void scroll_to(MainWin *w, GtkWidget *target)
{
    GtkAdjustment *adj;
    graphene_point_t pt;
    graphene_point_t out;
    double top;
    double h;
    double page;

    adj = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(w->editor_scroll));
    graphene_point_init(&pt, 0, 0);
    if (!gtk_widget_compute_point(target, w->editor_box, &pt, &out)) return;
    top = out.y;
    h = gtk_widget_get_height(target);
    page = gtk_adjustment_get_page_size(adj);
    if (top < gtk_adjustment_get_value(adj))
        gtk_adjustment_set_value(adj, top - 8);
    else if (top + h > gtk_adjustment_get_value(adj) + page)
        gtk_adjustment_set_value(adj, top + h - page + 8);
}

static void selection_changed(MainWin *w)
{
    editor_update_selection(w);
    mw_refresh(w, RF_PANEL);
}

void editor_select_row(MainWin *w, int row, int extend)
{
    if (row < 0 || row >= w->nrows) return;
    if (extend && w->sel_kind == SEL_ROW) {
        w->sel_end = row;
    } else {
        w->sel_kind = SEL_ROW;
        w->sel_start = row;
        w->sel_end = row;
    }
    selection_changed(w);
    scroll_to(w, w->row_widgets[row]);
}

void editor_select_gap(MainWin *w, int gap)
{
    if (gap < 0 || gap > w->nrows) return;
    w->sel_kind = SEL_GAP;
    w->sel_gap = gap;
    selection_changed(w);
    scroll_to(w, w->gap_widgets[gap]);
}

void editor_clear_selection(MainWin *w)
{
    w->sel_kind = SEL_NONE;
    selection_changed(w);
}

/* ================================================================
 * マウス
 * ================================================================ */

static void on_row_pressed(GtkGestureClick *g, int n_press, double x, double y,
                           gpointer data)
{
    MainWin *w;
    GtkWidget *row;
    GdkModifierType st;
    int idx;

    (void)n_press; (void)x; (void)y;
    w = (MainWin *)data;
    row = gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(g));
    idx = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(row), "index"));
    st = gtk_event_controller_get_current_event_state(GTK_EVENT_CONTROLLER(g));
    gtk_widget_grab_focus(w->editor_box);
    editor_select_row(w, idx, (st & GDK_SHIFT_MASK) != 0);
}

static void on_gap_pressed(GtkGestureClick *g, int n_press, double x, double y,
                           gpointer data)
{
    MainWin *w;
    GtkWidget *gap;

    (void)n_press; (void)x; (void)y;
    w = (MainWin *)data;
    gap = gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(g));
    gtk_widget_grab_focus(w->editor_box);
    editor_select_gap(w, GPOINTER_TO_INT(g_object_get_data(G_OBJECT(gap), "index")));
}

/* ---- ドラッグで並べ替え ---- */

static GdkContentProvider *on_drag_prepare(GtkDragSource *src, double x,
                                           double y, gpointer data)
{
    GtkWidget *row;
    int idx;

    (void)x; (void)y; (void)data;
    row = gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(src));
    idx = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(row), "index"));
    return gdk_content_provider_new_typed(G_TYPE_INT, idx);
}

static void on_drag_begin(GtkDragSource *src, GdkDrag *drag, gpointer data)
{
    GtkWidget *row;
    GdkPaintable *pt;

    (void)drag; (void)data;
    row = gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(src));
    pt = gtk_widget_paintable_new(row);
    gtk_drag_source_set_icon(src, pt, 20, 10);
    g_object_unref(pt);
}

static gboolean on_gap_drop(GtkDropTarget *t, const GValue *value, double x,
                            double y, gpointer data)
{
    MainWin *w;
    GtkWidget *gapw;
    Routine *r;
    int from;
    int gap;
    int start;
    int count;
    int lo;
    int hi;
    int dest;

    (void)x; (void)y;
    w = (MainWin *)data;
    if (!G_VALUE_HOLDS_INT(value)) return FALSE;
    gapw = gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(t));
    gap = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(gapw), "index"));
    from = g_value_get_int(value);
    r = mw_routine(w);
    if (r == NULL || from < 0 || from >= r->nchips) return FALSE;

    /* 選んでいる範囲の中をつかんだら、範囲ごと動かす */
    lo = (w->sel_start < w->sel_end) ? w->sel_start : w->sel_end;
    hi = (w->sel_start < w->sel_end) ? w->sel_end : w->sel_start;
    if (w->sel_kind == SEL_ROW && from >= lo && from <= hi) {
        start = lo;
        count = hi - lo + 1;
    } else {
        start = from;
        count = 1;
    }
    if (gap >= start && gap <= start + count) return FALSE;   /* 動かない */

    mw_begin_change(w);
    r = mw_routine(w);
    dest = routine_move_chips(r, start, count, gap);
    if (dest < 0) return FALSE;
    w->sel_kind = SEL_ROW;
    w->sel_start = dest;
    w->sel_end = dest + count - 1;
    mw_refresh(w, RF_EDITOR | RF_PANEL | RF_TITLE);
    return TRUE;
}

/* ---- キー ---- */

static gboolean on_key(GtkEventControllerKey *c, guint keyval, guint keycode,
                       GdkModifierType state, gpointer data)
{
    MainWin *w;
    int shift;
    int cur;

    (void)c; (void)keycode;
    w = (MainWin *)data;
    shift = (state & GDK_SHIFT_MASK) != 0;
    if (mw_routine(w) == NULL) return FALSE;

    switch (keyval) {
    case GDK_KEY_Up:
    case GDK_KEY_KP_Up:
        if (w->sel_kind == SEL_ROW) {
            cur = shift ? w->sel_end : w->sel_start;
            if (cur > 0) editor_select_row(w, cur - 1, shift);
        } else if (w->sel_kind == SEL_GAP) {
            if (w->sel_gap > 0) editor_select_row(w, w->sel_gap - 1, 0);
        } else if (w->nrows > 0) {
            editor_select_row(w, w->nrows - 1, 0);
        }
        return TRUE;
    case GDK_KEY_Down:
    case GDK_KEY_KP_Down:
        if (w->sel_kind == SEL_ROW) {
            cur = w->sel_end;
            if (cur + 1 < w->nrows) editor_select_row(w, cur + 1, shift);
        } else if (w->sel_kind == SEL_GAP) {
            if (w->sel_gap < w->nrows) editor_select_row(w, w->sel_gap, 0);
        } else if (w->nrows > 0) {
            editor_select_row(w, 0, 0);
        }
        return TRUE;
    case GDK_KEY_Delete:
    case GDK_KEY_BackSpace:
        mw_delete(w);
        return TRUE;
    case GDK_KEY_Insert:
        /* 選んでいる行の前の行間へ */
        if (w->sel_kind == SEL_ROW) editor_select_gap(w, w->sel_start);
        else if (w->sel_kind == SEL_NONE) editor_select_gap(w, w->nrows);
        return TRUE;
    case GDK_KEY_Escape:
        editor_clear_selection(w);
        return TRUE;
    default:
        break;
    }
    return FALSE;
}

/* 何も無いところをクリックしたら末尾の行間を選ぶ */
static void on_empty_pressed(GtkGestureClick *g, int n_press, double x,
                             double y, gpointer data)
{
    MainWin *w;
    GtkWidget *picked;

    (void)n_press;
    w = (MainWin *)data;
    picked = gtk_widget_pick(w->editor_box, x, y, GTK_PICK_DEFAULT);
    if (picked != w->editor_box) return;      /* 行や行間の上 (そちらで処理) */
    (void)g;
    if (mw_routine(w) != NULL) {
        gtk_widget_grab_focus(w->editor_box);
        editor_select_gap(w, w->nrows);
    }
}

/* ================================================================
 * 組み立て
 * ================================================================ */

static GtkWidget *make_gap(MainWin *w, int index)
{
    GtkWidget *gap;
    GtkWidget *line;
    GtkGesture *click;
    GtkDropTarget *drop;

    gap = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_add_css_class(gap, "gap");
    line = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_add_css_class(line, "gap-line");
    gtk_widget_set_valign(line, GTK_ALIGN_CENTER);
    gtk_widget_set_vexpand(line, TRUE);
    gtk_box_append(GTK_BOX(gap), line);
    gtk_widget_set_tooltip_text(gap, tr("editor.gap_tip"));
    g_object_set_data(G_OBJECT(gap), "index", GINT_TO_POINTER(index));

    click = gtk_gesture_click_new();
    g_signal_connect(click, "pressed", G_CALLBACK(on_gap_pressed), w);
    gtk_widget_add_controller(gap, GTK_EVENT_CONTROLLER(click));

    drop = gtk_drop_target_new(G_TYPE_INT, GDK_ACTION_MOVE);
    g_signal_connect(drop, "drop", G_CALLBACK(on_gap_drop), w);
    gtk_widget_add_controller(gap, GTK_EVENT_CONTROLLER(drop));
    return gap;
}

static GtkWidget *make_row(MainWin *w, const Project *p, const Routine *r,
                           int index)
{
    GtkWidget *row;
    GtkWidget *num;
    GtkWidget *text;
    GtkWidget *warn;
    GtkGesture *click;
    GtkDragSource *drag;
    StrBuf sb;
    ChipCheck chk;
    const Chip *c;

    c = &r->chips[index];
    sb_init(&sb);

    row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_widget_add_css_class(row, "chip-row");
    gtk_widget_add_css_class(row, op_css_class(c->op));
    g_object_set_data(G_OBJECT(row), "index", GINT_TO_POINTER(index));

    sb_printf(&sb, "%d", index + 1);
    num = ui_label(sb.buf, "line-no");
    gtk_label_set_xalign(GTK_LABEL(num), 1.0f);
    gtk_widget_set_size_request(num, 36, -1);
    gtk_box_append(GTK_BOX(row), num);

    sb_clear(&sb);
    chip_display(p, c, &sb);
    text = ui_label(sb.buf, "chip-text");
    gtk_widget_set_hexpand(text, TRUE);
    gtk_label_set_ellipsize(GTK_LABEL(text), PANGO_ELLIPSIZE_END);
    gtk_box_append(GTK_BOX(row), text);

    project_check_chip(p, r, index, &chk);
    if (chk.code != CHK_OK) {
        sb_clear(&sb);
        chip_check_text(p, chk.code, chk.id, chk.arg, &sb);
        warn = ui_label("⚠", "chip-warn");
        gtk_widget_set_tooltip_text(warn, sb.buf);
        gtk_box_append(GTK_BOX(row), warn);
        gtk_widget_add_css_class(row, "has-warning");
    }

    click = gtk_gesture_click_new();
    g_signal_connect(click, "pressed", G_CALLBACK(on_row_pressed), w);
    gtk_widget_add_controller(row, GTK_EVENT_CONTROLLER(click));

    drag = gtk_drag_source_new();
    gtk_drag_source_set_actions(drag, GDK_ACTION_MOVE);
    g_signal_connect(drag, "prepare", G_CALLBACK(on_drag_prepare), w);
    g_signal_connect(drag, "drag-begin", G_CALLBACK(on_drag_begin), w);
    gtk_widget_add_controller(row, GTK_EVENT_CONTROLLER(drag));

    sb_free(&sb);
    return row;
}

/* 作り直した後、部品の位置が決まってから選択の位置まで動かす */
static gboolean scroll_later(gpointer data)
{
    MainWin *w;

    w = (MainWin *)data;
    g_object_set_data(G_OBJECT(w->editor_box), "scroll-timer", NULL);
    if (w->sel_kind == SEL_ROW && w->sel_end >= 0 && w->sel_end < w->nrows)
        scroll_to(w, w->row_widgets[w->sel_end]);
    else if (w->sel_kind == SEL_GAP && w->sel_gap >= 0 && w->sel_gap <= w->nrows)
        scroll_to(w, w->gap_widgets[w->sel_gap]);
    return G_SOURCE_REMOVE;
}

void editor_rebuild(MainWin *w)
{
    GtkWidget *child;
    Routine *r;
    int i;

    while ((child = gtk_widget_get_first_child(w->editor_box)) != NULL)
        gtk_box_remove(GTK_BOX(w->editor_box), child);
    w->nrows = 0;

    r = mw_routine(w);
    if (r == NULL) {
        gtk_box_append(GTK_BOX(w->editor_box),
                       ui_label(tr("editor.no_routine"), "placeholder"));
        w->sel_kind = SEL_NONE;
        return;
    }

    array_reserve((void **)&w->row_widgets, &w->cap_rows, r->nchips + 1,
                  sizeof(GtkWidget *));
    array_reserve((void **)&w->gap_widgets, &w->cap_gaps, r->nchips + 1,
                  sizeof(GtkWidget *));
    for (i = 0; i < r->nchips; i++) {
        w->gap_widgets[i] = make_gap(w, i);
        gtk_box_append(GTK_BOX(w->editor_box), w->gap_widgets[i]);
        w->row_widgets[i] = make_row(w, w->project, r, i);
        gtk_box_append(GTK_BOX(w->editor_box), w->row_widgets[i]);
    }
    w->gap_widgets[r->nchips] = make_gap(w, r->nchips);
    gtk_widget_add_css_class(w->gap_widgets[r->nchips], "gap-last");
    gtk_box_append(GTK_BOX(w->editor_box), w->gap_widgets[r->nchips]);
    w->nrows = r->nchips;

    /* 選択が範囲の外になっていたら直す */
    if (w->sel_kind == SEL_ROW) {
        if (w->nrows == 0) {
            w->sel_kind = SEL_GAP;
            w->sel_gap = 0;
        } else {
            if (w->sel_start >= w->nrows) w->sel_start = w->nrows - 1;
            if (w->sel_end >= w->nrows) w->sel_end = w->nrows - 1;
        }
    } else if (w->sel_kind == SEL_GAP && w->sel_gap > w->nrows) {
        w->sel_gap = w->nrows;
    }
    editor_update_selection(w);
    if (w->sel_kind != SEL_NONE
        && g_object_get_data(G_OBJECT(w->editor_box), "scroll-timer") == NULL) {
        guint id = g_timeout_add(60, scroll_later, w);
        g_object_set_data(G_OBJECT(w->editor_box), "scroll-timer", GUINT_TO_POINTER(id));
    }
}

GtkWidget *editor_create(MainWin *w)
{
    GtkEventController *key;
    GtkGesture *click;

    w->editor_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_add_css_class(w->editor_box, "editor");
    gtk_widget_set_focusable(w->editor_box, TRUE);
    gtk_widget_set_vexpand(w->editor_box, TRUE);

    key = gtk_event_controller_key_new();
    g_signal_connect(key, "key-pressed", G_CALLBACK(on_key), w);
    gtk_widget_add_controller(w->editor_box, key);

    click = gtk_gesture_click_new();
    g_signal_connect(click, "pressed", G_CALLBACK(on_empty_pressed), w);
    gtk_widget_add_controller(w->editor_box, GTK_EVENT_CONTROLLER(click));

    w->editor_scroll = gtk_scrolled_window_new();
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(w->editor_scroll), w->editor_box);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(w->editor_scroll),
                                   GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_widget_set_vexpand(w->editor_scroll, TRUE);
    return w->editor_scroll;
}
