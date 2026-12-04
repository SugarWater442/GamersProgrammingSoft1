/*
 * project.h -- プロジェクト (編集データ) のモデル
 *
 * プロジェクトは次のものを持つ:
 *   - ファイル (モジュール)   … ユーザーが自由に作るグループ。「ファイル」スコープの単位
 *   - 構造体の定義
 *   - データ (変数・定数・文字列・バイト列)
 *   - ルーチン (プログラムチップの並び)
 *   - 外部ルーチンの宣言
 * どれも作成時に識別ID が付き、同一性は名前ではなく識別ID で判定する。
 *
 * 各一覧は「ポインタの可変長配列」なので、追加・削除しても
 * 他の要素へのポインタは変わらない。
 *
 * ゲーマー式普通のプログラミングソフト1号 (Gamer's Programming Soft 1)
 * MIT License
 */
#ifndef GPS_PROJECT_H
#define GPS_PROJECT_H

#include "util.h"
#include "types.h"
#include "chip.h"

/* モード */
#define MODE_APP   0   /* OS内のソフト用 */
#define MODE_OS    1   /* OS開発用 */

/* 出力の種類 (OS内のソフト用のとき) */
#define OUT_EXEC     0   /* 実行ファイル */
#define OUT_STATIC   1   /* スタティックライブラリ (.a) */
#define OUT_SHARED   2   /* 共有ライブラリ (.so) */
#define OUT_BOTH     3   /* .a と .so の両方 */

/* ターゲットCPU */
#define TARGET_X86_64  0
#define TARGET_ARM64   1   /* 将来 (設計のみ) */

/* スコープ */
#define SCOPE_GLOBAL   0
#define SCOPE_FILE     1
#define SCOPE_ROUTINE  2

/* データの種類 */
#define DK_VAR     0   /* 変数 */
#define DK_CONST   1   /* 定数 */
#define DK_STRING  2   /* 文字列 */
#define DK_BYTES   3   /* バイト列 */

/* ルーチン内データの役割 */
#define DROLE_LOCAL   0   /* ローカル一時変数 (Locals) */
#define DROLE_PARAM   1   /* 引数 */
#define DROLE_RETURN  2   /* 戻り値 */

/* 呼び出し規約 (calling conventions) */
#define CC_UNKNOWN   0   /* 不明・未定義 */
#define CC_NONE      1   /* なし (引数・戻り値なし) */
#define CC_SYSV      2   /* LinuxAPI 用: x86-64 System V ABI */
#define CC_SYSCALL   3   /* LinuxAPI 用: システムコール規約 */
#define CC_ORIGINAL  4   /* オリジナル (OS開発用) */
#define CC__COUNT    5

/* 識別ID が何を指しているか */
#define ENT_NONE     0
#define ENT_MODULE   1
#define ENT_STRUCT   2
#define ENT_DATA     3
#define ENT_ROUTINE  4
#define ENT_EXTERN   5
#define ENT_LABEL    6

typedef struct Module {
    char *id;
    char *name;
} Module;

/* 構造体のメンバ / 外部ルーチンの引数 */
typedef struct Member {
    char   *name;
    TypeRef type;
} Member;

typedef struct StructDef {
    char   *id;
    char   *name;
    char   *module_id;   /* 所属ファイル */
    int     scope;       /* SCOPE_GLOBAL / SCOPE_FILE */
    Member *members;
    int     nmembers;
    int     cap;
} StructDef;

typedef struct DataItem {
    char   *id;
    char   *name;
    char   *module_id;   /* 所属ファイル */
    int     scope;       /* SCOPE_* */
    char   *routine_id;  /* SCOPE_ROUTINE のとき所属ルーチン */
    int     role;        /* SCOPE_ROUTINE のとき DROLE_* */
    int     kind;        /* DK_* */
    TypeRef type;
    char   *init;        /* 初期値 (文字列で保持。NULL = 0 で初期化) */
} DataItem;

typedef struct Routine {
    char  *id;
    char  *name;
    char  *module_id;
    int    scope;        /* SCOPE_GLOBAL / SCOPE_FILE */
    int    conv;         /* CC_* */
    char  *uses;         /* 保存するレジスタ (カンマ区切り。NULL = なし) */
    int    bits;         /* コードの大きさ: 16 / 32 / 64 (OS開発用のブートセクタなどは 16) */
    Chip  *chips;        /* プログラムチップの並び */
    int    nchips;
    int    cap;
} Routine;

typedef struct ExtRoutine {
    char   *id;
    char   *name;        /* 表示名 */
    char   *module_id;
    char   *symbol;      /* リンク時のシンボル名 */
    char   *library;     /* ライブラリ名 (例 "libc.so.6") */
    int     conv;        /* CC_* (必ず明示する) */
    int     variadic;    /* 可変長引数なら 1 */
    Member *params;
    int     nparams;
    int     pcap;
    int     has_ret;
    TypeRef ret;
} ExtRoutine;

