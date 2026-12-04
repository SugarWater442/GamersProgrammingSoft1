/*
 * util.h -- メモリ確保・可変長文字列などの小物
 *
 * ゲーマー式普通のプログラミングソフト1号 (Gamer's Programming Soft 1)
 * MIT License
 */
#ifndef GPS_UTIL_H
#define GPS_UTIL_H

#include <stddef.h>

/* 確保に失敗したらメッセージを出して終了する malloc / realloc / strdup */
void *xmalloc(size_t n);
void *xcalloc(size_t count, size_t n);
void *xrealloc(void *p, size_t n);
char *xstrdup(const char *s);

/* NULL を許す strdup (NULL なら NULL を返す) */
char *xstrdup_or_null(const char *s);

/* 古い文字列を free して新しい複製に置き換える */
void str_replace(char **dst, const char *src);

/*
 * 可変長配列の容量を need 個以上にする。
 *   *arr : 配列の先頭 (NULL でもよい)
 *   *cap : 現在の容量 (要素数)
 *   elsize : 要素 1 個のバイト数
 */
void array_reserve(void **arr, int *cap, int need, size_t elsize);

/* ---- 可変長文字列 ---- */
typedef struct StrBuf {
    char   *buf;   /* 常に 0 終端 (sb_init 後は空文字列) */
    size_t  len;
    size_t  cap;
} StrBuf;

void sb_init(StrBuf *sb);
void sb_free(StrBuf *sb);
void sb_clear(StrBuf *sb);
void sb_putc(StrBuf *sb, char c);
void sb_puts(StrBuf *sb, const char *s);
void sb_putn(StrBuf *sb, const char *s, size_t n);
void sb_printf(StrBuf *sb, const char *fmt, ...);

/* UTF-8 として正しいバイト列なら 1 */
int utf8_is_valid(const char *s);

/* 改行・タブ・\ を \n \t \\ の形にして sb に足す (1 行の入力欄で見せるため) */
void sb_put_escaped(StrBuf *sb, const char *s);

/* \n \t \r \\ をもとの文字に戻した新しい文字列 (ほかの \ はそのまま残す) */
char *str_unescape(const char *s);

/* エラーメッセージ用: buf が NULL でなければ書式付きで書き込む */
void set_err(char *buf, int bufsize, const char *fmt, ...);

#endif
