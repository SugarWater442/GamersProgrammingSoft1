/*
 * edit.h -- ルーチンの行の編集 (挿入・削除・移動・貼り付け)、名前の検索、行ごとのチェック
 *
 * ゲーマー式普通のプログラミングソフト1号 (Gamer's Programming Soft 1)
 * MIT License
 */
#ifndef GPS_EDIT_H
#define GPS_EDIT_H

#include "project.h"

/* ================================================================
 * 行の編集
 * index は 0 から。「行間」は 0 (先頭の前) 〜 nchips (末尾の後)。
 * ================================================================ */

/* gap 番目の行間に chip を入れる (chip の中身は移される) */
void routine_insert_chip(Routine *r, int gap, Chip *chip);

/* start から count 行を消す */
void routine_delete_chips(Routine *r, int start, int count);

/*
 * start から count 行を、gap 番目の行間へ動かす (gap は動かす前の番号)。
 * 動かした後の先頭の行番号を返す。動かせないとき (行間が範囲の内側) は -1。
 */
int routine_move_chips(Routine *r, int start, int count, int gap);

/* start から count 行の複製を作る (返り値は free_chip_array で解放) */
Chip *routine_copy_chips(const Routine *r, int start, int count);
void  free_chip_array(Chip *chips, int count);

/*
 * chips (count 行) の複製を gap 番目の行間へ入れる。
 * 中にあるラベルには新しい識別ID を付け、そのラベルへのジャンプも付け替える。
 */
void routine_paste_chips(Project *p, Routine *r, int gap,
                         const Chip *chips, int count);

/* 新しいラベルのチップを作る (識別ID はプロジェクトから割り当てる) */
void chip_make_label(Project *p, Chip *c, const char *name);

/* ラベルの表示名 (名前が無ければ NULL) と、それを持つルーチン */
const char *project_label_name(const Project *p, const char *label_id,
                               const Routine **owner);

/* ================================================================
 * 名前の検索 (インクリメンタル検索用)
 * ================================================================ */

/* 検索の対象 (ビットの組み合わせ) */
#define SK_DATA     0x01
#define SK_ROUTINE  0x02
#define SK_EXTERN   0x04
#define SK_LABEL    0x08
#define SK_STRUCT   0x10
#define SK_MODULE   0x20

typedef struct SearchHit {
    int         ent;     /* ENT_* */
    const char *id;      /* プロジェクトの中の文字列を指す */
    const char *name;
    int         rank;    /* 0: 名前の前方一致 1: ID の前方一致 2: 名前の部分一致 */
} SearchHit;

/*
 * query で名前 (または識別ID) を検索する。
 *   - 前方一致を先に、部分一致を後に並べる。英字の大文字・小文字は区別しない。
 *   - query が空なら全部。
 *   - ctx が NULL でなければ、そのルーチンから見えるものだけにする
 *     (ラベルはそのルーチンの中のものだけ)。
 * 見つかった数を返す。*hits は free で解放する。
 */
int project_search(const Project *p, const char *query, int kinds,
                   const Routine *ctx, SearchHit **hits);

/* 名前の検索で使う一致判定 (0: 前方一致 1: 部分一致 -1: 一致しない) */
int name_match(const char *name, const char *query);

/* ================================================================
 * 行ごとのチェック
 * ================================================================ */

#define CHK_OK                   0
#define CHK_UNKNOWN_OP           1
#define CHK_MISSING_OPERAND      2   /* arg = オペランド番号 */
#define CHK_BAD_OPERAND_KIND     3   /* arg = オペランド番号 */
#define CHK_NO_COND              4
#define CHK_DATA_NOT_FOUND       5   /* id */
#define CHK_DATA_OUT_OF_SCOPE    6   /* id */
#define CHK_LABEL_NOT_HERE       7   /* id */
#define CHK_ROUTINE_NOT_FOUND    8   /* id */
#define CHK_ROUTINE_OUT_OF_SCOPE 9   /* id */
#define CHK_EXTERN_NOT_FOUND     10  /* id */
#define CHK_BAD_REGISTER         11  /* id = レジスタ名 */
#define CHK_ARG_COUNT            12  /* arg = 必要な引数の数 */
#define CHK_NO_RETURN            13  /* 戻り値を返さないものから受け取ろうとした */
#define CHK_BAD_ARG              14  /* arg = 引数の番号 */
#define CHK__COUNT               15

typedef struct ChipCheck {
    int         code;    /* CHK_* */
    int         arg;     /* オペランド番号 (0 から) */
    const char *id;      /* 問題の識別ID など */
} ChipCheck;

/* r の index 行目を調べる。問題が無ければ code = CHK_OK */
void project_check_chip(const Project *p, const Routine *r, int index,
                        ChipCheck *out);

/* チェック結果の英語の説明 (project_validate 用) */
void chip_check_describe(const ChipCheck *c, StrBuf *out);

/* データ・ルーチンがルーチン r の中から見えるか */
int project_data_visible(const DataItem *d, const Routine *r);
int project_routine_visible(const Routine *callee, const Routine *r);

#endif
