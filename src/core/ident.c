/*
 * ident.c -- 識別ID
 *
 * ゲーマー式普通のプログラミングソフト1号 (Gamer's Programming Soft 1)
 * MIT License
 */
#include <string.h>
#include "util.h"
#include "ident.h"

static int is_ident_char(char c)
{
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z');
}

int ident_is_valid(const char *s)
{
    size_t i;
    size_t n;

    if (s == NULL) return 0;
    n = strlen(s);
    if (n < IDENT_MIN_LEN) return 0;
    for (i = 0; i < n; i++) {
        if (!is_ident_char(s[i])) return 0;
    }
    return 1;
}

char *ident_next(const char *s)
{
    size_t n;
    char *r;
    int i;
    int carry;

    n = strlen(s);
    r = (char *)xmalloc(n + 2);
    memcpy(r, s, n + 1);

    carry = 1;
    for (i = (int)n - 1; i >= 0 && carry; i--) {
        if (r[i] == '9') {
            r[i] = 'a';
            carry = 0;
        } else if (r[i] == 'z') {
            r[i] = '0';          /* 繰り上がり */
        } else {
            r[i]++;
            carry = 0;
        }
    }
    if (carry) {
        /* 全桁 z だった: 1 桁増やして全部 0 にする ("zzzzz" -> "000000") */
        memset(r, '0', n + 1);
        r[n + 1] = '\0';
    }
    return r;
}

int ident_compare(const char *a, const char *b)
{
    size_t la;
    size_t lb;

    la = strlen(a);
    lb = strlen(b);
    if (la != lb) return (la < lb) ? -1 : 1;
    return strcmp(a, b);
}
