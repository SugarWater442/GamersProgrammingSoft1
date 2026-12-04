/*
 * buildwin.c -- ビルド・実行と「出力を見る」ウィンドウ
 *
 *   ビルド       … 保存してから、機械語を直接作って実行ファイルにする (src/output)
 *   実行         … ビルドしてから、できたプログラムを動かして出力を集める
 *   出力を見る   … 問題の一覧 (クリックでその行へ)、プログラムの出力、
 *                  作られた機械語の一覧 (番地・バイト列・命令) を見せる
 *
 * プログラムの実行は GSubprocess で行い、画面は止めない。
 * 10 秒たっても終わらなければ止める。
 *
 * ゲーマー式普通のプログラミングソフト1号 (Gamer's Programming Soft 1)
 * MIT License
 */
#include <stdlib.h>
#include <string.h>
#include "ui.h"
#include "i18n.h"
#include "chiptext.h"
#include "../output/output.h"

#define RUN_TIMEOUT_SEC 10

/* 実行中のプログラムの情報 (MainWin が先に消えても大丈夫なように別に持つ) */
typedef struct RunJob {
    MainWin      *w;          /* cancelled なら使わない */
    GCancellable *cancel;
    GSubprocess  *proc;
    guint         timer;
    int           timed_out;
} RunJob;

/* ---------------------------------------------------------------- */

static void set_text(char **dst, const char *src)
{
    free(*dst);
    *dst = src ? xstrdup(src) : NULL;
}

/* 診断の一覧をまるごと写す */
static void copy_diags(DiagList *dst, const DiagList *src)
{
    int i;
    Diag *d;

    diag_free(dst);
    diag_init(dst);
    for (i = 0; i < src->n; i++) {
        diag_add(dst, src->items[i].code, src->items[i].routine_id,
                 src->items[i].line, src->items[i].arg);
        d = diag_last(dst);
        d->sub = src->items[i].sub;
        d->opr = src->items[i].opr;
        if (src->items[i].detail) d->detail = xstrdup(src->items[i].detail);
    }
}

static GtkWidget *mono_view(void)
{
    GtkWidget *v;

    v = gtk_text_view_new();
    gtk_text_view_set_editable(GTK_TEXT_VIEW(v), FALSE);
    gtk_text_view_set_monospace(GTK_TEXT_VIEW(v), TRUE);
    gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(v), GTK_WRAP_WORD_CHAR);
    gtk_text_view_set_left_margin(GTK_TEXT_VIEW(v), 8);
    gtk_text_view_set_top_margin(GTK_TEXT_VIEW(v), 6);
    gtk_text_view_set_bottom_margin(GTK_TEXT_VIEW(v), 6);
    gtk_widget_add_css_class(v, "mono-view");
    return v;
}

static GtkWidget *scrolled(GtkWidget *child, int min_height)
{
    GtkWidget *s;

    s = gtk_scrolled_window_new();
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(s), child);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(s),
                                   GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
    if (min_height > 0) gtk_scrolled_window_set_min_content_height(GTK_SCROLLED_WINDOW(s), min_height);
    return s;
}

static void view_set(GtkWidget *view, const char *text)
{
    GtkTextBuffer *b;

    b = gtk_text_view_get_buffer(GTK_TEXT_VIEW(view));
    /* プログラムの出力は UTF-8 とは限らないので、読めない所は置き換える */
    if (text != NULL && !g_utf8_validate(text, -1, NULL)) {
        char *fixed = g_utf8_make_valid(text, -1);
        gtk_text_buffer_set_text(b, fixed, -1);
        g_free(fixed);
        return;
    }
    gtk_text_buffer_set_text(b, text ? text : "", -1);
}

/* ================================================================
 * 出力ウィンドウ
 * ================================================================ */

/* 問題をクリック → そのルーチンのその行を選ぶ */
static void on_diag_activated(GtkListBox *box, GtkListBoxRow *row, gpointer data)
{
    MainWin *w = (MainWin *)data;
    const char *rid;
    int line;

    (void)box;
    rid = (const char *)g_object_get_data(G_OBJECT(row), "routine-id");
    line = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(row), "line"));
    if (rid == NULL || project_find_routine(w->project, rid) == NULL) return;
    mw_select_item(w, rid);
    mw_open_routine(w, rid);
    mw_refresh(w, RF_LIST);
    if (line >= 0) {
        gtk_widget_grab_focus(w->editor_box);
        editor_select_row(w, line, 0);
    }
    gtk_window_present(GTK_WINDOW(w->window));
}

