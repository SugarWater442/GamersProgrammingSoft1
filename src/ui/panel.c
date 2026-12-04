/*
 * panel.c -- 下のパネル (選んでいるものに合わせて中身が変わる)
 *
 *   行間を選んでいる   … 命令の一覧 (パレット)。押すとそこに行が入る
 *   行を 1 つ選んでいる … その行の編集 (命令・条件・オペランド)
 *   行を複数選んでいる … コピー・切り取り・削除
 *   左の一覧で選んだもの … データ・ルーチン・ファイルの登録内容の編集
 *
 * ゲーマー式普通のプログラミングソフト1号 (Gamer's Programming Soft 1)
 * MIT License
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <gtk/gtk.h>
#include "../core/util.h"
#include "../core/ident.h"
#include "../core/edit.h"
#include "i18n.h"
#include "chiptext.h"
#include "ui.h"

/* ================================================================
 * 小物
 * ================================================================ */

static void clear_panel(MainWin *w)
{
    GtkWidget *child;

    while ((child = gtk_widget_get_first_child(w->panel_box)) != NULL)
        gtk_box_remove(GTK_BOX(w->panel_box), child);
}

static GtkWidget *new_grid(void)
{
    GtkWidget *g;

    g = gtk_grid_new();
    gtk_grid_set_column_spacing(GTK_GRID(g), 14);
    gtk_grid_set_row_spacing(GTK_GRID(g), 6);
    return g;
}

static void grid_row(GtkWidget *grid, int *row, const char *key, GtkWidget *val)
{
    GtkWidget *k;

    k = ui_label(key, "prop-key");
    gtk_widget_set_valign(k, GTK_ALIGN_CENTER);
    gtk_widget_set_hexpand(val, TRUE);
    gtk_grid_attach(GTK_GRID(grid), k, 0, *row, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), val, 1, *row, 1, 1);
    (*row)++;
}

static GtkWidget *value_label(const char *text)
{
    GtkWidget *l;

    l = ui_label(text, "prop-val");
    gtk_label_set_selectable(GTK_LABEL(l), TRUE);
    gtk_label_set_wrap(GTK_LABEL(l), TRUE);
    return l;
}

static GtkWidget *button(const char *text, const char *css_class,
                         GCallback cb, MainWin *w)
{
    GtkWidget *b;

    b = gtk_button_new_with_label(text);
    if (css_class != NULL) gtk_widget_add_css_class(b, css_class);
    g_signal_connect(b, "clicked", cb, w);
    return b;
}

/* 長い説明文 (折り返す。パネルの幅を広げないように) */
static GtkWidget *hint_label(const char *text)
{
    GtkWidget *l = ui_label(text, "hint");

    gtk_label_set_wrap(GTK_LABEL(l), TRUE);
    gtk_label_set_wrap_mode(GTK_LABEL(l), PANGO_WRAP_WORD_CHAR);
    gtk_label_set_max_width_chars(GTK_LABEL(l), 50);
    gtk_label_set_width_chars(GTK_LABEL(l), 20);
    return l;
}

static GtkWidget *hbox(void)
{
    return gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
}

static void set_title(MainWin *w, const char *text)
{
    gtk_label_set_text(GTK_LABEL(w->panel_title), text);
}

/* ================================================================
 * 入力欄・選択欄 (値が変わったら apply_* が呼ばれる)
 * ================================================================ */

typedef void (*TextApply)(MainWin *w, int field, const char *text);
typedef void (*IndexApply)(MainWin *w, int field, int index);

static void entry_commit(GtkWidget *e)
{
    MainWin *w;
    TextApply fn;
    const char *text;
    const char *orig;

    w = (MainWin *)g_object_get_data(G_OBJECT(e), "mw");
    fn = (TextApply)g_object_get_data(G_OBJECT(e), "apply");
    orig = (const char *)g_object_get_data(G_OBJECT(e), "orig");
    text = gtk_editable_get_text(GTK_EDITABLE(e));
    if (w == NULL || fn == NULL) return;
    if (orig != NULL && strcmp(orig, text) == 0) return;   /* 変わっていない */
    g_object_set_data_full(G_OBJECT(e), "orig", g_strdup(text), g_free);
    fn(w, GPOINTER_TO_INT(g_object_get_data(G_OBJECT(e), "field")), text);
}

static void on_entry_activate(GtkEntry *e, gpointer data)
{
    (void)data;
    entry_commit(GTK_WIDGET(e));
}

static void on_entry_leave(GtkEventControllerFocus *c, gpointer data)
{
    (void)data;
    entry_commit(gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(c)));
}

static GtkWidget *make_entry(MainWin *w, const char *text, int field,
                             TextApply fn)
{
    GtkWidget *e;
    GtkEventController *focus;

    e = gtk_entry_new();
    gtk_editable_set_text(GTK_EDITABLE(e), text ? text : "");
    g_object_set_data(G_OBJECT(e), "mw", w);
    g_object_set_data(G_OBJECT(e), "apply", (gpointer)fn);
    g_object_set_data(G_OBJECT(e), "field", GINT_TO_POINTER(field));
    g_object_set_data_full(G_OBJECT(e), "orig", g_strdup(text ? text : ""), g_free);
    g_signal_connect(e, "activate", G_CALLBACK(on_entry_activate), NULL);
    focus = gtk_event_controller_focus_new();
    g_signal_connect(focus, "leave", G_CALLBACK(on_entry_leave), NULL);
    gtk_widget_add_controller(e, focus);
    return e;
}

static void on_drop_selected(GObject *obj, GParamSpec *ps, gpointer data)
{
    MainWin *w;
    IndexApply fn;

    (void)ps; (void)data;
    if (g_object_get_data(obj, "ready") == NULL) return;
    w = (MainWin *)g_object_get_data(obj, "mw");
    fn = (IndexApply)g_object_get_data(obj, "apply");
    fn(w, GPOINTER_TO_INT(g_object_get_data(obj, "field")),
       (int)gtk_drop_down_get_selected(GTK_DROP_DOWN(obj)));
}

static GtkWidget *make_drop(MainWin *w, const char *const *items, int n,
                            int selected, int field, IndexApply fn)
{
    GtkStringList *sl;
    GtkWidget *d;
    int i;

    sl = gtk_string_list_new(NULL);
    for (i = 0; i < n; i++) gtk_string_list_append(sl, items[i]);
    d = gtk_drop_down_new(G_LIST_MODEL(sl), NULL);
    if (selected >= 0 && selected < n)
        gtk_drop_down_set_selected(GTK_DROP_DOWN(d), (guint)selected);
    g_object_set_data(G_OBJECT(d), "mw", w);
    g_object_set_data(G_OBJECT(d), "apply", (gpointer)fn);
    g_object_set_data(G_OBJECT(d), "field", GINT_TO_POINTER(field));
    g_object_set_data(G_OBJECT(d), "ready", GINT_TO_POINTER(1));
    g_signal_connect(d, "notify::selected", G_CALLBACK(on_drop_selected), NULL);
    return d;
}

/* ================================================================
 * 行の挿入 (パレット)
 * ================================================================ */

static int op_available(const Project *p, int op)
{
    const OpInfo *info;

    info = op_info((OpCode)op);
    if (info == NULL) return 0;
    if (p->mode == MODE_APP && (info->flags & OPF_CPU_DEP)) return 0;
    if (p->mode == MODE_OS && (info->flags & OPF_APP)) return 0;
    return 1;
}

/* ラベルに付ける名前 (「ラベル1」「ラベル2」…) */
static void next_label_name(const Project *p, StrBuf *out)
{
    int n;
    int i;
    int j;

    n = 0;
    for (i = 0; i < p->nroutines; i++)
        for (j = 0; j < p->routines[i]->nchips; j++)
            if (p->routines[i]->chips[j].op == OP_LABEL) n++;
    sb_printf(out, tr("label.default_name"), n + 1);
}

static void insert_op_at_gap(MainWin *w, int op)
{
    Routine *r;
    Chip c;
    StrBuf name;
    int gap;

    r = mw_routine(w);
    if (r == NULL || w->sel_kind != SEL_GAP) return;
    gap = w->sel_gap;
    mw_begin_change(w);
    r = mw_routine(w);
    if (op == OP_LABEL) {
        sb_init(&name);
        next_label_name(w->project, &name);
        chip_make_label(w->project, &c, name.buf);
        sb_free(&name);
    } else {
        chip_init(&c, op);
        if (op == OP_JCC) c.cond = COND_EQ;
    }
    routine_insert_chip(r, gap, &c);
    w->project->dirty = 1;
    w->sel_kind = SEL_ROW;
    w->sel_start = gap;
    w->sel_end = gap;
    mw_refresh(w, RF_EDITOR | RF_PANEL | RF_TITLE);
}

static void on_palette_clicked(GtkButton *b, gpointer data)
{
    insert_op_at_gap((MainWin *)data,
                     GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b), "op")));
}

static gboolean palette_filter(GtkFlowBoxChild *child, gpointer data)
{
    GtkWidget *entry;
    const char *q;
    int op;

    entry = GTK_WIDGET(data);
    q = gtk_editable_get_text(GTK_EDITABLE(entry));
    if (q == NULL || q[0] == '\0') return TRUE;
    op = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(child), "op"));
    return name_match(op_display_name(op), q) >= 0
        || name_match(op_info((OpCode)op)->keyword, q) >= 0;
}

static void on_palette_search(GtkSearchEntry *e, gpointer data)
{
    (void)e;
    gtk_flow_box_invalidate_filter(GTK_FLOW_BOX(data));
}

