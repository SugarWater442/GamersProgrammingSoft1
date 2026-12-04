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
    if (o == NULL) return;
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
        free(prog->data[i].export_name);
    }
    for (i = 0; i < prog->nfuncs; i++) {
        IrFunc *f = &prog->funcs[i];
        for (j = 0; j < f->n; j++) {
            IrInsn *in = &f->insns[j];
            for (k = 0; k < CHIP_MAX_OPERANDS; k++) operand_free(&in->opr[k]);
            for (k = 0; k < in->call.nargs; k++) operand_free(&in->call.args[k]);
            free(in->call.args);
        }
        free(f->insns);
        for (j = 0; j < f->nitems; j++) {
            free(f->items[j].id);
            free(f->items[j].name);
            free(f->items[j].init);
        }
        free(f->items);
        for (j = 0; j < f->nuses; j++) free(f->uses[j]);
        free(f->uses);
        free(f->sym);
        free(f->name);
        free(f->routine_id);
        free(f->export_name);
    }
    for (i = 0; i < prog->nstatics; i++) free(prog->statics[i]);
    free(prog->statics);
    for (i = 0; i < prog->nimports; i++) {
        free(prog->imports[i].symbol);
        free(prog->imports[i].library);
    }
    free(prog->imports);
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

/*
 * データ 1 つ分の大きさ・境界・初期値を x に入れる。
 * 初期値が読めないなどの問題があれば診断を足して -1。
 */
static int make_data(const Project *p, const DataItem *d, IrData *x, DiagList *dl)
{
    long size;
    long align;
    char err[256];
    int aggregate;

    memset(x, 0, sizeof(*x));
    if (project_type_layout(p, &d->type, &size, &align, err, 256) != 0) return -1;
    aggregate = (d->type.ndims > 0 || d->type.base == TY_STRUCT);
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
            return -1;
        }
        if (d->type.ndims == 0) {
            size = len;
            x->align = 1;
        } else if (len > size) {
            diag_add(dl, DG_INIT_TOO_LONG, NULL, -1, d->name);
            free(b);
            x->section = IRS_BSS;
            return -1;
        }
        x->size = size;
        x->section = IRS_DATA;
        x->bytes = (unsigned char *)xcalloc((size_t)(size + 1), 1);
        memcpy(x->bytes, b, (size_t)len);
        free(b);
        return 0;
    }

    /* 変数・定数 */
    x->section = (d->kind == DK_CONST) ? IRS_RODATA : IRS_BSS;
    if (d->init != NULL && d->init[0] != '\0') {
        long long v;
        if (parse_number(d->init, &v) != 0
            || (aggregate && v != 0)
            || (!aggregate && !fits(v, d->type.bits))) {
            diag_add(dl, DG_BAD_INIT, NULL, -1, d->name);
            return -1;
        }
        x->bytes = (unsigned char *)xcalloc((size_t)size, 1);
        if (!aggregate) put_le(x->bytes, v, (int)size);
        if (x->section == IRS_BSS) x->section = IRS_DATA;
    } else if (x->section == IRS_RODATA) {
        x->bytes = (unsigned char *)xcalloc((size_t)size, 1);
    }
    return 0;
}

static void irdata_free(IrData *x)
{
    free(x->sym);
    free(x->name);
    free(x->id);
    free(x->bytes);
    free(x->export_name);
    memset(x, 0, sizeof(*x));
}

/* ルーチンがスタックフレームを使うか (オリジナルの規約は使わない) */
static int routine_uses_frame(const Routine *r)
{
    return r != NULL && r->conv != CC_ORIGINAL;
}

/* データをスタックフレームに置くか (フレームを使うルーチンのデータで、定数でないもの) */
static int data_in_frame(const Project *p, const DataItem *d)
{
    if (d == NULL || d->scope != SCOPE_ROUTINE || d->routine_id == NULL) return 0;
    if (d->kind == DK_CONST && d->role == DROLE_LOCAL) return 0;
    return routine_uses_frame(project_find_routine(p, d->routine_id));
}

