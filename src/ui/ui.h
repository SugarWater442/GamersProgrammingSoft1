/*
 * ui.h -- 画面の各部分で共有するもの
 *
 * メインウィンドウの状態は MainWin 1 つにまとめ、各部分 (editor.c、panel.c、
 * picker.c) はこれを受け取って動く。
 *
 * 大事な約束:
 *   プロジェクトは Undo/Redo のたびに作り直されるので、データやルーチンへの
 *   ポインタを持ち続けてはいけない。覚えておくのは識別ID (文字列) だけにする。
 *
 * ゲーマー式普通のプログラミングソフト1号 (Gamer's Programming Soft 1)
 * MIT License
 */
#ifndef GPS_UI_H
#define GPS_UI_H

#include <gtk/gtk.h>
#include "../core/project.h"
#include "../ir/diag.h"

/* 編集画面で何を選んでいるか */
#define SEL_NONE  0
#define SEL_ROW   1   /* 行 (sel_start 〜 sel_end) */
#define SEL_GAP   2   /* 行間 (sel_gap) */

/* 作り直す部分 (ビットの組み合わせ) */
#define RF_LIST    0x01   /* 左の一覧 */
#define RF_EDITOR  0x02   /* 編集画面の行 */
#define RF_PANEL   0x04   /* 下のパネル */
#define RF_TITLE   0x08   /* タイトル・状態表示 */
#define RF_ALL     0x0f

/* Undo/Redo 用のスナップショット (プロジェクトを文字列にしたもの) の積み重ね */
typedef struct History {
    char **items;
    int    n;
    int    cap;
} History;

typedef struct MainWin {
    GtkApplication *app;
    GtkWidget *window;
    GtkWidget *title;
    GtkWidget *lang_drop;
    GtkWidget *btn_new;
    GtkWidget *btn_open;
    GtkWidget *btn_save;
    GtkWidget *btn_save_as;
    GtkWidget *btn_undo;
    GtkWidget *btn_redo;
    GtkWidget *btn_build;
    GtkWidget *btn_run;
    GtkWidget *btn_output;
    GtkWidget *add_menu;        /* 「＋」ボタン */
    GtkWidget *add_popover_box;
    GtkWidget *sidebar_title;
    GtkWidget *list;

    GtkWidget *editor_title;
    GtkWidget *editor_scroll;
    GtkWidget *editor_box;      /* 行と行間を縦に並べる箱 */
    GtkWidget **row_widgets;    /* 行 (nrows 個) */
    GtkWidget **gap_widgets;    /* 行間 (nrows + 1 個) */
    int        nrows;
    int        cap_rows;
    int        cap_gaps;

    GtkWidget *panel_title;
    GtkWidget *panel_box;       /* 下のパネルの中身 (作り直す) */
    GtkWidget *status;

    Project   *project;
    char      *path;            /* 保存先 (新規なら NULL) */
    char      *saved_text;      /* 最後に保存・読み込みしたときの内容 (変更の検出用) */
    char      *selected_id;     /* 左の一覧で選んでいるもの */
    char      *routine_id;      /* 編集画面に出しているルーチン */

    int        sel_kind;        /* SEL_* */
    int        sel_start;
    int        sel_end;
    int        sel_gap;

    History    undo;
    History    redo;

    Chip      *clip;            /* コピーした行 */
    int        nclip;

    /* ビルドの結果 (buildwin.c) */
    GtkWidget *out_win;         /* 「出力を見る」ウィンドウ (無ければ NULL) */
    GtkWidget *out_status;
    GtkWidget *out_list;
    GtkWidget *out_list_box;
    GtkWidget *out_run_view;
    GtkWidget *out_run_box;
    GtkWidget *out_asm_view;
    DiagList   out_diags;
    char      *out_asm;         /* 機械語の一覧 */
    char      *out_path;        /* できた実行ファイル */
    char      *out_run_text;    /* プログラムの出力 */
    char      *out_run_state;   /* 「終了コード 0」など */
    int        out_run_ok;
    int        out_running;     /* プログラムを実行中 */
    void      *run_job;

    int        refreshing;      /* 作り直し中は選択の通知を無視する */
    guint      panel_idle;      /* パネルの作り直し待ち */
} MainWin;

/* ---- mainwin.c ---- */
/* 変更の直前に呼ぶ (Undo 用に今の状態を覚える) */
void mw_begin_change(MainWin *w);
/* mw_begin_change の後で、結局何も変えなかったときに呼ぶ */
void mw_cancel_change(MainWin *w);
/* 画面を作り直す */
void mw_refresh(MainWin *w, int flags);
/* 編集中のルーチン (無ければ NULL) */
Routine *mw_routine(MainWin *w);
/* 編集画面にルーチンを出す */
void mw_open_routine(MainWin *w, const char *routine_id);
/* 左の一覧で選ぶ (NULL で選択なし) */
void mw_select_item(MainWin *w, const char *id);
/* 状態表示に一言出す */
void mw_message(MainWin *w, const char *text);

void mw_undo(MainWin *w);
void mw_redo(MainWin *w);
void mw_copy(MainWin *w);
void mw_cut(MainWin *w);
void mw_paste(MainWin *w);
void mw_delete(MainWin *w);

/* ---- editor.c ---- */
GtkWidget *editor_create(MainWin *w);
void editor_rebuild(MainWin *w);
void editor_update_selection(MainWin *w);
void editor_select_row(MainWin *w, int row, int extend);
void editor_select_gap(MainWin *w, int gap);
void editor_clear_selection(MainWin *w);

/* ---- panel.c ---- */
void panel_rebuild(MainWin *w);

/* ---- buildwin.c ---- */
/* ビルドする (保存は済んでいること)。run なら続けて実行する */
void build_now(MainWin *w, int run);
/* 「出力を見る」: アセンブリを作り直してウィンドウを出す */
void mw_view_output(MainWin *w);
/* 出力ウィンドウを出す (asm_page ならアセンブリのページ) */
void mw_show_output(MainWin *w, int asm_page);
/* 閉じるときの片付け */
void build_cleanup(MainWin *w);

/* ---- picker.c ---- */
typedef struct PickItem {
    char      *title;     /* 表示する名前 */
    char      *note;      /* 右に小さく出す説明 (種類・スコープなど) */
    char      *id;        /* 識別ID・レジスタ名・命令名など */
    int        kind;      /* 呼び出し側が決める種類 */
    long long  value;     /* 数値 (即値・命令番号など) */
} PickItem;

typedef struct PickList {
    PickItem *items;
    int       n;
    int       cap;
} PickList;

void picklist_add(PickList *l, const char *title, const char *note,
                  const char *id, int kind, long long value);

/* query に合う候補を l に入れる */
typedef void (*PickFill)(MainWin *w, void *ctx, const char *query, PickList *l);
/* 候補が選ばれたとき */
typedef void (*PickChosen)(MainWin *w, void *ctx, const PickItem *item);

/*
 * anchor の下に検索付きの一覧を出す。文字を打つと絞り込まれる。
 * ctx は picker が g_free で解放する (NULL 可)。
 */
void picker_popup(MainWin *w, GtkWidget *anchor, const char *placeholder,
                  PickFill fill, PickChosen chosen, void *ctx);

/* ---- 小物 ---- */
GtkWidget *ui_label(const char *text, const char *css_class);

#endif
