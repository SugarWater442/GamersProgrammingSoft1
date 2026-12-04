/*
 * image.c -- ELF64 実行ファイルと生のバイナリを作る
 *
 * ELF の形 (System V ABI / ELF-64 Object File Format より):
 *   ELF ヘッダ (64 バイト)
 *   プログラムヘッダ (56 バイト × 個数)
 *   命令 (text) … 定数 (rodata)           ← 1 つ目の LOAD (R+X)
 *   (4096 バイト境界まで 0 で埋める)
 *   データ (data)                         ← 2 つ目の LOAD (R+W)、bss はメモリ上だけ
 *
 * ゲーマー式普通のプログラミングソフト1号 (Gamer's Programming Soft 1)
 * MIT License
 */
#include <stdlib.h>
#include <string.h>
#include "../core/util.h"
#include "image.h"

#define PAGE 0x1000LL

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

/* f の大きさが len になるまで 0 を足す */
static void pad_to(StrBuf *f, long long len)
{
    static const char zero[64] = { 0 };

    while ((long long)f->len < len) {
        long long n = len - (long long)f->len;
        if (n > 64) n = 64;
        sb_putn(f, zero, (size_t)n);
    }
}

static void put_sec(StrBuf *f, const MSection *s)
{
    if (s->size > 0 && s->bytes != NULL) sb_putn(f, (const char *)s->bytes, (size_t)s->size);
}

/* 動的リンクの情報 (外部ルーチンを使うとき・共有ライブラリのとき) */
#define INTERP "/lib64/ld-linux-x86-64.so.2"

typedef struct DynInfo {
    StrBuf    str;        /* 文字列表 (.dynstr) */
    long     *lib_name;   /* 各ライブラリ名の文字列表での位置 */
    int       nlibs;
    long     *sym_name;   /* 各関数名の位置 (imports と同じ順) */
    long     *exp_name;   /* 外に見せる記号の名前の位置 (exports と同じ順) */
    long      runpath;    /* "$ORIGIN" (実行ファイルと同じフォルダの .so を探す) */
    long      soname;     /* 共有ライブラリ自身の名前 */
} DynInfo;

static long dynstr_add(DynInfo *d, const char *s)
{
    long at = (long)d->str.len;

    sb_putn(&d->str, s, strlen(s) + 1);
    return at;
}

static void dyn_build(const MCode *mc, DynInfo *d, int shared, const char *soname)
{
    int i;
    int j;

    sb_init(&d->str);
    sb_putc(&d->str, '\0');
    d->lib_name = (long *)xcalloc((size_t)mc->nimports + 1, sizeof(long));
    d->sym_name = (long *)xcalloc((size_t)mc->nimports + 1, sizeof(long));
    d->exp_name = (long *)xcalloc((size_t)mc->nexports + 1, sizeof(long));
    d->nlibs = 0;
    for (i = 0; i < mc->nimports; i++) {
        /* 同じライブラリは 1 回だけ */
        for (j = 0; j < i; j++)
            if (strcmp(mc->imports[j].library, mc->imports[i].library) == 0) break;
        if (j == i) d->lib_name[d->nlibs++] = dynstr_add(d, mc->imports[i].library);
    }
    for (i = 0; i < mc->nimports; i++) d->sym_name[i] = dynstr_add(d, mc->imports[i].symbol);
    if (shared)
        for (i = 0; i < mc->nexports; i++)
            if (mc->exports[i].is_func) d->exp_name[i] = dynstr_add(d, mc->exports[i].name);
    d->runpath = dynstr_add(d, "$ORIGIN");
    d->soname = (shared && soname != NULL) ? dynstr_add(d, soname) : 0;
}

static void dyn_free(DynInfo *d)
{
    sb_free(&d->str);
    free(d->lib_name);
    free(d->sym_name);
    free(d->exp_name);
}

