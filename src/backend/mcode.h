/*
 * mcode.h -- バックエンドが作る機械語の入れ物 (CPU に依存しない)
 *
 * バックエンド (src/backend/<cpu>/) はプログラムチップの中間表現から
 * 機械語のバイト列を直接作り、ここに入れる。外部のアセンブラやリンカは使わない。
 *
 *   セクション  … text (命令)、rodata (定数)、data (初期値あり)、bss (初期値なし)
 *   再配置      … 「text の何バイト目に、どこかの場所への相対アドレス (32bit) を書く」
 *                 という約束。置き場所 (アドレス) が決まってから出力側 (src/output) が書き込む。
 *   一覧        … 「出力を見る」で見せる、アドレス・バイト列・命令の文字の一覧
 *
 * ゲーマー式普通のプログラミングソフト1号 (Gamer's Programming Soft 1)
 * MIT License
 */
#ifndef GPS_MCODE_H
#define GPS_MCODE_H

#include "../core/util.h"

#define SEC_TEXT    0
#define SEC_RODATA  1
#define SEC_DATA    2
#define SEC_BSS     3
#define SEC__COUNT  4

typedef struct MSection {
    unsigned char *bytes;   /* bss は NULL (大きさだけ) */
    long           size;
    long           cap;
    long           align;   /* セクションの先頭の境界 */
} MSection;

/*
 * 再配置の種類
 *   MR_REL32 / MR_REL16 … text の at から 4 / 2 バイトに「(sec の off の番地) - (text の next の番地)」
 *   MR_ABS32 / MR_ABS16 … text の at から 4 / 2 バイトに「sec の off の番地」そのもの (16/32 ビットのコード用)
 */
#define MR_REL32  0
#define MR_REL16  1
#define MR_ABS32  2
#define MR_ABS16  3

typedef struct MReloc {
    long  at;
    long  next;
    int   sec;
    long  off;
    int   kind;   /* MR_* */
    char *sym;    /* NULL でなければ、まだ場所の決まらない外の記号 (スタティックライブラリの関数)。
                     リンクで sec / off が決まったら NULL に戻す */
} MReloc;

/* 一覧の 1 行 (len = 0 ならコメントや見出しだけの行) */
typedef struct MLine {
    int   sec;
    long  off;
    long  len;
    char *text;
} MLine;

/* 共有ライブラリから借りる関数 (動的リンク)。got = data の中の 8 バイトの置き場所 */
typedef struct MImport {
    char *symbol;
    char *library;
    long  got;
} MImport;

/* ライブラリとして外から使えるようにする記号 (グローバルなルーチン・データ) */
typedef struct MExport {
    char *name;
    int   sec;
    long  off;
    long  size;
    int   is_func;
} MExport;

typedef struct MCode {
    MSection  sec[SEC__COUNT];
    MReloc   *relocs;
    int       nrelocs;
    int       cap_relocs;
    MLine    *lines;
    int       nlines;
    int       cap_lines;
    long      entry;        /* プログラムの始まり (text の中の位置) */
    long      org;          /* OS開発用: 読み込まれる番地 (ORG) */
    int       bits;         /* 64 (将来 16 / 32 も) */
    int       boot;         /* OS開発用: ブートセクタ (510 バイトまで埋めて 55 AA) */
    MImport  *imports;      /* 動的リンクする関数 (0 個なら静的な実行ファイル) */
    int       nimports;
    MExport  *exports;      /* ライブラリにするとき外に見せる記号 */
    int       nexports;
} MCode;

void mcode_init(MCode *m);
void mcode_free(MCode *m);

/* セクションの末尾にバイトを足す (bss は大きさだけ増やす) */
void mcode_put(MCode *m, int sec, const unsigned char *b, long n);
/* セクションの大きさを align の倍数にそろえる (text は fill で埋める) */
void mcode_align(MCode *m, int sec, long align, unsigned char fill);

void mcode_reloc(MCode *m, long at, long next, int sec, long off, int kind);
void mcode_line(MCode *m, int sec, long off, long len, const char *text);
void mcode_import(MCode *m, const char *symbol, const char *library, long got);
/* 場所の決まらない外の記号への相対アドレス (MR_REL32) */
void mcode_reloc_sym(MCode *m, long at, long next, const char *sym, int kind);
void mcode_export(MCode *m, const char *name, int sec, long off, long size, int is_func);

/*
 * 一覧を文字にする。base[] は各セクションの先頭の番地
 * (出力側がレイアウトを決めたあとの値)。
 */
void mcode_listing(const MCode *m, const long long base[SEC__COUNT], StrBuf *out);

/* 再配置を当てはめる (text を書き換える)。範囲外があれば -1。
   場所の決まらない外の記号 (sym) は飛ばす (0 のまま) */
int mcode_apply_relocs(MCode *m, const long long base[SEC__COUNT]);

#endif
