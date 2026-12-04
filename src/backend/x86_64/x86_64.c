/*
 * x86_64.c -- Intel64 (x86-64) 用のコード生成
 *
 * 中間表現の命令を、x86-64 の機械語 (オペコード) に直接変換する。
 * 外部のアセンブラは使わない。
 *
 * 命令の形 (Intel SDM の書き方):
 *   [66] [REX] オペコード [ModR/M] [SIB] [変位] [即値]
 *     66      … 16bit のとき付ける
 *     REX     … 0100WRXB。W=64bit、R=ModR/M の reg が r8〜r15、B=rm / base が r8〜r15
 *     ModR/M  … mod(2) reg(3) rm(3)
 *   データの場所は「RIP 相対」(mod=00 rm=101 + 32bit 変位) で指す。
 *   変位は置き場所が決まってから書き込む (再配置、mcode.h)。
 *
 * ゲーマー式普通のプログラミングソフト1号 (Gamer's Programming Soft 1)
 * MIT License
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include "../../core/util.h"
#include "../../core/chip.h"
#include "x86_64.h"

/* ================================================================
 * レジスタ
 * ================================================================ */

#define RK_GPR   0   /* 汎用レジスタ */
#define RK_SEG   1   /* セグメントレジスタ */
#define RK_CR    2   /* コントロールレジスタ */

typedef struct RegInfo {
    const char *name;
    int num;      /* 番号 (0〜15) */
    int size;     /* バイト数 */
    int kind;     /* RK_* */
    int high8;    /* ah ch dh bh */
    int rex8;     /* spl bpl sil dil (REX が必要) */
} RegInfo;

static const RegInfo regs[] = {
    { "rax", 0, 8, 0, 0, 0 }, { "rcx", 1, 8, 0, 0, 0 }, { "rdx", 2, 8, 0, 0, 0 },
    { "rbx", 3, 8, 0, 0, 0 }, { "rsp", 4, 8, 0, 0, 0 }, { "rbp", 5, 8, 0, 0, 0 },
    { "rsi", 6, 8, 0, 0, 0 }, { "rdi", 7, 8, 0, 0, 0 },
    { "r8", 8, 8, 0, 0, 0 },  { "r9", 9, 8, 0, 0, 0 },  { "r10", 10, 8, 0, 0, 0 },
    { "r11", 11, 8, 0, 0, 0 }, { "r12", 12, 8, 0, 0, 0 }, { "r13", 13, 8, 0, 0, 0 },
    { "r14", 14, 8, 0, 0, 0 }, { "r15", 15, 8, 0, 0, 0 },

    { "eax", 0, 4, 0, 0, 0 }, { "ecx", 1, 4, 0, 0, 0 }, { "edx", 2, 4, 0, 0, 0 },
    { "ebx", 3, 4, 0, 0, 0 }, { "esp", 4, 4, 0, 0, 0 }, { "ebp", 5, 4, 0, 0, 0 },
    { "esi", 6, 4, 0, 0, 0 }, { "edi", 7, 4, 0, 0, 0 },
    { "r8d", 8, 4, 0, 0, 0 },  { "r9d", 9, 4, 0, 0, 0 },  { "r10d", 10, 4, 0, 0, 0 },
    { "r11d", 11, 4, 0, 0, 0 }, { "r12d", 12, 4, 0, 0, 0 }, { "r13d", 13, 4, 0, 0, 0 },
    { "r14d", 14, 4, 0, 0, 0 }, { "r15d", 15, 4, 0, 0, 0 },

    { "ax", 0, 2, 0, 0, 0 }, { "cx", 1, 2, 0, 0, 0 }, { "dx", 2, 2, 0, 0, 0 },
    { "bx", 3, 2, 0, 0, 0 }, { "sp", 4, 2, 0, 0, 0 }, { "bp", 5, 2, 0, 0, 0 },
    { "si", 6, 2, 0, 0, 0 }, { "di", 7, 2, 0, 0, 0 },
    { "r8w", 8, 2, 0, 0, 0 },  { "r9w", 9, 2, 0, 0, 0 },  { "r10w", 10, 2, 0, 0, 0 },
    { "r11w", 11, 2, 0, 0, 0 }, { "r12w", 12, 2, 0, 0, 0 }, { "r13w", 13, 2, 0, 0, 0 },
    { "r14w", 14, 2, 0, 0, 0 }, { "r15w", 15, 2, 0, 0, 0 },

    { "al", 0, 1, 0, 0, 0 }, { "cl", 1, 1, 0, 0, 0 }, { "dl", 2, 1, 0, 0, 0 },
    { "bl", 3, 1, 0, 0, 0 },
    { "ah", 4, 1, 0, 1, 0 }, { "ch", 5, 1, 0, 1, 0 }, { "dh", 6, 1, 0, 1, 0 },
    { "bh", 7, 1, 0, 1, 0 },
    { "spl", 4, 1, 0, 0, 1 }, { "bpl", 5, 1, 0, 0, 1 }, { "sil", 6, 1, 0, 0, 1 },
    { "dil", 7, 1, 0, 0, 1 },
    { "r8b", 8, 1, 0, 0, 0 },  { "r9b", 9, 1, 0, 0, 0 },  { "r10b", 10, 1, 0, 0, 0 },
    { "r11b", 11, 1, 0, 0, 0 }, { "r12b", 12, 1, 0, 0, 0 }, { "r13b", 13, 1, 0, 0, 0 },
    { "r14b", 14, 1, 0, 0, 0 }, { "r15b", 15, 1, 0, 0, 0 },

    { "es", 0, 2, RK_SEG, 0, 0 }, { "cs", 1, 2, RK_SEG, 0, 0 }, { "ss", 2, 2, RK_SEG, 0, 0 },
    { "ds", 3, 2, RK_SEG, 0, 0 }, { "fs", 4, 2, RK_SEG, 0, 0 }, { "gs", 5, 2, RK_SEG, 0, 0 },

    { "cr0", 0, 8, RK_CR, 0, 0 }, { "cr2", 2, 8, RK_CR, 0, 0 }, { "cr3", 3, 8, RK_CR, 0, 0 },
    { "cr4", 4, 8, RK_CR, 0, 0 },
    { NULL, 0, 0, 0, 0, 0 }
};

static const RegInfo *reg_find(const char *name)
{
    int i;

    if (name == NULL) return NULL;
    for (i = 0; regs[i].name != NULL; i++)
        if (strcmp(regs[i].name, name) == 0) return &regs[i];
    return NULL;
}

int x86_64_reg_bits(const char *name)
{
    const RegInfo *r = reg_find(name);
    return r ? r->size * 8 : 0;
}

/* 番号と大きさから汎用レジスタの名前 (high8 は使わない) */
static const char *gpr_name(int num, int size)
{
    int i;

    for (i = 0; regs[i].name != NULL; i++)
        if (regs[i].kind == RK_GPR && regs[i].num == num && regs[i].size == size
            && !regs[i].high8)
            return regs[i].name;
    return "?";
}

/* ================================================================
 * オペランド (符号化用)
 * ================================================================ */

#define XK_NONE  0
#define XK_REG   1
#define XK_MEM   2
#define XK_IMM   3

#define REG_RAX  0
#define REG_RCX  1
#define REG_RDX  2
#define REG_RSP  4
#define REG_RBP  5
#define REG_R10  10
#define REG_R11  11

#define NO_BASE  (-1)    /* MEM: RIP 相対 */

typedef struct XOp {
    int        kind;      /* XK_* */
    int        size;      /* バイト数 (MEM は 0 のこともある) */
    int        reg;       /* REG: 番号 / MEM: 土台のレジスタ番号 (NO_BASE = RIP 相対) */
    int        rkind;     /* REG: RK_* */
    int        high8;
    int        rex8;
    const char *sym;      /* MEM (RIP 相対): 記号名 */
    long       disp;      /* MEM (土台あり): 変位 */
    long long  imm;       /* IMM: 値 */
    char       text[128]; /* 一覧用の文字 */
} XOp;

static const char *size_word(int size)
{
    switch (size) {
    case 1:  return "byte";
    case 2:  return "word";
    case 4:  return "dword";
    case 8:  return "qword";
    default: return "";
    }
}

static XOp xreg(int num, int size)
{
    XOp o;

    memset(&o, 0, sizeof(o));
    o.kind = XK_REG;
    o.reg = num;
    o.size = size;
    o.rkind = RK_GPR;
    snprintf(o.text, sizeof(o.text), "%s", gpr_name(num, size));
    return o;
}

static XOp xreg_info(const RegInfo *r)
{
    XOp o;

    memset(&o, 0, sizeof(o));
    o.kind = XK_REG;
    o.reg = r->num;
    o.size = r->size;
    o.rkind = r->kind;
    o.high8 = r->high8;
    o.rex8 = r->rex8;
    snprintf(o.text, sizeof(o.text), "%s", r->name);
    return o;
}

static XOp ximm(long long v)
{
    XOp o;

    memset(&o, 0, sizeof(o));
    o.kind = XK_IMM;
    o.imm = v;
    snprintf(o.text, sizeof(o.text), "%lld", v);
    return o;
}

/* RIP 相対のメモリ (name は一覧に出す名前) */
static XOp xmem_sym(const char *sym, const char *name, int size)
{
    XOp o;

    memset(&o, 0, sizeof(o));
    o.kind = XK_MEM;
    o.reg = NO_BASE;
    o.sym = sym;
    o.size = size;
    if (size) snprintf(o.text, sizeof(o.text), "%s [%s]", size_word(size), name ? name : sym);
    else snprintf(o.text, sizeof(o.text), "[%s]", name ? name : sym);
    return o;
}

/* [レジスタ] (asize = アドレスのレジスタの大きさ。64 ビットのコードでは 8) */
static XOp xmem_base_a(int base, int size, int asize)
{
    XOp o;

    memset(&o, 0, sizeof(o));
    o.kind = XK_MEM;
    o.reg = base;
    o.size = size;
    if (size) snprintf(o.text, sizeof(o.text), "%s [%s]", size_word(size), gpr_name(base, asize));
    else snprintf(o.text, sizeof(o.text), "[%s]", gpr_name(base, asize));
    return o;
}

static XOp xmem_base(int base, int size)
{
    return xmem_base_a(base, size, 8);
}

