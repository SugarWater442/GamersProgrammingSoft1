/*
 * elflib.c -- スタティックライブラリ (.a) を作る・読んで取り込む (自前のリンカ)
 *
 * .o の形 (ELF-64 Object File Format / System V ABI x86-64 より):
 *   ELF ヘッダ (64 バイト、e_type = 1 再配置可能)
 *   セクションの中身 … .text .rodata .data (.bss は大きさだけ)
 *                      .rela.text .rela.data (再配置) .symtab .strtab (記号)
 *                      .gps1 (このソフトで作った印) .shstrtab (セクション名)
 *   セクションヘッダ (64 バイト × 12)
 *
 * 再配置の種類 (このソフトが書くもの・読めるもの):
 *   R_X86_64_PC32  (2)  … 命令の中の相対アドレス (セクションの記号 + ずれ)
 *   R_X86_64_PLT32 (4)  … ほかのスタティックライブラリの関数を呼ぶ (未定義の記号)
 *   R_X86_64_64    (1)  … GOT (data の 8 バイト) に共有ライブラリの関数の番地
 *
 * .gps1 セクションの中身 (文字):
 *   GPS1 object 1
 *   import<TAB>記号<TAB>ライブラリ      … 借りる関数 (共有ライブラリ)
 *   line<TAB>セクション<TAB>位置<TAB>長さ<TAB>文字   … 機械語の一覧 (出力を見る用)
 *
 * ゲーマー式普通のプログラミングソフト1号 (Gamer's Programming Soft 1)
 * MIT License
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../core/util.h"
#include "elflib.h"

#define GPS1_MAGIC "GPS1 object 1\n"

#define R_X86_64_64     1
#define R_X86_64_PC32   2
#define R_X86_64_PLT32  4

static long long align_up(long long v, long long a)
{
    if (a <= 1) return v;
    return (v + a - 1) / a * a;
}

static void put_le(StrBuf *f, unsigned long long v, int n)
{
    unsigned char b[8];
    int i;

    for (i = 0; i < n; i++) b[i] = (unsigned char)((v >> (8 * i)) & 0xff);
    sb_putn(f, (const char *)b, (size_t)n);
}

static void pad_to(StrBuf *f, long long len)
{
    static const char zero[64] = { 0 };

    while ((long long)f->len < len) {
        long long n = len - (long long)f->len;
        if (n > 64) n = 64;
        sb_putn(f, zero, (size_t)n);
    }
}

static long str_add(StrBuf *t, const char *s)
{
    long at = (long)t->len;

    sb_putn(t, s, strlen(s) + 1);
    return at;
}

static void shdr(StrBuf *f, long name, int type, long long flags, long long off,
                 long long size, int link, int info, long long align, long long entsize)
{
    put_le(f, (unsigned long long)name, 4);
    put_le(f, (unsigned long long)type, 4);
    put_le(f, (unsigned long long)flags, 8);
    put_le(f, 0, 8);                                /* sh_addr (まだ決まっていない) */
    put_le(f, (unsigned long long)off, 8);
    put_le(f, (unsigned long long)size, 8);
    put_le(f, (unsigned long long)link, 4);
    put_le(f, (unsigned long long)info, 4);
    put_le(f, (unsigned long long)align, 8);
    put_le(f, (unsigned long long)entsize, 8);
}

static void sym_entry(StrBuf *f, long name, int info, int shndx, long long value, long long size)
{
    put_le(f, (unsigned long long)name, 4);
    put_le(f, (unsigned long long)info, 1);
    put_le(f, 0, 1);
    put_le(f, (unsigned long long)shndx, 2);
    put_le(f, (unsigned long long)value, 8);
    put_le(f, (unsigned long long)size, 8);
}

static void rela_entry(StrBuf *f, long long off, int sym, int type, long long addend)
{
    put_le(f, (unsigned long long)off, 8);
    put_le(f, ((unsigned long long)sym << 32) | (unsigned long long)type, 8);
    put_le(f, (unsigned long long)addend, 8);
}

/* ================================================================
 * .o を書く
 * ================================================================ */

/* 未定義の記号 (名前だけ) の表 */
typedef struct Names {
    char **v;
    int    n;
} Names;

static int names_find(const Names *nm, const char *s)
{
    int i;

    for (i = 0; i < nm->n; i++)
        if (strcmp(nm->v[i], s) == 0) return i;
    return -1;
}