static void on_palette_activate(GtkSearchEntry *e, gpointer data)
{
    GtkWidget *flow;
    GtkWidget *child;
    MainWin *w;

    flow = GTK_WIDGET(data);
    w = (MainWin *)g_object_get_data(G_OBJECT(flow), "mw");
    (void)e;
    for (child = gtk_widget_get_first_child(flow); child != NULL;
         child = gtk_widget_get_next_sibling(child)) {
        if (gtk_widget_get_child_visible(child)
            && palette_filter(GTK_FLOW_BOX_CHILD(child),
                              g_object_get_data(G_OBJECT(flow), "entry"))) {
            insert_op_at_gap(w, GPOINTER_TO_INT(g_object_get_data(G_OBJECT(child), "op")));
            return;
        }
    }
}

static void build_palette(MainWin *w)
{
    GtkWidget *entry;
    GtkWidget *flow;
    GtkWidget *b;
    GtkWidget *child;
    StrBuf sb;
    int op;

    sb_init(&sb);
    sb_printf(&sb, tr("panel.insert_title"), w->sel_gap + 1);
    set_title(w, sb.buf);
    sb_free(&sb);

    entry = gtk_search_entry_new();
    g_object_set(entry, "placeholder-text", tr("panel.insert_search"), NULL);
    gtk_box_append(GTK_BOX(w->panel_box), entry);

    flow = gtk_flow_box_new();
    gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(flow), GTK_SELECTION_NONE);
    gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(flow), 12);
    gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(flow), 6);
    gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(flow), 6);
    gtk_widget_add_css_class(flow, "palette");
    g_object_set_data(G_OBJECT(flow), "mw", w);
    g_object_set_data(G_OBJECT(flow), "entry", entry);

    for (op = 0; op < OP__COUNT; op++) {
        if (!op_available(w->project, op)) continue;
        b = gtk_button_new_with_label(op_display_name(op));
        gtk_widget_add_css_class(b, "palette-button");
        gtk_widget_add_css_class(b, op_css_class(op));
        g_object_set_data(G_OBJECT(b), "op", GINT_TO_POINTER(op));
        g_signal_connect(b, "clicked", G_CALLBACK(on_palette_clicked), w);
        gtk_flow_box_append(GTK_FLOW_BOX(flow), b);
        child = gtk_widget_get_parent(b);
        g_object_set_data(G_OBJECT(child), "op", GINT_TO_POINTER(op));
    }
    gtk_flow_box_set_filter_func(GTK_FLOW_BOX(flow), palette_filter, entry, NULL);
    g_signal_connect(entry, "search-changed", G_CALLBACK(on_palette_search), flow);
    g_signal_connect(entry, "activate", G_CALLBACK(on_palette_activate), flow);
    gtk_box_append(GTK_BOX(w->panel_box), flow);
    gtk_box_append(GTK_BOX(w->panel_box), ui_label(tr("panel.insert_hint"), "hint"));
}

/* ================================================================
 * 1 行の編集
 * ================================================================ */

/* opr: 0〜2 = オペランド、OPR_ARG + i = i 番目の引数、OPR_NEW_ARG = 引数を足す */
#define OPR_NEW_ARG  99
#define OPR_ARG      100

typedef struct OperandCtx {
    int row;
    int opr;
} OperandCtx;

static Chip *selected_chip(MainWin *w)
{
    Routine *r;

    r = mw_routine(w);
    if (r == NULL || w->sel_kind != SEL_ROW || w->sel_start != w->sel_end) return NULL;
    if (w->sel_start < 0 || w->sel_start >= r->nchips) return NULL;
    return &r->chips[w->sel_start];
}

/* ---- 命令を変える ---- */

static void fill_ops(MainWin *w, void *ctx, const char *q, PickList *l)
{
    int op;

    (void)ctx;
    for (op = 0; op < OP__COUNT; op++) {
        if (!op_available(w->project, op)) continue;
        if (q[0] != '\0' && name_match(op_display_name(op), q) < 0
            && name_match(op_info((OpCode)op)->keyword, q) < 0) continue;
        picklist_add(l, op_display_name(op), op_info((OpCode)op)->keyword,
                     NULL, 0, op);
    }
}

static void chosen_op(MainWin *w, void *ctx, const PickItem *it)
{
    Chip *c;
    Chip nc;
    const OpInfo *info;
    int newop;
    int k;
    StrBuf name;

    (void)ctx;
    newop = (int)it->value;
    c = selected_chip(w);
    if (c == NULL || c->op == newop) return;
    mw_begin_change(w);
    c = selected_chip(w);

    if (newop == OP_LABEL) {
        sb_init(&name);
        next_label_name(w->project, &name);
        chip_make_label(w->project, &nc, name.buf);
        sb_free(&name);
        chip_free(c);
        *c = nc;
    } else {
        info = op_info((OpCode)newop);
        if (c->op == OP_LABEL) {
            chip_free(c);
            chip_init(c, newop);
        }
        c->op = newop;
        /* 新しい命令で使えないオペランドは消す (呼び出しの 2 つ目 = 戻り値の入れ先は残す) */
        for (k = 0; k < CHIP_MAX_OPERANDS; k++) {
            int lim = info->noperands + ((info->flags & OPF_CALL) ? 1 : 0);
            if (k >= lim || !(info->kinds[k] & OPK_BIT(c->opr[k].kind)))
                operand_clear(&c->opr[k]);
        }
        if (!(info->flags & OPF_CALL))
            while (c->nargs > 0) chip_remove_arg(c, c->nargs - 1);
        if (newop == OP_JCC && c->cond == COND_NONE) c->cond = COND_EQ;
        if (newop != OP_JCC) c->cond = COND_NONE;
    }
    w->project->dirty = 1;
    mw_refresh(w, RF_EDITOR | RF_PANEL | RF_TITLE);
}

static void on_op_button(GtkButton *b, gpointer data)
{
    picker_popup((MainWin *)data, GTK_WIDGET(b), tr("pick.op"), fill_ops,
                 chosen_op, NULL);
}

/* ---- オペランドを選ぶ ---- */

static void data_note(const Project *p, const DataItem *d, StrBuf *out)
{
    int i;

    if (d->type.base == TY_STRUCT) {
        const StructDef *s = project_find_struct(p, d->type.struct_id);
        sb_puts(out, s ? s->name : "?");
    } else {
        sb_printf(out, "%c%d", d->type.is_signed ? 's' : 'u', d->type.bits);
    }
    for (i = 0; i < d->type.ndims; i++) sb_printf(out, "[%ld]", d->type.dims[i]);
    switch (d->scope) {
    case SCOPE_GLOBAL:  sb_printf(out, " · %s", tr("scope.global")); break;
    case SCOPE_FILE:    sb_printf(out, " · %s", tr("scope.file")); break;
    default:            sb_printf(out, " · %s", tr("scope.routine")); break;
    }
    sb_printf(out, " · %s", d->id);
}

static int parse_imm(const char *q, long long *v)
{
    char *end;

    if (q == NULL || q[0] == '\0') return 0;
    errno = 0;
    *v = strtoll(q, &end, 0);
    if (errno != 0 || *end != '\0') {
        /* 大きな符号なしの値 (0xffffffffffffffff など) */
        unsigned long long u;
        errno = 0;
        u = strtoull(q, &end, 0);
        if (errno != 0 || *end != '\0' || q[0] == '-') return 0;
        *v = (long long)u;
    }
    return 1;
}

static void fill_operand(MainWin *w, void *vctx, const char *q, PickList *l)
{
    OperandCtx *ctx;
    Routine *r;
    const Chip *c;
    int kinds;
    long long v;
    SearchHit *hits;
    int n;
    int i;
    StrBuf note;

    ctx = (OperandCtx *)vctx;
    r = mw_routine(w);
    if (r == NULL || ctx->row >= r->nchips) return;
    c = &r->chips[ctx->row];
    if (ctx->opr >= OPR_NEW_ARG)
        kinds = OPK_BIT(OPK_DATA) | OPK_BIT(OPK_IMM) | OPK_BIT(OPK_REG);
    else
        kinds = op_info((OpCode)c->op)->kinds[ctx->opr];
    sb_init(&note);

    if ((kinds & OPK_BIT(OPK_IMM)) && parse_imm(q, &v)) {
        sb_printf(&note, "%lld", v);
        picklist_add(l, note.buf, tr("pick.kind.imm"), NULL, OPK_IMM, v);
    }
    if (kinds & OPK_BIT(OPK_DATA)) {
        n = project_search(w->project, q, SK_DATA, r, &hits);
        for (i = 0; i < n; i++) {
            sb_clear(&note);
            data_note(w->project, project_find_data(w->project, hits[i].id), &note);
            picklist_add(l, hits[i].name, note.buf, hits[i].id, OPK_DATA, 0);
        }
        free(hits);
    }
    if (kinds & OPK_BIT(OPK_LABEL)) {
        n = project_search(w->project, q, SK_LABEL, r, &hits);
        for (i = 0; i < n; i++) {
            Operand tmp;
            StrBuf t;
            sb_clear(&note);
            sb_printf(&note, "%s · %s", tr("pick.kind.label"), hits[i].id);
            sb_init(&t);
            tmp.kind = OPK_LABEL;
            tmp.ref = (char *)hits[i].id;
            tmp.text = NULL;
            tmp.imm = 0;
            operand_display(w->project, &tmp, &t);
            picklist_add(l, t.buf, note.buf, hits[i].id, OPK_LABEL, 0);
            sb_free(&t);
        }
        free(hits);
    }
    if (kinds & OPK_BIT(OPK_ROUTINE)) {
        n = project_search(w->project, q, SK_ROUTINE, r, &hits);
        for (i = 0; i < n; i++) {
            sb_clear(&note);
            sb_printf(&note, "%s · %s", tr("pick.kind.routine"), hits[i].id);
            picklist_add(l, hits[i].name, note.buf, hits[i].id, OPK_ROUTINE, 0);
        }
        free(hits);
    }
    if (kinds & OPK_BIT(OPK_EXTERN)) {
        n = project_search(w->project, q, SK_EXTERN, r, &hits);
        for (i = 0; i < n; i++) {
            sb_clear(&note);
            sb_printf(&note, "%s · %s", tr("pick.kind.extern"), hits[i].id);
            picklist_add(l, hits[i].name, note.buf, hits[i].id, OPK_EXTERN, 0);
        }
        free(hits);
    }
    /* レジスタは文字を打ったときか、レジスタしか使えないときだけ出す */
    if ((kinds & OPK_BIT(OPK_REG))
        && (q[0] != '\0' || kinds == OPK_BIT(OPK_REG))) {
        for (i = 0; x86_64_registers[i] != NULL; i++) {
            if (q[0] != '\0' && name_match(x86_64_registers[i], q) != 0) continue;
            picklist_add(l, x86_64_registers[i], tr("pick.kind.reg"),
                         x86_64_registers[i], OPK_REG, 0);
        }
    }
    sb_free(&note);
}

