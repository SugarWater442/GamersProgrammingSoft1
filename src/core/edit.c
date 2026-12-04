/*
 * edit.c -- ルーチンの行の編集、名前の検索、行ごとのチェック
 *
 * ゲーマー式普通のプログラミングソフト1号 (Gamer's Programming Soft 1)
 * MIT License
 */
#include <stdlib.h>
#include <string.h>
#include "util.h"
#include "ident.h"
#include "edit.h"

/* ================================================================
 * 行の編集
 * ================================================================ */

void routine_insert_chip(Routine *r, int gap, Chip *chip)
{
    int i;

    if (gap < 0) gap = 0;
    if (gap > r->nchips) gap = r->nchips;
    array_reserve((void **)&r->chips, &r->cap, r->nchips + 1, sizeof(Chip));
    for (i = r->nchips; i > gap; i--) r->chips[i] = r->chips[i - 1];
    r->chips[gap] = *chip;
    r->nchips++;
    chip_init(chip, chip->op);   /* 呼び出し側のチップは空にする */
}

void routine_delete_chips(Routine *r, int start, int count)
{
    int i;

    if (start < 0 || count <= 0 || start >= r->nchips) return;
    if (start + count > r->nchips) count = r->nchips - start;
    for (i = start; i < start + count; i++) chip_free(&r->chips[i]);
    for (i = start; i + count < r->nchips; i++) r->chips[i] = r->chips[i + count];
    r->nchips -= count;
}

int routine_move_chips(Routine *r, int start, int count, int gap)
{
    Chip *tmp;
    int i;
    int dest;

    if (start < 0 || count <= 0 || start + count > r->nchips) return -1;
    if (gap < 0 || gap > r->nchips) return -1;
    if (gap >= start && gap <= start + count) return -1;   /* 自分の中・すぐ前後 */

    tmp = (Chip *)xmalloc(sizeof(Chip) * (size_t)count);
    for (i = 0; i < count; i++) tmp[i] = r->chips[start + i];
    /* いったん抜く */
    for (i = start; i + count < r->nchips; i++) r->chips[i] = r->chips[i + count];
    r->nchips -= count;
    /* 抜いた分だけ行間の番号がずれる */
    dest = (gap > start) ? gap - count : gap;
    for (i = r->nchips - 1; i >= dest; i--) r->chips[i + count] = r->chips[i];
    for (i = 0; i < count; i++) r->chips[dest + i] = tmp[i];
    r->nchips += count;
    free(tmp);
    return dest;
}

Chip *routine_copy_chips(const Routine *r, int start, int count)
{
    Chip *c;
    int i;

    if (start < 0 || count <= 0 || start + count > r->nchips) return NULL;
    c = (Chip *)xmalloc(sizeof(Chip) * (size_t)count);
    for (i = 0; i < count; i++) chip_copy(&c[i], &r->chips[start + i]);
    return c;
}

void free_chip_array(Chip *chips, int count)
{
    int i;

    if (chips == NULL) return;
    for (i = 0; i < count; i++) chip_free(&chips[i]);
    free(chips);
}

void chip_make_label(Project *p, Chip *c, const char *name)
{
    chip_init(c, OP_LABEL);
    c->opr[0].kind = OPK_LABEL;
    c->opr[0].ref = project_alloc_id(p);
    if (name != NULL && name[0] != '\0') operand_set_text(&c->opr[1], OPK_TEXT, name);
}

void routine_paste_chips(Project *p, Routine *r, int gap,
                         const Chip *chips, int count)
{
    char **old_ids;
    char **new_ids;
    int nlabels;
    int i;
    int k;
    int m;
    Chip c;

    if (count <= 0) return;
    old_ids = (char **)xcalloc((size_t)count, sizeof(char *));
    new_ids = (char **)xcalloc((size_t)count, sizeof(char *));
    nlabels = 0;
    for (i = 0; i < count; i++) {
        if (chips[i].op == OP_LABEL && chips[i].opr[0].ref != NULL) {
            old_ids[nlabels] = chips[i].opr[0].ref;
            new_ids[nlabels] = project_alloc_id(p);
            nlabels++;
        }
    }
    for (i = 0; i < count; i++) {
        chip_copy(&c, &chips[i]);
        for (k = 0; k < CHIP_MAX_OPERANDS; k++) {
            if (c.opr[k].kind != OPK_LABEL || c.opr[k].ref == NULL) continue;
            for (m = 0; m < nlabels; m++) {
                if (strcmp(c.opr[k].ref, old_ids[m]) == 0) {
                    str_replace(&c.opr[k].ref, new_ids[m]);
                    break;
                }
            }
        }
        routine_insert_chip(r, gap + i, &c);
    }
    for (m = 0; m < nlabels; m++) free(new_ids[m]);
    free(old_ids);
    free(new_ids);
    p->dirty = 1;
}