/* [rbp + disp] (スタックフレームの中のデータ) */
static XOp xmem_frame(long disp, int size, const char *name)
{
    XOp o;

    memset(&o, 0, sizeof(o));
    o.kind = XK_MEM;
    o.reg = REG_RBP;
    o.disp = disp;
    o.size = size;
    if (name != NULL && size)
        snprintf(o.text, sizeof(o.text), "%s [%s]", size_word(size), name);
    else if (name != NULL)
        snprintf(o.text, sizeof(o.text), "[%s]", name);
    else
        snprintf(o.text, sizeof(o.text), "%s [rbp%+ld]", size_word(size), disp);
    return o;
}

/* ================================================================
 * 出力の小物
 * ================================================================ */

typedef struct Sym {
    char *name;
    int   sec;
    long  off;
} Sym;

/* 場所がまだ決まっていない記号への相対アドレス */
typedef struct Fix {
    long  at;
    long  next;
    char *sym;
    int   kind;        /* MR_* */
    int   line;        /* 診断用 */
    const char *routine_id;
} Fix;

typedef struct Ctx {
    const IrProgram *prog;
    MCode           *mc;
    DiagList        *dl;
    const IrFunc    *func;
    const IrInsn    *in;
    int              bits;      /* 今のコードの大きさ (16 / 32 / 64) */
    int              errors;
    Sym             *syms;
    int              nsyms;
    int              cap_syms;
    Fix             *fixes;
    int              nfixes;
    int              cap_fixes;
} Ctx;

static void err(Ctx *c, int code, const char *arg)
{
    diag_add(c->dl, code, c->func ? c->func->routine_id : NULL,
             c->in ? c->in->line : -1, arg);
    c->errors++;
}

static void sym_define(Ctx *c, const char *name, int sec, long off)
{
    Sym *s;

    if (c->nsyms == c->cap_syms) {
        c->cap_syms = c->cap_syms ? c->cap_syms * 2 : 64;
        c->syms = (Sym *)xrealloc(c->syms, sizeof(Sym) * (size_t)c->cap_syms);
    }
    s = &c->syms[c->nsyms++];
    s->name = xstrdup(name);
    s->sec = sec;
    s->off = off;
}

static const Sym *sym_find(const Ctx *c, const char *name)
{
    int i;

    for (i = c->nsyms - 1; i >= 0; i--)
        if (strcmp(c->syms[i].name, name) == 0) return &c->syms[i];
    return NULL;
}

/* 一覧に見出し・コメントの行を足す */
static void note(Ctx *c, const char *fmt, const char *a, const char *b)
{
    char buf[512];

    snprintf(buf, sizeof(buf), fmt, a ? a : "", b ? b : "");
    mcode_line(c->mc, SEC_TEXT, c->mc->sec[SEC_TEXT].size, 0, buf);
}

/* 組み立て中の 1 命令 */
typedef struct Enc {
    unsigned char b[24];
    int           n;
    int           fix;       /* 番地を書く位置 (-1 = なし) */
    const char   *fix_sym;
    int           fix_kind;  /* MR_* */
} Enc;

static void enc_init(Enc *e)
{
    e->n = 0;
    e->fix = -1;
    e->fix_sym = NULL;
    e->fix_kind = MR_REL32;
}

static void enc_byte(Enc *e, int v)
{
    if (e->n < (int)sizeof(e->b)) e->b[e->n++] = (unsigned char)(v & 0xff);
}

static void enc_le(Enc *e, long long v, int nbytes)
{
    int i;

    for (i = 0; i < nbytes; i++) enc_byte(e, (int)((v >> (8 * i)) & 0xff));
}

/* できた命令を text に足す。text は一覧に出す文字 */
static void commit(Ctx *c, const Enc *e, const char *text)
{
    long start;
    Fix *f;

    start = c->mc->sec[SEC_TEXT].size;
    mcode_put(c->mc, SEC_TEXT, e->b, e->n);
    mcode_line(c->mc, SEC_TEXT, start, e->n, text);
    if (e->fix >= 0) {
        if (c->nfixes == c->cap_fixes) {
            c->cap_fixes = c->cap_fixes ? c->cap_fixes * 2 : 64;
            c->fixes = (Fix *)xrealloc(c->fixes, sizeof(Fix) * (size_t)c->cap_fixes);
        }
        f = &c->fixes[c->nfixes++];
        f->at = start + e->fix;
        f->next = start + e->n;
        f->sym = xstrdup(e->fix_sym);
        f->kind = e->fix_kind;
        f->line = c->in ? c->in->line : -1;
        f->routine_id = c->func ? c->func->routine_id : NULL;
    }
}

/* 中身の決まったバイト列だけの命令 */
static void raw(Ctx *c, const char *text, int n, ...)
{
    Enc e;
    va_list ap;
    int i;

    enc_init(&e);
    va_start(ap, n);
    for (i = 0; i < n; i++) enc_byte(&e, va_arg(ap, int));
    va_end(ap);
    commit(c, &e, text);
}

/*
 * ModR/M を使う命令を組み立てる。
 *   size    … オペランドの大きさ (2 なら 66、8 なら REX.W。0 = どちらも付けない)
 *   opc     … オペコード (1〜3 バイト)
 *   regf    … ModR/M の reg 欄 (レジスタ番号か /数字)
 *   regop   … reg 欄がレジスタならそのオペランド (REX の要否を調べる。NULL 可)
 *   rm      … rm 欄 (レジスタかメモリ)
 *   immsize … 後ろに付ける即値のバイト数 (0 = なし)
 * 成功 0。REX と ah などが一緒に使えないときは -1。
 */
/* オペランドの大きさを切り替える 66 が要るか (16 ビットのコードでは 32 ビットが切り替え側) */
static int need66(int size, int bits)
{
    return (size == 2 && bits != 16) || (size == 4 && bits == 16);
}

/* 16 ビットのアドレスで使えるレジスタの rm 欄 (bx=7 si=4 di=5 bp=6、それ以外 -1) */
static int rm16(int reg)
{
    switch (reg) {
    case 3: return 7;
    case 6: return 4;
    case 7: return 5;
    case 5: return 6;
    }
    return -1;
}

static int enc_rm(Enc *e, int bits, int size, const unsigned char *opc, int nopc,
                  int regf, const XOp *regop, const XOp *rm,
                  int immsize, long long imm)
{
    int rex;
    int need_rex;
    int has_high8;
    int mod;
    int rmbits;
    int i;

    enc_init(e);
    rex = 0;
    need_rex = 0;
    has_high8 = 0;
    if (size == 8) rex |= 8;
    if (regf >= 8) rex |= 4;
    if (rm->kind == XK_REG && rm->reg >= 8) rex |= 1;
    if (rm->kind == XK_MEM && rm->reg != NO_BASE && rm->reg >= 8) rex |= 1;
    if (regop != NULL && regop->kind == XK_REG) {
        if (regop->rex8) need_rex = 1;
        if (regop->high8) has_high8 = 1;
    }
    if (rm->kind == XK_REG) {
        if (rm->rex8) need_rex = 1;
        if (rm->high8) has_high8 = 1;
    }
    if (rex) need_rex = 1;
    if (need_rex && bits != 64) return -2;
    if (need_rex && has_high8) return -1;

    if (need66(size, bits)) enc_byte(e, 0x66);
    if (need_rex) enc_byte(e, 0x40 | rex);
    for (i = 0; i < nopc; i++) enc_byte(e, opc[i]);

    if (rm->kind == XK_REG) {
        enc_byte(e, 0xC0 | ((regf & 7) << 3) | (rm->reg & 7));
    } else if (rm->reg == NO_BASE && bits == 16) {
        /* 16 ビット: mod=00 rm=110 + 番地 16 ビット (あとで書く) */
        enc_byte(e, 0x06 | ((regf & 7) << 3));
        e->fix = e->n;
        e->fix_sym = rm->sym;
        e->fix_kind = MR_ABS16;
        enc_le(e, 0, 2);
    } else if (rm->reg == NO_BASE && bits == 32) {
        /* 32 ビット: mod=00 rm=101 + 番地 32 ビット */
        enc_byte(e, 0x05 | ((regf & 7) << 3));
        e->fix = e->n;
        e->fix_sym = rm->sym;
        e->fix_kind = MR_ABS32;
        enc_le(e, 0, 4);
    } else if (rm->reg == NO_BASE) {
        /* RIP 相対: mod=00 rm=101 + disp32 (あとで書く) */
        enc_byte(e, 0x05 | ((regf & 7) << 3));
        e->fix = e->n;
        e->fix_sym = rm->sym;
        enc_le(e, 0, 4);
    } else if (bits == 16) {
        /* 16 ビット: [bx] [si] [di] [bp+変位] */
        rmbits = rm16(rm->reg);
        if (rmbits < 0) return -3;
        if (rm->disp == 0 && rmbits != 6) mod = 0;
        else if (rm->disp >= -128 && rm->disp <= 127) mod = 1;
        else mod = 2;
        enc_byte(e, (mod << 6) | ((regf & 7) << 3) | rmbits);
        if (mod == 1) enc_le(e, rm->disp, 1);
        if (mod == 2) enc_le(e, rm->disp, 2);
    } else {
        rmbits = rm->reg & 7;
        if (rm->disp == 0 && rmbits != 5) mod = 0;   /* rbp / r13 は変位 0 を付ける */
        else if (rm->disp >= -128 && rm->disp <= 127) mod = 1;
        else mod = 2;
        enc_byte(e, (mod << 6) | ((regf & 7) << 3) | rmbits);
        if (rmbits == 4) enc_byte(e, 0x24); /* rsp / r12 は SIB が要る */
        if (mod == 1) enc_le(e, rm->disp, 1);
        if (mod == 2) enc_le(e, rm->disp, 4);
    }
    if (immsize > 0) enc_le(e, imm, immsize);
    return 0;
}

/* enc_rm して、だめなら診断を出す */
static void op_rm(Ctx *c, const char *text, int size, const unsigned char *opc, int nopc,
                  int regf, const XOp *regop, const XOp *rm, int immsize, long long imm)
{
    Enc e;
    int rc;

    rc = enc_rm(&e, c->bits, size, opc, nopc, regf, regop, rm, immsize, imm);
    if (rc == -3) {
        err(c, DG_BAD_POINTER, gpr_name(rm->reg, 2));
        return;
    }
    if (rc == -2) {
        const XOp *h = (rm->kind == XK_REG) ? rm : regop;
        if (rm->kind == XK_MEM && rm->reg != NO_BASE) err(c, DG_REG_64ONLY, gpr_name(rm->reg, 8));
        else err(c, DG_REG_64ONLY, h ? h->text : "?");
        return;
    }
    if (rc != 0) {
        const XOp *h = (rm->kind == XK_REG && rm->high8) ? rm : regop;
        err(c, DG_BAD_REG_USE, h ? h->text : "?");
        return;
    }
    commit(c, &e, text);
}