static void names_add(Names *nm, const char *s)
{
    if (names_find(nm, s) >= 0) return;
    nm->v = (char **)xrealloc(nm->v, sizeof(char *) * (size_t)(nm->n + 1));
    nm->v[nm->n++] = (char *)s;     /* 借りるだけ (mc が持っている) */
}

/* 一覧の文字から改行・タブを空白にして書く */
static void put_clean(StrBuf *f, const char *s)
{
    for (; *s; s++) sb_putc(f, (*s == '\n' || *s == '\t' || *s == '\r') ? ' ' : *s);
}

int elfobj_write(const MCode *mc, StrBuf *f)
{
    static const char shstr[] =
        "\0.text\0.rodata\0.data\0.bss\0.rela.text\0.rela.data\0.symtab\0.strtab"
        "\0.gps1\0.note.GNU-stack\0.shstrtab";
    /* 上の文字列の中での各名前の位置 */
    enum { N_TEXT = 1, N_RODATA = 7, N_DATA = 15, N_BSS = 21, N_RTEXT = 26, N_RDATA = 37,
           N_SYMTAB = 48, N_STRTAB = 56, N_GPS1 = 64, N_STACK = 70, N_SHSTR = 86 };
    StrBuf strtab;
    StrBuf symtab;
    StrBuf rtext;
    StrBuf rdata;
    StrBuf info;
    Names undef;
    long *exp_name;
    long *und_name;
    int nlocal;
    int first_undef;
    long long off;
    long long sec_off[SEC__COUNT];
    long long rt_off, rd_off, sym_off, str_off, gps_off, shs_off, sh_off;
    long long al[SEC__COUNT];
    int i;
    int rc = 0;

    memset(&undef, 0, sizeof(undef));
    for (i = 0; i < mc->nimports; i++) names_add(&undef, mc->imports[i].symbol);
    for (i = 0; i < mc->nrelocs; i++)
        if (mc->relocs[i].sym != NULL) names_add(&undef, mc->relocs[i].sym);

    /* 記号の表: 0 空、1〜4 セクション、外に見せる記号、未定義の記号 */
    sb_init(&strtab);
    sb_putc(&strtab, '\0');
    exp_name = (long *)xcalloc((size_t)mc->nexports + 1, sizeof(long));
    und_name = (long *)xcalloc((size_t)undef.n + 1, sizeof(long));
    for (i = 0; i < mc->nexports; i++) exp_name[i] = str_add(&strtab, mc->exports[i].name);
    for (i = 0; i < undef.n; i++) und_name[i] = str_add(&strtab, undef.v[i]);

    sb_init(&symtab);
    sym_entry(&symtab, 0, 0, 0, 0, 0);
    for (i = 0; i < SEC__COUNT; i++) sym_entry(&symtab, 0, 3, i + 1, 0, 0);  /* STT_SECTION */
    nlocal = 1 + SEC__COUNT;
    for (i = 0; i < mc->nexports; i++) {
        const MExport *x = &mc->exports[i];
        sym_entry(&symtab, exp_name[i], 0x10 | (x->is_func ? 2 : 1), x->sec + 1, x->off, x->size);
    }
    first_undef = nlocal + mc->nexports;
    for (i = 0; i < undef.n; i++) sym_entry(&symtab, und_name[i], 0x10, 0, 0, 0);

    /* 再配置 */
    sb_init(&rtext);
    sb_init(&rdata);
    for (i = 0; i < mc->nrelocs; i++) {
        const MReloc *r = &mc->relocs[i];
        if (r->sym != NULL) {
            rela_entry(&rtext, r->at, first_undef + names_find(&undef, r->sym), R_X86_64_PLT32,
                       r->at - r->next);
        } else if (r->kind == MR_REL32) {
            rela_entry(&rtext, r->at, 1 + r->sec, R_X86_64_PC32, r->off - (r->next - r->at));
        } else {
            rc = -1;      /* 16/32 ビットの再配置はライブラリにできない */
        }
    }
    for (i = 0; i < mc->nimports; i++)
        rela_entry(&rdata, mc->imports[i].got,
                   first_undef + names_find(&undef, mc->imports[i].symbol), R_X86_64_64, 0);

    /* このソフトで作った印と、借りる関数と、一覧 */
    sb_init(&info);
    sb_puts(&info, GPS1_MAGIC);
    for (i = 0; i < mc->nimports; i++) {
        sb_puts(&info, "import\t");
        put_clean(&info, mc->imports[i].symbol);
        sb_putc(&info, '\t');
        put_clean(&info, mc->imports[i].library);
        sb_putc(&info, '\n');
    }
    for (i = 0; i < mc->nlines; i++) {
        const MLine *l = &mc->lines[i];
        sb_printf(&info, "line\t%d\t%ld\t%ld\t", l->sec, l->off, l->len);
        put_clean(&info, l->text);
        sb_putc(&info, '\n');
    }

    /* ファイルの中の位置 */
    off = 64;
    for (i = 0; i < SEC__COUNT; i++) {
        al[i] = mc->sec[i].align > 16 ? mc->sec[i].align : 16;
        sec_off[i] = align_up(off, al[i]);
        if (i != SEC_BSS) off = sec_off[i] + mc->sec[i].size;
    }
    rt_off = align_up(off, 8);
    rd_off = rt_off + (long long)rtext.len;
    sym_off = align_up(rd_off + (long long)rdata.len, 8);
    str_off = sym_off + (long long)symtab.len;
    gps_off = str_off + (long long)strtab.len;
    shs_off = gps_off + (long long)info.len;
    sh_off = align_up(shs_off + (long long)sizeof(shstr), 8);

    /* ---- ELF ヘッダ ---- */
    sb_putn(f, "\x7f" "ELF", 4);
    put_le(f, 2, 1);
    put_le(f, 1, 1);
    put_le(f, 1, 1);
    put_le(f, 0, 1);
    pad_to(f, 16);
    put_le(f, 1, 2);             /* e_type: 再配置可能 */
    put_le(f, 62, 2);            /* x86-64 */
    put_le(f, 1, 4);
    put_le(f, 0, 8);             /* e_entry */
    put_le(f, 0, 8);             /* e_phoff */
    put_le(f, (unsigned long long)sh_off, 8);
    put_le(f, 0, 4);
    put_le(f, 64, 2);
    put_le(f, 0, 2);             /* e_phentsize */
    put_le(f, 0, 2);             /* e_phnum */
    put_le(f, 64, 2);
    put_le(f, 12, 2);            /* e_shnum */
    put_le(f, 11, 2);            /* e_shstrndx */

    for (i = 0; i < SEC__COUNT; i++) {
        if (i == SEC_BSS) continue;
        pad_to(f, sec_off[i]);
        if (mc->sec[i].size > 0) sb_putn(f, (const char *)mc->sec[i].bytes, (size_t)mc->sec[i].size);
    }
    pad_to(f, rt_off);
    sb_putn(f, rtext.buf, rtext.len);
    sb_putn(f, rdata.buf, rdata.len);
    pad_to(f, sym_off);
    sb_putn(f, symtab.buf, symtab.len);
    sb_putn(f, strtab.buf, strtab.len);
    sb_putn(f, info.buf, info.len);
    sb_putn(f, shstr, sizeof(shstr));
    pad_to(f, sh_off);

    /* ---- セクションヘッダ ---- */
    shdr(f, 0, 0, 0, 0, 0, 0, 0, 0, 0);
    shdr(f, N_TEXT, 1, 6, sec_off[SEC_TEXT], mc->sec[SEC_TEXT].size, 0, 0, al[SEC_TEXT], 0);
    shdr(f, N_RODATA, 1, 2, sec_off[SEC_RODATA], mc->sec[SEC_RODATA].size, 0, 0, al[SEC_RODATA], 0);
    shdr(f, N_DATA, 1, 3, sec_off[SEC_DATA], mc->sec[SEC_DATA].size, 0, 0, al[SEC_DATA], 0);
    shdr(f, N_BSS, 8, 3, sec_off[SEC_BSS], mc->sec[SEC_BSS].size, 0, 0, al[SEC_BSS], 0);
    shdr(f, N_RTEXT, 4, 0x40, rt_off, (long long)rtext.len, 7, 1, 8, 24);
    shdr(f, N_RDATA, 4, 0x40, rd_off, (long long)rdata.len, 7, 3, 8, 24);
    shdr(f, N_SYMTAB, 2, 0, sym_off, (long long)symtab.len, 8, nlocal, 8, 24);
    shdr(f, N_STRTAB, 3, 0, str_off, (long long)strtab.len, 0, 0, 1, 0);
    shdr(f, N_GPS1, 1, 0, gps_off, (long long)info.len, 0, 0, 1, 0);
    shdr(f, N_STACK, 1, 0, shs_off, 0, 0, 0, 1, 0);
    shdr(f, N_SHSTR, 3, 0, shs_off, (long long)sizeof(shstr), 0, 0, 1, 0);

    sb_free(&strtab);
    sb_free(&symtab);
    sb_free(&rtext);
    sb_free(&rdata);
    sb_free(&info);
    free(exp_name);
    free(und_name);
    free(undef.v);
    return rc;
}