const char *project_label_name(const Project *p, const char *label_id,
                               const Routine **owner)
{
    int i;
    int j;
    const Routine *r;
    const Chip *c;

    if (owner != NULL) *owner = NULL;
    if (label_id == NULL) return NULL;
    for (i = 0; i < p->nroutines; i++) {
        r = p->routines[i];
        for (j = 0; j < r->nchips; j++) {
            c = &r->chips[j];
            if (c->op == OP_LABEL && c->opr[0].ref != NULL
                && strcmp(c->opr[0].ref, label_id) == 0) {
                if (owner != NULL) *owner = r;
                if (c->opr[1].kind == OPK_TEXT && c->opr[1].text != NULL
                    && c->opr[1].text[0] != '\0') return c->opr[1].text;
                return NULL;
            }
        }
    }
    return NULL;
}

/* ================================================================
 * 名前の検索
 * ================================================================ */

static char lower_ascii(char c)
{
    return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
}

/* 英字の大文字・小文字を区別せず s が q で始まるか */
static int starts_with(const char *s, const char *q)
{
    while (*q) {
        if (lower_ascii(*s) != lower_ascii(*q)) return 0;
        s++;
        q++;
    }
    return 1;
}

static int contains(const char *s, const char *q)
{
    for (; *s; s++) {
        if (starts_with(s, q)) return 1;
    }
    return 0;
}

int name_match(const char *name, const char *query)
{
    if (query == NULL || query[0] == '\0') return 0;
    if (name == NULL) return -1;
    if (starts_with(name, query)) return 0;
    if (contains(name, query)) return 1;
    return -1;
}

typedef struct HitList {
    SearchHit *items;
    int n;
    int cap;
} HitList;

static void consider(HitList *l, const char *query, int ent, const char *id,
                     const char *name)
{
    int rank;
    SearchHit *h;

    if (query == NULL || query[0] == '\0') {
        rank = 0;
    } else if (name != NULL && starts_with(name, query)) {
        rank = 0;
    } else if (starts_with(id, query)) {
        rank = 1;
    } else if (name != NULL && contains(name, query)) {
        rank = 2;
    } else {
        return;
    }
    array_reserve((void **)&l->items, &l->cap, l->n + 1, sizeof(SearchHit));
    h = &l->items[l->n++];
    h->ent = ent;
    h->id = id;
    h->name = name;
    h->rank = rank;
}

static int cmp_hit(const void *a, const void *b)
{
    const SearchHit *x = (const SearchHit *)a;
    const SearchHit *y = (const SearchHit *)b;
    int c;

    if (x->rank != y->rank) return x->rank - y->rank;
    c = strcmp(x->name ? x->name : "", y->name ? y->name : "");
    if (c != 0) return c;
    return ident_compare(x->id, y->id);
}

int project_search(const Project *p, const char *query, int kinds,
                   const Routine *ctx, SearchHit **hits)
{
    HitList l;
    int i;
    int j;

    memset(&l, 0, sizeof(l));
    if (kinds & SK_DATA) {
        for (i = 0; i < p->ndata; i++) {
            const DataItem *d = p->data[i];
            if (ctx != NULL && !project_data_visible(d, ctx)) continue;
            consider(&l, query, ENT_DATA, d->id, d->name);
        }
    }
    if (kinds & SK_ROUTINE) {
        for (i = 0; i < p->nroutines; i++) {
            const Routine *r = p->routines[i];
            if (ctx != NULL && !project_routine_visible(r, ctx)) continue;
            consider(&l, query, ENT_ROUTINE, r->id, r->name);
        }
    }
    if (kinds & SK_EXTERN) {
        for (i = 0; i < p->nexterns; i++)
            consider(&l, query, ENT_EXTERN, p->externs[i]->id, p->externs[i]->name);
    }
    if (kinds & SK_STRUCT) {
        for (i = 0; i < p->nstructs; i++)
            consider(&l, query, ENT_STRUCT, p->structs[i]->id, p->structs[i]->name);
    }
    if (kinds & SK_MODULE) {
        for (i = 0; i < p->nmodules; i++)
            consider(&l, query, ENT_MODULE, p->modules[i]->id, p->modules[i]->name);
    }
    if (kinds & SK_LABEL) {
        for (i = 0; i < p->nroutines; i++) {
            const Routine *r = p->routines[i];
            if (ctx != NULL && r != ctx) continue;
            for (j = 0; j < r->nchips; j++) {
                const Chip *c = &r->chips[j];
                if (c->op != OP_LABEL || c->opr[0].ref == NULL) continue;
                consider(&l, query, ENT_LABEL, c->opr[0].ref,
                         c->opr[1].kind == OPK_TEXT ? c->opr[1].text : NULL);
            }
        }
    }
    if (l.n > 1) qsort(l.items, (size_t)l.n, sizeof(SearchHit), cmp_hit);
    *hits = l.items;
    return l.n;
}