static void build_data(const Project *p, IrProgram *prog, DiagList *dl)
{
    int i;
    IrData *x;

    prog->data = (IrData *)xcalloc((size_t)(p->ndata + 1), sizeof(IrData));
    for (i = 0; i < p->ndata; i++) {
        if (data_in_frame(p, p->data[i])) continue;
        x = &prog->data[prog->ndata];
        if (make_data(p, p->data[i], x, dl) != 0 && x->sym == NULL) continue;
        if (prog->output != OUT_EXEC && p->data[i]->scope == SCOPE_GLOBAL)
            x->export_name = xstrdup(p->data[i]->name);
        prog->ndata++;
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

/* f のフレームにある識別ID のデータ (無ければ NULL) */
static const IrFrameItem *frame_item(const IrFunc *f, const char *id)
{
    int i;

    if (f == NULL || id == NULL) return NULL;
    for (i = 0; i < f->nitems; i++)
        if (strcmp(f->items[i].id, id) == 0) return &f->items[i];
    return NULL;
}

static void convert_operand(const Project *p, const IrFunc *f, const Operand *o,
                            IrOperand *x)
{
    const IrFrameItem *fi;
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
        fi = frame_item(f, o->ref);
        if (fi != NULL) {
            x->frame = 1;
            x->frame_off = fi->off;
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

static int info_is_call(int op)
{
    return op == OP_CALL_ROUTINE || op == OP_CALL_EXTERN;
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

static long align_up(long v, long a)
{
    if (a <= 1) return v;
    return (v + a - 1) / a * a;
}

/* 文字列の前後の空白を除いた複製 */
static char *trim_dup(const char *s, size_t n)
{
    char *d;

    while (n > 0 && (*s == ' ' || *s == '\t')) s++, n--;
    while (n > 0 && (s[n - 1] == ' ' || s[n - 1] == '\t')) n--;
    d = (char *)xmalloc(n + 1);
    memcpy(d, s, n);
    d[n] = '\0';
    return d;
}

/* Uses (カンマ区切り) を f->uses に分ける */
static void build_uses(const Routine *r, IrFunc *f)
{
    const char *s;
    const char *e;
    char *name;

    if (r->uses == NULL) return;
    s = r->uses;
    for (;;) {
        e = strchr(s, ',');
        if (e == NULL) e = s + strlen(s);
        name = trim_dup(s, (size_t)(e - s));
        if (name[0] != '\0') {
            f->uses = (char **)xrealloc(f->uses, sizeof(char *) * (size_t)(f->nuses + 1));
            f->uses[f->nuses++] = name;
        } else {
            free(name);
        }
        if (*e == '\0') break;
        s = e + 1;
    }
}

/*
 * スタックフレームの配置を決める。
 *   [rbp + 16 + 8*(i-6)]  7 個目からの引数 (呼ぶ側がスタックに積む)
 *   [rbp + 8]             戻り番地
 *   [rbp]                 呼んだ側の rbp
 *   [rbp - ...]           レジスタで来た引数・戻り値・ローカル (登録順に下へ)
 */
static void build_frame(const Project *p, const Routine *r, IrFunc *f, DiagList *dl)
{
    int i;
    int takes;
    int need_conv_reported;
    long cur;
    IrData x;
    IrFrameItem *it;
    const DataItem *d;
    int aggregate;

    f->ret_item = -1;
    if (!routine_uses_frame(r)) return;
    takes = routine_takes_args(r);
    need_conv_reported = 0;
    cur = 0;
    f->items = (IrFrameItem *)xcalloc((size_t)(p->ndata + 1), sizeof(IrFrameItem));
    for (i = 0; i < p->ndata; i++) {
        d = p->data[i];
        if (!data_in_frame(p, d) || strcmp(d->routine_id, r->id) != 0) continue;
        if (d->role != DROLE_LOCAL && !takes && !need_conv_reported) {
            diag_add(dl, DG_NEED_CONV, r->id, -1, r->name);
            need_conv_reported = 1;
        }
        if (make_data(p, d, &x, dl) != 0) {
            irdata_free(&x);
            continue;
        }
        aggregate = (d->type.ndims > 0 || d->type.base == TY_STRUCT
                     || d->kind == DK_STRING || d->kind == DK_BYTES);
        if (d->role != DROLE_LOCAL && aggregate) diag_add(dl, DG_BAD_PARAM, r->id, -1, d->name);

        it = &f->items[f->nitems++];
        it->id = xstrdup(d->id);
        it->name = xstrdup(d->name);
        it->role = d->role;
        it->param = (d->role == DROLE_PARAM) ? f->nparams++ : -1;
        it->size = x.size > 0 ? x.size : 1;
        it->bits = aggregate ? 0 : d->type.bits;
        it->is_signed = d->type.is_signed;
        if (d->role != DROLE_PARAM) {
            it->init = x.bytes;
            x.bytes = NULL;
        }
        if (d->role == DROLE_RETURN && f->ret_item < 0) f->ret_item = f->nitems - 1;
        if (it->param >= IR_REG_PARAMS) {
            it->off = 16 + 8 * (long)(it->param - IR_REG_PARAMS);
        } else {
            cur += it->size;
            cur = align_up(cur, x.align > 1 ? (x.align > 16 ? 16 : x.align) : 1);
            it->off = -cur;
        }
        irdata_free(&x);
    }
    f->has_frame = (f->nitems > 0);
    f->frame_size = align_up(cur, 8);
    /* 呼び出しの直前に rsp が 16 の倍数になるように (Uses の push の分も入れて) */
    if (f->has_frame && (f->frame_size + 8 * (long)f->nuses) % 16 != 0) f->frame_size += 8;
}

int ir_is_static_lib(const char *library)
{
    size_t n;

    if (library == NULL) return 0;
    n = strlen(library);
    return n > 2 && strcmp(library + n - 2, ".a") == 0;
}

int ir_symbol_ok(const char *name)
{
    const unsigned char *s = (const unsigned char *)name;

    if (s == NULL || *s == '\0') return 0;
    for (; *s; s++)
        if (*s <= ' ' || *s == 0x7f) return 0;
    return 1;
}

static void add_static(IrProgram *prog, const char *library)
{
    int i;

    for (i = 0; i < prog->nstatics; i++)
        if (strcmp(prog->statics[i], library) == 0) return;
    prog->statics = (char **)xrealloc(prog->statics, sizeof(char *) * (size_t)(prog->nstatics + 1));
    prog->statics[prog->nstatics++] = xstrdup(library);
}

int ir_add_import(IrProgram *prog, const char *symbol, const char *library)
{
    int i;
    IrImport *im;

    for (i = 0; i < prog->nimports; i++)
        if (strcmp(prog->imports[i].symbol, symbol) == 0) return i;
    prog->imports = (IrImport *)xrealloc(prog->imports,
                                         sizeof(IrImport) * (size_t)(prog->nimports + 1));
    im = &prog->imports[prog->nimports];
    im->symbol = xstrdup(symbol);
    im->library = xstrdup(library);
    return prog->nimports++;
}

static int type_is_aggregate(const TypeRef *t)
{
    return t->ndims > 0 || t->base == TY_STRUCT;
}

/* 呼び出しの情報 (引数・戻り値・規約) を作る。問題があれば -1 */
static int build_call(const Project *p, IrProgram *prog, const Routine *r, int line,
                      const Chip *c, IrFunc *f, IrInsn *in, DiagList *dl)
{
    int k;
    const Routine *callee;
    const ExtRoutine *e;
    const DataItem *ret;

    in->call.nargs = c->nargs;
    in->call.args = (IrOperand *)xcalloc((size_t)(c->nargs + 1), sizeof(IrOperand));
    for (k = 0; k < c->nargs; k++) convert_operand(p, f, &c->args[k], &in->call.args[k]);

    if (c->op == OP_CALL_ROUTINE) {
        callee = project_find_routine(p, c->opr[0].ref);
        if (callee == NULL) return -1;
        in->call.conv = callee->conv;
        if (routine_takes_args(callee)) {
            ret = routine_return(p, callee);
            if (ret != NULL && !type_is_aggregate(&ret->type) && ret->kind != DK_STRING
                && ret->kind != DK_BYTES) {
                in->call.ret_bits = ret->type.bits;
                in->call.ret_signed = ret->type.is_signed;
            }
        }
        return 0;
    }

    /* 外部ルーチン */
    e = project_find_extern(p, c->opr[0].ref);
    if (e == NULL) return -1;
    if (p->mode == MODE_OS) {
        diag_add(dl, DG_EXTERN_IN_OS, r->id, line, e->name);
        return -1;
    }
    if (e->conv != CC_SYSV) {
        diag_add(dl, DG_EXTERN_CONV, r->id, line, e->name);
        return -1;
    }
    if (e->symbol == NULL || e->symbol[0] == '\0' || e->library == NULL
        || e->library[0] == '\0') {
        diag_add(dl, DG_NO_SYMBOL, r->id, line, e->name);
        return -1;
    }
    for (k = 0; k < e->nparams; k++) {
        if (type_is_aggregate(&e->params[k].type)) {
            diag_add(dl, DG_BAD_PARAM, r->id, line, e->params[k].name);
            return -1;
        }
    }
    if (e->has_ret) {
        if (type_is_aggregate(&e->ret)) {
            diag_add(dl, DG_BAD_PARAM, r->id, line, e->name);
            return -1;
        }
        in->call.ret_bits = e->ret.bits;
        in->call.ret_signed = e->ret.is_signed;
    }
    in->call.conv = e->conv;
    in->call.variadic = e->variadic;
    if (ir_is_static_lib(e->library)) {
        in->call.is_static = 1;
        add_static(prog, e->library);
    } else {
        ir_add_import(prog, e->symbol, e->library);
    }
    return 0;
}

static void build_func(const Project *p, IrProgram *prog, const Routine *r, IrFunc *f,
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
    f->bits = r->bits ? r->bits : 64;
    if (prog->output != OUT_EXEC && r->scope == SCOPE_GLOBAL) f->export_name = xstrdup(r->name);
    if (p->mode == MODE_APP && f->bits != 64) diag_add(dl, DG_BITS_IN_APP, r->id, -1, r->name);
    f->insns = (IrInsn *)xcalloc((size_t)(r->nchips + 1), sizeof(IrInsn));
    f->n = 0;
    build_uses(r, f);
    build_frame(p, r, f, dl);
    if (f->has_frame && f->bits != 64) diag_add(dl, DG_FRAME_BITS, r->id, -1, r->name);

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
        for (k = 0; k < CHIP_MAX_OPERANDS; k++) convert_operand(p, f, &c->opr[k], &in->opr[k]);

        if (c->op == OP_LABEL) continue;
        if (c->op == OP_CALL_ROUTINE || c->op == OP_CALL_EXTERN) {
            if (build_call(p, prog, r, j, c, f, in, dl) != 0) continue;
        }
        if (p->mode == MODE_APP && app_forbidden(c->op)) {
            diag_add(dl, DG_NOT_IN_APP, r->id, j, op_info((OpCode)c->op)->keyword);
            continue;
        }
        /* 書き込み先 (呼び出しでは 2 つ目 = 戻り値の入れ先) */
        k = info_is_call(c->op) ? 1 : 0;
        if ((k == 1 || writes_first(c->op))
            && in->opr[k].kind == IRO_MEM && in->opr[k].is_const) {
            diag_add(dl, DG_WRITE_CONST, r->id, j, in->opr[k].name);
            continue;
        }
        if (c->op == OP_XCHG && in->opr[1].kind == IRO_MEM && in->opr[1].is_const) {
            diag_add(dl, DG_WRITE_CONST, r->id, j, in->opr[1].name);
            continue;
        }
        /* 配列・構造体はアドレス取得 (と、呼び出しの引数) 以外では直接使えない */
        for (k = 0; k < CHIP_MAX_OPERANDS; k++) {
            if (in->opr[k].kind != IRO_MEM || !in->opr[k].aggregate) continue;
            if (c->op == OP_ADDR && k == 1) continue;
            diag_add(dl, DG_AGGREGATE, r->id, j, in->opr[k].name);
            break;
        }
    }
}

/* ライブラリで外に見せる名前が使えるか、重なっていないか */
static void check_exports(IrProgram *prog, DiagList *dl)
{
    const char **names;
    const char **ids;
    int n = 0;
    int i;
    int j;

    names = (const char **)xmalloc(sizeof(char *) * (size_t)(prog->nfuncs + prog->ndata + 1));
    ids = (const char **)xmalloc(sizeof(char *) * (size_t)(prog->nfuncs + prog->ndata + 1));
    for (i = 0; i < prog->nfuncs; i++)
        if (prog->funcs[i].export_name) {
            ids[n] = prog->funcs[i].routine_id;
            names[n++] = prog->funcs[i].export_name;
        }
    for (i = 0; i < prog->ndata; i++)
        if (prog->data[i].export_name) {
            ids[n] = prog->data[i].id;
            names[n++] = prog->data[i].export_name;
        }
    for (i = 0; i < n; i++) {
        if (!ir_symbol_ok(names[i])) {
            diag_add(dl, DG_BAD_EXPORT, NULL, -1, names[i]);
            continue;
        }
        for (j = 0; j < i; j++)
            if (strcmp(names[i], names[j]) == 0) {
                diag_add(dl, DG_DUP_EXPORT, NULL, -1, names[i]);
                break;
            }
    }
    (void)ids;
    free(names);
    free(ids);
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
    prog->boot = (p->mode == MODE_OS && p->boot);
    prog->output = (p->mode == MODE_APP) ? p->output : OUT_EXEC;

    build_data(p, prog, dl);

    prog->funcs = (IrFunc *)xcalloc((size_t)(p->nroutines + 1), sizeof(IrFunc));
    for (i = 0; i < p->nroutines; i++) {
        build_func(p, prog, p->routines[i], &prog->funcs[prog->nfuncs], dl);
        prog->nfuncs++;
    }

    check_exports(prog, dl);

    entry = NULL;
    if (p->entry_id != NULL) entry = project_find_routine(p, p->entry_id);
    if (entry == NULL && p->nroutines > 0) entry = p->routines[0];
    if (entry == NULL) {
        /* ライブラリには始まりのルーチンは要らない */
        if (prog->output == OUT_EXEC) diag_add(dl, DG_NO_ROUTINE, NULL, -1, NULL);
    } else {
        prog->entry_sym = make_sym("r_", entry->id);
    }

    return (dl->n == before) ? 0 : -1;
}