/* ================================================================
 * .a を書く
 * ================================================================ */

static void ar_header(StrBuf *f, const char *name, long long size, const char *mode)
{
    char h[128];

    snprintf(h, sizeof(h), "%-16s%-12s%-6s%-6s%-8s%-10lld`\n", name, "0", "0", "0", mode, size);
    sb_putn(f, h, 60);
}

static void put_be32(StrBuf *f, unsigned long v)
{
    sb_putc(f, (char)((v >> 24) & 0xff));
    sb_putc(f, (char)((v >> 16) & 0xff));
    sb_putc(f, (char)((v >> 8) & 0xff));
    sb_putc(f, (char)(v & 0xff));
}

void archive_write(const MCode *mc, const StrBuf *obj, StrBuf *out)
{
    long long idx_size;
    long long member_off;
    int i;

    idx_size = 4 + 4LL * mc->nexports;
    for (i = 0; i < mc->nexports; i++) idx_size += (long long)strlen(mc->exports[i].name) + 1;
    member_off = 8 + 60 + idx_size + (idx_size & 1);

    sb_puts(out, "!<arch>\n");
    /* 記号の索引: 数 (4 バイト、大きい桁から)、各記号の入っている .o の位置、名前 */
    ar_header(out, "/", idx_size, "0");
    put_be32(out, (unsigned long)mc->nexports);
    for (i = 0; i < mc->nexports; i++) put_be32(out, (unsigned long)member_off);
    for (i = 0; i < mc->nexports; i++)
        sb_putn(out, mc->exports[i].name, strlen(mc->exports[i].name) + 1);
    if (idx_size & 1) sb_putc(out, '\n');
    /* .o */
    ar_header(out, "gps1.o/", (long long)obj->len, "644");
    sb_putn(out, obj->buf, obj->len);
    if (obj->len & 1) sb_putc(out, '\n');
}