/* RIP 相対のメモリを使う op_rm (記号名 sym を一時的に指す) */
static void op_rm_sym(Ctx *c, const char *text, const unsigned char *opc, int regf,
                      const char *sym, const XOp *m)
{
    XOp x = *m;

    x.reg = NO_BASE;
    x.sym = sym;
    op_rm(c, text, 0, opc, 1, regf, NULL, &x, 0, 0);
}

/* 8bit なら base、それ以外は base+1 */
static int w_op(int size, int base)
{
    return size == 1 ? base : base + 1;
}

static int fits_s8(long long v)  { return v >= -128 && v <= 127; }
static int fits_s32(long long v) { return v >= -2147483648LL && v <= 2147483647LL; }

/* 大きさ size のビット列として見たときの符号付きの値 */
static long long sext_size(long long v, int size)
{
    if (size >= 8) return v;
    v &= (1LL << (size * 8)) - 1;
    if (v & (1LL << (size * 8 - 1))) v -= (1LL << (size * 8));
    return v;
}

/* bits の大きさに入る即値か */
static int imm_fits(long long v, int size)
{
    int bits = size * 8;

    if (bits >= 64 || bits == 0) return 1;
    if (v < 0) return v >= -(1LL << (bits - 1));
    return (unsigned long long)v <= (1ULL << bits) - 1;
}

static void imm_too_big(Ctx *c, long long v)
{
    char b[32];

    snprintf(b, sizeof(b), "%lld", v);
    err(c, DG_IMM_TOO_BIG, b);
}

static void text2(char *buf, size_t n, const char *mn, const XOp *a, const XOp *b)
{
    if (b != NULL) snprintf(buf, n, "%s %s, %s", mn, a->text, b->text);
    else if (a != NULL) snprintf(buf, n, "%s %s", mn, a->text);
    else snprintf(buf, n, "%s", mn);
}

/* ================================================================
 * 命令の符号化
 * ================================================================ */

/* mov a, b (a: REG/MEM、b: REG/MEM/IMM。大きさはそろっていること) */
static void x_mov(Ctx *c, const XOp *a, const XOp *b)
{
    char t[300];
    unsigned char opc;
    Enc e;
    int size = a->size;

    text2(t, sizeof(t), "mov", a, b);
    if (b->kind == XK_IMM) {
        if (a->kind == XK_REG && size == 8 && !fits_s32(b->imm)) {
            if (b->imm >= 0 && b->imm <= 0xFFFFFFFFLL) {
                /* mov r32, imm32 (上位 32bit は 0 になる) */
                enc_init(&e);
                if (a->reg >= 8) enc_byte(&e, 0x41);
                enc_byte(&e, 0xB8 + (a->reg & 7));
                enc_le(&e, b->imm, 4);
            } else {
                /* mov r64, imm64 */
                enc_init(&e);
                enc_byte(&e, 0x48 | (a->reg >= 8 ? 1 : 0));
                enc_byte(&e, 0xB8 + (a->reg & 7));
                enc_le(&e, b->imm, 8);
            }
            commit(c, &e, t);
            return;
        }
        if (a->kind == XK_REG && size != 8) {
            /* mov r, imm (B0+r / B8+r) */
            int need_rex = a->reg >= 8 || a->rex8;
            if (need_rex && c->bits != 64) { err(c, DG_REG_64ONLY, a->text); return; }
            enc_init(&e);
            if (need66(size, c->bits)) enc_byte(&e, 0x66);
            if (need_rex) enc_byte(&e, 0x40 | (a->reg >= 8 ? 1 : 0));
            enc_byte(&e, (size == 1 ? 0xB0 : 0xB8) + (a->reg & 7));
            enc_le(&e, b->imm, size);
            commit(c, &e, t);
            return;
        }
        /* mov r/m, imm (C6 /0 ib、C7 /0 iw/id) */
        opc = (unsigned char)w_op(size, 0xC6);
        op_rm(c, t, size, &opc, 1, 0, NULL, a, size == 8 ? 4 : size, b->imm);
        return;
    }
    if (b->kind == XK_REG && b->rkind == RK_SEG) {
        /* mov r/m16, Sreg (8C) */
        opc = 0x8C;
        op_rm(c, t, a->kind == XK_REG ? a->size : 0, &opc, 1, b->reg, NULL, a, 0, 0);
        return;
    }
    if (a->kind == XK_REG && a->rkind == RK_SEG) {
        /* mov Sreg, r/m16 (8E) */
        opc = 0x8E;
        op_rm(c, t, 0, &opc, 1, a->reg, NULL, b, 0, 0);
        return;
    }
    if (a->kind == XK_REG && a->rkind == RK_CR) {
        /* mov crN, r64 (0F 22) */
        unsigned char o2[2] = { 0x0F, 0x22 };
        op_rm(c, t, 0, o2, 2, a->reg, NULL, b, 0, 0);
        return;
    }
    if (b->kind == XK_REG && b->rkind == RK_CR) {
        /* mov r64, crN (0F 20) */
        unsigned char o2[2] = { 0x0F, 0x20 };
        op_rm(c, t, 0, o2, 2, b->reg, NULL, a, 0, 0);
        return;
    }
    if (b->kind == XK_REG) {
        /* mov r/m, r (88 / 89) */
        opc = (unsigned char)w_op(size, 0x88);
        op_rm(c, t, size, &opc, 1, b->reg, b, a, 0, 0);
        return;
    }
    /* mov r, r/m (8A / 8B) */
    opc = (unsigned char)w_op(size, 0x8A);
    op_rm(c, t, size, &opc, 1, a->reg, a, b, 0, 0);
}

/* add/or/and/sub/xor/cmp: /digit と 2 オペランド形のオペコード */
static const struct { const char *mn; int digit; int base; } alu_ops[] = {
    { "add", 0, 0x00 }, { "or", 1, 0x08 }, { "and", 4, 0x20 },
    { "sub", 5, 0x28 }, { "xor", 6, 0x30 }, { "cmp", 7, 0x38 }
};
#define ALU_ADD 0
#define ALU_OR  1
#define ALU_AND 2
#define ALU_SUB 3
#define ALU_XOR 4
#define ALU_CMP 5

static void x_alu(Ctx *c, int which, const XOp *a, const XOp *b)
{
    char t[300];
    unsigned char opc;
    int size = a->size;
    long long v;

    text2(t, sizeof(t), alu_ops[which].mn, a, b);
    if (b->kind == XK_IMM) {
        v = sext_size(b->imm, size);
        if (size == 1) {
            opc = 0x80;
            op_rm(c, t, size, &opc, 1, alu_ops[which].digit, NULL, a, 1, v);
        } else if (fits_s8(v)) {
            opc = 0x83;
            op_rm(c, t, size, &opc, 1, alu_ops[which].digit, NULL, a, 1, v);
        } else {
            opc = 0x81;
            op_rm(c, t, size, &opc, 1, alu_ops[which].digit, NULL, a, size == 2 ? 2 : 4, v);
        }
        return;
    }
    if (b->kind == XK_REG) {
        opc = (unsigned char)w_op(size, alu_ops[which].base);
        op_rm(c, t, size, &opc, 1, b->reg, b, a, 0, 0);
        return;
    }
    opc = (unsigned char)w_op(size, alu_ops[which].base + 2);
    op_rm(c, t, size, &opc, 1, a->reg, a, b, 0, 0);
}

/* F6/F7 の仲間: not=2 neg=3 div=6 idiv=7 */
static void x_f7(Ctx *c, const char *mn, int digit, const XOp *a)
{
    char t[300];
    unsigned char opc = (unsigned char)w_op(a->size, 0xF6);

    text2(t, sizeof(t), mn, a, NULL);
    op_rm(c, t, a->size, &opc, 1, digit, NULL, a, 0, 0);
}

/* シフト・ローテート: rol=0 ror=1 shl=4 shr=5 sar=7。count が NULL なら cl */
static void x_shift(Ctx *c, const char *mn, int digit, const XOp *a, const XOp *count)
{
    char t[300];
    unsigned char opc;
    XOp cl;

    if (count == NULL) {
        cl = xreg(REG_RCX, 1);
        text2(t, sizeof(t), mn, a, &cl);
        opc = (unsigned char)w_op(a->size, 0xD2);
        op_rm(c, t, a->size, &opc, 1, digit, NULL, a, 0, 0);
        return;
    }
    text2(t, sizeof(t), mn, a, count);
    if (count->imm == 1) {
        opc = (unsigned char)w_op(a->size, 0xD0);
        op_rm(c, t, a->size, &opc, 1, digit, NULL, a, 0, 0);
    } else {
        opc = (unsigned char)w_op(a->size, 0xC0);
        op_rm(c, t, a->size, &opc, 1, digit, NULL, a, 1, count->imm);
    }
}

/* imul r64, r/m64 */
static void x_imul(Ctx *c, const XOp *r, const XOp *rm)
{
    char t[300];
    unsigned char opc[2] = { 0x0F, 0xAF };

    text2(t, sizeof(t), "imul", r, rm);
    op_rm(c, t, r->size, opc, 2, r->reg, r, rm, 0, 0);
}

/* 64bit レジスタ r に、src を広げて入れる (movzx / movsx / movsxd / mov r32) */
static void x_widen(Ctx *c, const XOp *r, const XOp *src, int is_signed)
{
    char t[300];
    unsigned char opc[2];
    XOp r32;

    if (src->size == 8) {
        x_mov(c, r, src);
        return;
    }
    if (src->size == 4) {
        if (is_signed) {
            text2(t, sizeof(t), "movsxd", r, src);
            opc[0] = 0x63;
            op_rm(c, t, 8, opc, 1, r->reg, r, src, 0, 0);
        } else {
            r32 = xreg(r->reg, 4);
            x_mov(c, &r32, src);
        }
        return;
    }
    text2(t, sizeof(t), is_signed ? "movsx" : "movzx", r, src);
    opc[0] = 0x0F;
    opc[1] = (unsigned char)((is_signed ? 0xBE : 0xB6) + (src->size == 2 ? 1 : 0));
    op_rm(c, t, 8, opc, 2, r->reg, r, src, 0, 0);
}