static void chosen_operand(MainWin *w, void *vctx, const PickItem *it)
{
    OperandCtx *ctx;
    Routine *r;
    Chip *c;
    Operand *o;
    Operand tmp;

    ctx = (OperandCtx *)vctx;
    r = mw_routine(w);
    if (r == NULL || ctx->row >= r->nchips) return;
    c = &r->chips[ctx->row];
    if (ctx->opr >= OPR_ARG && ctx->opr - OPR_ARG >= c->nargs) return;
    if (ctx->opr == OPR_NEW_ARG && c->nargs >= CHIP_MAX_ARGS) return;
    mw_begin_change(w);
    r = mw_routine(w);
    c = &r->chips[ctx->row];
    memset(&tmp, 0, sizeof(tmp));
    if (ctx->opr == OPR_NEW_ARG) o = &tmp;
    else if (ctx->opr >= OPR_ARG) o = &c->args[ctx->opr - OPR_ARG];
    else o = &c->opr[ctx->opr];
    switch (it->kind) {
    case OPK_IMM:  operand_set_imm(o, it->value); break;
    case OPK_REG:  operand_set_text(o, OPK_REG, it->id); break;
    default:       operand_set_ref(o, it->kind, it->id); break;
    }
    if (o == &tmp) {
        chip_add_arg(c, &tmp);
        operand_clear(&tmp);
    }
    w->project->dirty = 1;
    mw_refresh(w, RF_EDITOR | RF_PANEL | RF_TITLE);
}

static void on_operand_button(GtkButton *b, gpointer data)
{
    OperandCtx *ctx;
    MainWin *w;

    w = (MainWin *)data;
    ctx = g_new0(OperandCtx, 1);
    ctx->row = w->sel_start;
    ctx->opr = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b), "opr"));
    picker_popup(w, GTK_WIDGET(b), tr("pick.operand"), fill_operand,
                 chosen_operand, ctx);
}

/* オペランドを未設定に戻す・引数を消す (× ボタン) */
static void on_clear_operand(GtkButton *b, gpointer data)
{
    MainWin *w = (MainWin *)data;
    int opr = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b), "opr"));
    Chip *c;

    if (selected_chip(w) == NULL) return;
    mw_begin_change(w);
    c = selected_chip(w);
    if (opr >= OPR_ARG) chip_remove_arg(c, opr - OPR_ARG);
    else if (opr >= 0 && opr < CHIP_MAX_OPERANDS) operand_clear(&c->opr[opr]);
    w->project->dirty = 1;
    mw_refresh(w, RF_EDITOR | RF_PANEL | RF_TITLE);
}

/* オペランドを選ぶボタン (押すと候補の一覧が出る) */
static GtkWidget *operand_button(MainWin *w, const Operand *o, int opr)
{
    StrBuf val;
    GtkWidget *b;

    sb_init(&val);
    if (o != NULL) {
        operand_display(w->project, o, &val);
        if (o->kind == OPK_DATA || o->kind == OPK_ROUTINE
            || o->kind == OPK_EXTERN || o->kind == OPK_LABEL)
            sb_printf(&val, "   (%s)", o->ref);
    } else {
        sb_puts(&val, tr("panel.add_arg"));
    }
    sb_puts(&val, "  ▾");
    b = gtk_button_new_with_label(val.buf);
    gtk_widget_add_css_class(b, "field-button");
    if (o != NULL && o->kind == OPK_NONE) gtk_widget_add_css_class(b, "unset");
    gtk_widget_set_halign(b, GTK_ALIGN_START);
    g_object_set_data(G_OBJECT(b), "opr", GINT_TO_POINTER(opr));
    g_signal_connect(b, "clicked", G_CALLBACK(on_operand_button), w);
    sb_free(&val);
    return b;
}

/* ボタンの横に × (消す) を付ける */
static GtkWidget *with_clear(MainWin *w, GtkWidget *main_button, int opr)
{
    GtkWidget *box = hbox();
    GtkWidget *x = gtk_button_new_with_label("×");

    gtk_widget_set_tooltip_text(x, tr(opr >= OPR_ARG ? "panel.remove_arg" : "panel.clear"));
    gtk_widget_add_css_class(x, "flat");
    g_object_set_data(G_OBJECT(x), "opr", GINT_TO_POINTER(opr));
    g_signal_connect(x, "clicked", G_CALLBACK(on_clear_operand), w);
    gtk_box_append(GTK_BOX(box), main_button);
    gtk_box_append(GTK_BOX(box), x);
    return box;
}

static void prim_type_text(const TypeRef *t, StrBuf *out)
{
    int i;

    if (t->base == TY_STRUCT) sb_puts(out, tr("type.struct"));
    else sb_printf(out, "%c%d", t->is_signed ? 's' : 'u', t->bits);
    for (i = 0; i < t->ndims; i++) sb_printf(out, "[%ld]", t->dims[i]);
}

/* 呼ぶ先の i 番目の引数の名前と型 (分からなければ空) */
static void callee_param(const Project *p, const Chip *c, int i, StrBuf *out)
{
    const DataItem *params[CHIP_MAX_ARGS];
    const Routine *r;
    const ExtRoutine *e;
    int n;

    if (c->op == OP_CALL_ROUTINE) {
        r = project_find_routine(p, c->opr[0].ref);
        if (r == NULL || !routine_takes_args(r)) return;
        n = routine_params(p, r, params, CHIP_MAX_ARGS);
        if (i < n && i < CHIP_MAX_ARGS) {
            sb_printf(out, "%s (", params[i]->name);
            prim_type_text(&params[i]->type, out);
            sb_putc(out, ')');
        }
    } else {
        e = project_find_extern(p, c->opr[0].ref);
        if (e == NULL) return;
        if (i < e->nparams) {
            sb_printf(out, "%s (", e->params[i].name);
            prim_type_text(&e->params[i].type, out);
            sb_putc(out, ')');
        } else if (e->variadic) {
            sb_puts(out, tr("panel.variadic_arg"));
        }
    }
}

/* 呼び出しの行: 戻り値の入れ先と引数の並び */
static void call_rows(MainWin *w, const Chip *c, GtkWidget *grid, int *row)
{
    StrBuf sb;
    int k;
    int want;
    const Routine *r;
    const ExtRoutine *e;

    sb_init(&sb);
    for (k = 0; k < c->nargs; k++) {
        sb_clear(&sb);
        sb_printf(&sb, tr("panel.arg_n"), k + 1);
        {
            StrBuf pn;
            sb_init(&pn);
            callee_param(w->project, c, k, &pn);
            if (pn.len > 0) sb_printf(&sb, "\n%s", pn.buf);
            sb_free(&pn);
        }
        grid_row(grid, row, sb.buf,
                 with_clear(w, operand_button(w, &c->args[k], OPR_ARG + k), OPR_ARG + k));
    }
    /* まだ足りない引数の案内 */
    want = -1;
    if (c->op == OP_CALL_ROUTINE && (r = project_find_routine(w->project, c->opr[0].ref)) != NULL)
        want = routine_takes_args(r) ? routine_params(w->project, r, NULL, 0) : 0;
    if (c->op == OP_CALL_EXTERN && (e = project_find_extern(w->project, c->opr[0].ref)) != NULL)
        want = e->nparams;
    if (c->nargs < CHIP_MAX_ARGS) {
        sb_clear(&sb);
        if (want > c->nargs) {
            sb_printf(&sb, tr("panel.arg_n"), c->nargs + 1);
            {
                StrBuf pn;
                sb_init(&pn);
                callee_param(w->project, c, c->nargs, &pn);
                if (pn.len > 0) sb_printf(&sb, "\n%s", pn.buf);
                sb_free(&pn);
            }
        } else {
            sb_puts(&sb, tr("panel.args"));
        }
        grid_row(grid, row, sb.buf, operand_button(w, NULL, OPR_NEW_ARG));
    }
    /* 戻り値の入れ先 */
    if (c->opr[1].kind != OPK_NONE)
        grid_row(grid, row, tr("panel.ret_to"),
                 with_clear(w, operand_button(w, &c->opr[1], 1), 1));
    else
        grid_row(grid, row, tr("panel.ret_to"), operand_button(w, &c->opr[1], 1));
    sb_free(&sb);
}

