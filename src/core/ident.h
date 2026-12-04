/*
 * ident.h -- 識別ID
 *
 * 識別ID は 0-9a-z (36 進) の 0 終端文字列。
 * "00000" から始まり、"zzzzz" の次は "000000" (桁が増える)。
 * 削除された ID は再利用しない (カウンタは戻さない)。
 *
 * ゲーマー式普通のプログラミングソフト1号 (Gamer's Programming Soft 1)
 * MIT License
 */
#ifndef GPS_IDENT_H
#define GPS_IDENT_H

#define IDENT_FIRST   "00000"
#define IDENT_MIN_LEN 5

/* 識別ID として正しい文字列なら 1 */
int ident_is_valid(const char *s);

/* s の次の ID を新しく確保して返す (呼び出し側で free する) */
char *ident_next(const char *s);

/*
 * ID の大小比較 (発行順)。a が先なら負、同じなら 0、a が後なら正。
 * 桁数が多いほうが後に発行されたもの。
 */
int ident_compare(const char *a, const char *b);

#endif
