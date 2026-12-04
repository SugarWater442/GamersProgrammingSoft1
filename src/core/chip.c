/*
 * chip.c -- プログラムチップ
 *
 * ゲーマー式普通のプログラミングソフト1号 (Gamer's Programming Soft 1)
 * MIT License
 */
#include <stdlib.h>
#include <string.h>
#include "util.h"
#include "chip.h"

#define CD  OPF_CPU_DEP
#define OS  OPF_OS_DEV
#define AP  OPF_APP
#define CL  OPF_CALL

/* オペランドに使える種類 */
#define D    OPK_BIT(OPK_DATA)
#define I    OPK_BIT(OPK_IMM)
#define R    OPK_BIT(OPK_REG)
#define L    OPK_BIT(OPK_LABEL)
#define RT   OPK_BIT(OPK_ROUTINE)
#define EX   OPK_BIT(OPK_EXTERN)
#define T    OPK_BIT(OPK_TEXT)
#define DR   (D | R)              /* データかレジスタ */
#define DST  (D | R)              /* 書き込み先 */
#define SRC  (D | I | R)          /* 読み出し元 */

/* OpCode と同じ順に並べること */
static const OpInfo op_table[OP__COUNT] = {
    { OP_COMMENT,      "comment",      1, 0, { T, 0, 0 } },
    { OP_LABEL,        "label",        1, 0, { L, 0, 0 } },
    { OP_COPY,         "copy",         2, 0, { DST, SRC, 0 } },
    { OP_ADD,          "add",          2, 0, { DST, SRC, 0 } },
    { OP_SUB,          "sub",          2, 0, { DST, SRC, 0 } },
    { OP_MUL_S,        "mul_s",        2, 0, { DST, SRC, 0 } },
    { OP_MUL_U,        "mul_u",        2, 0, { DST, SRC, 0 } },
    { OP_DIV_S,        "div_s",        2, 0, { DST, SRC, 0 } },
    { OP_DIV_U,        "div_u",        2, 0, { DST, SRC, 0 } },
    { OP_MOD_S,        "mod_s",        2, 0, { DST, SRC, 0 } },
    { OP_MOD_U,        "mod_u",        2, 0, { DST, SRC, 0 } },
    { OP_NEG,          "neg",          1, 0, { DST, 0, 0 } },
    { OP_SHL,          "shl",          2, 0, { DST, SRC, 0 } },
    { OP_SHR,          "shr",          2, 0, { DST, SRC, 0 } },
    { OP_SAR,          "sar",          2, 0, { DST, SRC, 0 } },
    { OP_ROL,          "rol",          2, 0, { DST, SRC, 0 } },
    { OP_ROR,          "ror",          2, 0, { DST, SRC, 0 } },
    { OP_AND,          "and",          2, 0, { DST, SRC, 0 } },
    { OP_OR,           "or",           2, 0, { DST, SRC, 0 } },
    { OP_XOR,          "xor",          2, 0, { DST, SRC, 0 } },
    { OP_NOT,          "not",          1, 0, { DST, 0, 0 } },
    { OP_BT,           "bt",           2, 0, { DST, SRC, 0 } },
    { OP_BTS,          "bts",          2, 0, { DST, SRC, 0 } },
    { OP_BTR,          "btr",          2, 0, { DST, SRC, 0 } },
    { OP_SEXT,         "sext",         2, 0, { DST, DR, 0 } },
    { OP_ZEXT,         "zext",         2, 0, { DST, DR, 0 } },
    { OP_XCHG,         "xchg",         2, 0, { DST, DST, 0 } },
    { OP_ADDR,         "addr",         2, 0, { DST, D, 0 } },
    { OP_LOAD_IND,     "load_ind",     2, 0, { DST, DR, 0 } },
    { OP_STORE_IND,    "store_ind",    2, 0, { DR, SRC, 0 } },
    { OP_CMP,          "cmp",          2, 0, { SRC, SRC, 0 } },
    { OP_JCC,          "jcc",          1, 0, { L, 0, 0 } },
    { OP_JMP,          "jmp",          1, 0, { L|DR, 0, 0 } },
    { OP_CALL,         "call",         1, 0, { L|DR, 0, 0 } },
    { OP_RET,          "ret",          0, 0, { 0, 0, 0 } },
    { OP_PUSH,         "push",         1, OS, { SRC, 0, 0 } },
    { OP_POP,          "pop",          1, OS, { DST, 0, 0 } },
    { OP_CALL_ROUTINE, "call_routine", 1, CL, { RT, DST, 0 } },
    { OP_CALL_EXTERN,  "call_extern",  1, AP | CL, { EX, DST, 0 } },
    { OP_SYSCALL,      "syscall",      1, AP, { I|D, 0, 0 } },
    { OP_NOP,          "nop",          0, 0, { 0, 0, 0 } },
    { OP_EMIT_BYTES,   "emit_bytes",   1, OS, { T, 0, 0 } },
    { OP_ORG,          "org",          1, OS, { I, 0, 0 } },
    { OP_ALIGN,        "align",        1, OS, { I, 0, 0 } },
    { OP_INT,          "int",          1, CD | OS, { I, 0, 0 } },
    { OP_CLI,          "cli",          0, CD | OS, { 0, 0, 0 } },
    { OP_STI,          "sti",          0, CD | OS, { 0, 0, 0 } },
    { OP_HLT,          "hlt",          0, CD | OS, { 0, 0, 0 } },
    { OP_IN,           "in",           2, CD | OS, { R, I|R, 0 } },
    { OP_OUT,          "out",          2, CD | OS, { I|R, R, 0 } },
};

