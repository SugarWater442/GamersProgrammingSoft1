/*
 * i18n.c -- 画面の文字列の日本語/英語切り替え
 *
 * gettext ではなく小さな自前の仕組みにしている。
 * 理由: 実行中に言語をすぐ切り替えたいこと、訳ファイルを
 *       テキストエディタで直接編集できるようにしたいこと。
 *
 * ゲーマー式普通のプログラミングソフト1号 (Gamer's Programming Soft 1)
 * MIT License
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../core/util.h"
#include "paths.h"
#include "i18n.h"

typedef struct Entry {
    char *key;
    char *val;
} Entry;

typedef struct Catalog {
    Entry *items;
    int    n;
    int    cap;
} Catalog;

static Catalog g_cur;       /* 今の言語 */
static Catalog g_base;      /* 英語 (訳が無いときの予備) */
static char    g_lang[16] = "";

static void catalog_free(Catalog *c)
{
    int i;

    for (i = 0; i < c->n; i++) {
        free(c->items[i].key);
        free(c->items[i].val);
    }
    free(c->items);
    c->items = NULL;
    c->n = 0;
    c->cap = 0;
}

static char *trim(char *s)
{
    char *e;

    while (*s == ' ' || *s == '\t') s++;
    e = s + strlen(s);
    while (e > s && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r'
                     || e[-1] == '\n')) e--;
    *e = '\0';
    return s;
}

/* "\n" を改行に直す */
static char *unescape(const char *s)
{
    StrBuf sb;

    sb_init(&sb);
    while (*s) {
        if (s[0] == '\\' && s[1] == 'n') {
            sb_putc(&sb, '\n');
            s += 2;
        } else {
            sb_putc(&sb, *s);
            s++;
        }
    }
    return sb.buf;
}

static int catalog_load(Catalog *c, const char *lang)
{
    char *path;
    char *fname;
    FILE *fp;
    char line[2048];
    char *eq;
    char *k;
    char *v;

    fname = (char *)xmalloc(strlen(lang) + 8);
    sprintf(fname, "%s.txt", lang);
    path = paths_data_file("locale", fname);
    free(fname);
    fp = fopen(path, "r");
    if (fp == NULL) {
        fprintf(stderr, "gps1: cannot open %s\n", path);
        free(path);
        return -1;
    }
    free(path);

    while (fgets(line, sizeof(line), fp) != NULL) {
        k = trim(line);
        if (*k == '\0' || *k == '#') continue;
        eq = strchr(k, '=');
        if (eq == NULL) continue;
        *eq = '\0';
        v = trim(eq + 1);
        k = trim(k);
        array_reserve((void **)&c->items, &c->cap, c->n + 1, sizeof(Entry));
        c->items[c->n].key = xstrdup(k);
        c->items[c->n].val = unescape(v);
        c->n++;
    }
    fclose(fp);
    return 0;
}

static const char *catalog_get(const Catalog *c, const char *key)
{
    int i;

    for (i = 0; i < c->n; i++) {
        if (strcmp(c->items[i].key, key) == 0) return c->items[i].val;
    }
    return NULL;
}

int i18n_set_language(const char *lang)
{
    Catalog tmp;

    memset(&tmp, 0, sizeof(tmp));
    if (catalog_load(&tmp, lang) != 0) {
        catalog_free(&tmp);
        return -1;
    }
    catalog_free(&g_cur);
    g_cur = tmp;
    snprintf(g_lang, sizeof(g_lang), "%s", lang);

    if (g_base.n == 0 && strcmp(lang, "en") != 0) catalog_load(&g_base, "en");
    return 0;
}

const char *i18n_language(void)
{
    return g_lang;
}

const char *tr(const char *key)
{
    const char *v;

    v = catalog_get(&g_cur, key);
    if (v == NULL) v = catalog_get(&g_base, key);
    if (v == NULL) v = key;
    return v;
}

void i18n_shutdown(void)
{
    catalog_free(&g_cur);
    catalog_free(&g_base);
}