static void out_update(MainWin *w)
{
    GtkWidget *child;
    GtkWidget *row;
    StrBuf sb;
    int i;

    if (w->out_win == NULL) return;
    sb_init(&sb);

    /* 見出し */
    gtk_widget_remove_css_class(w->out_status, "out-ok");
    gtk_widget_remove_css_class(w->out_status, "out-bad");
    if (w->out_diags.n > 0) {
        sb_printf(&sb, tr("out.failed"), w->out_diags.n);
        gtk_widget_add_css_class(w->out_status, "out-bad");
    } else if (w->out_running) {
        sb_puts(&sb, tr("out.running"));
    } else if (w->out_run_state != NULL) {
        sb_puts(&sb, w->out_run_state);
        gtk_widget_add_css_class(w->out_status, w->out_run_ok ? "out-ok" : "out-bad");
    } else if (w->out_path != NULL) {
        sb_printf(&sb, tr("out.ok"), w->out_path);
        gtk_widget_add_css_class(w->out_status, "out-ok");
    } else {
        sb_puts(&sb, tr("out.check_ok"));
        gtk_widget_add_css_class(w->out_status, "out-ok");
    }
    gtk_label_set_text(GTK_LABEL(w->out_status), sb.buf);

    /* 問題の一覧 */
    while ((child = gtk_widget_get_first_child(w->out_list)) != NULL)
        gtk_list_box_remove(GTK_LIST_BOX(w->out_list), child);
    for (i = 0; i < w->out_diags.n; i++) {
        const Diag *d = &w->out_diags.items[i];
        GtkWidget *l;

        sb_clear(&sb);
        diag_text(w->project, d, &sb);
        l = ui_label(sb.buf, "diag-text");
        gtk_label_set_wrap(GTK_LABEL(l), TRUE);
        gtk_label_set_selectable(GTK_LABEL(l), FALSE);
        row = gtk_list_box_row_new();
        gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), l);
        gtk_widget_add_css_class(row, "diag-row");
        if (d->routine_id != NULL) {
            g_object_set_data_full(G_OBJECT(row), "routine-id",
                                   g_strdup(d->routine_id), g_free);
            g_object_set_data(G_OBJECT(row), "line", GINT_TO_POINTER(d->line));
        } else {
            gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), FALSE);
        }
        gtk_list_box_append(GTK_LIST_BOX(w->out_list), row);
    }
    gtk_widget_set_visible(w->out_list_box, w->out_diags.n > 0);

    /* プログラムの出力 */
    gtk_widget_set_visible(w->out_run_box, w->out_run_text != NULL || w->out_running);
    view_set(w->out_run_view, (w->out_run_text && w->out_run_text[0])
                              ? w->out_run_text : tr("out.no_output"));

    view_set(w->out_asm_view, w->out_asm ? w->out_asm : "");
    sb_free(&sb);
}

static void on_out_destroy(GtkWidget *widget, gpointer data)
{
    MainWin *w = (MainWin *)data;

    (void)widget;
    w->out_win = NULL;
}

static GtkWidget *section(const char *title, GtkWidget *content, GtkWidget **box_out)
{
    GtkWidget *box;

    box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_box_append(GTK_BOX(box), ui_label(title, "pane-title"));
    gtk_box_append(GTK_BOX(box), content);
    if (box_out) *box_out = box;
    return box;
}