/* lea r64, [記号] */
static void x_lea(Ctx *c, const XOp *r, const XOp *m)
{
    char t[300];
    unsigned char opc = 0x8D;

    text2(t, sizeof(t), "lea", r, m);
    op_rm(c, t, 8, &opc, 1, r->reg, r, m, 0, 0);
}

/* bt=4 bts=5 btr=6 (即値) / A3 AB B3 (レジスタ) */
static void x_bt(Ctx *c, const char *mn, int digit, const XOp *a, const XOp *b)
{
    char t[300];
    unsigned char opc[2];

    text2(t, sizeof(t), mn, a, b);
    opc[0] = 0x0F;
    if (b->kind == XK_IMM) {
        opc[1] = 0xBA;
        op_rm(c, t, a->size, opc, 2, digit, NULL, a, 1, b->imm);
    } else {
        opc[1] = (unsigned char)(digit == 4 ? 0xA3 : digit == 5 ? 0xAB : 0xB3);
        op_rm(c, t, a->size, opc, 2, b->reg, b, a, 0, 0);
    }
}

/* xchg r/m, r */
static void x_xchg(Ctx *c, const XOp *rm, const XOp *r)
{
    char t[300];
    unsigned char opc = (unsigned char)w_op(r->size, 0x86);

    text2(t, sizeof(t), "xchg", rm, r);
    op_rm(c, t, r->size, &opc, 1, r->reg, r, rm, 0, 0);
}

/* 記号への相対ジャンプ・コール (rel32) */
static void x_rel(Ctx *c, const char *mn, const unsigned char *opc, int nopc,
                  const char *sym, const char *name)
{
    Enc e;
    char t[300];
    int i;

    enc_init(&e);
    for (i = 0; i < nopc; i++) enc_byte(&e, opc[i]);
    e.fix = e.n;
    e.fix_sym = sym;
    if (c->bits == 16) {
        e.fix_kind = MR_REL16;
        enc_le(&e, 0, 2);
    } else {
        enc_le(&e, 0, 4);
    }
    snprintf(t, sizeof(t), "%s %s", mn, name ? name : sym);
    commit(c, &e, t);
}

/* ジャンプ・コールの先がレジスタ・メモリ (FF /4 jmp、FF /2 call) */
static void x_indirect(Ctx *c, const char *mn, int digit, const XOp *a)
{
    char t[300];
    unsigned char opc = 0xFF;

    text2(t, sizeof(t), mn, a, NULL);
    op_rm(c, t, 0, &opc, 1, digit, NULL, a, 0, 0);
}

/* ================================================================
 * 中間表現 → 符号化
 * ================================================================ */

/* 中間表現のオペランドを符号化用にする。だめなら -1 */
static int to_x(Ctx *c, const IrOperand *o, XOp *x)
{
    const RegInfo *r;

    switch (o->kind) {
    case IRO_REG:
        r = reg_find(o->text);
        if (r == NULL) {
            err(c, DG_BAD_REG_USE, o->text ? o->text : "?");
            return -1;
        }
        if (c->bits != 64 && r->kind == RK_GPR && (r->num >= 8 || r->size == 8 || r->rex8)) {
            err(c, DG_REG_64ONLY, r->name);
            return -1;
        }
        *x = xreg_info(r);
        /* 16/32 ビットのコードではコントロールレジスタは 32 ビットの汎用レジスタと組む */
        if (c->bits != 64 && r->kind == RK_CR) x->size = 4;
        return 0;
    case IRO_MEM:
        if (o->frame) *x = xmem_frame(o->frame_off, o->aggregate ? 0 : o->bits / 8, o->name);
        else *x = xmem_sym(o->sym, o->name, o->aggregate ? 0 : o->bits / 8);
        return 0;
    case IRO_IMM:
        *x = ximm(o->imm);
        return 0;
    default:
        err(c, DG_BAD_REG_USE, o->text ? o->text : "?");
        return -1;
    }
}

/* 汎用レジスタでなければ (セグメント・コントロールレジスタなら) 診断 */
static int need_gpr(Ctx *c, const XOp *x)
{
    if (x->kind == XK_REG && x->rkind != RK_GPR) {
        err(c, DG_BAD_REG_USE, x->text);
        return 0;
    }
    return 1;
}

/* 64bit の作業用レジスタ num に、x を (符号 / ゼロ) 拡張して読む */
static void load_ext(Ctx *c, int num, const XOp *x, int is_signed)
{
    XOp r = xreg(num, 8);

    if (x->kind == XK_IMM) {
        x_mov(c, &r, x);
        return;
    }
    x_widen(c, &r, x, is_signed);
}

/* 作業用レジスタ num の値を a に書く (a の大きさに合わせる) */
static void store(Ctx *c, const XOp *a, int num)
{
    XOp r = xreg(num, a->size);

    x_mov(c, a, &r);
}

/* アドレスの大きさ (64 ビットのコードなら 64 ビット、16 なら 16 ビット) か */
static int need64(Ctx *c, const XOp *x, const IrOperand *o)
{
    char tmp[32];

    if (x->kind == XK_IMM) return 1;
    if (x->size != c->bits / 8) {
        if (c->bits == 64) {
            err(c, DG_NEED_64BIT, o->kind == IRO_REG ? o->text : o->name);
        } else {
            snprintf(tmp, sizeof(tmp), "%d/%d", x->size * 8, c->bits);
            err(c, DG_SIZE_MISMATCH, tmp);
        }
        return 0;
    }
    return 1;
}

/* 作業用レジスタ (r10 / r11) が要る形。16/32 ビットのコードでは使えないので診断 */
static int scratch_ok(Ctx *c)
{
    if (c->bits == 64) return 1;
    err(c, DG_NEED_REG, c->in ? op_info((OpCode)c->in->op)->keyword : "?");
    return 0;
}

/* 16/32 ビットのコードでは使えない命令 */
static int only64(Ctx *c)
{
    if (c->bits == 64) return 1;
    err(c, DG_NOT_IN_BITS, c->in ? op_info((OpCode)c->in->op)->keyword : "?");
    return 0;
}

static int size_mismatch(Ctx *c, int za, int zb)
{
    char tmp[32];

    if (za && zb && za != zb) {
        snprintf(tmp, sizeof(tmp), "%d/%d", za * 8, zb * 8);
        err(c, DG_SIZE_MISMATCH, tmp);
        return 1;
    }
    return 0;
}

/* copy / add / sub / and / or / xor / cmp  (a <op>= b)。which = -1 なら copy */
static void binary(Ctx *c, int which, XOp *a, XOp *b)
{
    XOp r11;
    XOp r10;
    int size;

    if (which >= 0 && (!need_gpr(c, a) || !need_gpr(c, b))) return;

    /* 比較で 1 つ目が数値のとき: いったん r11 に入れる */
    if (a->kind == XK_IMM) {
        if (!scratch_ok(c)) return;
        size = b->kind == XK_IMM ? 8 : b->size;
        if (!imm_fits(a->imm, size)) { imm_too_big(c, a->imm); return; }
        r11 = xreg(REG_R11, 8);
        x_mov(c, &r11, a);
        if (b->kind == XK_IMM) {
            if (!fits_s32(b->imm)) {
                r10 = xreg(REG_R10, 8);
                x_mov(c, &r10, b);
                x_alu(c, which, &r11, &r10);
            } else {
                x_alu(c, which, &r11, b);
            }
        } else {
            r11 = xreg(REG_R11, size);
            x_alu(c, which, &r11, b);
        }
        return;
    }

    if (size_mismatch(c, a->size, b->size)) return;
    size = a->size;

    /* セグメント・コントロールレジスタに数値は直接入れられない */
    if (b->kind == XK_IMM && a->kind == XK_REG && a->rkind != RK_GPR) {
        err(c, DG_BAD_REG_USE, a->text);
        return;
    }
    if (b->kind == XK_IMM) {
        if (!imm_fits(b->imm, size)) { imm_too_big(c, b->imm); return; }
        if (size == 8 && !fits_s32(b->imm)) {
            if (which < 0 && a->kind == XK_REG) {
                x_mov(c, a, b);
            } else {
                r11 = xreg(REG_R11, 8);
                x_mov(c, &r11, b);
                if (which < 0) x_mov(c, a, &r11);
                else x_alu(c, which, a, &r11);
            }
            return;
        }
        if (which < 0) x_mov(c, a, b);
        else x_alu(c, which, a, b);
        return;
    }
    /* セグメント・コントロールレジスタとの copy はそのまま */
    if (which < 0 && ((a->kind == XK_REG && a->rkind != RK_GPR)
                      || (b->kind == XK_REG && b->rkind != RK_GPR))) {
        if (a->kind == XK_MEM && b->rkind == RK_CR) {
            err(c, DG_BAD_REG_USE, b->text);
            return;
        }
        if (b->kind == XK_MEM && a->rkind == RK_CR) {
            err(c, DG_BAD_REG_USE, a->text);
            return;
        }
        x_mov(c, a, b);
        return;
    }
    if (a->kind == XK_MEM && b->kind == XK_MEM) {
        if (!scratch_ok(c)) return;
        r11 = xreg(REG_R11, size);
        x_mov(c, &r11, b);
        if (which < 0) x_mov(c, a, &r11);
        else x_alu(c, which, a, &r11);
        return;
    }
    if (which < 0) x_mov(c, a, b);
    else x_alu(c, which, a, b);
}

static int is_rcx(const XOp *x)
{
    return x->kind == XK_REG && x->rkind == RK_GPR && x->reg == REG_RCX && !x->high8;
}

static void shift(Ctx *c, const char *mn, int digit, XOp *a, XOp *b)
{
    if (!need_gpr(c, a) || !need_gpr(c, b)) return;
    if (b->kind == XK_IMM) {
        if (b->imm < 0 || b->imm > 255) { imm_too_big(c, b->imm); return; }
        x_shift(c, mn, digit, a, b);
        return;
    }
    if (is_rcx(a) || (a->kind == XK_REG && a->high8 && a->reg == 5)) {
        err(c, DG_BAD_REG_USE, a->text);
        return;
    }
    if (!(b->kind == XK_REG && b->reg == REG_RCX && b->size == 1 && !b->high8)) {
        if (!scratch_ok(c)) return;
        load_ext(c, REG_RCX, b, 0);
    }
    x_shift(c, mn, digit, a, NULL);
}

