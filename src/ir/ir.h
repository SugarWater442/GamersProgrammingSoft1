/*
 * ir.h -- 中間表現 (CPU に依存しない形)
 *
 * プロジェクト (編集データ) を、コード生成しやすい形に直したもの。
 *   - データ:   記号名 (d_<識別ID>)、置き場所 (data / rodata / bss)、大きさ、初期値のバイト列
 *   - ルーチン: 記号名 (r_<識別ID>)、命令の並び (オペランドは記号名・大きさ付き)
 * 名前 (日本語可) は記号名に使わず、コメントとして残すだけにする。
 *
 * CPU ごとのバックエンド (src/backend/<cpu>/) はこれを受け取って機械語やアセンブリにする。
 *
 * ゲーマー式普通のプログラミングソフト1号 (Gamer's Programming Soft 1)
 * MIT License
 */
#ifndef GPS_IR_H
#define GPS_IR_H

#include "../core/project.h"
#include "diag.h"

/* データの置き場所 */
#define IRS_DATA    0   /* 初期値あり・書き換え可 */
#define IRS_RODATA  1   /* 定数 */
#define IRS_BSS     2   /* 初期値なし (0) */

/* オペランドの種類 */
#define IRO_NONE    0
#define IRO_MEM     1   /* データ (メモリ) */
#define IRO_IMM     2   /* 即値 */
#define IRO_REG     3   /* レジスタ (CPU 依存の名前) */
#define IRO_LABEL   4   /* ルーチン内のラベル */
#define IRO_FUNC    5   /* ルーチン */
#define IRO_EXTERN  6   /* 外部ルーチン */
#define IRO_TEXT    7   /* 文字列 */

typedef struct IrOperand {
    int        kind;        /* IRO_* */
    char      *sym;         /* 記号名 (MEM / LABEL / FUNC / EXTERN) */
    char      *name;        /* 表示名 (コメント用) */
    int        bits;        /* MEM: 8/16/32/64 (配列・構造体は 0) */
    int        is_signed;
    int        aggregate;   /* MEM: 配列・構造体なら 1 */
    int        is_const;    /* MEM: 定数なら 1 */
    long long  imm;
    char      *text;        /* REG: レジスタ名 / TEXT: 文字列 */
    int        frame;       /* MEM: スタックフレームの中 (ローカル・引数・戻り値) なら 1 */
    long       frame_off;   /* MEM: frame のとき、フレームの土台 (rbp) からの位置 */
} IrOperand;

/* 呼び出し (call_routine / call_extern) の情報 */
typedef struct IrCall {
    IrOperand *args;        /* 引数 (data / imm / reg) */
    int        nargs;
    int        conv;        /* 呼ばれる側の呼び出し規約 (CC_*) */
    int        variadic;    /* 可変長引数なら 1 */
    int        ret_bits;    /* 戻り値の大きさ (0 = 戻り値なし) */
    int        ret_signed;
    int        is_static;   /* 外部ルーチンがスタティックライブラリ (.a) にあるなら 1 */
} IrCall;

typedef struct IrInsn {
    int       op;           /* OpCode */
    int       cond;         /* CondCode */
    IrOperand opr[CHIP_MAX_OPERANDS];
    IrCall    call;         /* OP_CALL_ROUTINE / OP_CALL_EXTERN のとき */
    int       line;         /* 元の行番号 (0 から) */
} IrInsn;

/* スタックフレームに置くデータ (ローカル・引数・戻り値) */
typedef struct IrFrameItem {
    char          *id;
    char          *name;
    int            role;     /* DROLE_* */
    int            param;    /* 引数なら何番目か (0 から)、それ以外は -1 */
    long           off;      /* 土台 (rbp) からの位置 */
    long           size;
    int            bits;     /* 整数なら 8/16/32/64、配列・構造体は 0 */
    int            is_signed;
    unsigned char *init;     /* 初期値 (NULL なら 0) */
} IrFrameItem;

typedef struct IrFunc {
    char   *sym;
    char   *name;
    char   *routine_id;
    int     conv;
    int     bits;         /* コードの大きさ (16 / 32 / 64) */
    IrInsn *insns;
    int     n;
    /* 入口と出口 */
    int          has_frame;   /* スタックフレームを作るなら 1 */
    long         frame_size;  /* 土台より下に取る大きさ (8 の倍数) */
    IrFrameItem *items;
    int          nitems;
    int          nparams;
    int          ret_item;    /* 戻り値の items の番号 (-1 = なし) */
    char       **uses;        /* 保存するレジスタの名前 */
    int          nuses;
    char        *export_name; /* ライブラリで外に見せる名前 (NULL = 見せない) */
} IrFunc;

typedef struct IrData {
    char          *sym;
    char          *name;
    char          *id;
    int            section;  /* IRS_* */
    long           size;
    long           align;
    unsigned char *bytes;    /* size バイト (IRS_BSS なら NULL) */
    char          *export_name; /* ライブラリで外に見せる名前 (NULL = 見せない) */
} IrData;

/* 外部ルーチン (共有ライブラリの関数) */
typedef struct IrImport {
    char *symbol;
    char *library;
} IrImport;

typedef struct IrProgram {
    int      mode;           /* MODE_* */
    int      target;         /* TARGET_* */
    char    *name;
    IrData  *data;
    int      ndata;
    IrFunc  *funcs;
    int      nfuncs;
    char    *entry_sym;      /* 始まりのルーチンの記号名 */
    IrImport *imports;
    int      nimports;
    int      boot;           /* ブートセクタにする */
    int      output;         /* OUT_* (OS開発用ではいつも OUT_EXEC) */
    char   **statics;        /* 静的リンクするライブラリ (.a) のパス (プロジェクトに書いたまま) */
    int      nstatics;
} IrProgram;

/* レジスタで渡す引数の数 (System V / システムコール規約。7 個目からはスタック) */
#define IR_REG_PARAMS 6

/*
 * プロジェクトから中間表現を作る。問題は diags に足す。
 * 問題が 1 つも無ければ 0、あれば -1 (prog は途中まで作られているので ir_free すること)。
 */
int  ir_build(const Project *p, IrProgram *prog, DiagList *diags);
/* 動的リンクする関数を足す (同じ名前があれば足さない)。番号を返す */
int  ir_add_import(IrProgram *prog, const char *symbol, const char *library);
/* ライブラリの名前がスタティックライブラリ (.a) なら 1 */
int  ir_is_static_lib(const char *library);
/* ライブラリで外に見せる名前に使えるなら 1 (空白・制御文字なし、空でない) */
int  ir_symbol_ok(const char *name);
void ir_free(IrProgram *prog);

#endif
