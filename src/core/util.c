/*
 * util.c -- メモリ確保・可変長文字列などの小物
 *
 * ゲーマー式普通のプログラミングソフト1号 (Gamer's Programming Soft 1)
 * MIT License
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include "util.h"

static void out_of_memory(void)
{
    fprintf(stderr, "out of memory\n");
    exit(1);
}

void *xmalloc(size_t n)
{
    void *p;

    if (n == 0) n = 1;
    p = malloc(n);
    if (p == NULL) out_of_memory();
    return p;
}

void *xcalloc(size_t count, size_t n)
{
    void *p;

    if (count == 0) count = 1;
    if (n == 0) n = 1;
    p = calloc(count, n);
    if (p == NULL) out_of_memory();
    return p;
}

void *xrealloc(void *p, size_t n)
{
    void *q;

    if (n == 0) n = 1;
    q = realloc(p, n);
    if (q == NULL) out_of_memory();
    return q;
}

char *xstrdup(const char *s)
{
    size_t n;
    char *p;

    if (s == NULL) s = "";
    n = strlen(s);
    p = (char *)xmalloc(n + 1);
    memcpy(p, s, n + 1);
    return p;
}

char *xstrdup_or_null(const char *s)
{
    if (s == NULL) return NULL;
    return xstrdup(s);
}

void str_replace(char **dst, const char *src)
{
    char *n;

    n = xstrdup_or_null(src);
    free(*dst);
    *dst = n;
}

void array_reserve(void **arr, int *cap, int need, size_t elsize)
{
    int newcap;

    if (need <= *cap) return;
    newcap = (*cap > 0) ? *cap : 8;
    while (newcap < need) newcap *= 2;
    *arr = xrealloc(*arr, (size_t)newcap * elsize);
    *cap = newcap;
}

/* ---- 可変長文字列 ---- */

static void sb_grow(StrBuf *sb, size_t add)
{
    size_t need;
    size_t newcap;

    need = sb->len + add + 1;
    if (need <= sb->cap) return;
    newcap = (sb->cap > 0) ? sb->cap : 64;
    while (newcap < need) newcap *= 2;
    sb->buf = (char *)xrealloc(sb->buf, newcap);
    sb->cap = newcap;
}

void sb_init(StrBuf *sb)
{
    sb->buf = NULL;
    sb->len = 0;
    sb->cap = 0;
    sb_grow(sb, 0);
    sb->buf[0] = '\0';
}

void sb_free(StrBuf *sb)
{
    free(sb->buf);
    sb->buf = NULL;
    sb->len = 0;
    sb->cap = 0;
}

void sb_clear(StrBuf *sb)
{
    sb->len = 0;
    if (sb->buf != NULL) sb->buf[0] = '\0';
}

void sb_putc(StrBuf *sb, char c)
{
    sb_grow(sb, 1);
    sb->buf[sb->len++] = c;
    sb->buf[sb->len] = '\0';
}

void sb_putn(StrBuf *sb, const char *s, size_t n)
{
    sb_grow(sb, n);
    memcpy(sb->buf + sb->len, s, n);
    sb->len += n;
    sb->buf[sb->len] = '\0';
}

void sb_puts(StrBuf *sb, const char *s)
{
    sb_putn(sb, s, strlen(s));
}

void sb_printf(StrBuf *sb, const char *fmt, ...)
{
    va_list ap;
    int n;

    va_start(ap, fmt);
    n = vsnprintf(NULL, 0, fmt, ap);
    va_end(ap);
    if (n <= 0) return;

    sb_grow(sb, (size_t)n);
    va_start(ap, fmt);
    vsnprintf(sb->buf + sb->len, (size_t)n + 1, fmt, ap);
    va_end(ap);
    sb->len += (size_t)n;
}

int utf8_is_valid(const char *s)
{
    const unsigned char *p;
    int follow;
    int i;

    p = (const unsigned char *)s;
    while (*p) {
        if (*p < 0x80) {
            p++;
            continue;
        } else if ((*p & 0xE0) == 0xC0) {
            if (*p < 0xC2) return 0;           /* 冗長な表現 */
            follow = 1;
        } else if ((*p & 0xF0) == 0xE0) {
            follow = 2;
        } else if ((*p & 0xF8) == 0xF0) {
            if (*p > 0xF4) return 0;
            follow = 3;
        } else {
            return 0;
        }
        p++;
        for (i = 0; i < follow; i++) {
            if ((*p & 0xC0) != 0x80) return 0;
            p++;
        }
    }
    return 1;
}

void set_err(char *buf, int bufsize, const char *fmt, ...)
{
    va_list ap;

    if (buf == NULL || bufsize <= 0) return;
    va_start(ap, fmt);
    vsnprintf(buf, (size_t)bufsize, fmt, ap);
    va_end(ap);
}

void sb_put_escaped(StrBuf *sb, const char *s)
{
    if (s == NULL) return;
    for (; *s; s++) {
        switch (*s) {
        case '\n': sb_puts(sb, "\\n");  break;
        case '\t': sb_puts(sb, "\\t");  break;
        case '\r': sb_puts(sb, "\\r");  break;
        case '\\': sb_puts(sb, "\\\\"); break;
        default:   sb_putc(sb, *s);     break;
        }
    }
}

char *str_unescape(const char *s)
{
    StrBuf sb;

    sb_init(&sb);
    for (; s != NULL && *s; s++) {
        if (*s == '\\' && s[1] != '\0') {
            switch (s[1]) {
            case 'n':  sb_putc(&sb, '\n'); s++; continue;
            case 't':  sb_putc(&sb, '\t'); s++; continue;
            case 'r':  sb_putc(&sb, '\r'); s++; continue;
            case '\\': sb_putc(&sb, '\\'); s++; continue;
            }
        }
        sb_putc(&sb, *s);
    }
    if (sb.buf == NULL) return xstrdup("");
    return sb.buf;
}