/* 乗算・除算・割った余り: 64bit に広げて計算し、a の大きさで書き戻す */
static void muldiv(Ctx *c, int op, XOp *a, XOp *b)
{
    int is_signed;
    XOp r11 = xreg(REG_R11, 8);
    XOp r10 = xreg(REG_R10, 8);
    XOp rax = xreg(REG_RAX, 8);
    XOp edx = xreg(REG_RDX, 4);

    if (!need_gpr(c, a) || !need_gpr(c, b)) return;
    if (a->kind == XK_IMM) { err(c, DG_WRITE_IMM, NULL); return; }
    if (!only64(c)) return;
    is_signed = (op == OP_MUL_S || op == OP_DIV_S || op == OP_MOD_S);
    load_ext(c, REG_R11, a, is_signed);
    load_ext(c, REG_R10, b, is_signed);
    if (op == OP_MUL_S || op == OP_MUL_U) {
        x_imul(c, &r11, &r10);
        store(c, a, REG_R11);
        return;
    }
    x_mov(c, &rax, &r11);
    if (is_signed) {
        raw(c, "cqo", 2, 0x48, 0x99);
        x_f7(c, "idiv", 7, &r10);
    } else {
        x_alu(c, ALU_XOR, &edx, &edx);
        x_f7(c, "div", 6, &r10);
    }
    if (op == OP_DIV_S || op == OP_DIV_U) store(c, a, REG_RAX);
    else store(c, a, REG_RDX);
}

static void bitop(Ctx *c, const char *mn, int digit, int writeback, XOp *a, XOp *b)
{
    XOp r11 = xreg(REG_R11, 8);
    XOp r10 = xreg(REG_R10, 8);

    if (!need_gpr(c, a) || !need_gpr(c, b)) return;
    if (c->bits != 64) {
        /* 16/32 ビット: そのまま bt a, b (a はレジスタかデータ、b は数値か同じ大きさのレジスタ) */
        if (a->kind == XK_IMM || b->kind == XK_MEM) { scratch_ok(c); return; }
        if (b->kind == XK_IMM && (b->imm < 0 || b->imm >= a->size * 8)) { imm_too_big(c, b->imm); return; }
        if (b->kind == XK_REG && size_mismatch(c, a->size, b->size)) return;
        x_bt(c, mn, digit, a, b);
        return;
    }
    load_ext(c, REG_R11, a, 0);
    if (b->kind == XK_IMM) {
        if (b->imm < 0 || b->imm > 63) { imm_too_big(c, b->imm); return; }
        x_bt(c, mn, digit, &r11, b);
    } else {
        load_ext(c, REG_R10, b, 0);
        x_bt(c, mn, digit, &r11, &r10);
    }
    if (writeback && a->kind != XK_IMM) store(c, a, REG_R11);
}

static void xchg(Ctx *c, XOp *a, XOp *b)
{
    XOp r11;

    if (!need_gpr(c, a) || !need_gpr(c, b)) return;
    if (size_mismatch(c, a->size, b->size)) return;
    if (b->kind == XK_REG) { x_xchg(c, a, b); return; }
    if (a->kind == XK_REG) { x_xchg(c, b, a); return; }
    if (!scratch_ok(c)) return;
    r11 = xreg(REG_R11, a->size);
    x_mov(c, &r11, a);
    x_xchg(c, b, &r11);
    x_mov(c, a, &r11);
}

static const char *jcc_name(int cond, int *cc)
{
    switch (cond) {
    case COND_EQ:   *cc = 0x4; return "je";
    case COND_NE:   *cc = 0x5; return "jne";
    case COND_LT_S: *cc = 0xC; return "jl";
    case COND_LE_S: *cc = 0xE; return "jle";
    case COND_GT_S: *cc = 0xF; return "jg";
    case COND_GE_S: *cc = 0xD; return "jge";
    case COND_LT_U: *cc = 0x2; return "jb";
    case COND_LE_U: *cc = 0x6; return "jbe";
    case COND_GT_U: *cc = 0x7; return "ja";
    case COND_GE_U: *cc = 0x3; return "jae";
    }
    *cc = -1;
    return "jmp";
}

/* jmp / call の先 */
static void jump(Ctx *c, int is_call, const IrOperand *o)
{
    XOp x;
    unsigned char opc = is_call ? 0xE8 : 0xE9;

    if (o->kind == IRO_LABEL || o->kind == IRO_FUNC) {
        x_rel(c, is_call ? "call" : "jmp", &opc, 1, o->sym, o->name);
        return;
    }
    if (to_x(c, o, &x) != 0) return;
    if (!need_gpr(c, &x) || !need64(c, &x, o)) return;
    if (x.kind == XK_IMM) { err(c, DG_BAD_REG_USE, x.text); return; }
    x.size = c->bits / 8;
    if (x.kind == XK_MEM)
        snprintf(x.text, sizeof(x.text), "%s [%s]", size_word(x.size), o->name ? o->name : o->sym);
    x_indirect(c, is_call ? "call" : "jmp", is_call ? 2 : 4, &x);
}

static void push_pop(Ctx *c, int is_push, const IrOperand *o)
{
    XOp x;
    Enc e;
    char t[300];
    unsigned char opc;

    if (to_x(c, o, &x) != 0) return;
    if (x.kind == XK_IMM) {
        if (!is_push) { err(c, DG_WRITE_IMM, NULL); return; }
        if (c->bits == 16 ? !imm_fits(x.imm, 2) : !fits_s32(x.imm)) { imm_too_big(c, x.imm); return; }
        enc_init(&e);
        if (fits_s8(x.imm)) { enc_byte(&e, 0x6A); enc_le(&e, x.imm, 1); }
        else { enc_byte(&e, 0x68); enc_le(&e, x.imm, c->bits == 16 ? 2 : 4); }
        snprintf(t, sizeof(t), "push %s %lld", size_word(c->bits / 8), x.imm);
        commit(c, &e, t);
        return;
    }
    if (x.kind == XK_REG && x.rkind == RK_SEG && x.reg < 4 && c->bits != 64) {
        /* push/pop es cs ss ds (16/32 ビットのコードだけ。pop cs は無い) */
        static const int pushop[4] = { 0x06, 0x0E, 0x16, 0x1E };
        if (!is_push && x.reg == 1) { err(c, DG_BAD_REG_USE, x.text); return; }
        text2(t, sizeof(t), is_push ? "push" : "pop", &x, NULL);
        raw(c, t, 1, pushop[x.reg] + (is_push ? 0 : 1));
        return;
    }
    if (x.kind == XK_REG && x.rkind == RK_SEG && (x.reg == 4 || x.reg == 5)) {
        /* push/pop fs・gs */
        text2(t, sizeof(t), is_push ? "push" : "pop", &x, NULL);
        raw(c, t, 2, 0x0F, (is_push ? 0xA0 : 0xA1) + (x.reg == 5 ? 8 : 0));
        return;
    }
    if (!need_gpr(c, &x) || !need64(c, &x, o)) return;
    text2(t, sizeof(t), is_push ? "push" : "pop", &x, NULL);
    if (x.kind == XK_REG) {
        enc_init(&e);
        if (x.reg >= 8) enc_byte(&e, 0x41);
        enc_byte(&e, (is_push ? 0x50 : 0x58) + (x.reg & 7));
        commit(c, &e, t);
        return;
    }
    opc = is_push ? 0xFF : 0x8F;
    op_rm(c, t, 0, &opc, 1, is_push ? 6 : 0, NULL, &x, 0, 0);
}

static void in_out(Ctx *c, int is_in, const IrOperand *oa, const IrOperand *ob)
{
    XOp a;
    XOp b;
    const XOp *acc;
    const XOp *port;
    Enc e;
    char t[300];
    int size;

    if (to_x(c, oa, &a) != 0 || to_x(c, ob, &b) != 0) return;
    acc = is_in ? &a : &b;
    port = is_in ? &b : &a;
    if (acc->kind != XK_REG || acc->rkind != RK_GPR || acc->reg != REG_RAX || acc->high8
        || acc->size == 8) {
        err(c, DG_BAD_REG_USE, acc->text);
        return;
    }
    size = acc->size;
    enc_init(&e);
    if (need66(size, c->bits)) enc_byte(&e, 0x66);
    if (port->kind == XK_IMM) {
        if (port->imm < 0 || port->imm > 255) { imm_too_big(c, port->imm); return; }
        enc_byte(&e, (is_in ? 0xE4 : 0xE6) + (size == 1 ? 0 : 1));
        enc_le(&e, port->imm, 1);
    } else if (port->kind == XK_REG && port->rkind == RK_GPR && port->reg == REG_RDX
               && port->size == 2) {
        enc_byte(&e, (is_in ? 0xEC : 0xEE) + (size == 1 ? 0 : 1));
    } else {
        err(c, DG_BAD_REG_USE, port->text);
        return;
    }
    text2(t, sizeof(t), is_in ? "in" : "out", &a, &b);
    commit(c, &e, t);
}

static void emit_bytes(Ctx *c, const char *text)
{
    Enc e;
    char tok[64];
    int n;
    long long v;
    char *end;
    StrBuf line;
    long start;
    unsigned char byte;

    sb_init(&line);
    sb_puts(&line, "db");
    start = c->mc->sec[SEC_TEXT].size;
    enc_init(&e);
    for (;;) {
        while (*text == ' ' || *text == '\t' || *text == ',') text++;
        if (*text == '\0') break;
        n = 0;
        while (*text && *text != ' ' && *text != '\t' && *text != ',') {
            if (n < (int)sizeof(tok) - 1) tok[n++] = *text;
            text++;
        }
        tok[n] = '\0';
        v = strtoll(tok, &end, 0);
        if (*end != '\0' || v < -128 || v > 255) {
            err(c, DG_BAD_BYTES, tok);
            sb_free(&line);
            return;
        }
        byte = (unsigned char)(v & 0xff);
        mcode_put(c->mc, SEC_TEXT, &byte, 1);
        sb_printf(&line, " 0x%02x", byte);
    }
    if (c->mc->sec[SEC_TEXT].size > start)
        mcode_line(c->mc, SEC_TEXT, start, c->mc->sec[SEC_TEXT].size - start, line.buf);
    sb_free(&line);
}


/* ================================================================
 * ルーチンの入口・出口と呼び出し (段階 5)
 * ================================================================ */

