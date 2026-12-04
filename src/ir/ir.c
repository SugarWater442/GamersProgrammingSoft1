/*
 * ir.c -- 中間表現を作る
 *
 * ゲーマー式普通のプログラミングソフト1号 (Gamer's Programming Soft 1)
 * MIT License
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include "../core/util.h"
#include "../core/edit.h"
#include "ir.h"

/* ================================================================
 * 後片付け
 * ================================================================ */

static void operand_free(IrOperand *o)
{
    free(o->sym);
    free(o->name);
    free(o->text);
    memset(o, 0, sizeof(*o));
}

void ir_free(IrProgram *prog)
{
    int i;
    int j;
    int k;

    for (i = 0; i < prog->ndata; i++) {
        free(prog->data[i].sym);
        free(prog->data[i].name);
        free(prog->data[i].id);
        free(prog->data[i].bytes);
    }
    for (i = 0; i < prog->nfuncs; i++) {
        IrFunc *f = &prog->funcs[i];
        for (j = 0; j < f->n; j++)
            for (k = 0; k < CHIP_MAX_OPERANDS; k++) operand_free(&f->insns[j].opr[k]);
        free(f->insns);
        free(f->sym);
        free(f->name);
        free(f->routine_id);
    }
    free(prog->data);
    free(prog->funcs);
    free(prog->name);
    free(prog->entry_sym);
    memset(prog, 0, sizeof(*prog));
}

static char *make_sym(const char *prefix, const char *id)
{
    char *s;

    s = (char *)xmalloc(strlen(prefix) + strlen(id) + 1);
    strcpy(s, prefix);
    strcat(s, id);
    return s;
}

/* ================================================================
 * データ
 * ================================================================ */

/* 数を読む (10 進・0x16 進・0 始まりの 8 進、- も可) */
static int parse_number(const char *s, long long *v)
{
    char *end;
    unsigned long long u;

    while (*s == ' ' || *s == '\t') s++;
    if (*s == '\0') return -1;
    errno = 0;
    if (*s == '-') {
        *v = strtoll(s, &end, 0);
    } else {
        u = strtoull(s, &end, 0);
        *v = (long long)u;
    }
    if (errno != 0) return -1;
    while (*end == ' ' || *end == '\t') end++;
    return (*end == '\0') ? 0 : -1;
}

/* v が bits ビットに入るか (符号あり・なしのどちらかで入れば良い) */
static int fits(long long v, int bits)
{
    long long lo;
    unsigned long long hi;

    if (bits >= 64) return 1;
    lo = -(1LL << (bits - 1));
    hi = (1ULL << bits) - 1;
    if (v < 0) return v >= lo;
    return (unsigned long long)v <= hi;
}

static void put_le(unsigned char *b, long long v, int bytes)
{
    int i;
    unsigned long long u;

    u = (unsigned long long)v;
    for (i = 0; i < bytes; i++) {
        b[i] = (unsigned char)(u & 0xff);
        u >>= 8;
    }
}

/* "0x55 0xAA, 1 2" のようなバイト列を読む。読めなければ -1 */
static int parse_bytes(const char *s, unsigned char **out, long *len)
{
    StrBuf sb;
    char tok[64];
    int n;
    long long v;

    sb_init(&sb);
    for (;;) {
        while (*s == ' ' || *s == '\t' || *s == ',' || *s == '\n') s++;
        if (*s == '\0') break;
        n = 0;
        while (*s && *s != ' ' && *s != '\t' && *s != ',' && *s != '\n') {
            if (n < (int)sizeof(tok) - 1) tok[n++] = *s;
            s++;
        }
        tok[n] = '\0';
        if (parse_number(tok, &v) != 0 || v < -128 || v > 255) {
            sb_free(&sb);
            return -1;
        }
        sb_putc(&sb, (char)(v & 0xff));
    }
    *out = (unsigned char *)sb.buf;
    *len = (long)sb.len;
    return 0;
}