/* ================================================================
 * .a を読む
 * ================================================================ */

typedef struct LSym {
    char     *name;
    int       global;
    int       is_func;
    int       sec;       /* SEC_*、未定義なら -1 */
    long long value;
    long long size;
} LSym;

typedef struct LRel {
    int       sec;       /* 書き込む場所のセクション (SEC_TEXT / SEC_DATA) */
    long long off;
    int       type;
    int       sym;
    long long addend;
} LRel;

typedef struct LImport {
    char *symbol;
    char *library;
} LImport;

typedef struct LLine {
    int   sec;
    long  off;
    long  len;
    char *text;
} LLine;

typedef struct LObj {
    char          *shown;
    unsigned char *bytes[SEC__COUNT];
    long long      size[SEC__COUNT];
    long long      align[SEC__COUNT];
    long long      shift[SEC__COUNT];   /* 取り込んだあとの、mc のセクションの中での先頭 */
    LSym          *syms;
    int            nsyms;
    LRel          *rels;
    int            nrels;
    LImport       *imports;
    int            nimports;
    LLine         *lines;
    int            nlines;
} LObj;

struct LibSet {
    LObj *objs;
    int   n;
};

LibSet *libset_new(void)
{
    return (LibSet *)xcalloc(1, sizeof(LibSet));
}

static void lobj_free(LObj *o)
{
    int i;

    free(o->shown);
    for (i = 0; i < SEC__COUNT; i++) free(o->bytes[i]);
    for (i = 0; i < o->nsyms; i++) free(o->syms[i].name);
    free(o->syms);
    free(o->rels);
    for (i = 0; i < o->nimports; i++) {
        free(o->imports[i].symbol);
        free(o->imports[i].library);
    }
    free(o->imports);
    for (i = 0; i < o->nlines; i++) free(o->lines[i].text);
    free(o->lines);
}