/* ================================================================
 * 行ごとのチェック
 * ================================================================ */

int project_data_visible(const DataItem *d, const Routine *r)
{
    if (d->scope == SCOPE_GLOBAL) return 1;
    if (d->scope == SCOPE_FILE) return strcmp(d->module_id, r->module_id) == 0;
    return d->routine_id != NULL && strcmp(d->routine_id, r->id) == 0;
}

int project_routine_visible(const Routine *callee, const Routine *r)
{
    if (callee->scope == SCOPE_GLOBAL) return 1;
    return strcmp(callee->module_id, r->module_id) == 0;
}

static int label_in_routine(const Routine *r, const char *id)
{
    int j;

    for (j = 0; j < r->nchips; j++) {
        if (r->chips[j].op == OP_LABEL && r->chips[j].opr[0].ref != NULL
            && strcmp(r->chips[j].opr[0].ref, id) == 0) return 1;
    }
    return 0;
}

static void set_chk(ChipCheck *out, int code, int arg, const char *id)
{
    out->code = code;
    out->arg = arg;
    out->id = id;
}

/* オペランド 1 つのチェック (データ・ルーチンなどが見えるか)。問題なしなら 0 */
static int check_ref(const Project *p, const Routine *r, const Operand *o, int k,
                     ChipCheck *out)
{
    const DataItem *d;
    const Routine *callee;

    switch (o->kind) {
    case OPK_DATA:
        d = project_find_data(p, o->ref);
        if (d == NULL) { set_chk(out, CHK_DATA_NOT_FOUND, k, o->ref); return -1; }
        if (!project_data_visible(d, r)) {
            set_chk(out, CHK_DATA_OUT_OF_SCOPE, k, o->ref);
            return -1;
        }
        break;
    case OPK_LABEL:
        if (!label_in_routine(r, o->ref)) {
            set_chk(out, CHK_LABEL_NOT_HERE, k, o->ref);
            return -1;
        }
        break;
    case OPK_ROUTINE:
        callee = project_find_routine(p, o->ref);
        if (callee == NULL) {
            set_chk(out, CHK_ROUTINE_NOT_FOUND, k, o->ref);
            return -1;
        }
        if (!project_routine_visible(callee, r)) {
            set_chk(out, CHK_ROUTINE_OUT_OF_SCOPE, k, o->ref);
            return -1;
        }
        break;
    case OPK_EXTERN:
        if (project_find_extern(p, o->ref) == NULL) {
            set_chk(out, CHK_EXTERN_NOT_FOUND, k, o->ref);
            return -1;
        }
        break;
    case OPK_REG:
        if (p->target == TARGET_X86_64 && !is_x86_64_register(o->text)) {
            set_chk(out, CHK_BAD_REGISTER, k, o->text);
            return -1;
        }
        break;
    default:
        break;
    }
    return 0;
}