typedef struct Project {
    char  *name;
    int    mode;          /* MODE_* */
    int    target;        /* TARGET_* */
    char  *next_id;       /* 次に割り当てる識別ID */
    char  *entry_id;      /* プログラムの始まりのルーチン (NULL なら最初のルーチン) */
    int    boot;          /* OS開発用: ブートセクタにする (510 バイトまで埋めて 55 AA を付ける) */
    int    output;        /* OS内のソフト用: OUT_* (OS開発用ではいつも .bin) */

    Module     **modules;  int nmodules;  int cap_modules;
    StructDef  **structs;  int nstructs;  int cap_structs;
    DataItem   **data;     int ndata;     int cap_data;
    Routine    **routines; int nroutines; int cap_routines;
    ExtRoutine **externs;  int nexterns;  int cap_externs;

    int dirty;            /* 変更されていて未保存なら 1 */
} Project;

/* ---- 作成・破棄 ---- */
Project *project_new(const char *name, int mode, int target);
void     project_free(Project *p);

/* 新しい識別ID を割り当てる (返り値は project が持つのではなく呼び出し側が free する) */
char *project_alloc_id(Project *p);

/* ---- 追加 (失敗時は NULL) ---- */
Module     *project_add_module(Project *p, const char *name);
StructDef  *project_add_struct(Project *p, const char *name,
                               const char *module_id, int scope);
DataItem   *project_add_data(Project *p, const char *name,
                             const char *module_id, int scope,
                             const char *routine_id, int kind,
                             const TypeRef *type);
Routine    *project_add_routine(Project *p, const char *name,
                                const char *module_id, int scope, int conv);
ExtRoutine *project_add_extern(Project *p, const char *name,
                               const char *module_id, const char *symbol,
                               const char *library, int conv);

void struct_add_member(StructDef *s, const char *name, const TypeRef *type);
void extern_add_param(ExtRoutine *e, const char *name, const TypeRef *type);

/* ルーチンにプログラムチップを追加する (chip の中身は移される) */
void routine_append_chip(Routine *r, Chip *chip);
/* ラベルチップを末尾に追加し、そのラベルの識別ID を返す (ルーチンが持つ) */
const char *routine_append_label(Project *p, Routine *r);

/* ---- 検索 ---- */
Module     *project_find_module(const Project *p, const char *id);
StructDef  *project_find_struct(const Project *p, const char *id);
DataItem   *project_find_data(const Project *p, const char *id);
Routine    *project_find_routine(const Project *p, const char *id);
ExtRoutine *project_find_extern(const Project *p, const char *id);
/*
 * ルーチンの引数 (role=param のデータ、登録順)。out が NULL なら数だけ返す。
 * 引数・戻り値を使えるのは呼び出し規約が System V / システムコールのルーチンだけ。
 */
int         routine_params(const Project *p, const Routine *r,
                           const DataItem **out, int max);
/* ルーチンの戻り値 (role=return のデータ。無ければ NULL) */
const DataItem *routine_return(const Project *p, const Routine *r);
/* 引数・戻り値を受け渡す呼び出し規約か */
int         routine_takes_args(const Routine *r);
/* 識別ID が何を指しているか (ENT_*) */
int         project_entity_kind(const Project *p, const char *id);

/* ---- 削除 (成功 0、失敗 -1 と理由) ---- */
int project_remove_data(Project *p, const char *id, char *err, int errsize);
int project_remove_routine(Project *p, const char *id, char *err, int errsize);
int project_remove_struct(Project *p, const char *id, char *err, int errsize);
int project_remove_extern(Project *p, const char *id, char *err, int errsize);
int project_remove_module(Project *p, const char *id, char *err, int errsize);

/* データ・構造体・ルーチン・外部ルーチンの所属ファイルを変える */
int project_move_to_module(Project *p, const char *id, const char *module_id,
                           char *err, int errsize);

/* ---- 型の大きさ ---- */
/*
 * 型のバイト数と境界 (アライメント) を求める。
 * 構造体は自然な境界に合わせてメンバを並べる (C の構造体と同じ考え方)。
 * 成功 0、失敗 (存在しない構造体・自分自身を含む構造体など) -1。
 */
int project_type_layout(const Project *p, const TypeRef *t,
                        long *size, long *align, char *err, int errsize);
/* 構造体メンバのオフセット */
int project_member_offset(const Project *p, const StructDef *s, int index,
                          long *offset, char *err, int errsize);

/* ---- 検証 ---- */
/* 問題を out に 1 行ずつ書き、問題の数を返す (0 なら問題なし) */
int project_validate(const Project *p, StrBuf *out);

/* 名前用の文字列 */
const char *scope_keyword(int scope);
int         scope_from_keyword(const char *kw);
const char *data_kind_keyword(int kind);
int         data_kind_from_keyword(const char *kw);
const char *role_keyword(int role);
int         role_from_keyword(const char *kw);
const char *conv_keyword(int conv);
int         conv_from_keyword(const char *kw);
const char *mode_keyword(int mode);
int         mode_from_keyword(const char *kw);
const char *target_keyword(int target);
int         target_from_keyword(const char *kw);

#endif