static void out_create(MainWin *w)
{
    GtkWidget *win;
    GtkWidget *stack;
    GtkWidget *sw;
    GtkWidget *result;
    GtkWidget *outer;
    GtkWidget *s;

    win = gtk_window_new();
    gtk_window_set_transient_for(GTK_WINDOW(win), GTK_WINDOW(w->window));
    gtk_window_set_default_size(GTK_WINDOW(win), 760, 620);
    gtk_window_set_title(GTK_WINDOW(win), tr("out.title"));
    gtk_widget_add_css_class(win, "gps-window");
    g_signal_connect(win, "destroy", G_CALLBACK(on_out_destroy), w);

    stack = gtk_stack_new();
    gtk_stack_set_transition_type(GTK_STACK(stack), GTK_STACK_TRANSITION_TYPE_CROSSFADE);
    sw = gtk_stack_switcher_new();
    gtk_stack_switcher_set_stack(GTK_STACK_SWITCHER(sw), GTK_STACK(stack));
    gtk_widget_set_halign(sw, GTK_ALIGN_CENTER);

    /* 結果のページ */
    result = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_add_css_class(result, "card");
    w->out_status = ui_label("", "out-status");
    gtk_label_set_wrap(GTK_LABEL(w->out_status), TRUE);
    gtk_box_append(GTK_BOX(result), w->out_status);

    w->out_list = gtk_list_box_new();
    gtk_widget_add_css_class(w->out_list, "diag-list");
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(w->out_list), GTK_SELECTION_NONE);
    gtk_list_box_set_activate_on_single_click(GTK_LIST_BOX(w->out_list), TRUE);
    g_signal_connect(w->out_list, "row-activated", G_CALLBACK(on_diag_activated), w);
    s = scrolled(w->out_list, 120);
    gtk_widget_set_vexpand(s, TRUE);
    gtk_box_append(GTK_BOX(result), section(tr("out.problems"), s, &w->out_list_box));
    gtk_widget_set_vexpand(w->out_list_box, TRUE);

    w->out_run_view = mono_view();
    s = scrolled(w->out_run_view, 120);
    gtk_widget_set_vexpand(s, TRUE);
    gtk_box_append(GTK_BOX(result), section(tr("out.program_output"), s, &w->out_run_box));
    gtk_widget_set_vexpand(w->out_run_box, TRUE);

    gtk_stack_add_titled(GTK_STACK(stack), result, "result", tr("out.tab_result"));

    /* アセンブリのページ */
    w->out_asm_view = mono_view();
    gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(w->out_asm_view), GTK_WRAP_NONE);
    s = scrolled(w->out_asm_view, 0);
    gtk_widget_add_css_class(s, "card");
    gtk_stack_add_titled(GTK_STACK(stack), s, "asm", tr("out.tab_asm"));

    outer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_add_css_class(outer, "main-area");
    gtk_box_append(GTK_BOX(outer), sw);
    gtk_widget_set_vexpand(stack, TRUE);
    gtk_box_append(GTK_BOX(outer), stack);
    gtk_window_set_child(GTK_WINDOW(win), outer);
    g_object_set_data(G_OBJECT(win), "stack", stack);
    w->out_win = win;
}

void mw_show_output(MainWin *w, int asm_page)
{
    if (w->out_win == NULL) out_create(w);
    out_update(w);
    if (asm_page) {
        GtkWidget *stack = (GtkWidget *)g_object_get_data(G_OBJECT(w->out_win), "stack");
        gtk_stack_set_visible_child_name(GTK_STACK(stack), "asm");
    }
    gtk_window_present(GTK_WINDOW(w->out_win));
}

/* 「出力を見る」: 今の内容で機械語の一覧を作り直して見せる (ビルドはしない) */
void mw_view_output(MainWin *w)
{
    StrBuf sb;
    DiagList dl;

    if (!w->out_running) {
        sb_init(&sb);
        diag_init(&dl);
        generate_listing(w->project, w->path, &sb, &dl);
        set_text(&w->out_asm, sb.buf);
        copy_diags(&w->out_diags, &dl);
        diag_free(&dl);
        sb_free(&sb);
    }
    mw_show_output(w, w->out_diags.n == 0 && w->out_path == NULL);
}

/* ================================================================
 * 実行
 * ================================================================ */

static void job_free(RunJob *j)
{
    if (j->timer != 0) g_source_remove(j->timer);
    if (j->proc) g_object_unref(j->proc);
    if (j->cancel) g_object_unref(j->cancel);
    g_free(j);
}

static gboolean on_run_timeout(gpointer data)
{
    RunJob *j = (RunJob *)data;

    j->timer = 0;
    j->timed_out = 1;
    g_subprocess_force_exit(j->proc);
    return G_SOURCE_REMOVE;
}

static void on_run_done(GObject *src, GAsyncResult *res, gpointer data)
{
    RunJob *j = (RunJob *)data;
    MainWin *w;
    GBytes *out = NULL;
    GError *err = NULL;
    StrBuf sb;
    gboolean ok;

    ok = g_subprocess_communicate_finish(G_SUBPROCESS(src), res, &out, NULL, &err);
    if (g_cancellable_is_cancelled(j->cancel)) {
        /* ウィンドウが閉じられた */
        if (out) g_bytes_unref(out);
        g_clear_error(&err);
        job_free(j);
        return;
    }
    w = j->w;
    w->run_job = NULL;
    w->out_running = 0;
    sb_init(&sb);
    if (!ok) {
        sb_printf(&sb, tr("out.run_failed"), err ? err->message : "?");
        w->out_run_ok = 0;
    } else {
        gsize n = 0;
        const char *p = out ? (const char *)g_bytes_get_data(out, &n) : NULL;
        StrBuf t;

        sb_init(&t);
        if (p != NULL && n > 0) sb_putn(&t, p, n);
        set_text(&w->out_run_text, t.buf ? t.buf : "");
        sb_free(&t);
        if (j->timed_out) {
            sb_puts(&sb, tr("out.timeout"));
            w->out_run_ok = 0;
        } else if (g_subprocess_get_if_signaled(j->proc)) {
            sb_printf(&sb, tr("out.signal"), g_subprocess_get_term_sig(j->proc));
            w->out_run_ok = 0;
        } else {
            int code = g_subprocess_get_exit_status(j->proc);
            sb_printf(&sb, tr("out.exit"), code);
            w->out_run_ok = 1;
        }
    }
    set_text(&w->out_run_state, sb.buf);
    mw_message(w, sb.buf);
    sb_free(&sb);
    if (out) g_bytes_unref(out);
    g_clear_error(&err);
    job_free(j);
    mw_refresh(w, RF_TITLE);
    mw_show_output(w, 0);
}