/* 呼び出しのチップ: 戻り値の受け取り先と引数 */
static void check_call(const Project *p, const Routine *r, const Chip *c, ChipCheck *out)
{
    const Routine *callee = NULL;
    const ExtRoutine *ext = NULL;
    int k;
    int want;
    int variadic;
    int has_ret;
    const int src = OPK_BIT(OPK_DATA) | OPK_BIT(OPK_IMM) | OPK_BIT(OPK_REG);
    const int dst = OPK_BIT(OPK_DATA) | OPK_BIT(OPK_REG);

    if (c->opr[1].kind != OPK_NONE) {
        if (!(dst & OPK_BIT(c->opr[1].kind))) {
            set_chk(out, CHK_BAD_OPERAND_KIND, 1, NULL);
            return;
        }
        if (check_ref(p, r, &c->opr[1], 1, out) != 0) return;
    }
    for (k = 0; k < c->nargs; k++) {
        if (!(src & OPK_BIT(c->args[k].kind))) {
            set_chk(out, CHK_BAD_ARG, k, NULL);
            return;
        }
        if (check_ref(p, r, &c->args[k], k, out) != 0) return;
    }
    if (c->op == OP_CALL_ROUTINE) {
        callee = project_find_routine(p, c->opr[0].ref);
        if (callee == NULL) return;
        want = routine_takes_args(callee) ? routine_params(p, callee, NULL, 0) : 0;
        variadic = 0;
        has_ret = routine_takes_args(callee) && routine_return(p, callee) != NULL;
    } else {
        ext = project_find_extern(p, c->opr[0].ref);
        if (ext == NULL) return;
        want = ext->nparams;
        variadic = ext->variadic;
        has_ret = ext->has_ret;
    }
    if (variadic ? c->nargs < want : c->nargs != want) {
        set_chk(out, CHK_ARG_COUNT, want, NULL);
        return;
    }
    if (c->opr[1].kind != OPK_NONE && !has_ret) {
        set_chk(out, CHK_NO_RETURN, 1, NULL);
        return;
    }
}

void project_check_chip(const Project *p, const Routine *r, int index,
                        ChipCheck *out)
{
    const Chip *c;
    const OpInfo *info;
    const Operand *o;
    int k;

    set_chk(out, CHK_OK, 0, NULL);
    c = &r->chips[index];
    info = op_info((OpCode)c->op);
    if (info == NULL) {
        set_chk(out, CHK_UNKNOWN_OP, 0, NULL);
        return;
    }
    if (c->op == OP_LABEL) return;
    if (c->op == OP_JCC && (c->cond <= COND_NONE || c->cond >= COND__COUNT)) {
        set_chk(out, CHK_NO_COND, 0, NULL);
        return;
    }
    for (k = 0; k < info->noperands; k++) {
        o = &c->opr[k];
        if (o->kind == OPK_NONE) {
            set_chk(out, CHK_MISSING_OPERAND, k, NULL);
            return;
        }
        if (!(info->kinds[k] & OPK_BIT(o->kind))) {
            set_chk(out, CHK_BAD_OPERAND_KIND, k, NULL);
            return;
        }
        if (check_ref(p, r, o, k, out) != 0) return;
    }
    if (info->flags & OPF_CALL) check_call(p, r, c, out);
}

void chip_check_describe(const ChipCheck *c, StrBuf *out)
{
    const char *id = c->id ? c->id : "";

    switch (c->code) {
    case CHK_OK:                   sb_puts(out, "ok"); break;
    case CHK_UNKNOWN_OP:           sb_puts(out, "unknown instruction"); break;
    case CHK_MISSING_OPERAND:      sb_printf(out, "operand %d missing", c->arg + 1); break;
    case CHK_BAD_OPERAND_KIND:     sb_printf(out, "operand %d has a wrong kind", c->arg + 1); break;
    case CHK_NO_COND:              sb_puts(out, "condition missing"); break;
    case CHK_DATA_NOT_FOUND:       sb_printf(out, "data %s not found", id); break;
    case CHK_DATA_OUT_OF_SCOPE:    sb_printf(out, "data %s is out of scope", id); break;
    case CHK_LABEL_NOT_HERE:       sb_printf(out, "label %s not in this routine", id); break;
    case CHK_ROUTINE_NOT_FOUND:    sb_printf(out, "routine %s not found", id); break;
    case CHK_ROUTINE_OUT_OF_SCOPE: sb_printf(out, "routine %s is out of scope", id); break;
    case CHK_EXTERN_NOT_FOUND:     sb_printf(out, "extern %s not found", id); break;
    case CHK_BAD_REGISTER:         sb_printf(out, "unknown register %s", id); break;
    case CHK_ARG_COUNT:            sb_printf(out, "needs %d argument(s)", c->arg); break;
    case CHK_NO_RETURN:            sb_puts(out, "it returns no value"); break;
    case CHK_BAD_ARG:              sb_printf(out, "argument %d has a wrong kind", c->arg + 1); break;
    default:                       sb_puts(out, "?"); break;
    }
}