/* 引数を渡すレジスタ (index 番目、0 から 5) */
static int param_reg(int conv, int index)
{
    static const int sysv[6] = { 7, 6, 2, 1, 8, 9 };      /* rdi rsi rdx rcx r8 r9 */
    static const int sysc[6] = { 7, 6, 2, 10, 8, 9 };     /* rdi rsi rdx r10 r8 r9 */

    if (index < 0 || index >= 6) return -1;
    return conv == CC_SYSCALL ? sysc[index] : sysv[index];
}

static void push_reg(Ctx *c, int num)
{
    Enc e;
    char t[64];

    enc_init(&e);
    if (num >= 8) enc_byte(&e, 0x41);
    enc_byte(&e, 0x50 + (num & 7));
    snprintf(t, sizeof(t), "push %s", gpr_name(num, c->bits / 8));
    commit(c, &e, t);
}

static void pop_reg(Ctx *c, int num)
{
    Enc e;
    char t[64];

    enc_init(&e);
    if (num >= 8) enc_byte(&e, 0x41);
    enc_byte(&e, 0x58 + (num & 7));
    snprintf(t, sizeof(t), "pop %s", gpr_name(num, c->bits / 8));
    commit(c, &e, t);
}

/* rsp を v だけ動かす (add / sub rsp, v) */
static void adjust_rsp(Ctx *c, int which, long v)
{
    XOp rsp = xreg(REG_RSP, 8);
    XOp imm = ximm(v);

    if (v != 0) x_alu(c, which, &rsp, &imm);
}

/* Uses のレジスタ番号を調べる (だめなら診断を出して -1) */
static int uses_reg(Ctx *c, const char *name)
{
    const RegInfo *r = reg_find(name);

    if (r == NULL || r->kind != RK_GPR || r->size != c->bits / 8 || r->high8
        || r->num == REG_RSP || r->num == REG_RBP || (c->bits != 64 && r->num >= 8)) {
        err(c, DG_BAD_USES, name);
        return -1;
    }
    return r->num;
}

static XOp item_mem(const IrFrameItem *it, long add, int size)
{
    return xmem_frame(it->off + add, size, add == 0 ? it->name : NULL);
}

/* 入口: フレームを作り、Uses を保存し、ローカルを 0 にし、引数を置き、初期値を書く */
static void prologue(Ctx *c, const IrFunc *f)
{
    int i;
    long k;
    const IrFrameItem *it;
    XOp m;
    XOp v;
    XOp r;

    if (f->has_frame) {
        XOp rbp = xreg(REG_RBP, 8);
        XOp rsp = xreg(REG_RSP, 8);
        push_reg(c, REG_RBP);
        x_mov(c, &rbp, &rsp);
        adjust_rsp(c, ALU_SUB, f->frame_size);
    }
    for (i = 0; i < f->nuses; i++) {
        int num = uses_reg(c, f->uses[i]);
        if (num >= 0) push_reg(c, num);
    }
    if (!f->has_frame) return;

    /* ローカルの場所を 0 にする */
    if (f->frame_size > 0 && f->frame_size <= 128) {
        v = ximm(0);
        for (k = 8; k <= f->frame_size; k += 8) {
            m = xmem_frame(-k, 8, NULL);
            x_mov(c, &m, &v);
        }
    } else if (f->frame_size > 128) {
        XOp r11 = xreg(REG_R11, 8);
        XOp rbp = xreg(REG_RBP, 8);
        XOp eight = ximm(8);
        long top;
        long here;
        m = xmem_frame(-f->frame_size, 0, NULL);
        x_lea(c, &r11, &m);
        top = c->mc->sec[SEC_TEXT].size;
        m = xmem_base(REG_R11, 8);
        v = ximm(0);
        x_mov(c, &m, &v);
        x_alu(c, ALU_ADD, &r11, &eight);
        x_alu(c, ALU_CMP, &r11, &rbp);
        here = c->mc->sec[SEC_TEXT].size;
        raw(c, "jne (clear locals)", 2, 0x75, (int)((top - (here + 2)) & 0xff));
    }

    /* レジスタで来た引数をフレームに置く */
    for (i = 0; i < f->nitems; i++) {
        it = &f->items[i];
        if (it->param < 0 || it->param >= IR_REG_PARAMS || it->bits == 0) continue;
        r = xreg(param_reg(f->conv, it->param), it->bits / 8);
        m = item_mem(it, 0, it->bits / 8);
        x_mov(c, &m, &r);
    }

    /* 初期値 (0 でない 4 バイトずつ) */
    for (i = 0; i < f->nitems; i++) {
        it = &f->items[i];
        if (it->init == NULL) continue;
        for (k = 0; k < it->size; ) {
            int n = (it->size - k >= 4) ? 4 : 1;
            long long val = 0;
            int b;
            for (b = n - 1; b >= 0; b--) val = (val << 8) | it->init[k + b];
            if (val != 0) {
                m = item_mem(it, k, n);
                if (n == 4) snprintf(m.text, sizeof(m.text), "dword [rbp%+ld]", it->off + k);
                v = ximm(n == 4 ? sext_size(val, 4) : val);
                x_mov(c, &m, &v);
            }
            k += n;
        }
    }
}

/* 出口: 戻り値を rax に入れ、Uses を戻し、フレームを片付けて戻る */
static void epilogue(Ctx *c, const IrFunc *f, const char *why)
{
    int i;
    char t[64];

    if (f->ret_item >= 0 && f->items[f->ret_item].bits > 0) {
        const IrFrameItem *it = &f->items[f->ret_item];
        XOp m = item_mem(it, 0, it->bits / 8);
        load_ext(c, REG_RAX, &m, it->is_signed);
    }
    for (i = f->nuses - 1; i >= 0; i--) {
        const RegInfo *r = reg_find(f->uses[i]);
        if (r != NULL && r->kind == RK_GPR && r->size == c->bits / 8 && !r->high8
            && r->num != REG_RSP && r->num != REG_RBP && (c->bits == 64 || r->num < 8))
            pop_reg(c, r->num);
    }
    if (f->has_frame) raw(c, "leave", 1, 0xC9);
    snprintf(t, sizeof(t), "ret%s%s", why ? "    ; " : "", why ? why : "");
    raw(c, t, 1, 0xC3);
}

/* 引数を 1 つスタックに積む (64bit に広げて) */
static void push_arg(Ctx *c, const IrOperand *o)
{
    XOp x;
    XOp r11 = xreg(REG_R11, 8);
    Enc e;
    char t[300];
    unsigned char opc;

    if (o->kind == IRO_MEM && o->aggregate) {
        /* 配列・構造体・文字列はアドレスを渡す */
        if (o->frame) x = xmem_frame(o->frame_off, 0, o->name);
        else x = xmem_sym(o->sym, o->name, 0);
        x_lea(c, &r11, &x);
        push_reg(c, REG_R11);
        return;
    }
    if (to_x(c, o, &x) != 0 || !need_gpr(c, &x)) return;
    if (x.kind == XK_IMM && fits_s32(x.imm)) {
        enc_init(&e);
        if (fits_s8(x.imm)) { enc_byte(&e, 0x6A); enc_le(&e, x.imm, 1); }
        else { enc_byte(&e, 0x68); enc_le(&e, x.imm, 4); }
        snprintf(t, sizeof(t), "push qword %lld", x.imm);
        commit(c, &e, t);
        return;
    }
    if (x.kind == XK_REG && x.size == 8) {
        push_reg(c, x.reg);
        return;
    }
    if (x.kind == XK_MEM && x.size == 8) {
        text2(t, sizeof(t), "push", &x, NULL);
        opc = 0xFF;
        op_rm(c, t, 0, &opc, 1, 6, NULL, &x, 0, 0);
        return;
    }
    load_ext(c, REG_R11, &x, o->kind == IRO_MEM ? o->is_signed : 0);
    push_reg(c, REG_R11);
}

/*
 * ルーチン・外部ルーチンの呼び出し (System V ABI)
 *   1. (外部ルーチンなら) rsp を 16 の倍数にそろえ、元の rsp を覚えておく
 *   2. 引数を後ろから順にスタックに積み、前の 6 個をレジスタに取り出す
 *      (残りはそのままスタックで渡す)
 *   3. call して、スタックの引数を片付ける
 *   4. 戻り値 (rax) を入れ先に書く
 */
static void call_with_args(Ctx *c, const IrInsn *in)
{
    const IrCall *k = &in->call;
    int is_ext = (in->op == OP_CALL_EXTERN);
    int nreg;
    int nstack;
    long pad;
    int i;
    XOp x;

    if (c->bits != 64 && (is_ext || k->nargs > 0 || in->opr[1].kind != IRO_NONE)) {
        only64(c);
        return;
    }
    nreg = k->nargs < IR_REG_PARAMS ? k->nargs : IR_REG_PARAMS;
    nstack = k->nargs - nreg;
    pad = (nstack % 2) ? 8 : 0;

    if (is_ext) {
        XOp r11 = xreg(REG_R11, 8);
        XOp rsp = xreg(REG_RSP, 8);
        XOp m16 = ximm(-16);
        x_mov(c, &r11, &rsp);
        x_alu(c, ALU_AND, &rsp, &m16);
        adjust_rsp(c, ALU_SUB, 8);
        push_reg(c, REG_R11);
    }
    adjust_rsp(c, ALU_SUB, pad);
    for (i = k->nargs - 1; i >= 0; i--) push_arg(c, &k->args[i]);
    for (i = 0; i < nreg; i++) pop_reg(c, param_reg(k->conv, i));
    if (k->variadic) {
        XOp eax = xreg(REG_RAX, 4);
        x_alu(c, ALU_XOR, &eax, &eax);
    }

    if (is_ext && k->is_static) {
        /* スタティックライブラリ (.a) の関数: リンクで中身を取り込み、直接呼ぶ */
        char sym[300];
        unsigned char opc = 0xE8;
        snprintf(sym, sizeof(sym), "ext:%s", in->opr[0].sym);
        x_rel(c, "call", &opc, 1, sym, in->opr[0].name);
    } else if (is_ext) {
        char sym[300];
        char t[300];
        snprintf(sym, sizeof(sym), "got:%s", in->opr[0].sym);
        x = xmem_sym(sym, NULL, 8);
        snprintf(x.text, sizeof(x.text), "[%s@GOT]", in->opr[0].sym);
        snprintf(t, sizeof(t), "call qword [%s]    ; %s", in->opr[0].sym,
                 in->opr[0].name ? in->opr[0].name : "");
        {
            unsigned char opc = 0xFF;   /* FF /2 = call r/m64 */
            op_rm_sym(c, t, &opc, 2, sym, &x);
        }
    } else {
        unsigned char opc = 0xE8;
        x_rel(c, "call", &opc, 1, in->opr[0].sym, in->opr[0].name);
    }

    adjust_rsp(c, ALU_ADD, 8L * nstack + pad);
    if (is_ext) raw(c, "pop rsp", 1, 0x5C);

    /* 戻り値 */
    if (in->opr[1].kind != IRO_NONE && k->ret_bits > 0) {
        int rb = k->ret_bits / 8;
        if (to_x(c, &in->opr[1], &x) != 0 || !need_gpr(c, &x)) return;
        if (x.size > rb) {
            XOp rax = xreg(REG_RAX, 8);
            XOp src = xreg(REG_RAX, rb);
            x_widen(c, &rax, &src, k->ret_signed);
        }
        store(c, &x, REG_RAX);
    }
}