void libset_free(LibSet *ls)
{
    int i;

    if (ls == NULL) return;
    for (i = 0; i < ls->n; i++) lobj_free(&ls->objs[i]);
    free(ls->objs);
    free(ls);
}

static unsigned long long get_le(const unsigned char *p, int n)
{
    unsigned long long v = 0;
    int i;

    for (i = n - 1; i >= 0; i--) v = (v << 8) | p[i];
    return v;
}

/* buf の中の [off, off+len) が範囲内か */
static int in_range(long long size, long long off, long long len)
{
    return off >= 0 && len >= 0 && off <= size && len <= size - off;
}

static const char *sec_names[SEC__COUNT] = { ".text", ".rodata", ".data", ".bss" };

/* .gps1 の中身を読む */
static int parse_info(LObj *o, const char *p, long long len)
{
    const char *end = p + len;
    const char *nl;
    char *line;
    char *t1;
    char *t2;

    if (len < (long long)strlen(GPS1_MAGIC) || memcmp(p, GPS1_MAGIC, strlen(GPS1_MAGIC)) != 0)
        return -1;
    p += strlen(GPS1_MAGIC);
    while (p < end) {
        nl = memchr(p, '\n', (size_t)(end - p));
        if (nl == NULL) nl = end;
        line = (char *)xmalloc((size_t)(nl - p) + 1);
        memcpy(line, p, (size_t)(nl - p));
        line[nl - p] = '\0';
        p = nl + 1;
        if (strncmp(line, "import\t", 7) == 0) {
            t1 = line + 7;
            t2 = strchr(t1, '\t');
            if (t2 != NULL) {
                *t2++ = '\0';
                o->imports = (LImport *)xrealloc(o->imports, sizeof(LImport) * (size_t)(o->nimports + 1));
                o->imports[o->nimports].symbol = xstrdup(t1);
                o->imports[o->nimports].library = xstrdup(t2);
                o->nimports++;
            }
        } else if (strncmp(line, "line\t", 5) == 0) {
            int sec;
            long off;
            long n;
            int used = 0;
            if (sscanf(line + 5, "%d\t%ld\t%ld\t%n", &sec, &off, &n, &used) >= 3 && used > 0
                && sec >= 0 && sec < SEC__COUNT) {
                o->lines = (LLine *)xrealloc(o->lines, sizeof(LLine) * (size_t)(o->nlines + 1));
                o->lines[o->nlines].sec = sec;
                o->lines[o->nlines].off = off;
                o->lines[o->nlines].len = n;
                o->lines[o->nlines].text = xstrdup(line + 5 + used);
                o->nlines++;
            }
        }
        free(line);
    }
    return 0;
}

