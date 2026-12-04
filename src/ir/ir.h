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
} IrOperand;

typedef struct IrInsn {
    int       op;           /* OpCode */
    int       cond;         /* CondCode */
    IrOperand opr[CHIP_MAX_OPERANDS];
    int       line;         /* 元の行番号 (0 から) */
} IrInsn;

typedef struct IrFunc {
    char   *sym;
    char   *name;
    char   *routine_id;
    int     conv;
    IrInsn *insns;
    int     n;
} IrFunc;

typedef struct IrData {
    char          *sym;
    char          *name;
    char          *id;
    int            section;  /* IRS_* */
    long           size;
    long           align;
    unsigned char *bytes;    /* size バイト (IRS_BSS なら NULL) */
} IrData;

typedef struct IrProgram {
    int      mode;           /* MODE_* */
    int      target;         /* TARGET_* */
    char    *name;
    IrData  *data;
    int      ndata;
    IrFunc  *funcs;
    int      nfuncs;
    char    *entry_sym;      /* 始まりのルーチンの記号名 */
} IrProgram;

/*
 * プロジェクトから中間表現を作る。問題は diags に足す。
 * 問題が 1 つも無ければ 0、あれば -1 (prog は途中まで作られているので ir_free すること)。
 */
int  ir_build(const Project *p, IrProgram *prog, DiagList *diags);
void ir_free(IrProgram *prog);

#endif
