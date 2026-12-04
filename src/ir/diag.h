/*
 * diag.h -- ビルドのときの問題の知らせ (診断)
 *
 * 文章ではなく「番号 + 引数」で持ち、画面で翻訳して出す
 * (data/locale の「diag.<番号>」)。
 *
 * ゲーマー式普通のプログラミングソフト1号 (Gamer's Programming Soft 1)
 * MIT License
 */
#ifndef GPS_DIAG_H
#define GPS_DIAG_H

#include "../core/util.h"

#define DG_CHECK            1   /* 行のチェック (sub = CHK_*, arg = 識別ID, opr) */
#define DG_NO_ROUTINE       2   /* ルーチンが 1 つもない */
#define DG_AGGREGATE        3   /* 配列・構造体のデータを直接使った (arg = 名前) */
#define DG_SIZE_MISMATCH    4   /* サイズが合わない (arg = "32/64" など) */
#define DG_IMM_TOO_BIG      5   /* 即値が大きすぎる (arg = 値) */
#define DG_NEED_64BIT       6   /* 64bit (アドレス) が必要 (arg = 名前) */
#define DG_WRITE_CONST      7   /* 定数に書き込もうとした (arg = 名前) */
#define DG_WRITE_IMM        8   /* 書き込み先が数値 */
#define DG_NOT_YET          9   /* この版ではまだ使えない命令 (arg = 命令名) */
#define DG_BAD_INIT         10  /* 初期値が読めない (arg = 名前) */
#define DG_INIT_TOO_LONG    11  /* 初期値が長すぎる (arg = 名前) */
#define DG_BAD_BYTES        12  /* バイト列が読めない (arg = 文字列) */
#define DG_NOT_IN_APP       13  /* OS内のソフト用では使えない (arg = 命令名) */
#define DG_TOO_FAR          14  /* 相対アドレスが届かない (プログラムが大きすぎる) */
#define DG_BAD_PARAM        15  /* 引数・戻り値に配列・構造体を使った (arg = 名前) */
#define DG_IO               16  /* ファイルを書けない (arg = パス) */
#define DG_NEED_SAVE        17  /* 先に保存が必要 */
#define DG_BAD_REG_USE      18  /* そのレジスタはここでは使えない (arg = レジスタ名) */
#define DG_NEED_CONV        19  /* 引数・戻り値があるのに呼び出し規約が System V でない (arg = ルーチン名) */
#define DG_EXTERN_IN_OS     20  /* OS開発用で外部ルーチンを呼んだ */
#define DG_EXTERN_CONV      21  /* 外部ルーチンの呼び出し規約が System V でない (arg = 名前) */
#define DG_BAD_USES         22  /* Uses に書けないレジスタ (arg = レジスタ名) */
#define DG_NO_SYMBOL        23  /* 外部ルーチンのシンボル名・ライブラリ名が空 (arg = 名前) */
#define DG_NOT_IN_BITS      24  /* 16/32 ビットのコードでは使えない命令 (arg = 命令名) */
#define DG_REG_64ONLY       25  /* 64 ビットのコードでしか使えないレジスタ (arg = レジスタ名) */
#define DG_NEED_REG         26  /* 16/32 ビット: この組み合わせは書けない。レジスタを使う (arg = 命令名) */
#define DG_BITS_IN_APP      27  /* OS内のソフト用なのに 64 ビットでないルーチン (arg = ルーチン名) */
#define DG_BAD_POINTER      28  /* 16 ビット: アドレスに使えないレジスタ (arg = レジスタ名) */
#define DG_FRAME_BITS       29  /* 16/32 ビットのルーチンでスタックフレームが要る (arg = ルーチン名) */
#define DG_BOOT_TOO_BIG     30  /* ブートセクタに入りきらない (arg = バイト数) */
#define DG_BAD_EXPORT       31  /* ライブラリで外に見せる名前に使えない (arg = 名前) */
#define DG_DUP_EXPORT       32  /* 外に見せる名前が重なっている (arg = 名前) */
#define DG_LIB_OPEN         33  /* ライブラリを読めない (arg = パス) */
#define DG_LIB_FORMAT       34  /* このソフトで作ったライブラリではない・壊れている (arg = パス) */
#define DG_UNDEF_SYMBOL     35  /* どのライブラリにも無い記号 (arg = 名前) */
#define DG_DUP_SYMBOL       36  /* 2 つのライブラリに同じ記号 (arg = 名前) */
#define DG__COUNT           37

typedef struct Diag {
    int   code;        /* DG_* */
    int   sub;         /* DG_CHECK のとき CHK_* */
    int   opr;         /* オペランド番号 (0 から) */
    char *routine_id;  /* どのルーチンか (NULL 可) */
    int   line;        /* 何行目か (0 から、-1 = 行に関係しない) */
    char *arg;         /* 引数 */
    char *detail;      /* 詳しい出力 (ツールのエラーなど) */
} Diag;

typedef struct DiagList {
    Diag *items;
    int   n;
    int   cap;
} DiagList;

void diag_init(DiagList *l);
void diag_free(DiagList *l);
void diag_add(DiagList *l, int code, const char *routine_id, int line,
              const char *arg);
/* 最後に足した診断 (sub・opr・detail を書き足すため) */
Diag *diag_last(DiagList *l);

/* 英語の短い説明 (テストやコマンドライン用) */
void diag_describe(const Diag *d, StrBuf *out);

#endif