static void start_run(MainWin *w, const char *exe)
{
    GSubprocessLauncher *l;
    GSubprocess *proc;
    GError *err = NULL;
    RunJob *j;
    char *dir;
    StrBuf sb;

    l = g_subprocess_launcher_new(G_SUBPROCESS_FLAGS_STDOUT_PIPE |
                                  G_SUBPROCESS_FLAGS_STDERR_MERGE);
    /* キーボード入力は無し (読もうとしてもすぐ終わりになる) */
    g_subprocess_launcher_set_stdin_file_path(l, "/dev/null");
    if (w->path != NULL) {
        dir = g_path_get_dirname(w->path);
        g_subprocess_launcher_set_cwd(l, dir);
        g_free(dir);
    }
    proc = g_subprocess_launcher_spawn(l, &err, exe, NULL);
    g_object_unref(l);
    if (proc == NULL) {
        sb_init(&sb);
        sb_printf(&sb, tr("out.run_failed"), err ? err->message : "?");
        set_text(&w->out_run_state, sb.buf);
        w->out_run_ok = 0;
        sb_free(&sb);
        g_clear_error(&err);
        mw_show_output(w, 0);
        return;
    }
    j = g_new0(RunJob, 1);
    j->w = w;
    j->proc = proc;
    j->cancel = g_cancellable_new();
    j->timer = g_timeout_add_seconds(RUN_TIMEOUT_SEC, on_run_timeout, j);
    w->run_job = j;
    w->out_running = 1;
    set_text(&w->out_run_text, "");
    set_text(&w->out_run_state, NULL);
    g_subprocess_communicate_async(proc, NULL, j->cancel, on_run_done, j);
    mw_message(w, tr("out.running"));
    mw_refresh(w, RF_TITLE);
    mw_show_output(w, 0);
}

/* ================================================================
 * ビルド (保存が済んでから呼ばれる)
 * ================================================================ */

void build_now(MainWin *w, int run)
{
    BuildResult res;
    DiagList dl;
    StrBuf sb;
    int rc;

    if (w->out_running) return;
    diag_init(&dl);
    rc = build_project(w->project, w->path, NULL, &res, &dl);
    copy_diags(&w->out_diags, &dl);
    set_text(&w->out_asm, res.listing);
    set_text(&w->out_path, rc == 0 ? res.out_path : NULL);
    if (rc == 0 && res.out_path2 != NULL) {
        /* .a と .so の両方: 2 つの名前を並べて見せる */
        StrBuf both;
        sb_init(&both);
        sb_printf(&both, "%s, %s", res.out_path2, res.out_path);
        set_text(&w->out_path, both.buf);
        sb_free(&both);
    }
    set_text(&w->out_run_text, NULL);
    set_text(&w->out_run_state, NULL);

    sb_init(&sb);
    if (rc == 0) {
        mw_message(w, tr("msg.built"));
        if (run && w->project->mode == MODE_APP && w->project->output == OUT_EXEC)
            start_run(w, res.out_path);
        else if (w->out_win != NULL) out_update(w);
    } else {
        sb_printf(&sb, tr("msg.build_failed"), dl.n);
        mw_message(w, sb.buf);
        mw_show_output(w, 0);
    }
    sb_free(&sb);
    build_result_free(&res);
    diag_free(&dl);
}

/* ウィンドウが閉じるとき */
void build_cleanup(MainWin *w)
{
    RunJob *j = (RunJob *)w->run_job;

    if (j != NULL) {
        /* 後で on_run_done が呼ばれたら j を片付けるだけにする */
        g_cancellable_cancel(j->cancel);
        g_subprocess_force_exit(j->proc);
        w->run_job = NULL;
    }
    if (w->out_win != NULL) gtk_window_destroy(GTK_WINDOW(w->out_win));
    diag_free(&w->out_diags);
    free(w->out_asm);
    free(w->out_path);
    free(w->out_run_text);
    free(w->out_run_state);
}