static void insn(Ctx *c, const IrInsn *in)
{
    const IrOperand *oa = &in->opr[0];
    const IrOperand *ob = &in->opr[1];
    XOp a;
    XOp b;
    char t[300];
    int n2;
    int cc;
    unsigned char opc[2];

    c->in = in;
    if (in->op != OP_LABEL && in->op != OP_COMMENT) {
        char num[32];
        snprintf(num, sizeof(num), "%d", in->line + 1);
        note(c, "    ; %s: %s", num, op_info((OpCode)in->op)->keyword);
    }

    /* 2 オペランドの命令はここで符号化用に直す */
    n2 = 0;
    switch (in->op) {
    case OP_COPY: case OP_ADD: case OP_SUB: case OP_AND: case OP_OR: case OP_XOR:
    case OP_CMP: case OP_MUL_S: case OP_MUL_U: case OP_DIV_S: case OP_DIV_U:
    case OP_MOD_S: case OP_MOD_U: case OP_SHL: case OP_SHR: case OP_SAR:
    case OP_ROL: case OP_ROR: case OP_BT: case OP_BTS: case OP_BTR:
    case OP_SEXT: case OP_ZEXT: case OP_XCHG:
        if (to_x(c, oa, &a) != 0 || to_x(c, ob, &b) != 0) return;
        n2 = 1;
        break;
    case OP_NEG: case OP_NOT:
        if (to_x(c, oa, &a) != 0) return;
        break;
    default:
        break;
    }
    (void)n2;

    switch (in->op) {
    case OP_COMMENT: {
        StrBuf sb;
        const char *p;
        sb_init(&sb);
        sb_puts(&sb, "    ; ");
        for (p = oa->text ? oa->text : ""; *p; p++)
            sb_putc(&sb, (*p == '\n' || *p == '\r') ? ' ' : *p);
        mcode_line(c->mc, SEC_TEXT, c->mc->sec[SEC_TEXT].size, 0, sb.buf);
        sb_free(&sb);
        break;
    }
    case OP_LABEL:
        sym_define(c, oa->sym, SEC_TEXT, c->mc->sec[SEC_TEXT].size);
        note(c, "%s:", ob->kind == IRO_TEXT && ob->text ? ob->text : oa->sym, NULL);
        break;
    case OP_COPY: binary(c, -1, &a, &b); break;
    case OP_ADD:  binary(c, ALU_ADD, &a, &b); break;
    case OP_SUB:  binary(c, ALU_SUB, &a, &b); break;
    case OP_AND:  binary(c, ALU_AND, &a, &b); break;
    case OP_OR:   binary(c, ALU_OR, &a, &b); break;
    case OP_XOR:  binary(c, ALU_XOR, &a, &b); break;
    case OP_CMP:  binary(c, ALU_CMP, &a, &b); break;
    case OP_MUL_S: case OP_MUL_U: case OP_DIV_S: case OP_DIV_U:
    case OP_MOD_S: case OP_MOD_U:
        muldiv(c, in->op, &a, &b);
        break;
    case OP_NEG:
        if (need_gpr(c, &a)) x_f7(c, "neg", 3, &a);
        break;
    case OP_NOT:
        if (need_gpr(c, &a)) x_f7(c, "not", 2, &a);
        break;
    case OP_SHL:  shift(c, "shl", 4, &a, &b); break;
    case OP_SHR:  shift(c, "shr", 5, &a, &b); break;
    case OP_SAR:  shift(c, "sar", 7, &a, &b); break;
    case OP_ROL:  shift(c, "rol", 0, &a, &b); break;
    case OP_ROR:  shift(c, "ror", 1, &a, &b); break;
    case OP_BT:   bitop(c, "bt", 4, 0, &a, &b); break;
    case OP_BTS:  bitop(c, "bts", 5, 1, &a, &b); break;
    case OP_BTR:  bitop(c, "btr", 6, 1, &a, &b); break;
    case OP_SEXT:
    case OP_ZEXT:
        if (!need_gpr(c, &a) || !need_gpr(c, &b)) break;
        if (c->bits != 64) {
            /* 16/32 ビット: 書き込み先はレジスタ。movzx / movsx a, b */
            if (a.kind != XK_REG || b.kind == XK_IMM) { scratch_ok(c); break; }
            if (b.size == a.size) { x_mov(c, &a, &b); break; }
            if (b.size > a.size || b.size == 4) { size_mismatch(c, a.size, b.size); break; }
            {
                unsigned char o2[2];
                char t2[300];
                text2(t2, sizeof(t2), in->op == OP_SEXT ? "movsx" : "movzx", &a, &b);
                o2[0] = 0x0F;
                o2[1] = (unsigned char)((in->op == OP_SEXT ? 0xBE : 0xB6) + (b.size == 2 ? 1 : 0));
                op_rm(c, t2, a.size, o2, 2, a.reg, &a, &b, 0, 0);
            }
            break;
        }
        load_ext(c, REG_R11, &b, in->op == OP_SEXT);
        store(c, &a, REG_R11);
        break;
    case OP_XCHG: xchg(c, &a, &b); break;
    case OP_ADDR:
        if (to_x(c, oa, &a) != 0) break;
        if (!need_gpr(c, &a) || !need64(c, &a, oa)) break;
        if (ob->frame) b = xmem_frame(ob->frame_off, 0, ob->name);
        else b = xmem_sym(ob->sym, ob->name, 0);
        if (c->bits != 64) {
            /* 16/32 ビット: mov レジスタ, 番地 (番地は置き場所が決まってから書く) */
            Enc e;
            if (a.kind != XK_REG) { scratch_ok(c); break; }
            enc_init(&e);
            enc_byte(&e, 0xB8 + (a.reg & 7));
            e.fix = e.n;
            e.fix_sym = ob->sym;
            e.fix_kind = c->bits == 16 ? MR_ABS16 : MR_ABS32;
            enc_le(&e, 0, c->bits / 8);
            snprintf(t, sizeof(t), "mov %s, %s    ; address", a.text, ob->name ? ob->name : ob->sym);
            commit(c, &e, t);
            break;
        }
        if (a.kind == XK_REG) {
            x_lea(c, &a, &b);
        } else {
            XOp r11 = xreg(REG_R11, 8);
            x_lea(c, &r11, &b);
            store(c, &a, REG_R11);
        }
        break;
    case OP_LOAD_IND: {
        XOp m;
        if (to_x(c, oa, &a) != 0 || to_x(c, ob, &b) != 0) break;
        if (!need_gpr(c, &a) || !need_gpr(c, &b) || !need64(c, &b, ob)) break;
        if (a.kind == XK_IMM) { err(c, DG_WRITE_IMM, NULL); break; }
        if (c->bits != 64) {
            /* 16/32 ビット: 読み込み先・アドレスともレジスタ */
            if (a.kind != XK_REG || b.kind != XK_REG) { scratch_ok(c); break; }
            m = xmem_base_a(b.reg, a.size, b.size);
            x_mov(c, &a, &m);
            break;
        }
        load_ext(c, REG_R11, &b, 0);
        m = xmem_base(REG_R11, a.size);
        if (a.kind == XK_REG) {
            x_mov(c, &a, &m);
        } else {
            XOp r10 = xreg(REG_R10, a.size);
            x_mov(c, &r10, &m);
            store(c, &a, REG_R10);
        }
        break;
    }
    case OP_STORE_IND: {
        XOp m;
        if (to_x(c, oa, &a) != 0 || to_x(c, ob, &b) != 0) break;
        if (!need_gpr(c, &a) || !need_gpr(c, &b) || !need64(c, &a, oa)) break;
        if (c->bits != 64) {
            /* 16/32 ビット: アドレスはレジスタ、書く値は数値 (アドレスと同じ大きさ) かレジスタ */
            if (a.kind != XK_REG || b.kind == XK_MEM) { scratch_ok(c); break; }
            m = xmem_base_a(a.reg, b.kind == XK_IMM ? a.size : b.size, a.size);
            if (b.kind == XK_IMM && !imm_fits(b.imm, m.size)) { imm_too_big(c, b.imm); break; }
            x_mov(c, &m, &b);
            break;
        }
        load_ext(c, REG_R11, &a, 0);
        if (b.kind == XK_IMM) {
            m = xmem_base(REG_R11, 8);
            if (fits_s32(b.imm)) {
                x_mov(c, &m, &b);
            } else {
                XOp r10 = xreg(REG_R10, 8);
                x_mov(c, &r10, &b);
                x_mov(c, &m, &r10);
            }
        } else if (b.kind == XK_REG) {
            m = xmem_base(REG_R11, b.size);
            x_mov(c, &m, &b);
        } else {
            XOp r10 = xreg(REG_R10, b.size);
            m = xmem_base(REG_R11, b.size);
            x_mov(c, &r10, &b);
            x_mov(c, &m, &r10);
        }
        break;
    }
    case OP_JCC: {
        const char *mn = jcc_name(in->cond, &cc);
        if (cc < 0) { err(c, DG_NOT_YET, "jcc"); break; }
        opc[0] = 0x0F;
        opc[1] = (unsigned char)(0x80 + cc);
        x_rel(c, mn, opc, 2, oa->sym, oa->name);
        break;
    }
    case OP_JMP:  jump(c, 0, oa); break;
    case OP_CALL: jump(c, 1, oa); break;
    case OP_RET:  epilogue(c, c->func, NULL); break;
    case OP_PUSH: push_pop(c, 1, oa); break;
    case OP_POP:  push_pop(c, 0, oa); break;
    case OP_CALL_ROUTINE:
    case OP_CALL_EXTERN:
        call_with_args(c, in);
        break;
    case OP_SYSCALL:
        if (!only64(c)) break;
        if (oa->kind == IRO_IMM) {
            XOp eax = xreg(REG_RAX, 4);
            if (oa->imm < 0 || oa->imm > 0xFFFFFFFFLL) { imm_too_big(c, oa->imm); break; }
            a = ximm(oa->imm);
            x_mov(c, &eax, &a);
        } else {
            if (to_x(c, oa, &a) != 0 || !need_gpr(c, &a)) break;
            load_ext(c, REG_RAX, &a, 0);
        }
        raw(c, "syscall", 2, 0x0F, 0x05);
        break;
    case OP_NOP:   raw(c, "nop", 1, 0x90); break;
    case OP_EMIT_BYTES: emit_bytes(c, oa->text ? oa->text : ""); break;
    case OP_ORG:
        c->mc->org = oa->imm;
        snprintf(t, sizeof(t), "    ; org 0x%llx", (unsigned long long)oa->imm);
        mcode_line(c->mc, SEC_TEXT, c->mc->sec[SEC_TEXT].size, 0, t);
        break;
    case OP_ALIGN: {
        long start = c->mc->sec[SEC_TEXT].size;
        if (oa->imm < 1 || oa->imm > 4096) { imm_too_big(c, oa->imm); break; }
        mcode_align(c->mc, SEC_TEXT, (long)oa->imm, 0x90);
        snprintf(t, sizeof(t), "align %lld (nop)", oa->imm);
        mcode_line(c->mc, SEC_TEXT, start, c->mc->sec[SEC_TEXT].size - start, t);
        break;
    }
    case OP_INT:
        if (oa->imm < 0 || oa->imm > 255) { imm_too_big(c, oa->imm); break; }
        snprintf(t, sizeof(t), "int %lld", oa->imm);
        raw(c, t, 2, 0xCD, (int)oa->imm);
        break;
    case OP_CLI:   raw(c, "cli", 1, 0xFA); break;
    case OP_STI:   raw(c, "sti", 1, 0xFB); break;
    case OP_HLT:   raw(c, "hlt", 1, 0xF4); break;
    case OP_IN:    in_out(c, 1, oa, ob); break;
    case OP_OUT:   in_out(c, 0, oa, ob); break;
    default:
        err(c, DG_NOT_YET, op_info((OpCode)in->op)->keyword);
        break;
    }
}