const char *const x86_64_registers[] = {
    "rax", "rbx", "rcx", "rdx", "rsi", "rdi", "rbp", "rsp",
    "r8", "r9", "r10", "r11", "r12", "r13", "r14", "r15",
    "eax", "ebx", "ecx", "edx", "esi", "edi", "ebp", "esp",
    "r8d", "r9d", "r10d", "r11d", "r12d", "r13d", "r14d", "r15d",
    "ax", "bx", "cx", "dx", "si", "di", "bp", "sp",
    "r8w", "r9w", "r10w", "r11w", "r12w", "r13w", "r14w", "r15w",
    "al", "bl", "cl", "dl", "ah", "bh", "ch", "dh",
    "sil", "dil", "bpl", "spl",
    "r8b", "r9b", "r10b", "r11b", "r12b", "r13b", "r14b", "r15b",
    "cs", "ds", "es", "fs", "gs", "ss",
    "cr0", "cr2", "cr3", "cr4",
    NULL
};

int is_x86_64_register(const char *name)
{
    int i;

    if (name == NULL) return 0;
    for (i = 0; x86_64_registers[i] != NULL; i++) {
        if (strcmp(x86_64_registers[i], name) == 0) return 1;
    }
    return 0;
}

const OpInfo *op_info(OpCode op)
{
    if ((int)op < 0 || op >= OP__COUNT) return NULL;
    return &op_table[op];
}

int op_from_keyword(const char *kw)
{
    int i;

    for (i = 0; i < OP__COUNT; i++) {
        if (strcmp(op_table[i].keyword, kw) == 0) return i;
    }
    return -1;
}

static const char *cond_names[COND__COUNT] = {
    "none",
    "eq", "ne",
    "lt_s", "le_s", "gt_s", "ge_s",
    "lt_u", "le_u", "gt_u", "ge_u"
};

const char *cond_keyword(int cond)
{
    if (cond < 0 || cond >= COND__COUNT) return "none";
    return cond_names[cond];
}

int cond_from_keyword(const char *kw)
{
    int i;

    for (i = 0; i < COND__COUNT; i++) {
        if (strcmp(cond_names[i], kw) == 0) return i;
    }
    return -1;
}

void operand_clear(Operand *o)
{
    free(o->ref);
    free(o->text);
    o->kind = OPK_NONE;
    o->ref = NULL;
    o->imm = 0;
    o->text = NULL;
}

void operand_set_ref(Operand *o, int kind, const char *id)
{
    operand_clear(o);
    o->kind = kind;
    o->ref = xstrdup(id);
}

void operand_set_imm(Operand *o, long long v)
{
    operand_clear(o);
    o->kind = OPK_IMM;
    o->imm = v;
}

void operand_set_text(Operand *o, int kind, const char *text)
{
    operand_clear(o);
    o->kind = kind;
    o->text = xstrdup(text);
}

void chip_init(Chip *c, int op)
{
    int i;

    c->op = op;
    c->cond = COND_NONE;
    c->args = NULL;
    c->nargs = 0;
    for (i = 0; i < CHIP_MAX_OPERANDS; i++) {
        c->opr[i].kind = OPK_NONE;
        c->opr[i].ref = NULL;
        c->opr[i].imm = 0;
        c->opr[i].text = NULL;
    }
}

void chip_free(Chip *c)
{
    int i;

    for (i = 0; i < CHIP_MAX_OPERANDS; i++) operand_clear(&c->opr[i]);
    for (i = 0; i < c->nargs; i++) operand_clear(&c->args[i]);
    free(c->args);
    c->args = NULL;
    c->nargs = 0;
}

void operand_copy(Operand *dst, const Operand *src)
{
    operand_clear(dst);
    dst->kind = src->kind;
    dst->ref = xstrdup_or_null(src->ref);
    dst->imm = src->imm;
    dst->text = xstrdup_or_null(src->text);
}

void chip_add_arg(Chip *c, const Operand *o)
{
    Operand *n;

    c->args = (Operand *)xrealloc(c->args, sizeof(Operand) * (size_t)(c->nargs + 1));
    n = &c->args[c->nargs++];
    n->kind = OPK_NONE;
    n->ref = NULL;
    n->imm = 0;
    n->text = NULL;
    operand_copy(n, o);
}

void chip_remove_arg(Chip *c, int index)
{
    int i;

    if (index < 0 || index >= c->nargs) return;
    operand_clear(&c->args[index]);
    for (i = index; i < c->nargs - 1; i++) c->args[i] = c->args[i + 1];
    c->nargs--;
    if (c->nargs == 0) {
        free(c->args);
        c->args = NULL;
    }
}

void chip_copy(Chip *dst, const Chip *src)
{
    int i;

    chip_init(dst, src->op);
    dst->cond = src->cond;
    for (i = 0; i < CHIP_MAX_OPERANDS; i++) {
        dst->opr[i].kind = src->opr[i].kind;
        dst->opr[i].ref = xstrdup_or_null(src->opr[i].ref);
        dst->opr[i].imm = src->opr[i].imm;
        dst->opr[i].text = xstrdup_or_null(src->opr[i].text);
    }
    for (i = 0; i < src->nargs; i++) chip_add_arg(dst, &src->args[i]);
}