/* 文字列のオペランド (コメント・生バイト・ラベルの名前) */
static void apply_chip_text(MainWin *w, int field, const char *text)
{
    Chip *c;

    if (selected_chip(w) == NULL) return;
    mw_begin_change(w);
    c = selected_chip(w);
    if (text[0] == '\0' && c->op == OP_LABEL) operand_clear(&c->opr[field]);
    else operand_set_text(&c->opr[field], OPK_TEXT, text);
    w->project->dirty = 1;
    mw_refresh(w, RF_EDITOR | RF_TITLE);
}

static void apply_cond(MainWin *w, int field, int index)
{
    Chip *c;

    (void)field;
    if (selected_chip(w) == NULL) return;
    mw_begin_change(w);
    c = selected_chip(w);
    c->cond = COND_EQ + index;
    w->project->dirty = 1;
    mw_refresh(w, RF_EDITOR | RF_TITLE);
}

static void on_delete_clicked(GtkButton *b, gpointer data)
{
    (void)b;
    mw_delete((MainWin *)data);
}

static void on_copy_clicked(GtkButton *b, gpointer data)
{
    (void)b;
    mw_copy((MainWin *)data);
}

static void on_cut_clicked(GtkButton *b, gpointer data)
{
    (void)b;
    mw_cut((MainWin *)data);
}

static void build_chip_editor(MainWin *w)
{
    Chip *c;
    const OpInfo *info;
    GtkWidget *grid;
    GtkWidget *b;
    GtkWidget *box;
    int row;
    int k;
    StrBuf sb;
    ChipCheck chk;

    c = selected_chip(w);
    info = op_info((OpCode)c->op);
    sb_init(&sb);
    sb_printf(&sb, tr("panel.row_title"), w->sel_start + 1);
    set_title(w, sb.buf);

    grid = new_grid();
    row = 0;

    b = gtk_button_new_with_label(op_display_name(c->op));
    gtk_widget_add_css_class(b, "field-button");
    g_signal_connect(b, "clicked", G_CALLBACK(on_op_button), w);
    gtk_widget_set_halign(b, GTK_ALIGN_START);
    grid_row(grid, &row, tr("panel.op"), b);

    if (c->op == OP_LABEL) {
        GtkWidget *e = make_entry(w, c->opr[1].kind == OPK_TEXT ? c->opr[1].text : "",
                                  1, apply_chip_text);
        grid_row(grid, &row, tr("panel.label_name"), e);
        grid_row(grid, &row, tr("props.id"),
                 value_label(c->opr[0].ref ? c->opr[0].ref : "?"));
    } else {
        if (c->op == OP_JCC) {
            const char *names[COND__COUNT];
            int i;
            for (i = COND_EQ; i < COND__COUNT; i++)
                names[i - COND_EQ] = cond_display_name(i);
            grid_row(grid, &row, tr("panel.cond"),
                     make_drop(w, names, COND__COUNT - COND_EQ,
                               c->cond >= COND_EQ ? c->cond - COND_EQ : 0,
                               0, apply_cond));
        }
        for (k = 0; k < info->noperands; k++) {
            sb_clear(&sb);
            operand_field_name(c->op, k, &sb);
            if (info->kinds[k] == OPK_BIT(OPK_TEXT)) {
                grid_row(grid, &row, sb.buf,
                         make_entry(w, c->opr[k].text, k, apply_chip_text));
            } else {
                grid_row(grid, &row, sb.buf, operand_button(w, &c->opr[k], k));
            }
        }
        if (info->flags & OPF_CALL) call_rows(w, c, grid, &row);
    }
    gtk_box_append(GTK_BOX(w->panel_box), grid);

    project_check_chip(w->project, mw_routine(w), w->sel_start, &chk);
    if (chk.code != CHK_OK) {
        sb_clear(&sb);
        sb_puts(&sb, "⚠ ");
        chip_check_text(w->project, chk.code, chk.id, chk.arg, &sb);
        gtk_box_append(GTK_BOX(w->panel_box), ui_label(sb.buf, "warning-text"));
    }

    box = hbox();
    gtk_box_append(GTK_BOX(box), button(tr("btn.copy"), NULL, G_CALLBACK(on_copy_clicked), w));
    gtk_box_append(GTK_BOX(box), button(tr("btn.cut"), NULL, G_CALLBACK(on_cut_clicked), w));
    gtk_box_append(GTK_BOX(box), button(tr("btn.delete_row"), "danger",
                                        G_CALLBACK(on_delete_clicked), w));
    gtk_box_append(GTK_BOX(w->panel_box), box);
    sb_free(&sb);
}

static void build_range(MainWin *w)
{
    GtkWidget *box;
    StrBuf sb;
    int n;

    n = abs(w->sel_end - w->sel_start) + 1;
    sb_init(&sb);
    sb_printf(&sb, tr("panel.range_title"), n);
    set_title(w, sb.buf);
    sb_free(&sb);
    box = hbox();
    gtk_box_append(GTK_BOX(box), button(tr("btn.copy"), NULL, G_CALLBACK(on_copy_clicked), w));
    gtk_box_append(GTK_BOX(box), button(tr("btn.cut"), NULL, G_CALLBACK(on_cut_clicked), w));
    gtk_box_append(GTK_BOX(box), button(tr("btn.delete_rows"), "danger",
                                        G_CALLBACK(on_delete_clicked), w));
    gtk_box_append(GTK_BOX(w->panel_box), box);
    gtk_box_append(GTK_BOX(w->panel_box), ui_label(tr("panel.range_hint"), "hint"));
}

/* ================================================================
 * 登録内容の編集 (データ・ルーチン・ファイル)
 * ================================================================ */

#define F_NAME      1
#define F_KIND      2
#define F_TYPE      3
#define F_DIMS      4
#define F_SCOPE     5
#define F_MODULE    6
#define F_ROUTINE   7
#define F_ROLE      8
#define F_INIT      9
#define F_CONV      10
#define F_USES      11
#define F_BITS      12

/* 「プログラムの始まり」のチェック */
static void on_entry_toggled(GtkCheckButton *cb, gpointer data)
{
    MainWin *w = (MainWin *)data;
    Project *p = w->project;
    const char *id = w->selected_id;
    int on;
    int now;

    if (w->refreshing || id == NULL || project_find_routine(p, id) == NULL) return;
    on = gtk_check_button_get_active(cb) ? 1 : 0;
    now = p->entry_id ? strcmp(p->entry_id, id) == 0
                      : (p->nroutines > 0 && strcmp(p->routines[0]->id, id) == 0);
    if (on == now) return;
    mw_begin_change(w);
    str_replace(&p->entry_id, on ? id : NULL);
    p->dirty = 1;
    mw_refresh(w, RF_LIST | RF_TITLE | RF_PANEL);
}

/* 型の選択肢: s8 s16 s32 s64 u8 u16 u32 u64 構造体… */
static const int prim_bits[8]   = { 8, 16, 32, 64, 8, 16, 32, 64 };
static const int prim_signed[8] = { 1, 1, 1, 1, 0, 0, 0, 0 };

static void after_item_change(MainWin *w, int panel_too)
{
    w->project->dirty = 1;
    mw_refresh(w, RF_LIST | RF_EDITOR | RF_TITLE | (panel_too ? RF_PANEL : 0));
}

static void show_error(MainWin *w, const char *what, const char *detail)
{
    StrBuf sb;

    sb_init(&sb);
    sb_printf(&sb, "%s: %s", what, detail);
    mw_message(w, sb.buf);
    sb_free(&sb);
}

static void apply_item_text(MainWin *w, int field, const char *text)
{
    const char *id;
    DataItem *d;
    Routine *r;
    Module *m;
    TypeRef t;

    id = w->selected_id;
    if (id == NULL) return;

    if (field == F_DIMS) {
        /* 先に正しいか確かめてから変える */
        d = project_find_data(w->project, id);
        if (d == NULL) return;
        typeref_init(&t);
        {
            StrBuf base;
            sb_init(&base);
            typeref_base_to_string(&d->type, &base);
            if (typeref_parse(&t, base.buf, text) != 0) {
                show_error(w, tr("msg.bad_dims"), text);
                sb_free(&base);
                typeref_free(&t);
                mw_refresh(w, RF_PANEL);
                return;
            }
            sb_free(&base);
        }
        mw_begin_change(w);
        d = project_find_data(w->project, id);
        typeref_set_dims(&d->type, t.ndims, t.dims);
        typeref_free(&t);
        after_item_change(w, 1);
        return;
    }

    mw_begin_change(w);
    d = project_find_data(w->project, id);
    r = project_find_routine(w->project, id);
    m = project_find_module(w->project, id);
    switch (field) {
    case F_NAME:
        if (d != NULL) str_replace(&d->name, text);
        else if (r != NULL) str_replace(&r->name, text);
        else if (m != NULL) str_replace(&m->name, text);
        break;
    case F_INIT:
        if (d != NULL && d->kind == DK_STRING) {
            /* 文字列は \n などで改行・タブを書ける */
            char *raw = str_unescape(text);
            str_replace(&d->init, raw[0] ? raw : NULL);
            free(raw);
        } else if (d != NULL) {
            str_replace(&d->init, text[0] ? text : NULL);
        }
        break;
    case F_USES:
        if (r != NULL) str_replace(&r->uses, text[0] ? text : NULL);
        break;
    default:
        break;
    }
    after_item_change(w, 0);
}