static void phdr(StrBuf *f, int type, int flags, long long off, long long vaddr,
                 long long filesz, long long memsz, long long align)
{
    put_le(f, (unsigned long long)type, 4);
    put_le(f, (unsigned long long)flags, 4);
    put_le(f, (unsigned long long)off, 8);
    put_le(f, (unsigned long long)vaddr, 8);
    put_le(f, (unsigned long long)vaddr, 8);
    put_le(f, (unsigned long long)filesz, 8);
    put_le(f, (unsigned long long)memsz, 8);
    put_le(f, (unsigned long long)align, 8);
}

static void dyn_entry(StrBuf *f, long long tag, long long val)
{
    put_le(f, (unsigned long long)tag, 8);
    put_le(f, (unsigned long long)val, 8);
}

/* セクションヘッダ 1 つ (64 バイト) */
static void shdr(StrBuf *f, long name, int type, long long flags, long long addr,
                 long long off, long long size, int link, int info, long long align,
                 long long entsize)
{
    put_le(f, (unsigned long long)name, 4);
    put_le(f, (unsigned long long)type, 4);
    put_le(f, (unsigned long long)flags, 8);
    put_le(f, (unsigned long long)addr, 8);
    put_le(f, (unsigned long long)off, 8);
    put_le(f, (unsigned long long)size, 8);
    put_le(f, (unsigned long long)link, 4);
    put_le(f, (unsigned long long)info, 4);
    put_le(f, (unsigned long long)align, 8);
    put_le(f, (unsigned long long)entsize, 8);
}

/* 共有ライブラリのセクションの番号 (外に見せる記号の st_shndx に使う) */
static const int so_shndx[SEC__COUNT] = { 5, 6, 8, 9 };

/*
 * 実行ファイル (shared = 0) と共有ライブラリ (shared = 1) の形:
 *   ELF ヘッダ、プログラムヘッダ
 *   (実行ファイルで外部ルーチンを使うとき) PHDR・動的リンカの名前 (INTERP)
 *   命令・定数
 *   (動的リンクのとき) 記号の表 (dynsym)、文字列表 (dynstr)、ハッシュ表 (hash)、書き込み指示 (rela)
 *   --- 4096 バイト境界 ---
 *   (動的リンクのとき) 動的セクション (dynamic)、データ (GOT を含む)、bss
 *   (共有ライブラリのとき) セクションの名前の表とセクションヘッダ (ld などのツールが読めるように)
 * 動的リンカ (ld-linux) が rela を見て、GOT に関数の番地を書き込んでくれる。
 * 共有ライブラリは番地 0 から始まる形で作り、どこに読み込まれても動く
 * (命令はデータを rip からの相対で指すので、番地を直す必要がない)。
 */