/* .o を 1 つ読む。このソフトで作ったものでなければ -1 */
static int parse_obj(LObj *o, const unsigned char *b, long long size)
{
    long long shoff;
    int shnum;
    int shstrndx;
    const unsigned char *sh;
    const unsigned char *shs;
    long long shs_size;
    int secmap[64];
    int i;
    int k;
    int symtab = -1;
    int gps1 = -1;

    if (size < 64 || memcmp(b, "\x7f" "ELF", 4) != 0 || b[4] != 2 || b[5] != 1) return -1;
    if (get_le(b + 16, 2) != 1 || get_le(b + 18, 2) != 62) return -1;
    shoff = (long long)get_le(b + 40, 8);
    shnum = (int)get_le(b + 60, 2);
    shstrndx = (int)get_le(b + 62, 2);
    if (get_le(b + 58, 2) != 64 || shnum <= 0 || shnum > 64 || shstrndx >= shnum) return -1;
    if (!in_range(size, shoff, 64LL * shnum)) return -1;
#define SH(i) (b + shoff + 64LL * (i))
    sh = SH(shstrndx);
    if (!in_range(size, (long long)get_le(sh + 24, 8), (long long)get_le(sh + 32, 8))) return -1;
    shs = b + get_le(sh + 24, 8);
    shs_size = (long long)get_le(sh + 32, 8);

    /* セクションの名前で、どれが何かを決める */
    for (i = 0; i < shnum; i++) {
        long long name;
        long long off;
        long long sz;
        int type;
        const char *nm;
        sh = SH(i);
        secmap[i] = -1;
        name = (long long)get_le(sh, 4);
        type = (int)get_le(sh + 4, 4);
        off = (long long)get_le(sh + 24, 8);
        sz = (long long)get_le(sh + 32, 8);
        if (name >= shs_size) return -1;
        nm = (const char *)shs + name;
        if (memchr(nm, '\0', (size_t)(shs_size - name)) == NULL) return -1;
        if (type != 8 && !in_range(size, off, sz)) return -1;
        for (k = 0; k < SEC__COUNT; k++) {
            if (strcmp(nm, sec_names[k]) != 0) continue;
            secmap[i] = k;
            o->size[k] = sz;
            o->align[k] = (long long)get_le(sh + 48, 8);
            if (o->align[k] < 1 || o->align[k] > 4096) o->align[k] = 16;
            if (k != SEC_BSS && sz > 0) {
                o->bytes[k] = (unsigned char *)xmalloc((size_t)sz);
                memcpy(o->bytes[k], b + off, (size_t)sz);
            }
        }
        if (type == 2) symtab = i;
        if (strcmp(nm, ".gps1") == 0) gps1 = i;
    }
    if (gps1 < 0 || symtab < 0) return -1;
    sh = SH(gps1);
    if (parse_info(o, (const char *)b + get_le(sh + 24, 8), (long long)get_le(sh + 32, 8)) != 0)
        return -1;

    /* 記号 */
    {
        const unsigned char *st;
        const unsigned char *strs;
        long long nst;
        long long strs_size;
        int link;
        sh = SH(symtab);
        st = b + get_le(sh + 24, 8);
        nst = (long long)get_le(sh + 32, 8) / 24;
        link = (int)get_le(sh + 40, 4);
        if (link <= 0 || link >= shnum) return -1;
        strs = b + get_le(SH(link) + 24, 8);
        strs_size = (long long)get_le(SH(link) + 32, 8);
        if (nst > 100000) return -1;
        o->syms = (LSym *)xcalloc((size_t)nst + 1, sizeof(LSym));
        o->nsyms = (int)nst;
        for (i = 0; i < nst; i++) {
            const unsigned char *e = st + 24LL * i;
            long long name = (long long)get_le(e, 4);
            int info = e[4];
            int shndx = (int)get_le(e + 6, 2);
            LSym *s = &o->syms[i];
            if (name >= strs_size || memchr(strs + name, '\0', (size_t)(strs_size - name)) == NULL)
                return -1;
            s->name = xstrdup((const char *)strs + name);
            s->global = (info >> 4) == 1;
            s->is_func = (info & 15) == 2;
            s->sec = (shndx > 0 && shndx < shnum) ? secmap[shndx] : -1;
            if (shndx > 0 && shndx < shnum && s->sec < 0) return -1;
            s->value = (long long)get_le(e + 8, 8);
            s->size = (long long)get_le(e + 16, 8);
            if (s->sec >= 0 && !in_range(o->size[s->sec], s->value, 0)) return -1;
        }
    }

    /* 再配置 */
    for (i = 0; i < shnum; i++) {
        const unsigned char *r;
        long long nr;
        int target;
        sh = SH(i);
        if (get_le(sh + 4, 4) != 4) continue;           /* SHT_RELA */
        target = (int)get_le(sh + 44, 4);
        if (target <= 0 || target >= shnum || secmap[target] < 0) return -1;
        r = b + get_le(sh + 24, 8);
        nr = (long long)get_le(sh + 32, 8) / 24;
        for (k = 0; k < nr; k++) {
            const unsigned char *e = r + 24LL * k;
            unsigned long long inf = get_le(e + 8, 8);
            LRel *x;
            o->rels = (LRel *)xrealloc(o->rels, sizeof(LRel) * (size_t)(o->nrels + 1));
            x = &o->rels[o->nrels++];
            x->sec = secmap[target];
            x->off = (long long)get_le(e, 8);
            x->type = (int)(inf & 0xffffffffULL);
            x->sym = (int)(inf >> 32);
            x->addend = (long long)get_le(e + 16, 8);
            if (x->sym <= 0 || x->sym >= o->nsyms) return -1;
            if (!in_range(o->size[x->sec], x->off, x->type == R_X86_64_64 ? 8 : 4)) return -1;
        }
    }
#undef SH
    return 0;
}