static void apply_item_index(MainWin *w, int field, int index)
{
    const char *id;
    DataItem *d;
    Routine *r;

    id = w->selected_id;
    if (id == NULL) return;
    mw_begin_change(w);
    d = project_find_data(w->project, id);
    r = project_find_routine(w->project, id);

    switch (field) {
    case F_KIND:
        if (d != NULL) d->kind = index;
        break;
    case F_TYPE:
        if (d == NULL) break;
        if (index < 8) typeref_set_prim(&d->type, prim_bits[index], prim_signed[index]);
        else if (index - 8 < w->project->nstructs)
            typeref_set_struct(&d->type, w->project->structs[index - 8]->id);
        break;
    case F_SCOPE:
        if (d != NULL) {
            if (index == SCOPE_ROUTINE) {
                Routine *owner = mw_routine(w);
                if (owner == NULL && w->project->nroutines > 0)
                    owner = w->project->routines[0];
                if (owner == NULL) {
                    mw_cancel_change(w);
                    mw_message(w, tr("msg.no_routine"));
                    mw_refresh(w, RF_PANEL);
                    return;
                }
                str_replace(&d->routine_id, owner->id);
                str_replace(&d->module_id, owner->module_id);
                d->role = DROLE_LOCAL;
            } else {
                str_replace(&d->routine_id, NULL);
            }
            d->scope = index;
        } else if (r != NULL) {
            r->scope = index;   /* 0 = グローバル 1 = ファイル */
        }
        break;
    case F_MODULE:
        if (index < 0 || index >= w->project->nmodules) break;
        project_move_to_module(w->project, id, w->project->modules[index]->id,
                               NULL, 0);
        break;
    case F_ROUTINE:
        if (d == NULL || index < 0 || index >= w->project->nroutines) break;
        str_replace(&d->routine_id, w->project->routines[index]->id);
        str_replace(&d->module_id, w->project->routines[index]->module_id);
        break;
    case F_ROLE:
        if (d != NULL) d->role = index;
        break;
    case F_CONV:
        if (r != NULL) r->conv = index;
        break;
    case F_BITS:
        if (r != NULL && index >= 0 && index < 3) r->bits = index == 0 ? 16 : index == 1 ? 32 : 64;
        break;
    default:
        break;
    }
    after_item_change(w, 1);
}

static void on_delete_item(GtkButton *b, gpointer data)
{
    MainWin *w;
    char err[256];
    char *id;
    int rc;

    (void)b;
    w = (MainWin *)data;
    if (w->selected_id == NULL) return;
    id = xstrdup(w->selected_id);
    mw_begin_change(w);
    switch (project_entity_kind(w->project, id)) {
    case ENT_DATA:    rc = project_remove_data(w->project, id, err, 256); break;
    case ENT_ROUTINE: rc = project_remove_routine(w->project, id, err, 256); break;
    case ENT_MODULE:  rc = project_remove_module(w->project, id, err, 256); break;
    case ENT_STRUCT:  rc = project_remove_struct(w->project, id, err, 256); break;
    case ENT_EXTERN:  rc = project_remove_extern(w->project, id, err, 256); break;
    default:          rc = -1; err[0] = '\0'; break;
    }
    if (rc != 0) {
        mw_cancel_change(w);     /* 何も変わっていないので Undo の記録を戻す */
        show_error(w, tr("msg.cannot_delete"), err);
        free(id);
        return;
    }
    if (w->routine_id != NULL && strcmp(w->routine_id, id) == 0)
        mw_open_routine(w, NULL);
    mw_select_item(w, NULL);
    w->project->dirty = 1;
    mw_refresh(w, RF_ALL);
    free(id);
}

static void on_edit_routine(GtkButton *b, gpointer data)
{
    MainWin *w;

    (void)b;
    w = (MainWin *)data;
    if (w->selected_id != NULL) mw_open_routine(w, w->selected_id);
}

static void type_size_text(const Project *p, const TypeRef *t, StrBuf *out)
{
    long size;
    long align;
    char err[256];

    if (project_type_layout(p, t, &size, &align, err, 256) == 0)
        sb_printf(out, "%ld %s", size, tr("unit.bytes"));
    else
        sb_printf(out, "%s: %s", tr("error"), err);
}

static void build_data_form(MainWin *w, DataItem *d)
{
    Project *p;
    GtkWidget *grid;
    GtkWidget *box;
    GtkWidget *wd;
    const char **names;
    int row;
    int i;
    int sel;
    StrBuf sb;
    const char *kinds[4];
    const char *scopes[3];
    const char *roles[3];
    static const char *const prims[8] = {
        "s8", "s16", "s32", "s64", "u8", "u16", "u32", "u64"
    };

    p = w->project;
    set_title(w, tr("panel.data_title"));
    grid = new_grid();
    row = 0;
    sb_init(&sb);

    grid_row(grid, &row, tr("props.name"), make_entry(w, d->name, F_NAME, apply_item_text));
    grid_row(grid, &row, tr("props.id"), value_label(d->id));

    kinds[0] = tr("datakind.var");
    kinds[1] = tr("datakind.const");
    kinds[2] = tr("datakind.string");
    kinds[3] = tr("datakind.bytes");
    grid_row(grid, &row, tr("props.kind"), make_drop(w, kinds, 4, d->kind, F_KIND, apply_item_index));

    /* 型 */
    names = (const char **)xmalloc(sizeof(char *) * (size_t)(8 + p->nstructs));
    for (i = 0; i < 8; i++) names[i] = prims[i];
    for (i = 0; i < p->nstructs; i++) names[8 + i] = p->structs[i]->name;
    sel = 0;
    if (d->type.base == TY_STRUCT) {
        for (i = 0; i < p->nstructs; i++)
            if (strcmp(p->structs[i]->id, d->type.struct_id) == 0) sel = 8 + i;
    } else {
        for (i = 0; i < 8; i++)
            if (prim_bits[i] == d->type.bits && prim_signed[i] == d->type.is_signed) sel = i;
    }
    grid_row(grid, &row, tr("props.type"),
             make_drop(w, names, 8 + p->nstructs, sel, F_TYPE, apply_item_index));
    free(names);

    typeref_dims_to_string(&d->type, &sb);
    wd = make_entry(w, sb.buf, F_DIMS, apply_item_text);
    g_object_set(wd, "placeholder-text", tr("panel.dims_hint"), NULL);
    grid_row(grid, &row, tr("props.dims"), wd);
    sb_clear(&sb);
    type_size_text(p, &d->type, &sb);
    grid_row(grid, &row, tr("props.size"), value_label(sb.buf));

    scopes[0] = tr("scope.global");
    scopes[1] = tr("scope.file");
    scopes[2] = tr("scope.routine");
    grid_row(grid, &row, tr("props.scope"), make_drop(w, scopes, 3, d->scope, F_SCOPE, apply_item_index));

    if (d->scope == SCOPE_ROUTINE) {
        names = (const char **)xmalloc(sizeof(char *) * (size_t)(p->nroutines + 1));
        sel = 0;
        for (i = 0; i < p->nroutines; i++) {
            names[i] = p->routines[i]->name;
            if (d->routine_id && strcmp(p->routines[i]->id, d->routine_id) == 0) sel = i;
        }
        grid_row(grid, &row, tr("props.routine"),
                 make_drop(w, names, p->nroutines, sel, F_ROUTINE, apply_item_index));
        free(names);
        roles[0] = tr("role.local");
        roles[1] = tr("role.param");
        roles[2] = tr("role.return");
        grid_row(grid, &row, tr("props.role"), make_drop(w, roles, 3, d->role, F_ROLE, apply_item_index));
    } else {
        names = (const char **)xmalloc(sizeof(char *) * (size_t)(p->nmodules + 1));
        sel = 0;
        for (i = 0; i < p->nmodules; i++) {
            names[i] = p->modules[i]->name;
            if (strcmp(p->modules[i]->id, d->module_id) == 0) sel = i;
        }
        grid_row(grid, &row, tr("props.file"),
                 make_drop(w, names, p->nmodules, sel, F_MODULE, apply_item_index));
        free(names);
    }
    if (d->kind == DK_STRING) {
        /* 改行などは \n の形で見せる */
        StrBuf esc;
        sb_init(&esc);
        sb_put_escaped(&esc, d->init);
        grid_row(grid, &row, tr("props.init"),
                 make_entry(w, esc.buf ? esc.buf : "", F_INIT, apply_item_text));
        sb_free(&esc);
    } else {
        grid_row(grid, &row, tr("props.init"), make_entry(w, d->init, F_INIT, apply_item_text));
    }
    gtk_box_append(GTK_BOX(w->panel_box), grid);

    box = hbox();
    gtk_box_append(GTK_BOX(box), button(tr("btn.delete_item"), "danger",
                                        G_CALLBACK(on_delete_item), w));
    gtk_box_append(GTK_BOX(w->panel_box), box);
    sb_free(&sb);
}