int image_elf64(MCode *mc, long long base[SEC__COUNT], StrBuf *file, int shared,
                const char *soname)
{
    long long vb;
    long long hdr;
    long long off;
    long long interp_off = 0;
    long long text_off;
    long long ro_off;
    long long dynsym_off = 0;
    long long dynstr_off = 0;
    long long hash_off = 0;
    long long rela_off = 0;
    long long seg1_end;
    long long data_off;
    long long dynamic_off = 0;
    long long data_start;
    long long bss_end;
    long long shstr_off = 0;
    long long sh_off = 0;
    int nph;
    int has_rw;
    int dyn;
    int ndyn = 0;
    int nsym;
    int nexp;
    int i;
    DynInfo d;
    static const char shstr[] =
        "\0.dynsym\0.dynstr\0.hash\0.rela.dyn\0.text\0.rodata\0.dynamic\0.data\0.bss\0.shstrtab";

    vb = shared ? 0 : ELF_BASE;
    dyn = shared || mc->nimports > 0;
    /* 共有ライブラリで外に見せるのはルーチンだけ。データを見せると、使う側の実行ファイルが
       写しを持ち (コピー再配置)、ライブラリの中の命令と別の場所になってしまうため */
    nexp = 0;
    if (shared)
        for (i = 0; i < mc->nexports; i++)
            if (mc->exports[i].is_func) nexp++;
    has_rw = dyn || mc->sec[SEC_DATA].size > 0 || mc->sec[SEC_BSS].size > 0;
    if (shared) nph = 3;                       /* LOAD, LOAD, DYNAMIC */
    else nph = dyn ? 5 : (has_rw ? 2 : 1);     /* PHDR, INTERP, LOAD, LOAD, DYNAMIC */
    nsym = 1 + mc->nimports + nexp;
    hdr = 64 + 56 * nph;
    off = hdr;
    if (dyn) dyn_build(mc, &d, shared, soname);
    if (dyn && !shared) {
        interp_off = off;
        off += (long long)sizeof(INTERP);
    }
    text_off = align_up(off, 16);
    ro_off = align_up(text_off + mc->sec[SEC_TEXT].size, 16);
    off = ro_off + mc->sec[SEC_RODATA].size;
    if (dyn) {
        dynsym_off = align_up(off, 8);
        dynstr_off = dynsym_off + 24LL * nsym;
        hash_off = align_up(dynstr_off + (long long)d.str.len, 8);
        rela_off = align_up(hash_off + 4LL * (2 + 1 + nsym), 8);
        off = rela_off + 24LL * mc->nimports;
        ndyn = d.nlibs + 6 + (mc->nimports > 0 ? 3 : 0) + 1 + (d.soname ? 1 : 0);
    }
    seg1_end = off;
    data_off = align_up(seg1_end, PAGE);
    dynamic_off = data_off;
    data_start = dyn ? align_up(dynamic_off + 16LL * ndyn, 16) : data_off;

    base[SEC_TEXT] = vb + text_off;
    base[SEC_RODATA] = vb + ro_off;
    base[SEC_DATA] = vb + data_start;
    base[SEC_BSS] = align_up(base[SEC_DATA] + mc->sec[SEC_DATA].size, 16);
    bss_end = base[SEC_BSS] + mc->sec[SEC_BSS].size;

    if (mcode_apply_relocs(mc, base) != 0) {
        if (dyn) dyn_free(&d);
        return -1;
    }
    if (file == NULL) {
        if (dyn) dyn_free(&d);
        return 0;
    }
    if (shared) {
        shstr_off = data_start + mc->sec[SEC_DATA].size;
        sh_off = align_up(shstr_off + (long long)sizeof(shstr), 8);
    }

    /* ---- ELF ヘッダ ---- */
    sb_putn(file, "\x7f" "ELF", 4);
    put_le(file, 2, 1);          /* 64 ビット */
    put_le(file, 1, 1);          /* リトルエンディアン */
    put_le(file, 1, 1);          /* 版 */
    put_le(file, 0, 1);          /* System V */
    pad_to(file, 16);
    put_le(file, shared ? 3 : 2, 2);   /* e_type: 共有ライブラリ / 実行ファイル */
    put_le(file, 62, 2);         /* e_machine: x86-64 */
    put_le(file, 1, 4);          /* e_version */
    put_le(file, shared ? 0 : (unsigned long long)(base[SEC_TEXT] + mc->entry), 8); /* e_entry */
    put_le(file, 64, 8);         /* e_phoff */
    put_le(file, (unsigned long long)sh_off, 8);   /* e_shoff (実行ファイルはセクションヘッダなし) */
    put_le(file, 0, 4);          /* e_flags */
    put_le(file, 64, 2);         /* e_ehsize */
    put_le(file, 56, 2);         /* e_phentsize */
    put_le(file, (unsigned long long)nph, 2);
    put_le(file, 64, 2);         /* e_shentsize */
    put_le(file, shared ? 11 : 0, 2);   /* e_shnum */
    put_le(file, shared ? 10 : 0, 2);   /* e_shstrndx */

    /* ---- プログラムヘッダ ---- */
    if (dyn && !shared) {
        phdr(file, 6, 4, 64, vb + 64, 56LL * nph, 56LL * nph, 8);              /* PT_PHDR */
        phdr(file, 3, 4, interp_off, vb + interp_off,
             (long long)sizeof(INTERP), (long long)sizeof(INTERP), 1);         /* PT_INTERP */
    }
    /* 命令と定数 (読み + 実行) */
    phdr(file, 1, 5, 0, vb, seg1_end, seg1_end, PAGE);
    /* データと bss (読み + 書き) */
    if (has_rw)
        phdr(file, 1, 6, data_off, vb + data_off,
             data_start - data_off + mc->sec[SEC_DATA].size,
             bss_end - (vb + data_off), PAGE);
    if (dyn)
        phdr(file, 2, 6, dynamic_off, vb + dynamic_off,
             16LL * ndyn, 16LL * ndyn, 8);                                     /* PT_DYNAMIC */

    if (dyn && !shared) {
        pad_to(file, interp_off);
        sb_putn(file, INTERP, sizeof(INTERP));
    }
    pad_to(file, text_off);
    put_sec(file, &mc->sec[SEC_TEXT]);
    pad_to(file, ro_off);
    put_sec(file, &mc->sec[SEC_RODATA]);

    if (dyn) {
        /* dynsym: 0 番は空。借りる関数は「大域・関数・未定義」(st_info 0x12) */
        pad_to(file, dynsym_off);
        pad_to(file, dynsym_off + 24);
        for (i = 0; i < mc->nimports; i++) {
            put_le(file, (unsigned long long)d.sym_name[i], 4);  /* st_name */
            put_le(file, 0x12, 1);                                 /* st_info */
            put_le(file, 0, 1);                                    /* st_other */
            put_le(file, 0, 2);                                    /* st_shndx */
            put_le(file, 0, 8);                                    /* st_value */
            put_le(file, 0, 8);                                    /* st_size */
        }
        /* 外に見せる記号: 大域・関数 (0x12) / 大域・データ (0x11) */
        for (i = 0; shared && i < mc->nexports; i++) {
            const MExport *x = &mc->exports[i];
            if (!x->is_func) continue;
            put_le(file, (unsigned long long)d.exp_name[i], 4);
            put_le(file, x->is_func ? 0x12 : 0x11, 1);
            put_le(file, 0, 1);
            put_le(file, (unsigned long long)so_shndx[x->sec], 2);
            put_le(file, (unsigned long long)(base[x->sec] + x->off), 8);
            put_le(file, (unsigned long long)x->size, 8);
        }
        sb_putn(file, d.str.buf, d.str.len);
        /* hash: 入れ物 1 つに全部の記号をつなぐ (探すときは名前を順に比べる) */
        pad_to(file, hash_off);
        put_le(file, 1, 4);                                        /* nbucket */
        put_le(file, (unsigned long long)nsym, 4);                 /* nchain */
        put_le(file, (unsigned long long)(nsym - 1), 4);           /* bucket[0] */
        for (i = 0; i < nsym; i++) put_le(file, (unsigned long long)(i > 0 ? i - 1 : 0), 4);
        /* rela: GOT に関数の番地を書いてもらう (R_X86_64_GLOB_DAT = 6) */
        pad_to(file, rela_off);
        for (i = 0; i < mc->nimports; i++) {
            put_le(file, (unsigned long long)(base[SEC_DATA] + mc->imports[i].got), 8);
            put_le(file, ((unsigned long long)(i + 1) << 32) | 6ULL, 8);
            put_le(file, 0, 8);
        }

        /* dynamic */
        pad_to(file, dynamic_off);
        for (i = 0; i < d.nlibs; i++) dyn_entry(file, 1, d.lib_name[i]);   /* DT_NEEDED */
        if (d.soname) dyn_entry(file, 14, d.soname);                        /* DT_SONAME */
        dyn_entry(file, 29, d.runpath);                                     /* DT_RUNPATH */
        dyn_entry(file, 4, vb + hash_off);                                  /* DT_HASH */
        dyn_entry(file, 5, vb + dynstr_off);                                /* DT_STRTAB */
        dyn_entry(file, 6, vb + dynsym_off);                                /* DT_SYMTAB */
        dyn_entry(file, 10, (long long)d.str.len);                          /* DT_STRSZ */
        dyn_entry(file, 11, 24);                                            /* DT_SYMENT */
        if (mc->nimports > 0) {
            dyn_entry(file, 7, vb + rela_off);                              /* DT_RELA */
            dyn_entry(file, 8, 24LL * mc->nimports);                        /* DT_RELASZ */
            dyn_entry(file, 9, 24);                                         /* DT_RELAENT */
        }
        dyn_entry(file, 0, 0);                                              /* DT_NULL */
    }

    if (mc->sec[SEC_DATA].size > 0) {
        pad_to(file, data_start);
        put_sec(file, &mc->sec[SEC_DATA]);
    }

    if (shared) {
        /* セクションヘッダ (ld や readelf が中身を読めるように) */
        pad_to(file, shstr_off);
        sb_putn(file, shstr, sizeof(shstr));
        pad_to(file, sh_off);
        shdr(file, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
        shdr(file, 1, 11, 2, vb + dynsym_off, dynsym_off, 24LL * nsym, 2, 1, 8, 24);   /* .dynsym */
        shdr(file, 9, 3, 2, vb + dynstr_off, dynstr_off, (long long)d.str.len, 0, 0, 1, 0); /* .dynstr */
        shdr(file, 17, 5, 2, vb + hash_off, hash_off, 4LL * (2 + 1 + nsym), 1, 0, 8, 4); /* .hash */
        shdr(file, 23, 4, 2, vb + rela_off, rela_off, 24LL * mc->nimports, 1, 0, 8, 24); /* .rela.dyn */
        shdr(file, 33, 1, 6, base[SEC_TEXT], text_off, mc->sec[SEC_TEXT].size, 0, 0, 16, 0); /* .text */
        shdr(file, 39, 1, 2, base[SEC_RODATA], ro_off, mc->sec[SEC_RODATA].size, 0, 0, 16, 0); /* .rodata */
        shdr(file, 47, 6, 3, vb + dynamic_off, dynamic_off, 16LL * ndyn, 2, 0, 8, 16); /* .dynamic */
        shdr(file, 56, 1, 3, base[SEC_DATA], data_start, mc->sec[SEC_DATA].size, 0, 0, 16, 0); /* .data */
        shdr(file, 62, 8, 3, base[SEC_BSS], data_start + mc->sec[SEC_DATA].size,
             mc->sec[SEC_BSS].size, 0, 0, 16, 0);                                       /* .bss */
        shdr(file, 67, 3, 0, 0, shstr_off, (long long)sizeof(shstr), 0, 0, 1, 0);       /* .shstrtab */
    }
    if (dyn) dyn_free(&d);
    return 0;
}

long long image_flat_size(const MCode *mc, const long long base[SEC__COUNT])
{
    return base[SEC_BSS] - mc->org + mc->sec[SEC_BSS].size;
}

int image_flat(MCode *mc, long long base[SEC__COUNT], StrBuf *file)
{
    long long org = mc->org;

    base[SEC_TEXT] = org;
    base[SEC_RODATA] = align_up(org + mc->sec[SEC_TEXT].size, 16);
    base[SEC_DATA] = align_up(base[SEC_RODATA] + mc->sec[SEC_RODATA].size, 16);
    base[SEC_BSS] = align_up(base[SEC_DATA] + mc->sec[SEC_DATA].size, 16);

    if (mcode_apply_relocs(mc, base) != 0) return -1;
    if (file == NULL) return 0;

    put_sec(file, &mc->sec[SEC_TEXT]);
    if (mc->sec[SEC_RODATA].size > 0) {
        pad_to(file, base[SEC_RODATA] - org);
        put_sec(file, &mc->sec[SEC_RODATA]);
    }
    if (mc->sec[SEC_DATA].size > 0) {
        pad_to(file, base[SEC_DATA] - org);
        put_sec(file, &mc->sec[SEC_DATA]);
    }
    /* bss も 0 で埋めてファイルに入れる (読み込むだけで 0 になっているように) */
    if (mc->sec[SEC_BSS].size > 0) pad_to(file, base[SEC_BSS] - org + mc->sec[SEC_BSS].size);
    /* ブートセクタ: 510 バイトまで 0 で埋め、最後の 2 バイトを 55 AA にする */
    if (mc->boot) {
        pad_to(file, 510);
        sb_putc(file, (char)0x55);
        sb_putc(file, (char)0xAA);
    }
    return 0;
}
