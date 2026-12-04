/*
 * types.c -- データの型
 *
 * ゲーマー式普通のプログラミングソフト1号 (Gamer's Programming Soft 1)
 * MIT License
 */
#include <stdlib.h>
#include <string.h>
#include "util.h"
#include "ident.h"
#include "types.h"

void typeref_init(TypeRef *t)
{
    t->base = TY_PRIM;
    t->bits = 32;
    t->is_signed = 1;
    t->struct_id = NULL;
    t->ndims = 0;
    t->dims = NULL;
}

void typeref_free(TypeRef *t)
{
    free(t->struct_id);
    free(t->dims);
    t->struct_id = NULL;
    t->dims = NULL;
    t->ndims = 0;
}

void typeref_copy(TypeRef *dst, const TypeRef *src)
{
    typeref_free(dst);
    dst->base = src->base;
    dst->bits = src->bits;
    dst->is_signed = src->is_signed;
    dst->struct_id = xstrdup_or_null(src->struct_id);
    dst->ndims = 0;
    dst->dims = NULL;
    typeref_set_dims(dst, src->ndims, src->dims);
}

void typeref_set_prim(TypeRef *t, int bits, int is_signed)
{
    free(t->struct_id);
    t->struct_id = NULL;
    t->base = TY_PRIM;
    t->bits = bits;
    t->is_signed = is_signed ? 1 : 0;
}

void typeref_set_struct(TypeRef *t, const char *struct_id)
{
    str_replace(&t->struct_id, struct_id);
    t->base = TY_STRUCT;
    t->bits = 0;
    t->is_signed = 0;
}

void typeref_set_dims(TypeRef *t, int ndims, const long *dims)
{
    int i;

    free(t->dims);
    t->dims = NULL;
    t->ndims = 0;
    if (ndims <= 0) return;
    t->dims = (long *)xmalloc(sizeof(long) * (size_t)ndims);
    for (i = 0; i < ndims; i++) t->dims[i] = dims[i];
    t->ndims = ndims;
}

long typeref_element_count(const TypeRef *t)
{
    long n;
    int i;

    n = 1;
    for (i = 0; i < t->ndims; i++) n *= t->dims[i];
    return n;
}

void typeref_base_to_string(const TypeRef *t, StrBuf *out)
{
    if (t->base == TY_STRUCT) {
        sb_printf(out, "struct:%s", t->struct_id ? t->struct_id : "");
    } else {
        sb_printf(out, "%c%d", t->is_signed ? 's' : 'u', t->bits);
    }
}

void typeref_dims_to_string(const TypeRef *t, StrBuf *out)
{
    int i;

    for (i = 0; i < t->ndims; i++) {
        if (i > 0) sb_putc(out, ',');
        sb_printf(out, "%ld", t->dims[i]);
    }
}

static int valid_bits(int b)
{
    return b == 8 || b == 16 || b == 32 || b == 64;
}

int typeref_parse(TypeRef *t, const char *base, const char *dims)
{
    const char *p;
    char *end;
    long v;
    long *tmp;
    int n;
    int cap;

    /* 土台 */
    if (base == NULL) return -1;
    if (strncmp(base, "struct:", 7) == 0) {
        if (!ident_is_valid(base + 7)) return -1;
        typeref_set_struct(t, base + 7);
    } else if (base[0] == 's' || base[0] == 'u') {
        v = strtol(base + 1, &end, 10);
        if (*end != '\0' || !valid_bits((int)v)) return -1;
        typeref_set_prim(t, (int)v, base[0] == 's');
    } else {
        return -1;
    }

    /* 次元 */
    typeref_set_dims(t, 0, NULL);
    if (dims == NULL || dims[0] == '\0') return 0;

    tmp = NULL;
    n = 0;
    cap = 0;
    p = dims;
    for (;;) {
        v = strtol(p, &end, 10);
        if (end == p || v <= 0) {
            free(tmp);
            return -1;
        }
        array_reserve((void **)&tmp, &cap, n + 1, sizeof(long));
        tmp[n++] = v;
        if (*end == '\0') break;
        if (*end != ',') {
            free(tmp);
            return -1;
        }
        p = end + 1;
    }
    typeref_set_dims(t, n, tmp);
    free(tmp);
    return 0;
}