int libset_load(LibSet *ls, const char *path, const char *shown, DiagList *dl)
{
    FILE *fp;
    unsigned char *buf;
    long long size;
    long long pos;
    long n;
    int found = 0;

    fp = fopen(path, "rb");
    if (fp == NULL) {
        diag_add(dl, DG_LIB_OPEN, NULL, -1, shown);
        return -1;
    }
    fseek(fp, 0, SEEK_END);
    n = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (n < 0 || n > 256L * 1024 * 1024) {
        fclose(fp);
        diag_add(dl, DG_LIB_OPEN, NULL, -1, shown);
        return -1;
    }
    size = n;
    buf = (unsigned char *)xmalloc((size_t)size + 1);
    if ((long long)fread(buf, 1, (size_t)size, fp) != size) {
        fclose(fp);
        free(buf);
        diag_add(dl, DG_LIB_OPEN, NULL, -1, shown);
        return -1;
    }
    fclose(fp);

    if (size < 8 || memcmp(buf, "!<arch>\n", 8) != 0) goto bad;
    pos = 8;
    while (pos + 60 <= size) {
        char name[17];
        char num[11];
        long long msize;
        const unsigned char *h = buf + pos;
        if (h[58] != '`' || h[59] != '\n') goto bad;
        memcpy(name, h, 16);
        name[16] = '\0';
        memcpy(num, h + 48, 10);
        num[10] = '\0';
        msize = atoll(num);
        if (!in_range(size, pos + 60, msize)) goto bad;
        if (name[0] != '/') {
            LObj o;
            memset(&o, 0, sizeof(o));
            if (parse_obj(&o, buf + pos + 60, msize) != 0) {
                lobj_free(&o);
                goto bad;
            }
            o.shown = xstrdup(shown);
            ls->objs = (LObj *)xrealloc(ls->objs, sizeof(LObj) * (size_t)(ls->n + 1));
            ls->objs[ls->n++] = o;
            found++;
        }
        pos += 60 + msize + (msize & 1);
    }
    if (found == 0) goto bad;
    free(buf);
    return 0;

bad:
    free(buf);
    diag_add(dl, DG_LIB_FORMAT, NULL, -1, shown);
    return -1;
}

int libset_nimports(const LibSet *ls)
{
    int i;
    int n = 0;

    for (i = 0; i < ls->n; i++) n += ls->objs[i].nimports;
    return n;
}

void libset_import(const LibSet *ls, int i, const char **symbol, const char **library)
{
    int k;

    for (k = 0; k < ls->n; k++) {
        if (i < ls->objs[k].nimports) {
            *symbol = ls->objs[k].imports[i].symbol;
            *library = ls->objs[k].imports[i].library;
            return;
        }
        i -= ls->objs[k].nimports;
    }
    *symbol = NULL;
    *library = NULL;
}

/* ================================================================
 * 取り込む (リンク)
 * ================================================================ */

/* 記号の場所 (取り込んだあと) */
typedef struct GSym {
    const char *name;
    int         sec;
    long long   off;
} GSym;

static const GSym *gsym_find(const GSym *g, int n, const char *name)
{
    int i;

    for (i = 0; i < n; i++)
        if (strcmp(g[i].name, name) == 0) return &g[i];
    return NULL;
}

