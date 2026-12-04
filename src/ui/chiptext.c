/*
 * chiptext.c -- プログラムチップを画面に出す文字列にする
 *
 * ゲーマー式普通のプログラミングソフト1号 (Gamer's Programming Soft 1)
 * MIT License
 */
#include <stdio.h>
#include <string.h>
#include "../core/util.h"
#include "../core/edit.h"
#include "i18n.h"
#include "chiptext.h"

const char *op_display_name(int op)
{
    const OpInfo *info;
    char key[64];
    const char *v;

    info = op_info((OpCode)op);
    if (info == NULL) return "?";
    snprintf(key, sizeof(key), "op.%s", info->keyword);
    v = tr(key);
    return (strcmp(v, key) == 0) ? info->keyword : v;
}

const char *cond_display_name(int cond)
{
    char key[64];

    snprintf(key, sizeof(key), "cond.%s", cond_keyword(cond));
    return tr(key);
}

void operand_field_name(int op, int index, StrBuf *out)
{
    const OpInfo *info;
    char key[64];
    const char *v;

    info = op_info((OpCode)op);
    if (info != NULL) {
        snprintf(key, sizeof(key), "opr.%s.%c", info->keyword, 'a' + index);
        v = tr(key);
        if (strcmp(v, key) != 0) {
            sb_puts(out, v);
            return;
        }
    }
    sb_printf(out, tr("opr.generic"), index + 1);
}

static void label_display(const Project *p, const char *id, StrBuf *out)
{
    const char *name;

    name = project_label_name(p, id, NULL);
    if (name != NULL) sb_puts(out, name);
    else sb_printf(out, tr("label.unnamed"), id ? id : "?");
}

void operand_display(const Project *p, const Operand *o, StrBuf *out)
{
    const DataItem *d;
    const Routine *r;
    const ExtRoutine *e;

    switch (o->kind) {
    case OPK_NONE:
        sb_puts(out, tr("opr.unset"));
        break;
    case OPK_DATA:
        d = project_find_data(p, o->ref);
        if (d != NULL) sb_puts(out, d->name);
        else sb_printf(out, "?%s", o->ref ? o->ref : "");
        break;
    case OPK_IMM:
        sb_printf(out, "%lld", o->imm);
        break;
    case OPK_REG:
        sb_puts(out, o->text ? o->text : "?");
        break;
    case OPK_LABEL:
        label_display(p, o->ref, out);
        break;
    case OPK_ROUTINE:
        r = project_find_routine(p, o->ref);
        if (r != NULL) sb_puts(out, r->name);
        else sb_printf(out, "?%s", o->ref ? o->ref : "");
        break;
    case OPK_EXTERN:
        e = project_find_extern(p, o->ref);
        if (e != NULL) sb_puts(out, e->name);
        else sb_printf(out, "?%s", o->ref ? o->ref : "");
        break;
    case OPK_TEXT:
        sb_puts(out, o->text ? o->text : "");
        break;
    default:
        sb_puts(out, "?");
        break;
    }
}

void chip_display(const Project *p, const Chip *c, StrBuf *out)
{
    const OpInfo *info;
    char key[64];
    const char *fmt;
    const char *s;
    StrBuf tmp;

    info = op_info((OpCode)c->op);
    if (info == NULL) {
        sb_puts(out, "?");
        return;
    }
    snprintf(key, sizeof(key), "fmt.%s", info->keyword);
    fmt = tr(key);
    if (strcmp(fmt, key) == 0) fmt = info->keyword;

    sb_init(&tmp);
    for (s = fmt; *s; s++) {
        if (*s == '{') {
            const char *e = strchr(s, '}');
            if (e != NULL) {
                size_t n = (size_t)(e - s - 1);
                sb_clear(&tmp);
                if (n == 1 && s[1] >= 'a' && s[1] <= 'c') {
                    operand_display(p, &c->opr[s[1] - 'a'], &tmp);
                } else if (n == 4 && strncmp(s + 1, "cond", 4) == 0) {
                    sb_puts(&tmp, c->cond == COND_NONE ? tr("opr.unset")
                                                       : cond_display_name(c->cond));
                } else if (n == 4 && strncmp(s + 1, "name", 4) == 0) {
                    label_display(p, c->opr[0].ref, &tmp);
                } else {
                    sb_putn(&tmp, s, n + 2);
                }
                sb_puts(out, tmp.buf);
                s = e;
                continue;
            }
        }
        sb_putc(out, *s);
    }

    /* 呼び出し: 「(引数, 引数) → 戻り値の入れ先」 */
    if (info->flags & OPF_CALL) {
        int k;
        sb_putc(out, '(');
        for (k = 0; k < c->nargs; k++) {
            if (k > 0) sb_puts(out, ", ");
            sb_clear(&tmp);
            operand_display(p, &c->args[k], &tmp);
            sb_puts(out, tmp.buf);
        }
        sb_putc(out, ')');
        if (c->opr[1].kind != OPK_NONE) {
            sb_clear(&tmp);
            operand_display(p, &c->opr[1], &tmp);
            sb_printf(out, " → %s", tmp.buf);
        }
    }
    sb_free(&tmp);
}

void chip_check_text(const Project *p, int code, const char *id, int arg,
                     StrBuf *out)
{
    char key[64];
    const char *name;
    const DataItem *d;
    const Routine *r;

    (void)arg;
    snprintf(key, sizeof(key), "chk.%d", code);
    name = id;
    if (id != NULL) {
        if ((d = project_find_data(p, id)) != NULL) name = d->name;
        else if ((r = project_find_routine(p, id)) != NULL) name = r->name;
    }
    if (code == CHK_MISSING_OPERAND || code == CHK_BAD_OPERAND_KIND || code == CHK_BAD_ARG)
        sb_printf(out, tr(key), arg + 1);
    else if (code == CHK_ARG_COUNT)
        sb_printf(out, tr(key), arg);
    else if (code == CHK_NO_RETURN)
        sb_puts(out, tr(key));
    else
        sb_printf(out, tr(key), name ? name : "");
}

void diag_text(const Project *p, const Diag *d, StrBuf *out)
{
    char key[32];
    const char *a;
    const Routine *r;
    int op;

    if (d->routine_id != NULL) {
        r = project_find_routine(p, d->routine_id);
        if (d->line >= 0)
            sb_printf(out, tr("diag.where_line"), r ? r->name : d->routine_id, d->line + 1);
        else
            sb_printf(out, tr("diag.where"), r ? r->name : d->routine_id);
        sb_putc(out, ' ');
    }
    if (d->code == DG_CHECK) {
        chip_check_text(p, d->sub, d->arg, d->opr, out);
        return;
    }
    a = d->arg ? d->arg : "";
    if (d->code == DG_NOT_YET || d->code == DG_NOT_IN_APP) {
        op = op_from_keyword(a);
        if (op >= 0) a = op_display_name(op);
    }
    snprintf(key, sizeof(key), "diag.%d", d->code);
    sb_printf(out, tr(key), a);
}

const char *op_css_class(int op)
{
    switch (op) {
    case OP_COMMENT: return "chip-comment";
    case OP_LABEL:   return "chip-label";
    case OP_CMP: case OP_JCC: case OP_JMP: case OP_RET:
        return "chip-flow";
    case OP_CALL: case OP_CALL_ROUTINE: case OP_CALL_EXTERN: case OP_SYSCALL:
        return "chip-call";
    default:
        break;
    }
    if (op_info((OpCode)op) != NULL && (op_info((OpCode)op)->flags & OPF_OS_DEV))
        return "chip-os";
    return "chip-normal";
}
