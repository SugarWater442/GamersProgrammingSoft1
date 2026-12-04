/*
 * mcode.c -- 機械語の入れ物
 *
 * ゲーマー式普通のプログラミングソフト1号 (Gamer's Programming Soft 1)
 * MIT License
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mcode.h"

void mcode_init(MCode *m)
{
    int i;

    memset(m, 0, sizeof(*m));
    for (i = 0; i < SEC__COUNT; i++) m->sec[i].align = 16;
    m->bits = 64;
}

void mcode_free(MCode *m)
{
    int i;

    for (i = 0; i < SEC__COUNT; i++) free(m->sec[i].bytes);
    for (i = 0; i < m->nlines; i++) free(m->lines[i].text);
    free(m->lines);
    for (i = 0; i < m->nrelocs; i++) free(m->relocs[i].sym);
    free(m->relocs);
    for (i = 0; i < m->nexports; i++) free(m->exports[i].name);
    free(m->exports);
    for (i = 0; i < m->nimports; i++) {
        free(m->imports[i].symbol);
        free(m->imports[i].library);
    }
    free(m->imports);
    memset(m, 0, sizeof(*m));
}

static void grow(MSection *s, long need)
{
    long cap;

    if (need <= s->cap) return;
    cap = s->cap ? s->cap : 256;
    while (cap < need) cap *= 2;
    s->bytes = (unsigned char *)xrealloc(s->bytes, (size_t)cap);
    s->cap = cap;
}

void mcode_put(MCode *m, int sec, const unsigned char *b, long n)
{
    MSection *s = &m->sec[sec];

    if (n <= 0) return;
    if (sec != SEC_BSS) {
        grow(s, s->size + n);
        if (b != NULL) memcpy(s->bytes + s->size, b, (size_t)n);
        else memset(s->bytes + s->size, 0, (size_t)n);
    }
    s->size += n;
}

void mcode_align(MCode *m, int sec, long align, unsigned char fill)
{
    MSection *s = &m->sec[sec];
    long pad;
    long i;

    if (align <= 1) return;
    pad = (align - s->size % align) % align;
    if (pad == 0) return;
    if (sec == SEC_BSS) {
        s->size += pad;
        return;
    }
    grow(s, s->size + pad);
    for (i = 0; i < pad; i++) s->bytes[s->size + i] = fill;
    s->size += pad;
}

void mcode_reloc(MCode *m, long at, long next, int sec, long off, int kind)
{
    MReloc *r;

    if (m->nrelocs == m->cap_relocs) {
        m->cap_relocs = m->cap_relocs ? m->cap_relocs * 2 : 64;
        m->relocs = (MReloc *)xrealloc(m->relocs, sizeof(MReloc) * (size_t)m->cap_relocs);
    }
    r = &m->relocs[m->nrelocs++];
    r->at = at;
    r->next = next;
    r->sec = sec;
    r->off = off;
    r->kind = kind;
    r->sym = NULL;
}

void mcode_reloc_sym(MCode *m, long at, long next, const char *sym, int kind)
{
    mcode_reloc(m, at, next, SEC_TEXT, 0, kind);
    m->relocs[m->nrelocs - 1].sym = xstrdup(sym);
}

void mcode_export(MCode *m, const char *name, int sec, long off, long size, int is_func)
{
    MExport *x;

    m->exports = (MExport *)xrealloc(m->exports, sizeof(MExport) * (size_t)(m->nexports + 1));
    x = &m->exports[m->nexports++];
    x->name = xstrdup(name);
    x->sec = sec;
    x->off = off;
    x->size = size;
    x->is_func = is_func;
}

void mcode_line(MCode *m, int sec, long off, long len, const char *text)
{
    MLine *l;

    if (m->nlines == m->cap_lines) {
        m->cap_lines = m->cap_lines ? m->cap_lines * 2 : 128;
        m->lines = (MLine *)xrealloc(m->lines, sizeof(MLine) * (size_t)m->cap_lines);
    }
    l = &m->lines[m->nlines++];
    l->sec = sec;
    l->off = off;
    l->len = len;
    l->text = xstrdup(text ? text : "");
}

void mcode_import(MCode *m, const char *symbol, const char *library, long got)
{
    MImport *im;

    m->imports = (MImport *)xrealloc(m->imports, sizeof(MImport) * (size_t)(m->nimports + 1));
    im = &m->imports[m->nimports++];
    im->symbol = xstrdup(symbol);
    im->library = xstrdup(library);
    im->got = got;
}

int mcode_apply_relocs(MCode *m, const long long base[SEC__COUNT])
{
    int i;
    long long v;
    unsigned char *p;
    const MReloc *r;

    for (i = 0; i < m->nrelocs; i++) {
        r = &m->relocs[i];
        if (r->sym != NULL) continue;
        p = m->sec[SEC_TEXT].bytes + r->at;
        switch (r->kind) {
        case MR_REL16:
            v = (base[r->sec] + r->off) - (base[SEC_TEXT] + r->next);
            if (v < -32768 || v > 32767) return -1;
            break;
        case MR_ABS16:
            v = base[r->sec] + r->off;
            if (v < 0 || v > 0xFFFF) return -1;
            break;
        case MR_ABS32:
            v = base[r->sec] + r->off;
            if (v < 0 || v > 0xFFFFFFFFLL) return -1;
            break;
        default:
            v = (base[r->sec] + r->off) - (base[SEC_TEXT] + r->next);
            if (v < -2147483648LL || v > 2147483647LL) return -1;
            break;
        }
        p[0] = (unsigned char)(v & 0xff);
        p[1] = (unsigned char)((v >> 8) & 0xff);
        if (r->kind == MR_REL16 || r->kind == MR_ABS16) continue;
        p[2] = (unsigned char)((v >> 16) & 0xff);
        p[3] = (unsigned char)((v >> 24) & 0xff);
    }
    return 0;
}

/* 1 行分: 番地  バイト列 (最大 10 バイトずつ)  文字 */
static void listing_line(const MCode *m, const MLine *l, const long long base[SEC__COUNT],
                         StrBuf *out)
{
    long j;
    long k;
    const MSection *s;
    char hex[64];
    int n;

    if (l->len == 0) {
        sb_printf(out, "%s\n", l->text);
        return;
    }
    s = &m->sec[l->sec];
    if (l->sec == SEC_BSS) {
        sb_printf(out, "%08llx  %-30s  %s\n",
                  (unsigned long long)(base[l->sec] + l->off), "(0)", l->text);
        return;
    }
    for (j = 0; j < l->len; j += 10) {
        if (l->sec != SEC_TEXT && j >= 30) {
            sb_printf(out, "          ... (%ld bytes)\n", l->len);
            break;
        }
        n = 0;
        hex[0] = '\0';
        for (k = j; k < l->len && k < j + 10; k++)
            n += snprintf(hex + n, sizeof(hex) - (size_t)n, "%02x ", s->bytes[l->off + k]);
        if (j == 0)
            sb_printf(out, "%08llx  %-30s  %s\n",
                      (unsigned long long)(base[l->sec] + l->off), hex, l->text);
        else
            sb_printf(out, "%08llx  %s\n",
                      (unsigned long long)(base[l->sec] + l->off + j), hex);
    }
}

/* 1 行分: 番地  バイト列 (10 バイトずつ)  文字。セクションの順に並べる */
void mcode_listing(const MCode *m, const long long base[SEC__COUNT], StrBuf *out)
{
    static const char *const titles[SEC__COUNT] = {
        "; ==== text (instructions) ====",
        "; ==== rodata (constants) ====",
        "; ==== data ====",
        "; ==== bss (zero-filled data) ===="
    };
    int sec;
    int i;
    int any;

    for (sec = 0; sec < SEC__COUNT; sec++) {
        any = 0;
        for (i = 0; i < m->nlines; i++) {
            if (m->lines[i].sec != sec) continue;
            if (!any) {
                sb_printf(out, "%s%s\n", sec == 0 ? "" : "\n", titles[sec]);
                any = 1;
            }
            listing_line(m, &m->lines[i], base, out);
        }
    }
}
