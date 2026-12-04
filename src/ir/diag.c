/*
 * diag.c -- ビルドのときの問題の知らせ
 *
 * ゲーマー式普通のプログラミングソフト1号 (Gamer's Programming Soft 1)
 * MIT License
 */
#include <stdlib.h>
#include <string.h>
#include "../core/util.h"
#include "../core/edit.h"
#include "diag.h"

void diag_init(DiagList *l)
{
    l->items = NULL;
    l->n = 0;
    l->cap = 0;
}

void diag_free(DiagList *l)
{
    int i;

    for (i = 0; i < l->n; i++) {
        free(l->items[i].routine_id);
        free(l->items[i].arg);
        free(l->items[i].detail);
    }
    free(l->items);
    diag_init(l);
}

void diag_add(DiagList *l, int code, const char *routine_id, int line,
              const char *arg)
{
    Diag *d;

    array_reserve((void **)&l->items, &l->cap, l->n + 1, sizeof(Diag));
    d = &l->items[l->n++];
    d->code = code;
    d->sub = 0;
    d->opr = 0;
    d->routine_id = xstrdup_or_null(routine_id);
    d->line = line;
    d->arg = xstrdup_or_null(arg);
    d->detail = NULL;
}

Diag *diag_last(DiagList *l)
{
    return (l->n > 0) ? &l->items[l->n - 1] : NULL;
}

void diag_describe(const Diag *d, StrBuf *out)
{
    const char *a = d->arg ? d->arg : "";

    if (d->routine_id != NULL) {
        if (d->line >= 0) sb_printf(out, "routine %s line %d: ", d->routine_id, d->line + 1);
        else sb_printf(out, "routine %s: ", d->routine_id);
    }
    switch (d->code) {
    case DG_CHECK: {
        ChipCheck c;
        c.code = d->sub;
        c.arg = d->opr;
        c.id = d->arg;
        chip_check_describe(&c, out);
        break;
    }
    case DG_NO_ROUTINE:    sb_puts(out, "no routine to start from"); break;
    case DG_AGGREGATE:     sb_printf(out, "array/struct data \"%s\" cannot be used directly", a); break;
    case DG_SIZE_MISMATCH: sb_printf(out, "size mismatch (%s)", a); break;
    case DG_IMM_TOO_BIG:   sb_printf(out, "number %s is too big", a); break;
    case DG_NEED_64BIT:    sb_printf(out, "\"%s\" must be 64-bit", a); break;
    case DG_WRITE_CONST:   sb_printf(out, "cannot write to constant \"%s\"", a); break;
    case DG_WRITE_IMM:     sb_puts(out, "destination is a number"); break;
    case DG_NOT_YET:       sb_printf(out, "\"%s\" is not supported yet", a); break;
    case DG_BAD_INIT:      sb_printf(out, "bad initial value of \"%s\"", a); break;
    case DG_INIT_TOO_LONG: sb_printf(out, "initial value of \"%s\" is too long", a); break;
    case DG_BAD_BYTES:     sb_printf(out, "bad bytes \"%s\"", a); break;
    case DG_NOT_IN_APP:    sb_printf(out, "\"%s\" cannot be used in application mode", a); break;
    case DG_BAD_PARAM:     sb_printf(out, "argument/return value \"%s\" cannot be an array or struct", a); break;
    case DG_NEED_CONV:     sb_printf(out, "routine \"%s\" has arguments or a return value; set its calling convention to System V", a); break;
    case DG_EXTERN_IN_OS:  sb_puts(out, "external routines can be used only for applications on an OS"); break;
    case DG_EXTERN_CONV:   sb_printf(out, "external routine \"%s\" must use the System V convention", a); break;
    case DG_BAD_USES:      sb_printf(out, "register %s cannot be listed in Uses", a); break;
    case DG_NO_SYMBOL:     sb_printf(out, "external routine \"%s\" needs a symbol and a library", a); break;
    case DG_NOT_IN_BITS:   sb_printf(out, "%s cannot be used in 16/32-bit code", a); break;
    case DG_REG_64ONLY:    sb_printf(out, "register %s exists only in 64-bit code", a); break;
    case DG_NEED_REG:      sb_printf(out, "%s: this combination needs a register in 16/32-bit code", a); break;
    case DG_BITS_IN_APP:   sb_printf(out, "routine \"%s\" must be 64-bit in application mode", a); break;
    case DG_BAD_POINTER:   sb_printf(out, "%s cannot hold an address in 16-bit code (use bx, si, di or bp)", a); break;
    case DG_FRAME_BITS:    sb_printf(out, "routine \"%s\" is 16/32-bit and cannot keep its data on the stack", a); break;
    case DG_BOOT_TOO_BIG:  sb_printf(out, "the boot sector is too large (%s bytes, 510 at most)", a); break;
    case DG_BAD_EXPORT:    sb_printf(out, "\"%s\" cannot be used as a library symbol name (no spaces)", a); break;
    case DG_DUP_EXPORT:    sb_printf(out, "two global items are both named \"%s\"", a); break;
    case DG_LIB_OPEN:      sb_printf(out, "cannot read the library %s", a); break;
    case DG_LIB_FORMAT:    sb_printf(out, "%s is not a library made by this software (or it is broken)", a); break;
    case DG_UNDEF_SYMBOL:  sb_printf(out, "symbol \"%s\" was not found in the libraries", a); break;
    case DG_DUP_SYMBOL:    sb_printf(out, "symbol \"%s\" is in more than one library", a); break;
    case DG_TOO_FAR:       sb_puts(out, "the program is too large (an address is out of reach)"); break;
    case DG_IO:            sb_printf(out, "cannot write %s", a); break;
    case DG_NEED_SAVE:     sb_puts(out, "save the project first"); break;
    case DG_BAD_REG_USE:   sb_printf(out, "register %s cannot be used here", a); break;
    default:               sb_puts(out, "?"); break;
    }
    if (d->detail != NULL) sb_printf(out, "\n%s", d->detail);
}
