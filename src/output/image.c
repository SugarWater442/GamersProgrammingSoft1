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
#include <string.h>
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

int image_elf64(MCode *mc, long long base[SEC__COUNT], StrBuf *file)
{
    long long hdr;
    long long text_off;
    long long ro_off;
    long long seg1_end;
    long long data_off;
    long long bss_end;
    int nph;
    int has_rw;

    has_rw = mc->sec[SEC_DATA].size > 0 || mc->sec[SEC_BSS].size > 0;
    nph = has_rw ? 2 : 1;
    hdr = 64 + 56 * nph;
    text_off = align_up(hdr, 16);
    ro_off = align_up(text_off + mc->sec[SEC_TEXT].size, 16);
    seg1_end = ro_off + mc->sec[SEC_RODATA].size;
    data_off = align_up(seg1_end, PAGE);

    base[SEC_TEXT] = ELF_BASE + text_off;
    base[SEC_RODATA] = ELF_BASE + ro_off;
    base[SEC_DATA] = ELF_BASE + data_off;
    base[SEC_BSS] = align_up(base[SEC_DATA] + mc->sec[SEC_DATA].size, 16);
    bss_end = base[SEC_BSS] + mc->sec[SEC_BSS].size;

    if (mcode_apply_relocs(mc, base) != 0) return -1;
    if (file == NULL) return 0;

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

    /* ---- プログラムヘッダ 1: 命令と定数 (読み + 実行) ---- */
    put_le(file, 1, 4);          /* PT_LOAD */
    put_le(file, 5, 4);          /* PF_R | PF_X */
    put_le(file, 0, 8);          /* p_offset */
    put_le(file, (unsigned long long)ELF_BASE, 8);   /* p_vaddr */
    put_le(file, (unsigned long long)ELF_BASE, 8);   /* p_paddr */
    put_le(file, (unsigned long long)seg1_end, 8);   /* p_filesz */
    put_le(file, (unsigned long long)seg1_end, 8);   /* p_memsz */
    put_le(file, (unsigned long long)PAGE, 8);       /* p_align */

    /* ---- プログラムヘッダ 2: データと bss (読み + 書き) ---- */
    if (has_rw) {
        put_le(file, 1, 4);
        put_le(file, 6, 4);      /* PF_R | PF_W */
        put_le(file, (unsigned long long)data_off, 8);
        put_le(file, (unsigned long long)base[SEC_DATA], 8);
        put_le(file, (unsigned long long)base[SEC_DATA], 8);
        put_le(file, (unsigned long long)mc->sec[SEC_DATA].size, 8);
        put_le(file, (unsigned long long)(bss_end - base[SEC_DATA]), 8);
        put_le(file, (unsigned long long)PAGE, 8);
    }

    pad_to(file, text_off);
    put_sec(file, &mc->sec[SEC_TEXT]);
    pad_to(file, ro_off);
    put_sec(file, &mc->sec[SEC_RODATA]);
    if (mc->sec[SEC_DATA].size > 0) {
        pad_to(file, data_off);
        put_sec(file, &mc->sec[SEC_DATA]);
    }
    return 0;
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
    return 0;
}