static void build_routine_form(MainWin *w, Routine *r)
{
    Project *p;
    GtkWidget *grid;
    GtkWidget *box;
    const char **names;
    const char *scopes[2];
    const char *convs[CC__COUNT];
    int row;
    int i;
    int sel;
    StrBuf sb;

    p = w->project;
    set_title(w, tr("panel.routine_title"));
    grid = new_grid();
    row = 0;
    sb_init(&sb);

    grid_row(grid, &row, tr("props.name"), make_entry(w, r->name, F_NAME, apply_item_text));
    grid_row(grid, &row, tr("props.id"), value_label(r->id));

    names = (const char **)xmalloc(sizeof(char *) * (size_t)(p->nmodules + 1));
    sel = 0;
    for (i = 0; i < p->nmodules; i++) {
        names[i] = p->modules[i]->name;
        if (strcmp(p->modules[i]->id, r->module_id) == 0) sel = i;
    }
    grid_row(grid, &row, tr("props.file"),
             make_drop(w, names, p->nmodules, sel, F_MODULE, apply_item_index));
    free(names);

    scopes[0] = tr("scope.global");
    scopes[1] = tr("scope.file");
    grid_row(grid, &row, tr("props.scope"), make_drop(w, scopes, 2, r->scope, F_SCOPE, apply_item_index));

    convs[CC_UNKNOWN] = tr("conv.unknown");
    convs[CC_NONE] = tr("conv.none");
    convs[CC_SYSV] = tr("conv.sysv");
    convs[CC_SYSCALL] = tr("conv.syscall");
    convs[CC_ORIGINAL] = tr("conv.original");
    grid_row(grid, &row, tr("props.conv"), make_drop(w, convs, CC__COUNT, r->conv, F_CONV, apply_item_index));
    if (p->mode == MODE_OS) {
        const char *bits[3];
        bits[0] = tr("bits.16");
        bits[1] = tr("bits.32");
        bits[2] = tr("bits.64");
        grid_row(grid, &row, tr("props.bits"),
                 make_drop(w, bits, 3, r->bits == 16 ? 0 : r->bits == 32 ? 1 : 2,
                           F_BITS, apply_item_index));
    }
    {
        GtkWidget *e = make_entry(w, r->uses, F_USES, apply_item_text);
        g_object_set(e, "placeholder-text", tr("panel.uses_hint"), NULL);
        grid_row(grid, &row, tr("props.uses"), e);
    }
    if (p->mode == MODE_OS || p->output == OUT_EXEC) {   /* ライブラリには始まりが無い */
        GtkWidget *cb = gtk_check_button_new_with_label(tr("props.entry_hint"));
        int is_entry = p->entry_id ? strcmp(p->entry_id, r->id) == 0
                                   : (p->nroutines > 0 && p->routines[0] == r);
        gtk_check_button_set_active(GTK_CHECK_BUTTON(cb), is_entry);
        g_signal_connect(cb, "toggled", G_CALLBACK(on_entry_toggled), w);
        grid_row(grid, &row, tr("props.entry"), cb);
    }
    {
        const DataItem *params[CHIP_MAX_ARGS];
        const DataItem *ret;
        int n;
        sb_clear(&sb);
        n = routine_params(p, r, params, CHIP_MAX_ARGS);
        for (i = 0; i < n && i < CHIP_MAX_ARGS; i++) {
            if (i > 0) sb_puts(&sb, ", ");
            sb_printf(&sb, "%s (", params[i]->name);
            prim_type_text(&params[i]->type, &sb);
            sb_putc(&sb, ')');
        }
        if (n == 0) sb_puts(&sb, tr("panel.none"));
        grid_row(grid, &row, tr("props.params"), value_label(sb.buf));
        sb_clear(&sb);
        ret = routine_return(p, r);
        if (ret != NULL) {
            sb_printf(&sb, "%s (", ret->name);
            prim_type_text(&ret->type, &sb);
            sb_putc(&sb, ')');
        } else {
            sb_puts(&sb, tr("panel.none"));
        }
        grid_row(grid, &row, tr("props.ret"), value_label(sb.buf));
    }
    sb_clear(&sb);
    sb_printf(&sb, "%d", r->nchips);
    grid_row(grid, &row, tr("props.lines"), value_label(sb.buf));
    gtk_box_append(GTK_BOX(w->panel_box), grid);
    gtk_box_append(GTK_BOX(w->panel_box), hint_label(tr("panel.routine_hint")));

    box = hbox();
    gtk_box_append(GTK_BOX(box), button(tr("btn.edit_routine"), "suggested",
                                        G_CALLBACK(on_edit_routine), w));
    gtk_box_append(GTK_BOX(box), button(tr("btn.delete_item"), "danger",
                                        G_CALLBACK(on_delete_item), w));
    gtk_box_append(GTK_BOX(w->panel_box), box);
    sb_free(&sb);
}

static void build_module_form(MainWin *w, Module *m)
{
    GtkWidget *grid;
    GtkWidget *box;
    int row;

    set_title(w, tr("panel.file_title"));
    grid = new_grid();
    row = 0;
    grid_row(grid, &row, tr("props.name"), make_entry(w, m->name, F_NAME, apply_item_text));
    grid_row(grid, &row, tr("props.id"), value_label(m->id));
    gtk_box_append(GTK_BOX(w->panel_box), grid);
    gtk_box_append(GTK_BOX(w->panel_box), ui_label(tr("panel.file_hint"), "hint"));
    box = hbox();
    gtk_box_append(GTK_BOX(box), button(tr("btn.delete_item"), "danger",
                                        G_CALLBACK(on_delete_item), w));
    gtk_box_append(GTK_BOX(w->panel_box), box);
}

/* ---- 構造体の編集 ---- */

static int prim_index(const TypeRef *t);

#define FS_NAME     1
#define FS_SCOPE    2
#define FS_MNAME    1000   /* + メンバーの番号 */
#define FS_MTYPE    2000
#define FS_MDIMS    3000

static StructDef *selected_struct(MainWin *w)
{
    if (w->selected_id == NULL) return NULL;
    return project_find_struct(w->project, w->selected_id);
}

/* 構造体 s が (中に入れた構造体もたどって) target を含むなら 1 */
static int struct_contains(const Project *p, const StructDef *s, const char *target, int depth)
{
    int i;
    const StructDef *c;

    if (s == NULL || depth > p->nstructs + 1) return 1;   /* おかしいときは「含む」として断る */
    if (strcmp(s->id, target) == 0) return 1;
    for (i = 0; i < s->nmembers; i++) {
        if (s->members[i].type.base != TY_STRUCT) continue;
        c = project_find_struct(p, s->members[i].type.struct_id);
        if (struct_contains(p, c, target, depth + 1)) return 1;
    }
    return 0;
}

/* メンバーの型に選べる構造体 (自分と、自分を含むものは除く)。数を返す */
static int member_struct_choices(const Project *p, const StructDef *self, const StructDef **out)
{
    int i;
    int n = 0;

    for (i = 0; i < p->nstructs; i++) {
        if (struct_contains(p, p->structs[i], self->id, 0)) continue;
        out[n++] = p->structs[i];
    }
    return n;
}

static void apply_struct_text(MainWin *w, int field, const char *text)
{
    StructDef *st = selected_struct(w);
    int i;
    TypeRef t;

    if (st == NULL) return;
    if (field >= FS_MDIMS) {
        StrBuf base;
        i = field - FS_MDIMS;
        if (i >= st->nmembers) return;
        typeref_init(&t);
        sb_init(&base);
        typeref_base_to_string(&st->members[i].type, &base);
        if (typeref_parse(&t, base.buf, text) != 0) {
            show_error(w, tr("msg.bad_dims"), text);
            sb_free(&base);
            typeref_free(&t);
            mw_refresh(w, RF_PANEL);
            return;
        }
        sb_free(&base);
        mw_begin_change(w);
        st = selected_struct(w);
        typeref_set_dims(&st->members[i].type, t.ndims, t.dims);
        typeref_free(&t);
        after_item_change(w, 1);
        return;
    }
    mw_begin_change(w);
    st = selected_struct(w);
    if (field == FS_NAME) {
        str_replace(&st->name, text);
    } else if (field >= FS_MNAME && field < FS_MTYPE && field - FS_MNAME < st->nmembers) {
        str_replace(&st->members[field - FS_MNAME].name, text);
    }
    after_item_change(w, field == FS_NAME ? 0 : 1);
}

static void apply_struct_index(MainWin *w, int field, int index)
{
    StructDef *st = selected_struct(w);
    const StructDef **choices;
    int nchoices;
    int i;

    if (st == NULL) return;
    if (field == FS_SCOPE) {
        if (index < 0 || index > 1 || index == st->scope) return;
        mw_begin_change(w);
        selected_struct(w)->scope = index;
        after_item_change(w, 1);
        return;
    }
    i = field - FS_MTYPE;
    if (i < 0 || i >= st->nmembers) return;
    choices = (const StructDef **)xmalloc(sizeof(StructDef *) * (size_t)(w->project->nstructs + 1));
    nchoices = member_struct_choices(w->project, st, choices);
    if (index >= 8 && index - 8 >= nchoices) { free(choices); return; }
    mw_begin_change(w);
    st = selected_struct(w);
    /* 型だけ変える (要素数はそのまま) */
    if (index < 8) typeref_set_prim(&st->members[i].type, prim_bits[index], prim_signed[index]);
    else typeref_set_struct(&st->members[i].type, choices[index - 8]->id);
    free(choices);
    after_item_change(w, 1);
}

static void on_struct_add_member(GtkButton *b, gpointer data)
{
    MainWin *w = (MainWin *)data;
    StructDef *st;
    TypeRef t;
    StrBuf name;

    (void)b;
    if (selected_struct(w) == NULL) return;
    mw_begin_change(w);
    st = selected_struct(w);
    typeref_init(&t);
    typeref_set_prim(&t, 32, 1);
    sb_init(&name);
    sb_printf(&name, tr("default.member"), st->nmembers + 1);
    struct_add_member(st, name.buf, &t);
    sb_free(&name);
    typeref_free(&t);
    after_item_change(w, 1);
}

static void on_struct_remove_member(GtkButton *b, gpointer data)
{
    MainWin *w = (MainWin *)data;
    StructDef *st = selected_struct(w);
    int i = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b), "member"));
    int j;

    if (st == NULL || i < 0 || i >= st->nmembers) return;
    mw_begin_change(w);
    st = selected_struct(w);
    free(st->members[i].name);
    typeref_free(&st->members[i].type);
    for (j = i; j < st->nmembers - 1; j++) st->members[j] = st->members[j + 1];
    st->nmembers--;
    after_item_change(w, 1);
}

