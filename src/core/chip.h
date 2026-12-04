/*
 * chip.h -- プログラムチップ (プログラム 1 行分のデータ)
 *
 * プログラムチップは「命令の種類 + オペランド (最大 3 個)」の構造体で持ち、
 * テキストの再解析はしない。
 * 編集画面 (段階 3) とコード生成 (段階 4) はこの定義を使う。
 *
 * ゲーマー式普通のプログラミングソフト1号 (Gamer's Programming Soft 1)
 * MIT License
 */
#ifndef GPS_CHIP_H
#define GPS_CHIP_H

/* ---- 命令の種類 ---- */
typedef enum OpCode {
    OP_COMMENT = 0,     /* コメント (コード生成なし) */
    OP_LABEL,           /* ラベル */
    OP_COPY,            /* コピー */
    OP_ADD,             /* 加算 */
    OP_SUB,             /* 減算 */
    OP_MUL_S,           /* 乗算 (符号あり) */
    OP_MUL_U,           /* 乗算 (符号なし) */
    OP_DIV_S,           /* 除算 (符号あり) */
    OP_DIV_U,           /* 除算 (符号なし) */
    OP_MOD_S,           /* 割った余り (符号あり) */
    OP_MOD_U,           /* 割った余り (符号なし) */
    OP_NEG,             /* 符号反転 */
    OP_SHL,             /* 左シフト */
    OP_SHR,             /* 右シフト */
    OP_SAR,             /* 算術右シフト */
    OP_ROL,             /* 左ローテート */
    OP_ROR,             /* 右ローテート */
    OP_AND,             /* AND 演算 */
    OP_OR,              /* OR 演算 */
    OP_XOR,             /* XOR 演算 */
    OP_NOT,             /* NOT */
    OP_BT,              /* ビットテスト */
    OP_BTS,             /* ビットセット */
    OP_BTR,             /* ビットクリア */
    OP_SEXT,            /* 符号拡張 */
    OP_ZEXT,            /* ゼロ拡張 */
    OP_XCHG,            /* 交換 */
    OP_ADDR,            /* アドレス取得 */
    OP_LOAD_IND,        /* 間接読み込み */
    OP_STORE_IND,       /* 間接書き込み */
    OP_CMP,             /* 比較 */
    OP_JCC,             /* 条件ジャンプ */
    OP_JMP,             /* ジャンプ */
    OP_CALL,            /* コール (ラベル・アドレス) */
    OP_RET,             /* リターン */
    OP_PUSH,            /* プッシュ */
    OP_POP,             /* ポップ */
    OP_CALL_ROUTINE,    /* ルーチン呼び出し */
    OP_CALL_EXTERN,     /* 外部ルーチン呼び出し */
    OP_SYSCALL,         /* システムコール */
    OP_NOP,             /* 何もしない */
    OP_EMIT_BYTES,      /* データ埋め込み (生バイト) */
    OP_ORG,             /* 位置指定 (ORG) */
    OP_ALIGN,           /* 位置合わせ (ALIGN) */
    OP_INT,             /* 割り込み (INT) */
    OP_CLI,
    OP_STI,
    OP_HLT,
    OP_IN,
    OP_OUT,
    OP__COUNT
} OpCode;

/* 命令の性質 (ビットの組み合わせ) */
#define OPF_CPU_DEP   0x01   /* CPU 依存の命令 */
#define OPF_OS_DEV    0x02   /* 主に OS開発用モードで使う */
#define OPF_APP       0x04   /* 主に OS内のソフト用モードで使う */
#define OPF_CALL      0x08   /* 引数の並び (args) と戻り値の受け取り先 (opr[1]) を持つ */

typedef struct OpInfo {
    OpCode      op;
    const char *keyword;     /* 保存ファイル用の名前 (英小文字) */
    int         noperands;   /* オペランドの数 */
    int         flags;       /* OPF_* */
    int         kinds[3];    /* 各オペランドに使える種類 (OPK_BIT の組み合わせ) */
} OpInfo;

const OpInfo *op_info(OpCode op);
/* 保存用の名前から探す。無ければ -1 */
int op_from_keyword(const char *kw);

/* ---- 条件ジャンプの条件 ---- */
typedef enum CondCode {
    COND_NONE = 0,
    COND_EQ,  COND_NE,
    COND_LT_S, COND_LE_S, COND_GT_S, COND_GE_S,
    COND_LT_U, COND_LE_U, COND_GT_U, COND_GE_U,
    COND__COUNT
} CondCode;

const char *cond_keyword(int cond);
int cond_from_keyword(const char *kw);  /* 無ければ -1 */

/* ---- オペランド ---- */
typedef enum OperandKind {
    OPK_NONE = 0,
    OPK_DATA,       /* データ参照 (ref = 識別ID) */
    OPK_IMM,        /* 即値 (imm) */
    OPK_REG,        /* レジスタ (text = レジスタ名) */
    OPK_LABEL,      /* ラベル参照 (ref = ラベルの識別ID) */
    OPK_ROUTINE,    /* ルーチン参照 (ref) */
    OPK_EXTERN,     /* 外部ルーチン参照 (ref) */
    OPK_TEXT,       /* 文字列 (コメント・生バイトなど) */
    OPK__COUNT
} OperandKind;

#define CHIP_MAX_OPERANDS 3
#define CHIP_MAX_ARGS     32   /* 呼び出しの引数の最大数 */

/* オペランドの種類をビットにしたもの (OpInfo.kinds 用) */
#define OPK_BIT(k)  (1 << (k))

/*
 * ラベルのチップは opr[0] にラベル自身の識別ID (OPK_LABEL)、
 * opr[1] にラベルの名前 (OPK_TEXT、無くてもよい) を持つ。
 *
 * 呼び出しのチップ (OPF_CALL: ルーチン呼び出し・外部ルーチン呼び出し) は
 *   opr[0] = 呼ぶもの、opr[1] = 戻り値の受け取り先 (無くてもよい)、
 *   args   = 引数の並び (データ・即値・レジスタ。配列・構造体のデータはアドレスを渡す)
 * を持つ。
 */

typedef struct Operand {
    int        kind;   /* OperandKind */
    char      *ref;    /* 識別ID (OPK_DATA / LABEL / ROUTINE / EXTERN) */
    long long  imm;    /* 即値 (OPK_IMM) */
    char      *text;   /* OPK_REG / OPK_TEXT */
} Operand;

typedef struct Chip {
    int     op;                          /* OpCode */
    int     cond;                        /* CondCode (OP_JCC のとき) */
    Operand opr[CHIP_MAX_OPERANDS];
    Operand *args;                       /* 引数 (OPF_CALL のとき。NULL 可) */
    int      nargs;
} Chip;

/* x86-64 のレジスタ名 (NULL で終わる) */
extern const char *const x86_64_registers[];
int is_x86_64_register(const char *name);

void chip_init(Chip *c, int op);
void chip_free(Chip *c);
void chip_copy(Chip *dst, const Chip *src);

/* 引数を末尾に足す (o の中身は写す) / index 番目を取り除く */
void chip_add_arg(Chip *c, const Operand *o);
void chip_remove_arg(Chip *c, int index);
/* 2 つのオペランドを写す (dst の古い中身は捨てる) */
void operand_copy(Operand *dst, const Operand *src);

void operand_clear(Operand *o);
void operand_set_ref(Operand *o, int kind, const char *id);
void operand_set_imm(Operand *o, long long v);
void operand_set_text(Operand *o, int kind, const char *text);

#endif