static void build_data(const Project *p, IrProgram *prog, DiagList *dl)
{
    int i;
    long size;
    long align;
    char err[256];
    const DataItem *d;
    IrData *x;
    int aggregate;

    prog->data = (IrData *)xcalloc((size_t)(p->ndata + 1), sizeof(IrData));
    for (i = 0; i < p->ndata; i++) {
        d = p->data[i];
        if (project_type_layout(p, &d->type, &size, &align, err, 256) != 0) continue;
        aggregate = (d->type.ndims > 0 || d->type.base == TY_STRUCT);
        x = &prog->data[prog->ndata++];
        x->sym = make_sym("d_", d->id);
        x->name = xstrdup(d->name);
        x->id = xstrdup(d->id);
        x->align = align;
        x->size = size;
        x->bytes = NULL;

        if (d->kind == DK_STRING || d->kind == DK_BYTES) {
            /* 文字列・バイト列: 配列でなければ初期値の長さちょうど */
            unsigned char *b;
            long len;
            if (d->kind == DK_STRING) {
                len = (long)strlen(d->init ? d->init : "");
                b = (unsigned char *)xstrdup(d->init ? d->init : "");
            } else if (parse_bytes(d->init ? d->init : "", &b, &len) != 0) {
                diag_add(dl, DG_BAD_INIT, NULL, -1, d->name);
                x->section = IRS_BSS;
                continue;
            }
            if (d->type.ndims == 0) {
                size = len;
                x->align = 1;
            } else if (len > size) {
                diag_add(dl, DG_INIT_TOO_LONG, NULL, -1, d->name);
                free(b);
                x->section = IRS_BSS;
                continue;
            }
            x->size = size;
            x->section = IRS_DATA;
            x->bytes = (unsigned char *)xcalloc((size_t)(size + 1), 1);
            memcpy(x->bytes, b, (size_t)len);
            free(b);
            continue;
        }

        /* 変数・定数 */
        x->section = (d->kind == DK_CONST) ? IRS_RODATA : IRS_BSS;
        if (d->init != NULL && d->init[0] != '\0') {
            long long v;
            if (parse_number(d->init, &v) != 0
                || (aggregate && v != 0)
                || (!aggregate && !fits(v, d->type.bits))) {
                diag_add(dl, DG_BAD_INIT, NULL, -1, d->name);
                continue;
            }
            x->bytes = (unsigned char *)xcalloc((size_t)size, 1);
            if (!aggregate) put_le(x->bytes, v, (int)size);
            if (x->section == IRS_BSS) x->section = IRS_DATA;
        } else if (x->section == IRS_RODATA) {
            x->bytes = (unsigned char *)xcalloc((size_t)size, 1);
        }
    }
}

/* ================================================================
 * ルーチン
 * ================================================================ */

/* 命令の最初のオペランドに書き込むか */
static int writes_first(int op)
{
    switch (op) {
    case OP_COPY: case OP_ADD: case OP_SUB:
    case OP_MUL_S: case OP_MUL_U: case OP_DIV_S: case OP_DIV_U:
    case OP_MOD_S: case OP_MOD_U: case OP_NEG:
    case OP_SHL: case OP_SHR: case OP_SAR: case OP_ROL: case OP_ROR:
    case OP_AND: case OP_OR: case OP_XOR: case OP_NOT:
    case OP_BTS: case OP_BTR: case OP_SEXT: case OP_ZEXT: case OP_XCHG:
    case OP_ADDR: case OP_LOAD_IND: case OP_POP: case OP_IN:
        return 1;
    }
    return 0;
}

static void convert_operand(const Project *p, const Operand *o, IrOperand *x)
{
    const DataItem *d;
    const Routine *r;
    const ExtRoutine *e;
    const char *lname;

    memset(x, 0, sizeof(*x));
    switch (o->kind) {
    case OPK_DATA:
        d = project_find_data(p, o->ref);
        x->kind = IRO_MEM;
        x->sym = make_sym("d_", o->ref);
        if (d != NULL) {
            x->name = xstrdup(d->name);
            x->aggregate = (d->type.ndims > 0 || d->type.base == TY_STRUCT);
            x->bits = x->aggregate ? 0 : d->type.bits;
            x->is_signed = d->type.is_signed;
            x->is_const = (d->kind == DK_CONST);
            if (d->kind == DK_STRING || d->kind == DK_BYTES) x->aggregate = 1, x->bits = 0;
        }
        break;
    case OPK_IMM:
        x->kind = IRO_IMM;
        x->imm = o->imm;
        break;
    case OPK_REG:
        x->kind = IRO_REG;
        x->text = xstrdup(o->text);
        break;
    case OPK_LABEL:
        x->kind = IRO_LABEL;
        x->sym = make_sym(".L_", o->ref);
        lname = project_label_name(p, o->ref, NULL);
        x->name = xstrdup_or_null(lname);
        break;
    case OPK_ROUTINE:
        r = project_find_routine(p, o->ref);
        x->kind = IRO_FUNC;
        x->sym = make_sym("r_", o->ref);
        x->name = xstrdup_or_null(r ? r->name : NULL);
        break;
    case OPK_EXTERN:
        e = project_find_extern(p, o->ref);
        x->kind = IRO_EXTERN;
        x->sym = xstrdup(e && e->symbol ? e->symbol : o->ref);
        x->name = xstrdup_or_null(e ? e->name : NULL);
        break;
    case OPK_TEXT:
        x->kind = IRO_TEXT;
        x->text = xstrdup(o->text ? o->text : "");
        break;
    default:
        x->kind = IRO_NONE;
        break;
    }
}