static void on_struct_move_member(GtkButton *b, gpointer data)
{
    MainWin *w = (MainWin *)data;
    StructDef *st = selected_struct(w);
    int i = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b), "member"));
    Member tmp;

    if (st == NULL || i <= 0 || i >= st->nmembers) return;
    mw_begin_change(w);
    st = selected_struct(w);
    tmp = st->members[i - 1];
    st->members[i - 1] = st->members[i];
    st->members[i] = tmp;
    after_item_change(w, 1);
}

static GtkWidget *small_button(const char *label, const char *tip, int member,
                               GCallback cb, MainWin *w)
{
    GtkWidget *x = gtk_button_new_with_label(label);

    gtk_widget_add_css_class(x, "flat");
    gtk_widget_set_tooltip_text(x, tip);
    g_object_set_data(G_OBJECT(x), "member", GINT_TO_POINTER(member));
    g_signal_connect(x, "clicked", cb, w);
    return x;
}

static void build_struct_view(MainWin *w, StructDef *s)
{
    Project *p = w->project;
    GtkWidget *grid;
    GtkWidget *box;
    GtkWidget *wd;
    const char *scopes[2];
    const char **names;
    const char **types;
    const StructDef **choices;
    int nchoices;
    int row;
    int i;
    int k;
    int sel;
    long off;
    char err[256];
    StrBuf sb;
    TypeRef t;
    static const char *const prims[8] = {
        "s8", "s16", "s32", "s64", "u8", "u16", "u32", "u64"
    };

    set_title(w, tr("panel.struct_title"));
    grid = new_grid();
    row = 0;
    sb_init(&sb);
    grid_row(grid, &row, tr("props.name"), make_entry(w, s->name, FS_NAME, apply_struct_text));
    grid_row(grid, &row, tr("props.id"), value_label(s->id));

    names = (const char **)xmalloc(sizeof(char *) * (size_t)(p->nmodules + 1));
    sel = 0;
    for (i = 0; i < p->nmodules; i++) {
        names[i] = p->modules[i]->name;
        if (strcmp(p->modules[i]->id, s->module_id) == 0) sel = i;
    }
    grid_row(grid, &row, tr("props.file"),
             make_drop(w, names, p->nmodules, sel, F_MODULE, apply_item_index));
    free(names);
    scopes[0] = tr("scope.global");
    scopes[1] = tr("scope.file");
    grid_row(grid, &row, tr("props.scope"), make_drop(w, scopes, 2, s->scope, FS_SCOPE, apply_struct_index));

    typeref_init(&t);
    typeref_set_struct(&t, s->id);
    type_size_text(p, &t, &sb);
    typeref_free(&t);
    grid_row(grid, &row, tr("props.size"), value_label(sb.buf));

    /* メンバー: 名前・型・要素数・位置・↑・× */
    choices = (const StructDef **)xmalloc(sizeof(StructDef *) * (size_t)(p->nstructs + 1));
    nchoices = member_struct_choices(p, s, choices);
    types = (const char **)xmalloc(sizeof(char *) * (size_t)(8 + nchoices));
    for (i = 0; i < 8; i++) types[i] = prims[i];
    for (i = 0; i < nchoices; i++) types[8 + i] = choices[i]->name;
    {
        GtkWidget *mg = gtk_grid_new();     /* メンバーの表: 名前・型・要素数・位置・↑・× */
        gtk_grid_set_row_spacing(GTK_GRID(mg), 6);
        gtk_grid_set_column_spacing(GTK_GRID(mg), 6);
        for (i = 0; i < s->nmembers; i++) {
            const TypeRef *mt = &s->members[i].type;
            wd = make_entry(w, s->members[i].name, FS_MNAME + i, apply_struct_text);
            gtk_editable_set_width_chars(GTK_EDITABLE(wd), 10);
            gtk_widget_set_hexpand(wd, TRUE);
            gtk_grid_attach(GTK_GRID(mg), wd, 0, i, 1, 1);
            sel = 2;
            if (mt->base == TY_STRUCT) {
                for (k = 0; k < nchoices; k++)
                    if (strcmp(choices[k]->id, mt->struct_id) == 0) sel = 8 + k;
            } else {
                sel = prim_index(mt);
            }
            gtk_grid_attach(GTK_GRID(mg), make_drop(w, types, 8 + nchoices, sel, FS_MTYPE + i,
                                                    apply_struct_index), 1, i, 1, 1);
            sb_clear(&sb);
            typeref_dims_to_string(mt, &sb);
            wd = make_entry(w, sb.buf, FS_MDIMS + i, apply_struct_text);
            g_object_set(wd, "placeholder-text", tr("panel.dims_short"), NULL);
            gtk_editable_set_width_chars(GTK_EDITABLE(wd), 6);
            gtk_widget_set_hexpand(wd, FALSE);
            gtk_widget_set_tooltip_text(wd, tr("panel.dims_hint"));
            gtk_grid_attach(GTK_GRID(mg), wd, 2, i, 1, 1);
            sb_clear(&sb);
            if (project_member_offset(p, s, i, &off, err, 256) == 0) sb_printf(&sb, "+%ld", off);
            wd = value_label(sb.buf);
            gtk_label_set_width_chars(GTK_LABEL(wd), 6);
            gtk_label_set_xalign(GTK_LABEL(wd), 0.0f);
            gtk_widget_set_tooltip_text(wd, tr("panel.member_offset"));
            gtk_grid_attach(GTK_GRID(mg), wd, 3, i, 1, 1);
            if (i > 0)
                gtk_grid_attach(GTK_GRID(mg), small_button("↑", tr("panel.member_up"), i,
                                G_CALLBACK(on_struct_move_member), w), 4, i, 1, 1);
            gtk_grid_attach(GTK_GRID(mg), small_button("×", tr("panel.member_remove"), i,
                            G_CALLBACK(on_struct_remove_member), w), 5, i, 1, 1);
        }
        if (s->nmembers > 0) grid_row(grid, &row, tr("panel.members"), mg);
    }
    free(types);
    free(choices);
    wd = gtk_button_new_with_label(tr("panel.add_member"));
    gtk_widget_set_halign(wd, GTK_ALIGN_START);
    g_signal_connect(wd, "clicked", G_CALLBACK(on_struct_add_member), w);
    grid_row(grid, &row, s->nmembers == 0 ? tr("panel.members") : "", wd);

    gtk_box_append(GTK_BOX(w->panel_box), grid);
    gtk_box_append(GTK_BOX(w->panel_box), hint_label(tr("panel.struct_hint")));
    box = hbox();
    gtk_box_append(GTK_BOX(box), button(tr("btn.delete_item"), "danger",
                                        G_CALLBACK(on_delete_item), w));
    gtk_box_append(GTK_BOX(w->panel_box), box);
    sb_free(&sb);
}

/* ---- 外部ルーチンの編集 ---- */

#define FX_NAME     1
#define FX_SYMBOL   2
#define FX_LIBRARY  3
#define FX_CONV     4
#define FX_RET      5
#define FX_PNAME    1000   /* + 引数の番号 */
#define FX_PTYPE    2000   /* + 引数の番号 */

static ExtRoutine *selected_extern(MainWin *w)
{
    if (w->selected_id == NULL) return NULL;
    return project_find_extern(w->project, w->selected_id);
}

static void apply_extern_text(MainWin *w, int field, const char *text)
{
    ExtRoutine *e;

    if (selected_extern(w) == NULL) return;
    mw_begin_change(w);
    e = selected_extern(w);
    if (field == FX_NAME) str_replace(&e->name, text);
    else if (field == FX_SYMBOL) str_replace(&e->symbol, text);
    else if (field == FX_LIBRARY) str_replace(&e->library, text);
    else if (field >= FX_PNAME && field < FX_PTYPE && field - FX_PNAME < e->nparams)
        str_replace(&e->params[field - FX_PNAME].name, text);
    after_item_change(w, 0);
}

static void apply_extern_index(MainWin *w, int field, int index)
{
    ExtRoutine *e;

    if (selected_extern(w) == NULL) return;
    mw_begin_change(w);
    e = selected_extern(w);
    if (field == FX_CONV) {
        e->conv = index;
    } else if (field == FX_RET) {
        e->has_ret = (index > 0);
        if (index > 0) typeref_set_prim(&e->ret, prim_bits[index - 1], prim_signed[index - 1]);
    } else if (field >= FX_PTYPE && field - FX_PTYPE < e->nparams && index < 8) {
        typeref_set_prim(&e->params[field - FX_PTYPE].type, prim_bits[index], prim_signed[index]);
    }
    after_item_change(w, 1);
}

static void on_extern_variadic(GtkCheckButton *cb, gpointer data)
{
    MainWin *w = (MainWin *)data;
    ExtRoutine *e = selected_extern(w);
    int on = gtk_check_button_get_active(cb) ? 1 : 0;

    if (w->refreshing || e == NULL || e->variadic == on) return;
    mw_begin_change(w);
    e = selected_extern(w);
    e->variadic = on;
    after_item_change(w, 1);
}

static void on_extern_add_param(GtkButton *b, gpointer data)
{
    MainWin *w = (MainWin *)data;
    ExtRoutine *e;
    TypeRef t;
    StrBuf name;

    (void)b;
    if (selected_extern(w) == NULL) return;
    mw_begin_change(w);
    e = selected_extern(w);
    typeref_init(&t);
    typeref_set_prim(&t, 64, 1);
    sb_init(&name);
    sb_printf(&name, tr("default.param"), e->nparams + 1);
    extern_add_param(e, name.buf, &t);
    sb_free(&name);
    typeref_free(&t);
    after_item_change(w, 1);
}

