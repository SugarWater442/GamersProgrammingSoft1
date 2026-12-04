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

/* OpCode と同じ順に並べること */
static const OpInfo op_table[OP__COUNT] = {
    { OP_COMMENT,      "comment",      1, 0 },
    { OP_LABEL,        "label",        1, 0 },
    { OP_COPY,         "copy",         2, 0 },
    { OP_ADD,          "add",          2, 0 },
    { OP_SUB,          "sub",          2, 0 },
    { OP_MUL_S,        "mul_s",        2, 0 },
    { OP_MUL_U,        "mul_u",        2, 0 },
    { OP_DIV_S,        "div_s",        2, 0 },
    { OP_DIV_U,        "div_u",        2, 0 },
    { OP_MOD_S,        "mod_s",        2, 0 },
    { OP_MOD_U,        "mod_u",        2, 0 },
    { OP_NEG,          "neg",          1, 0 },
    { OP_SHL,          "shl",          2, 0 },
    { OP_SHR,          "shr",          2, 0 },
    { OP_SAR,          "sar",          2, 0 },
    { OP_ROL,          "rol",          2, 0 },
    { OP_ROR,          "ror",          2, 0 },
    { OP_AND,          "and",          2, 0 },
    { OP_OR,           "or",           2, 0 },
    { OP_XOR,          "xor",          2, 0 },
    { OP_NOT,          "not",          1, 0 },
    { OP_BT,           "bt",           2, 0 },
    { OP_BTS,          "bts",          2, 0 },
    { OP_BTR,          "btr",          2, 0 },
    { OP_SEXT,         "sext",         2, 0 },
    { OP_ZEXT,         "zext",         2, 0 },
    { OP_XCHG,         "xchg",         2, 0 },
    { OP_ADDR,         "addr",         2, 0 },
    { OP_LOAD_IND,     "load_ind",     2, 0 },
    { OP_STORE_IND,    "store_ind",    2, 0 },
    { OP_CMP,          "cmp",          2, 0 },
    { OP_JCC,          "jcc",          1, 0 },
    { OP_JMP,          "jmp",          1, 0 },
    { OP_CALL,         "call",         1, 0 },
    { OP_RET,          "ret",          0, 0 },
    { OP_PUSH,         "push",         1, OS },
    { OP_POP,          "pop",          1, OS },
    { OP_CALL_ROUTINE, "call_routine", 1, 0 },
    { OP_CALL_EXTERN,  "call_extern",  1, AP },
    { OP_SYSCALL,      "syscall",      1, AP },
    { OP_NOP,          "nop",          0, 0 },
    { OP_EMIT_BYTES,   "emit_bytes",   1, OS },
    { OP_ORG,          "org",          1, OS },
    { OP_ALIGN,        "align",        1, OS },
    { OP_INT,          "int",          1, CD | OS },
    { OP_CLI,          "cli",          0, CD | OS },
    { OP_STI,          "sti",          0, CD | OS },
    { OP_HLT,          "hlt",          0, CD | OS },
    { OP_IN,           "in",           2, CD | OS },
    { OP_OUT,          "out",          2, CD | OS }
};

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
}