int libset_link(LibSet *ls, MCode *mc, int must_resolve, DiagList *dl)
{
    GSym *g;
    int ng = 0;
    int cap = 0;
    int i;
    int k;
    int s;
    int errors = 0;
    char t[600];

    g = NULL;
    /* 1. セクションをつなげて、記号の場所を決める */
    for (i = 0; i < ls->n; i++) {
        LObj *o = &ls->objs[i];
        mcode_align(mc, SEC_TEXT, 16, 0xCC);
        snprintf(t, sizeof(t), "; ==== library: %s ====", o->shown);
        mcode_line(mc, SEC_TEXT, mc->sec[SEC_TEXT].size, 0, "");
        mcode_line(mc, SEC_TEXT, mc->sec[SEC_TEXT].size, 0, t);
        for (s = 0; s < SEC__COUNT; s++) {
            mcode_align(mc, s, o->align[s] > 16 ? o->align[s] : 16, s == SEC_TEXT ? 0xCC : 0);
            o->shift[s] = mc->sec[s].size;
            mcode_put(mc, s, o->bytes[s], (long)o->size[s]);
            if (o->size[s] > mc->sec[s].align && o->align[s] > mc->sec[s].align)
                mc->sec[s].align = o->align[s];
        }
        for (k = 0; k < o->nlines; k++) {
            const LLine *l = &o->lines[k];
            if (l->off < 0 || l->len < 0 || l->off + l->len > o->size[l->sec]) continue;
            mcode_line(mc, l->sec, (long)(o->shift[l->sec] + l->off), l->len, l->text);
        }
        for (k = 0; k < o->nsyms; k++) {
            const LSym *y = &o->syms[k];
            if (!y->global || y->sec < 0) continue;
            if (gsym_find(g, ng, y->name) != NULL) {
                diag_add(dl, DG_DUP_SYMBOL, NULL, -1, y->name);
                errors++;
                continue;
            }
            if (ng == cap) {
                cap = cap ? cap * 2 : 32;
                g = (GSym *)xrealloc(g, sizeof(GSym) * (size_t)cap);
            }
            g[ng].name = y->name;
            g[ng].sec = y->sec;
            g[ng].off = o->shift[y->sec] + y->value;
            ng++;
            /* ライブラリを作るときは、取り込んだ記号もそのまま外に見せる */
            mcode_export(mc, y->name, y->sec, (long)(o->shift[y->sec] + y->value),
                         (long)y->size, y->is_func);
        }
    }

    /* 2. ライブラリの中の再配置 */
    for (i = 0; i < ls->n; i++) {
        LObj *o = &ls->objs[i];
        for (k = 0; k < o->nrels; k++) {
            const LRel *r = &o->rels[k];
            const LSym *y = &o->syms[r->sym];
            long long at = o->shift[r->sec] + r->off;
            if (r->sec == SEC_TEXT && (r->type == R_X86_64_PC32 || r->type == R_X86_64_PLT32)) {
                int ysec;
                long long yoff;
                if (y->sec >= 0) {
                    ysec = y->sec;
                    yoff = o->shift[y->sec] + y->value;
                } else {
                    const GSym *gs = gsym_find(g, ng, y->name);
                    if (gs == NULL) {
                        /* ほかのライブラリにあるかもしれない。あとでつなぐ */
                        mcode_reloc_sym(mc, (long)at, (long)(at + 4), y->name, MR_REL32);
                        continue;
                    }
                    ysec = gs->sec;
                    yoff = gs->off;
                }
                mcode_reloc(mc, (long)at, (long)(at + 4), ysec, (long)(yoff + r->addend + 4), MR_REL32);
            } else if (r->sec == SEC_DATA && r->type == R_X86_64_64 && y->sec < 0 && r->addend == 0) {
                const char *lib = NULL;
                int j;
                for (j = 0; j < o->nimports; j++)
                    if (strcmp(o->imports[j].symbol, y->name) == 0) lib = o->imports[j].library;
                if (lib == NULL) {
                    diag_add(dl, DG_LIB_FORMAT, NULL, -1, o->shown);
                    errors++;
                    continue;
                }
                mcode_import(mc, y->name, lib, (long)at);
            } else {
                diag_add(dl, DG_LIB_FORMAT, NULL, -1, o->shown);
                errors++;
            }
        }
    }

    /* 3. 場所の決まっていなかった記号をつなぐ */
    for (i = 0; i < mc->nrelocs; i++) {
        MReloc *r = &mc->relocs[i];
        const GSym *gs;
        if (r->sym == NULL) continue;
        gs = gsym_find(g, ng, r->sym);
        if (gs == NULL) {
            if (must_resolve) {
                int j;
                /* 同じ名前は 1 回だけ知らせる */
                for (j = 0; j < i; j++)
                    if (mc->relocs[j].sym != NULL && strcmp(mc->relocs[j].sym, r->sym) == 0) break;
                if (j == i) {
                    diag_add(dl, DG_UNDEF_SYMBOL, NULL, -1, r->sym);
                    errors++;
                }
            }
            continue;
        }
        r->sec = gs->sec;
        r->off = (long)gs->off;
        free(r->sym);
        r->sym = NULL;
    }
    if (must_resolve && errors == 0) {
        for (i = 0; i < mc->nrelocs; i++)
            if (mc->relocs[i].sym != NULL) errors++;
    }
    free(g);
    return errors ? -1 : 0;
}