static void on_extern_remove_param(GtkButton *b, gpointer data)
{
    MainWin *w = (MainWin *)data;
    ExtRoutine *e;
    int i = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b), "param"));
    int j;

    e = selected_extern(w);
    if (e == NULL || i < 0 || i >= e->nparams) return;
    mw_begin_change(w);
    e = selected_extern(w);
    free(e->params[i].name);
    typeref_free(&e->params[i].type);
    for (j = i; j < e->nparams - 1; j++) e->params[j] = e->params[j + 1];
    e->nparams--;
    after_item_change(w, 1);
}

/* 型の選択肢 (整数だけ) の中で t の位置 */
static int prim_index(const TypeRef *t)
{
    int i;

    for (i = 0; i < 8; i++)
        if (prim_bits[i] == t->bits && prim_signed[i] == t->is_signed) return i;
    return 3;
}

static void build_extern_view(MainWin *w, ExtRoutine *e)
{
    Project *p = w->project;
    GtkWidget *grid;
    GtkWidget *box;
    GtkWidget *wd;
    const char *convs[CC__COUNT];
    const char *rets[9];
    static const char *const prims[8] = {
        "s8", "s16", "s32", "s64", "u8", "u16", "u32", "u64"
    };
    const char **names;
    int row;
    int i;
    int sel;
    StrBuf sb;

    set_title(w, tr("panel.extern_title"));
    grid = new_grid();
    row = 0;
    sb_init(&sb);
    grid_row(grid, &row, tr("props.name"), make_entry(w, e->name, FX_NAME, apply_extern_text));
    grid_row(grid, &row, tr("props.id"), value_label(e->id));
    wd = make_entry(w, e->symbol, FX_SYMBOL, apply_extern_text);
    g_object_set(wd, "placeholder-text", tr("panel.symbol_hint"), NULL);
    grid_row(grid, &row, tr("props.symbol"), wd);
    wd = make_entry(w, e->library, FX_LIBRARY, apply_extern_text);
    g_object_set(wd, "placeholder-text", "libc.so.6", NULL);
    grid_row(grid, &row, tr("props.library"), wd);

    names = (const char **)xmalloc(sizeof(char *) * (size_t)(p->nmodules + 1));
    sel = 0;
    for (i = 0; i < p->nmodules; i++) {
        names[i] = p->modules[i]->name;
        if (strcmp(p->modules[i]->id, e->module_id) == 0) sel = i;
    }
    grid_row(grid, &row, tr("props.file"),
             make_drop(w, names, p->nmodules, sel, F_MODULE, apply_item_index));
    free(names);

    convs[CC_UNKNOWN] = tr("conv.unknown");
    convs[CC_NONE] = tr("conv.none");
    convs[CC_SYSV] = tr("conv.sysv");
    convs[CC_SYSCALL] = tr("conv.syscall");
    convs[CC_ORIGINAL] = tr("conv.original");
    grid_row(grid, &row, tr("props.conv"),
             make_drop(w, convs, CC__COUNT, e->conv, FX_CONV, apply_extern_index));

    rets[0] = tr("panel.none");
    for (i = 0; i < 8; i++) rets[i + 1] = prims[i];
    grid_row(grid, &row, tr("props.ret"),
             make_drop(w, rets, 9, e->has_ret ? prim_index(&e->ret) + 1 : 0,
                       FX_RET, apply_extern_index));

    for (i = 0; i < e->nparams; i++) {
        GtkWidget *x;
        box = hbox();
        gtk_box_append(GTK_BOX(box), make_entry(w, e->params[i].name, FX_PNAME + i,
                                                apply_extern_text));
        gtk_box_append(GTK_BOX(box), make_drop(w, prims, 8, prim_index(&e->params[i].type),
                                               FX_PTYPE + i, apply_extern_index));
        x = gtk_button_new_with_label("×");
        gtk_widget_add_css_class(x, "flat");
        gtk_widget_set_tooltip_text(x, tr("panel.remove_arg"));
        g_object_set_data(G_OBJECT(x), "param", GINT_TO_POINTER(i));
        g_signal_connect(x, "clicked", G_CALLBACK(on_extern_remove_param), w);
        gtk_box_append(GTK_BOX(box), x);
        sb_clear(&sb);
        sb_printf(&sb, tr("panel.arg_n"), i + 1);
        grid_row(grid, &row, sb.buf, box);
    }
    wd = gtk_button_new_with_label(tr("panel.add_param"));
    gtk_widget_set_halign(wd, GTK_ALIGN_START);
    g_signal_connect(wd, "clicked", G_CALLBACK(on_extern_add_param), w);
    grid_row(grid, &row, e->nparams == 0 ? tr("panel.args") : "", wd);

    wd = gtk_check_button_new_with_label(tr("props.variadic_hint"));
    gtk_check_button_set_active(GTK_CHECK_BUTTON(wd), e->variadic);
    g_signal_connect(wd, "toggled", G_CALLBACK(on_extern_variadic), w);
    grid_row(grid, &row, tr("props.variadic"), wd);
    gtk_box_append(GTK_BOX(w->panel_box), grid);
    gtk_box_append(GTK_BOX(w->panel_box), hint_label(tr("panel.extern_hint")));

    box = hbox();
    gtk_box_append(GTK_BOX(box), button(tr("btn.delete_item"), "danger",
                                        G_CALLBACK(on_delete_item), w));
    gtk_box_append(GTK_BOX(w->panel_box), box);
    sb_free(&sb);
}

/* ================================================================
 * 入口
 * ================================================================ */

/* ================================================================
 * プロジェクトの設定 (何も選んでいないとき)
 * ================================================================ */

static void apply_project_text(MainWin *w, int field, const char *text)
{
    (void)field;
    if (text == NULL || text[0] == '\0') { mw_refresh(w, RF_PANEL); return; }
    if (w->project->name != NULL && strcmp(w->project->name, text) == 0) return;
    mw_begin_change(w);
    str_replace(&w->project->name, text);
    w->project->dirty = 1;
    mw_refresh(w, RF_TITLE | RF_PANEL);
}

static void on_boot_toggled(GtkCheckButton *cb, gpointer data)
{
    MainWin *w = (MainWin *)data;
    int on;

    if (w->refreshing) return;
    on = gtk_check_button_get_active(cb) ? 1 : 0;
    if (on == w->project->boot) return;
    mw_begin_change(w);
    w->project->boot = on;
    w->project->dirty = 1;
    mw_refresh(w, RF_TITLE | RF_PANEL);
}

static void apply_project_index(MainWin *w, int field, int index)
{
    (void)field;
    if (index < 0 || index > OUT_BOTH || index == w->project->output) return;
    mw_begin_change(w);
    w->project->output = index;
    w->project->dirty = 1;
    mw_refresh(w, RF_LIST | RF_TITLE | RF_PANEL);
}

static void build_project_form(MainWin *w)
{
    Project *p = w->project;
    GtkWidget *grid;
    int row = 0;

    set_title(w, tr("panel.project_title"));
    grid = new_grid();
    grid_row(grid, &row, tr("props.name"), make_entry(w, p->name, 0, apply_project_text));
    grid_row(grid, &row, tr("status.mode"),
             value_label(p->mode == MODE_OS ? tr("mode.os") : tr("mode.app")));
    if (p->mode == MODE_APP) {
        const char *outs[4];
        outs[OUT_EXEC] = tr("output.exec");
        outs[OUT_STATIC] = tr("output.static");
        outs[OUT_SHARED] = tr("output.shared");
        outs[OUT_BOTH] = tr("output.both");
        grid_row(grid, &row, tr("props.output"),
                 make_drop(w, outs, 4, p->output, 0, apply_project_index));
    }
    if (p->mode == MODE_OS) {
        GtkWidget *cb = gtk_check_button_new_with_label(tr("props.boot_hint"));
        gtk_check_button_set_active(GTK_CHECK_BUTTON(cb), p->boot);
        g_signal_connect(cb, "toggled", G_CALLBACK(on_boot_toggled), w);
        grid_row(grid, &row, tr("props.boot"), cb);
    }
    gtk_box_append(GTK_BOX(w->panel_box), grid);
    gtk_box_append(GTK_BOX(w->panel_box),
                   hint_label(p->mode == MODE_OS ? tr("panel.project_hint_os")
                              : p->output == OUT_EXEC ? tr("panel.project_hint_app")
                              : tr("panel.project_hint_lib")));
    gtk_box_append(GTK_BOX(w->panel_box),
                   ui_label(mw_routine(w) ? tr("panel.hint_editor") : tr("props.none"), "placeholder"));
}

void panel_rebuild(MainWin *w)
{
    const char *id;
    DataItem *d;
    Routine *r;
    Module *m;
    StructDef *s;
    ExtRoutine *e;

    clear_panel(w);

    if (mw_routine(w) != NULL && w->sel_kind == SEL_GAP) {
        build_palette(w);
        return;
    }
    if (mw_routine(w) != NULL && w->sel_kind == SEL_ROW) {
        if (selected_chip(w) != NULL) build_chip_editor(w);
        else build_range(w);
        return;
    }

    id = w->selected_id;
    if (id != NULL && (d = project_find_data(w->project, id)) != NULL) {
        build_data_form(w, d);
    } else if (id != NULL && (r = project_find_routine(w->project, id)) != NULL) {
        build_routine_form(w, r);
    } else if (id != NULL && (m = project_find_module(w->project, id)) != NULL) {
        build_module_form(w, m);
    } else if (id != NULL && (s = project_find_struct(w->project, id)) != NULL) {
        build_struct_view(w, s);
    } else if (id != NULL && (e = project_find_extern(w->project, id)) != NULL) {
        build_extern_view(w, e);
    } else {
        build_project_form(w);
    }
}