/* ================================================================
 * データ
 * ================================================================ */

static void data_items(Ctx *c, int irs, int sec)
{
    int i;
    const IrData *d;
    long off;
    char t[300];

    for (i = 0; i < c->prog->ndata; i++) {
        d = &c->prog->data[i];
        if (d->section != irs) continue;
        if (d->align > 1) mcode_align(c->mc, sec, d->align, 0);
        off = c->mc->sec[sec].size;
        sym_define(c, d->sym, sec, off);
        if (d->export_name != NULL)
            mcode_export(c->mc, d->export_name, sec, off, d->size > 0 ? d->size : 1, 0);
        if (sec == SEC_BSS) mcode_put(c->mc, sec, NULL, d->size > 0 ? d->size : 1);
        else mcode_put(c->mc, sec, d->bytes, d->size);
        snprintf(t, sizeof(t), "%s (%s)", d->name, d->id);
        mcode_line(c->mc, sec, off, c->mc->sec[sec].size - off, t);
    }
}

/*
 * 外部ルーチンの置き場所 (GOT) を data に取る。実行時に動的リンカが番地を書き込む。
 * libc を使うときは終わりに libc の exit を呼ぶので、exit も借りる。
 * exit を借りたら 1 を返す。
 */
static int got_slot(Ctx *c, const char *symbol, const char *library)
{
    long off;
    char name[300];
    char t[300];

    mcode_align(c->mc, SEC_DATA, 8, 0);
    off = c->mc->sec[SEC_DATA].size;
    mcode_put(c->mc, SEC_DATA, NULL, 8);
    snprintf(name, sizeof(name), "got:%s", symbol);
    sym_define(c, name, SEC_DATA, off);
    mcode_import(c->mc, symbol, library, off);
    snprintf(t, sizeof(t), "GOT %s (%s)", symbol, library);
    mcode_line(c->mc, SEC_DATA, off, 8, t);
    return 0;
}

static int got_slots(Ctx *c)
{
    int i;
    int libc;
    int has_exit;
    const IrImport *im;

    libc = 0;
    has_exit = 0;
    for (i = 0; i < c->prog->nimports; i++) {
        im = &c->prog->imports[i];
        got_slot(c, im->symbol, im->library);
        if (strcmp(im->library, "libc.so.6") == 0) libc = 1;
        if (strcmp(im->symbol, "exit") == 0) has_exit = 1;
    }
    if (c->prog->output != OUT_EXEC) return 0;   /* ライブラリは終わり方を決めない */
    /* 共有ライブラリを使うなら、その中で printf などを使うかもしれないので、いつも libc の exit で終わる */
    if (c->prog->nimports > 0) libc = 1;
    if (libc && !has_exit) {
        got_slot(c, "exit", "libc.so.6");
        has_exit = 1;
    }
    return libc && has_exit;
}

/* ================================================================
 * 入口
 * ================================================================ */

int x86_64_generate(const IrProgram *prog, MCode *mc, DiagList *dl)
{
    Ctx c;
    int i;
    int j;
    const IrFunc *f;
    int is_bin;
    int has_exit;
    const Sym *s;
    char t[300];
    const IrFunc *ef;
    long fstart;

    memset(&c, 0, sizeof(c));
    c.prog = prog;
    c.mc = mc;
    c.dl = dl;
    c.bits = 64;
    mc->boot = prog->boot;
    is_bin = (prog->mode == MODE_OS);

    /* データの場所を先に決める */
    data_items(&c, IRS_DATA, SEC_DATA);
    has_exit = got_slots(&c);
    data_items(&c, IRS_RODATA, SEC_RODATA);
    data_items(&c, IRS_BSS, SEC_BSS);

    mc->entry = 0;
    if (!is_bin && prog->output == OUT_EXEC) {
        /* _start: 始まりのルーチンを呼んでから exit(0) */
        XOp edi = xreg(7, 4);
        XOp eax = xreg(REG_RAX, 4);
        XOp v60 = ximm(60);
        unsigned char opc = 0xE8;

        note(&c, "_start:    ; program start", NULL, NULL);
        ef = NULL;
        if (prog->entry_sym != NULL) {
            for (j = 0; j < prog->nfuncs; j++)
                if (strcmp(prog->funcs[j].sym, prog->entry_sym) == 0) ef = &prog->funcs[j];
            x_rel(&c, "call", &opc, 1, prog->entry_sym, ef ? ef->name : NULL);
        }
        /* 始まりのルーチンに戻り値があれば、それを終了コードにする */
        if (ef != NULL && ef->ret_item >= 0 && ef->items[ef->ret_item].bits > 0) {
            XOp eax2 = xreg(REG_RAX, 4);
            x_mov(&c, &edi, &eax2);
        } else {
            x_alu(&c, ALU_XOR, &edi, &edi);
        }
        if (has_exit) {
            /* libc の exit: 出力のバッファを書き出してから終わる */
            XOp m = xmem_sym("got:exit", NULL, 8);
            unsigned char ff = 0xFF;
            op_rm_sym(&c, "call qword [exit]    ; libc exit", &ff, 2, "got:exit", &m);
        }
        x_mov(&c, &eax, &v60);
        raw(&c, "syscall    ; exit(0)", 2, 0x0F, 0x05);
    }

    /* OS開発用では始まりのルーチンを先頭に置く */
    for (i = -1; i < prog->nfuncs; i++) {
        if (i == -1) {
            if (!is_bin || prog->entry_sym == NULL) continue;
            for (j = 0; j < prog->nfuncs; j++)
                if (strcmp(prog->funcs[j].sym, prog->entry_sym) == 0) break;
            if (j == prog->nfuncs) continue;
            f = &prog->funcs[j];
        } else {
            f = &prog->funcs[i];
            if (is_bin && prog->entry_sym != NULL && strcmp(f->sym, prog->entry_sym) == 0)
                continue;
        }
        c.func = f;
        c.in = NULL;
        c.bits = f->bits;
        note(&c, "", NULL, NULL);
        if (f->bits != 64)
            snprintf(t, sizeof(t), "; ---- routine: %s (%s), %d-bit code ----", f->name, f->routine_id, f->bits);
        else
            snprintf(t, sizeof(t), "; ---- routine: %s (%s) ----", f->name, f->routine_id);
        mcode_line(mc, SEC_TEXT, mc->sec[SEC_TEXT].size, 0, t);
        sym_define(&c, f->sym, SEC_TEXT, mc->sec[SEC_TEXT].size);
        fstart = mc->sec[SEC_TEXT].size;
        note(&c, "%s:", f->name, NULL);
        prologue(&c, f);
        for (j = 0; j < f->n; j++) insn(&c, &f->insns[j]);
        /* 最後まで来たら戻る (次のルーチンに落ちていかないように) */
        c.in = NULL;
        epilogue(&c, f, "end of routine");
        if (f->export_name != NULL)
            mcode_export(mc, f->export_name, SEC_TEXT, fstart, mc->sec[SEC_TEXT].size - fstart, 1);
    }
    c.func = NULL;
    c.in = NULL;

    /* 場所の決まっていなかった記号を、再配置に直す */
    for (i = 0; i < c.nfixes; i++) {
        s = sym_find(&c, c.fixes[i].sym);
        if (s == NULL && strncmp(c.fixes[i].sym, "ext:", 4) == 0) {
            /* スタティックライブラリの関数: 場所はリンクで決まる */
            mcode_reloc_sym(mc, c.fixes[i].at, c.fixes[i].next, c.fixes[i].sym + 4, c.fixes[i].kind);
            continue;
        }
        if (s == NULL) {
            diag_add(dl, DG_NOT_YET, c.fixes[i].routine_id, c.fixes[i].line, c.fixes[i].sym);
            c.errors++;
            continue;
        }
        mcode_reloc(mc, c.fixes[i].at, c.fixes[i].next, s->sec, s->off, c.fixes[i].kind);
    }

    for (i = 0; i < c.nsyms; i++) free(c.syms[i].name);
    free(c.syms);
    for (i = 0; i < c.nfixes; i++) free(c.fixes[i].sym);
    free(c.fixes);
    return c.errors ? -1 : 0;
}
