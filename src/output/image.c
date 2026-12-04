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

/* 動的リンクの情報 (外部ルーチンを使うときだけ) */
#define INTERP "/lib64/ld-linux-x86-64.so.2"

typedef struct DynInfo {
    StrBuf    str;        /* 文字列表 (.dynstr) */
    long     *lib_name;   /* 各ライブラリ名の文字列表での位置 */
    int       nlibs;
    long     *sym_name;   /* 各関数名の位置 (imports と同じ順) */
} DynInfo;

static long dynstr_add(DynInfo *d, const char *s)
{
    long at = (long)d->str.len;

    sb_putn(&d->str, s, strlen(s) + 1);
    return at;
}

static void dyn_build(const MCode *mc, DynInfo *d)
{
    int i;
    int j;

    sb_init(&d->str);
    sb_putc(&d->str, '\0');
    d->lib_name = (long *)xcalloc((size_t)mc->nimports + 1, sizeof(long));
    d->sym_name = (long *)xcalloc((size_t)mc->nimports + 1, sizeof(long));
    d->nlibs = 0;
    for (i = 0; i < mc->nimports; i++) {
        /* 同じライブラリは 1 回だけ */
        for (j = 0; j < i; j++)
            if (strcmp(mc->imports[j].library, mc->imports[i].library) == 0) break;
        if (j == i) d->lib_name[d->nlibs++] = dynstr_add(d, mc->imports[i].library);
    }
    for (i = 0; i < mc->nimports; i++) d->sym_name[i] = dynstr_add(d, mc->imports[i].symbol);
}

static void dyn_free(DynInfo *d)
{
    sb_free(&d->str);
    free(d->lib_name);
    free(d->sym_name);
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

/*
 * 外部ルーチンを使うときの形 (動的リンク):
 *   ELF ヘッダ、プログラムヘッダ (PHDR, INTERP, LOAD, LOAD, DYNAMIC)
 *   動的リンカの名前 (INTERP)
 *   命令・定数
 *   関数名の表 (dynsym)、文字列表 (dynstr)、ハッシュ表 (hash)、書き込み指示 (rela)
 *   --- 4096 バイト境界 ---
 *   動的セクション (dynamic)、データ (GOT を含む)、bss
 * 動的リンカ (ld-linux) が rela を見て、GOT に関数の番地を書き込んでくれる。
 */
int image_elf64(MCode *mc, long long base[SEC__COUNT], StrBuf *file)
{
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
    int nph;
    int has_rw;
    int dyn;
    int ndyn = 0;
    int nsym;
    int i;
    DynInfo d;

    dyn = mc->nimports > 0;
    has_rw = dyn || mc->sec[SEC_DATA].size > 0 || mc->sec[SEC_BSS].size > 0;
    nph = dyn ? 5 : (has_rw ? 2 : 1);
    nsym = mc->nimports + 1;
    hdr = 64 + 56 * nph;
    off = hdr;
    if (dyn) {
        dyn_build(mc, &d);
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
        ndyn = d.nlibs + 9;
    }
    seg1_end = off;
    data_off = align_up(seg1_end, PAGE);
    dynamic_off = data_off;
    data_start = dyn ? align_up(dynamic_off + 16LL * ndyn, 16) : data_off;

    base[SEC_TEXT] = ELF_BASE + text_off;
    base[SEC_RODATA] = ELF_BASE + ro_off;
    base[SEC_DATA] = ELF_BASE + data_start;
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

    /* ---- ELF ヘッダ ---- */
    sb_putn(file, "\x7f" "ELF", 4);
    put_le(file, 2, 1);          /* 64 ビット */
    put_le(file, 1, 1);          /* リトルエンディアン */
    put_le(file, 1, 1);          /* 版 */
    put_le(file, 0, 1);          /* System V */
    pad_to(file, 16);
    put_le(file, 2, 2);          /* e_type: 実行ファイル */
    put_le(file, 62, 2);         /* e_machine: x86-64 */
    put_le(file, 1, 4);          /* e_version */
    put_le(file, (unsigned long long)(base[SEC_TEXT] + mc->entry), 8); /* e_entry */
    put_le(file, 64, 8);         /* e_phoff */
    put_le(file, 0, 8);          /* e_shoff (セクションヘッダなし) */
    put_le(file, 0, 4);          /* e_flags */
    put_le(file, 64, 2);         /* e_ehsize */
    put_le(file, 56, 2);         /* e_phentsize */
    put_le(file, (unsigned long long)nph, 2);
    put_le(file, 64, 2);         /* e_shentsize */
    put_le(file, 0, 2);          /* e_shnum */
    put_le(file, 0, 2);          /* e_shstrndx */

    /* ---- プログラムヘッダ ---- */
    if (dyn) {
        phdr(file, 6, 4, 64, ELF_BASE + 64, 56LL * nph, 56LL * nph, 8);          /* PT_PHDR */
        phdr(file, 3, 4, interp_off, ELF_BASE + interp_off,
             (long long)sizeof(INTERP), (long long)sizeof(INTERP), 1);           /* PT_INTERP */
    }
    /* 命令と定数 (読み + 実行) */
    phdr(file, 1, 5, 0, ELF_BASE, seg1_end, seg1_end, PAGE);
    /* データと bss (読み + 書き) */
    if (has_rw)
        phdr(file, 1, 6, data_off, ELF_BASE + data_off,
             data_start - data_off + mc->sec[SEC_DATA].size,
             bss_end - (ELF_BASE + data_off), PAGE);
    if (dyn)
        phdr(file, 2, 6, dynamic_off, ELF_BASE + dynamic_off,
             16LL * ndyn, 16LL * ndyn, 8);                                       /* PT_DYNAMIC */

    if (dyn) {
        pad_to(file, interp_off);
        sb_putn(file, INTERP, sizeof(INTERP));
    }
    pad_to(file, text_off);
    put_sec(file, &mc->sec[SEC_TEXT]);
    pad_to(file, ro_off);
    put_sec(file, &mc->sec[SEC_RODATA]);

    if (dyn) {
        /* dynsym: 0 番は空。関数は「大域・関数・未定義」(st_info 0x12) */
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
        sb_putn(file, d.str.buf, d.str.len);
        /* hash: 入れ物 1 つ、中身なし (この実行ファイルから他へ見せる関数は無い) */
        pad_to(file, hash_off);
        put_le(file, 1, 4);                                        /* nbucket */
        put_le(file, (unsigned long long)nsym, 4);                 /* nchain */
        put_le(file, 0, 4);                                        /* bucket[0] */
        for (i = 0; i < nsym; i++) put_le(file, 0, 4);             /* chain[] */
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
        dyn_entry(file, 4, ELF_BASE + hash_off);                          /* DT_HASH */
        dyn_entry(file, 5, ELF_BASE + dynstr_off);                        /* DT_STRTAB */
        dyn_entry(file, 6, ELF_BASE + dynsym_off);                        /* DT_SYMTAB */
        dyn_entry(file, 10, (long long)d.str.len);                        /* DT_STRSZ */
        dyn_entry(file, 11, 24);                                          /* DT_SYMENT */
        dyn_entry(file, 7, ELF_BASE + rela_off);                          /* DT_RELA */
        dyn_entry(file, 8, 24LL * mc->nimports);                          /* DT_RELASZ */
        dyn_entry(file, 9, 24);                                           /* DT_RELAENT */
        dyn_entry(file, 0, 0);                                            /* DT_NULL */
        dyn_free(&d);
    }

    if (mc->sec[SEC_DATA].size > 0) {
        pad_to(file, data_start);
        put_sec(file, &mc->sec[SEC_DATA]);
    }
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