static int app_forbidden(int op)
{
    switch (op) {
    case OP_ORG: case OP_INT: case OP_CLI: case OP_STI: case OP_HLT:
    case OP_IN: case OP_OUT:
        return 1;
    }
    return 0;
}

static void build_func(const Project *p, const Routine *r, IrFunc *f,
                       DiagList *dl)
{
    int j;
    int k;
    ChipCheck chk;
    const Chip *c;
    IrInsn *in;

    f->sym = make_sym("r_", r->id);
    f->name = xstrdup(r->name);
    f->routine_id = xstrdup(r->id);
    f->conv = r->conv;
    f->insns = (IrInsn *)xcalloc((size_t)(r->nchips + 1), sizeof(IrInsn));
    f->n = 0;

    for (j = 0; j < r->nchips; j++) {
        c = &r->chips[j];
        project_check_chip(p, r, j, &chk);
        if (chk.code != CHK_OK) {
            Diag *d;
            diag_add(dl, DG_CHECK, r->id, j, chk.id);
            d = diag_last(dl);
            d->sub = chk.code;
            d->opr = chk.arg;
            continue;
        }
        in = &f->insns[f->n++];
        in->op = c->op;
        in->cond = c->cond;
        in->line = j;
        for (k = 0; k < CHIP_MAX_OPERANDS; k++) convert_operand(p, &c->opr[k], &in->opr[k]);

        if (c->op == OP_LABEL) continue;
        if (c->op == OP_CALL_EXTERN) {
            diag_add(dl, DG_NOT_YET, r->id, j, op_info((OpCode)c->op)->keyword);
            continue;
        }
        if (p->mode == MODE_APP && app_forbidden(c->op)) {
            diag_add(dl, DG_NOT_IN_APP, r->id, j, op_info((OpCode)c->op)->keyword);
            continue;
        }
        /* 書き込み先 */
        if (writes_first(c->op) && in->opr[0].kind == IRO_MEM && in->opr[0].is_const) {
            diag_add(dl, DG_WRITE_CONST, r->id, j, in->opr[0].name);
            continue;
        }
        if (c->op == OP_XCHG && in->opr[1].kind == IRO_MEM && in->opr[1].is_const) {
            diag_add(dl, DG_WRITE_CONST, r->id, j, in->opr[1].name);
            continue;
        }
        /* 配列・構造体はアドレス取得 (と、ジャンプ・コールの先) 以外では直接使えない */
        for (k = 0; k < CHIP_MAX_OPERANDS; k++) {
            if (in->opr[k].kind != IRO_MEM || !in->opr[k].aggregate) continue;
            if (c->op == OP_ADDR && k == 1) continue;
            diag_add(dl, DG_AGGREGATE, r->id, j, in->opr[k].name);
            break;
        }
    }
}

int ir_build(const Project *p, IrProgram *prog, DiagList *dl)
{
    int i;
    int before;
    const Routine *entry;

    memset(prog, 0, sizeof(*prog));
    before = dl->n;
    prog->mode = p->mode;
    prog->target = p->target;
    prog->name = xstrdup(p->name);

    build_data(p, prog, dl);

    prog->funcs = (IrFunc *)xcalloc((size_t)(p->nroutines + 1), sizeof(IrFunc));
    for (i = 0; i < p->nroutines; i++) {
        build_func(p, p->routines[i], &prog->funcs[prog->nfuncs], dl);
        prog->nfuncs++;
    }

    entry = NULL;
    if (p->entry_id != NULL) entry = project_find_routine(p, p->entry_id);
    if (entry == NULL && p->nroutines > 0) entry = p->routines[0];
    if (entry == NULL) diag_add(dl, DG_NO_ROUTINE, NULL, -1, NULL);
    else prog->entry_sym = make_sym("r_", entry->id);

    return (dl->n == before) ? 0 : -1;
}
