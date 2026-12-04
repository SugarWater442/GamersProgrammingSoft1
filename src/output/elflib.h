/*
 * elflib.h -- スタティックライブラリ (.a) を作る・読んで取り込む (自前のリンカ)
 *
 * 外部のツール (ar・ld) は使わない。
 *
 *   .o … ELF64 の再配置可能オブジェクト (ET_REL)。番地はまだ決まっておらず、
 *        「ここに、あの記号の番地を書く」という指示 (再配置) を持つ。
 *        Linux の標準の形なので、C 言語のプログラムなどからも ld でつなげる。
 *        このソフトで作った印として、.gps1 セクション (借りる関数と、機械語の一覧) を入れる。
 *   .a … ar 形式の書庫。記号の索引 ("/") と .o を 1 つ入れる。
 *
 * 読み込めるのは、このソフトで作った .a だけ (.gps1 セクションがあるもの)。
 *
 * ゲーマー式普通のプログラミングソフト1号 (Gamer's Programming Soft 1)
 * MIT License
 */
#ifndef GPS_ELFLIB_H
#define GPS_ELFLIB_H

#include "../backend/mcode.h"
#include "../ir/diag.h"

/* mc から .o を作る。16/32 ビットの再配置があれば -1 */
int elfobj_write(const MCode *mc, StrBuf *out);
/* .o (obj) を 1 つ入れた .a を作る。記号の索引には mc の外に見せる記号を入れる */
void archive_write(const MCode *mc, const StrBuf *obj, StrBuf *out);

/* 読み込んだライブラリ */
typedef struct LibSet LibSet;

LibSet *libset_new(void);
void    libset_free(LibSet *ls);

/*
 * .a を読む。失敗したら診断を足して -1 (DG_LIB_OPEN / DG_LIB_FORMAT)。
 * shown はメッセージ・一覧に出す名前 (プロジェクトに書いた名前)。
 */
int libset_load(LibSet *ls, const char *path, const char *shown, DiagList *dl);

/* 読み込んだライブラリが借りる関数 (共有ライブラリ) の数と中身 */
int  libset_nimports(const LibSet *ls);
void libset_import(const LibSet *ls, int i, const char **symbol, const char **library);

/*
 * ライブラリの中身を mc に取り込み、場所の決まっていなかった記号をつなぐ。
 * must_resolve が 1 なら、つなげない記号があると DG_UNDEF_SYMBOL (実行ファイル・.so を作るとき)。
 * 成功 0、問題があれば -1。
 */
int libset_link(LibSet *ls, MCode *mc, int must_resolve, DiagList *dl);

#endif
