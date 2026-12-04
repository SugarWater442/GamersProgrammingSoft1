/*
 * project.c -- プロジェクト (編集データ) のモデル
 *
 * エラーメッセージは今のところ英語で返す。
 * (画面に出すときに翻訳の仕組みへ通す予定: 段階 3)
 *
 * ゲーマー式普通のプログラミングソフト1号 (Gamer's Programming Soft 1)
 * MIT License
 */
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include "util.h"
#include "ident.h"
#include "project.h"

/* ================================================================
 * 名前用の文字列
 * ================================================================ */

static int find_keyword(const char *const *table, int n, const char *kw)
{
    int i;

    if (kw == NULL) return -1;
    for (i = 0; i < n; i++) {
        if (strcmp(table[i], kw) == 0) return i;
    }
    return -1;
}

static const char *const scope_names[] = { "global", "file", "routine" };
static const char *const kind_names[]  = { "var", "const", "string", "bytes" };
static const char *const role_names[]  = { "local", "param", "return" };
static const char *const conv_names[]  = { "unknown", "none", "sysv", "syscall", "original" };
static const char *const mode_names[]  = { "app", "os" };
static const char *const target_names[] = { "x86_64", "arm64" };

#define NELEM(a) ((int)(sizeof(a) / sizeof((a)[0])))

const char *scope_keyword(int v)
{ return (v >= 0 && v < NELEM(scope_names)) ? scope_names[v] : "?"; }
int scope_from_keyword(const char *kw)
{ return find_keyword(scope_names, NELEM(scope_names), kw); }

const char *data_kind_keyword(int v)
{ return (v >= 0 && v < NELEM(kind_names)) ? kind_names[v] : "?"; }
int data_kind_from_keyword(const char *kw)
{ return find_keyword(kind_names, NELEM(kind_names), kw); }

const char *role_keyword(int v)
{ return (v >= 0 && v < NELEM(role_names)) ? role_names[v] : "?"; }
int role_from_keyword(const char *kw)
{ return find_keyword(role_names, NELEM(role_names), kw); }

const char *conv_keyword(int v)
{ return (v >= 0 && v < NELEM(conv_names)) ? conv_names[v] : "?"; }
int conv_from_keyword(const char *kw)
{ return find_keyword(conv_names, NELEM(conv_names), kw); }

const char *mode_keyword(int v)
{ return (v >= 0 && v < NELEM(mode_names)) ? mode_names[v] : "?"; }
int mode_from_keyword(const char *kw)
{ return find_keyword(mode_names, NELEM(mode_names), kw); }

const char *target_keyword(int v)
{ return (v >= 0 && v < NELEM(target_names)) ? target_names[v] : "?"; }
int target_from_keyword(const char *kw)
{ return find_keyword(target_names, NELEM(target_names), kw); }

/* ================================================================
 * 作成・破棄
 * ================================================================ */

Project *project_new(const char *name, int mode, int target)
{
    Project *p;

    p = (Project *)xcalloc(1, sizeof(Project));
    p->name = xstrdup(name);
    p->mode = mode;
    p->target = target;
    p->next_id = xstrdup(IDENT_FIRST);
    return p;
}

static void free_members(Member *m, int n)
{
    int i;

    for (i = 0; i < n; i++) {
        free(m[i].name);
        typeref_free(&m[i].type);
    }
    free(m);
}

static void module_free(Module *m)
{
    free(m->id);
    free(m->name);
    free(m);
}

static void struct_free(StructDef *s)
{
    free(s->id);
    free(s->name);
    free(s->module_id);
    free_members(s->members, s->nmembers);
    free(s);
}

static void data_free(DataItem *d)
{
    free(d->id);
    free(d->name);
    free(d->module_id);
    free(d->routine_id);
    typeref_free(&d->type);
    free(d->init);
    free(d);
}

static void routine_free(Routine *r)
{
    int i;

    free(r->id);
    free(r->name);
    free(r->module_id);
    free(r->uses);
    for (i = 0; i < r->nchips; i++) chip_free(&r->chips[i]);
    free(r->chips);
    free(r);
}

static void extern_free(ExtRoutine *e)
{
    free(e->id);
    free(e->name);
    free(e->module_id);
    free(e->symbol);
    free(e->library);
    free_members(e->params, e->nparams);
    typeref_free(&e->ret);
    free(e);
}

void project_free(Project *p)
{
    int i;

    if (p == NULL) return;
    for (i = 0; i < p->nmodules; i++)  module_free(p->modules[i]);
    for (i = 0; i < p->nstructs; i++)  struct_free(p->structs[i]);
    for (i = 0; i < p->ndata; i++)     data_free(p->data[i]);
    for (i = 0; i < p->nroutines; i++) routine_free(p->routines[i]);
    for (i = 0; i < p->nexterns; i++)  extern_free(p->externs[i]);
    free(p->modules);
    free(p->structs);
    free(p->data);
    free(p->routines);
    free(p->externs);
    free(p->name);
    free(p->next_id);
    free(p);
}

char *project_alloc_id(Project *p)
{
    char *id;

    id = p->next_id;
    p->next_id = ident_next(id);
    p->dirty = 1;
    return id;   /* 古いカウンタの文字列をそのまま渡す */
}

/* ================================================================
 * 追加
 * ================================================================ */

/* ポインタ配列の末尾に追加する */
static void ptr_push(void ***arr, int *n, int *cap, void *item)
{
    array_reserve((void **)arr, cap, *n + 1, sizeof(void *));
    (*arr)[(*n)++] = item;
}

Module *project_add_module(Project *p, const char *name)
{
    Module *m;

    m = (Module *)xcalloc(1, sizeof(Module));
    m->id = project_alloc_id(p);
    m->name = xstrdup(name);
    ptr_push((void ***)&p->modules, &p->nmodules, &p->cap_modules, m);
    return m;
}

StructDef *project_add_struct(Project *p, const char *name,
                              const char *module_id, int scope)
{
    StructDef *s;

    if (project_find_module(p, module_id) == NULL) return NULL;
    if (scope != SCOPE_GLOBAL && scope != SCOPE_FILE) return NULL;
    s = (StructDef *)xcalloc(1, sizeof(StructDef));
    s->id = project_alloc_id(p);
    s->name = xstrdup(name);
    s->module_id = xstrdup(module_id);
    s->scope = scope;
    ptr_push((void ***)&p->structs, &p->nstructs, &p->cap_structs, s);
    return s;
}

DataItem *project_add_data(Project *p, const char *name,
                           const char *module_id, int scope,
                           const char *routine_id, int kind,
                           const TypeRef *type)
{
    DataItem *d;
    Routine *r;

    r = NULL;
    if (scope == SCOPE_ROUTINE) {
        r = project_find_routine(p, routine_id);
        if (r == NULL) return NULL;
        module_id = r->module_id;   /* ルーチン内データはルーチンと同じファイル */
    } else if (scope != SCOPE_GLOBAL && scope != SCOPE_FILE) {
        return NULL;
    }
    if (project_find_module(p, module_id) == NULL) return NULL;

    d = (DataItem *)xcalloc(1, sizeof(DataItem));
    d->id = project_alloc_id(p);
    d->name = xstrdup(name);
    d->module_id = xstrdup(module_id);
    d->scope = scope;
    d->routine_id = (r != NULL) ? xstrdup(r->id) : NULL;
    d->role = DROLE_LOCAL;
    d->kind = kind;
    typeref_init(&d->type);
    if (type != NULL) typeref_copy(&d->type, type);
    d->init = NULL;
    ptr_push((void ***)&p->data, &p->ndata, &p->cap_data, d);
    return d;
}

Routine *project_add_routine(Project *p, const char *name,
                             const char *module_id, int scope, int conv)
{
    Routine *r;

    if (project_find_module(p, module_id) == NULL) return NULL;
    if (scope != SCOPE_GLOBAL && scope != SCOPE_FILE) return NULL;
    r = (Routine *)xcalloc(1, sizeof(Routine));
    r->id = project_alloc_id(p);
    r->name = xstrdup(name);
    r->module_id = xstrdup(module_id);
    r->scope = scope;
    r->conv = conv;
    ptr_push((void ***)&p->routines, &p->nroutines, &p->cap_routines, r);
    return r;
}

ExtRoutine *project_add_extern(Project *p, const char *name,
                               const char *module_id, const char *symbol,
                               const char *library, int conv)
{
    ExtRoutine *e;

    if (project_find_module(p, module_id) == NULL) return NULL;
    e = (ExtRoutine *)xcalloc(1, sizeof(ExtRoutine));
    e->id = project_alloc_id(p);
    e->name = xstrdup(name);
    e->module_id = xstrdup(module_id);
    e->symbol = xstrdup(symbol);
    e->library = xstrdup(library);
    e->conv = conv;
    typeref_init(&e->ret);
    ptr_push((void ***)&p->externs, &p->nexterns, &p->cap_externs, e);
    return e;
}

static void member_push(Member **arr, int *n, int *cap,
                        const char *name, const TypeRef *type)
{
    Member *m;

    array_reserve((void **)arr, cap, *n + 1, sizeof(Member));
    m = &(*arr)[(*n)++];
    m->name = xstrdup(name);
    typeref_init(&m->type);
    typeref_copy(&m->type, type);
}

void struct_add_member(StructDef *s, const char *name, const TypeRef *type)
{
    member_push(&s->members, &s->nmembers, &s->cap, name, type);
}

void extern_add_param(ExtRoutine *e, const char *name, const TypeRef *type)
{
    member_push(&e->params, &e->nparams, &e->pcap, name, type);
}

void routine_append_chip(Routine *r, Chip *chip)
{
    array_reserve((void **)&r->chips, &r->cap, r->nchips + 1, sizeof(Chip));
    r->chips[r->nchips++] = *chip;   /* 中身を移す */
    chip_init(chip, chip->op);       /* 呼び出し側のチップは空にする */
}

const char *routine_append_label(Project *p, Routine *r)
{
    Chip c;
    char *id;

    chip_init(&c, OP_LABEL);
    id = project_alloc_id(p);
    c.opr[0].kind = OPK_LABEL;
    c.opr[0].ref = id;
    routine_append_chip(r, &c);
    return r->chips[r->nchips - 1].opr[0].ref;
}

/* ================================================================
 * 検索
 * ================================================================ */

#define FIND_BY_ID(arr, n, id) \
    do { int i_; if ((id) == NULL) return NULL; \
         for (i_ = 0; i_ < (n); i_++) \
             if (strcmp((arr)[i_]->id, (id)) == 0) return (arr)[i_]; \
         return NULL; } while (0)

Module *project_find_module(const Project *p, const char *id)
{ FIND_BY_ID(p->modules, p->nmodules, id); }

StructDef *project_find_struct(const Project *p, const char *id)
{ FIND_BY_ID(p->structs, p->nstructs, id); }

DataItem *project_find_data(const Project *p, const char *id)
{ FIND_BY_ID(p->data, p->ndata, id); }

Routine *project_find_routine(const Project *p, const char *id)
{ FIND_BY_ID(p->routines, p->nroutines, id); }

ExtRoutine *project_find_extern(const Project *p, const char *id)
{ FIND_BY_ID(p->externs, p->nexterns, id); }

/* ラベルを持っているルーチンを探す */
static Routine *find_label_owner(const Project *p, const char *id)
{
    int i;
    int j;
    Routine *r;

    for (i = 0; i < p->nroutines; i++) {
        r = p->routines[i];
        for (j = 0; j < r->nchips; j++) {
            if (r->chips[j].op == OP_LABEL && r->chips[j].opr[0].ref != NULL
                && strcmp(r->chips[j].opr[0].ref, id) == 0) {
                return r;
            }
        }
    }
    return NULL;
}

int project_entity_kind(const Project *p, const char *id)
{
    if (id == NULL) return ENT_NONE;
    if (project_find_module(p, id))  return ENT_MODULE;
    if (project_find_struct(p, id))  return ENT_STRUCT;
    if (project_find_data(p, id))    return ENT_DATA;
    if (project_find_routine(p, id)) return ENT_ROUTINE;
    if (project_find_extern(p, id))  return ENT_EXTERN;
    if (find_label_owner(p, id))     return ENT_LABEL;
    return ENT_NONE;
}

/* ================================================================
 * 使われているかどうか (削除の前に調べる)
 * ================================================================ */

static int chips_refer(const Routine *r, const char *id)
{
    int j;
    int k;

    for (j = 0; j < r->nchips; j++) {
        if (r->chips[j].op == OP_LABEL) continue;   /* ラベル定義そのもの */
        for (k = 0; k < CHIP_MAX_OPERANDS; k++) {
            if (r->chips[j].opr[k].ref != NULL
                && strcmp(r->chips[j].opr[k].ref, id) == 0) return 1;
        }
    }
    return 0;
}

/* 識別ID id を参照しているものの名前を返す (無ければ NULL) */
static const char *find_user(const Project *p, const char *id)
{
    int i;
    int j;

    for (i = 0; i < p->nroutines; i++) {
        if (chips_refer(p->routines[i], id)) return p->routines[i]->name;
    }
    for (i = 0; i < p->ndata; i++) {
        if (p->data[i]->type.base == TY_STRUCT
            && strcmp(p->data[i]->type.struct_id, id) == 0) return p->data[i]->name;
    }
    for (i = 0; i < p->nstructs; i++) {
        for (j = 0; j < p->structs[i]->nmembers; j++) {
            const TypeRef *t = &p->structs[i]->members[j].type;
            if (t->base == TY_STRUCT && strcmp(t->struct_id, id) == 0)
                return p->structs[i]->name;
        }
    }
    for (i = 0; i < p->nexterns; i++) {
        const ExtRoutine *e = p->externs[i];
        for (j = 0; j < e->nparams; j++) {
            if (e->params[j].type.base == TY_STRUCT
                && strcmp(e->params[j].type.struct_id, id) == 0) return e->name;
        }
        if (e->has_ret && e->ret.base == TY_STRUCT
            && strcmp(e->ret.struct_id, id) == 0) return e->name;
    }
    return NULL;
}

/* ポインタ配列から index 番目を取り除く (順番は保つ) */
static void ptr_remove_at(void **arr, int *n, int index)
{
    int i;

    for (i = index; i < *n - 1; i++) arr[i] = arr[i + 1];
    (*n)--;
}

static int index_of(void **arr, int n, const char *id, size_t id_offset)
{
    int i;
    char *item_id;

    for (i = 0; i < n; i++) {
        item_id = *(char **)((char *)arr[i] + id_offset);
        if (strcmp(item_id, id) == 0) return i;
    }
    return -1;
}

/* ================================================================
 * 削除
 * 削除しても識別ID のカウンタは戻さないので、同じ ID が再び使われることはない。
 * ================================================================ */

int project_remove_data(Project *p, const char *id, char *err, int errsize)
{
    int i;
    const char *user;

    i = index_of((void **)p->data, p->ndata, id, offsetof(DataItem, id));
    if (i < 0) {
        set_err(err, errsize, "data %s not found", id);
        return -1;
    }
    user = find_user(p, id);
    if (user != NULL) {
        set_err(err, errsize, "data %s is used by \"%s\"", id, user);
        return -1;
    }
    data_free(p->data[i]);
    ptr_remove_at((void **)p->data, &p->ndata, i);
    p->dirty = 1;
    return 0;
}

int project_remove_routine(Project *p, const char *id, char *err, int errsize)
{
    int i;
    int k;
    Routine *r;

    i = index_of((void **)p->routines, p->nroutines, id, offsetof(Routine, id));
    if (i < 0) {
        set_err(err, errsize, "routine %s not found", id);
        return -1;
    }
    r = p->routines[i];

    /* 他のルーチンから呼ばれていないか */
    for (k = 0; k < p->nroutines; k++) {
        if (p->routines[k] != r && chips_refer(p->routines[k], id)) {
            set_err(err, errsize, "routine %s is used by \"%s\"",
                    id, p->routines[k]->name);
            return -1;
        }
    }
    /* このルーチンのローカルデータが他から使われていないか */
    for (k = 0; k < p->ndata; k++) {
        DataItem *d = p->data[k];
        if (d->scope == SCOPE_ROUTINE && strcmp(d->routine_id, id) == 0) {
            int m;
            for (m = 0; m < p->nroutines; m++) {
                if (p->routines[m] != r && chips_refer(p->routines[m], d->id)) {
                    set_err(err, errsize, "local data %s is used by \"%s\"",
                            d->id, p->routines[m]->name);
                    return -1;
                }
            }
        }
    }
    /* ローカルデータも一緒に消す */
    k = 0;
    while (k < p->ndata) {
        DataItem *d = p->data[k];
        if (d->scope == SCOPE_ROUTINE && strcmp(d->routine_id, id) == 0) {
            data_free(d);
            ptr_remove_at((void **)p->data, &p->ndata, k);
        } else {
            k++;
        }
    }
    routine_free(r);
    ptr_remove_at((void **)p->routines, &p->nroutines, i);
    p->dirty = 1;
    return 0;
}

int project_remove_struct(Project *p, const char *id, char *err, int errsize)
{
    int i;
    const char *user;

    i = index_of((void **)p->structs, p->nstructs, id, offsetof(StructDef, id));
    if (i < 0) {
        set_err(err, errsize, "struct %s not found", id);
        return -1;
    }
    user = find_user(p, id);
    if (user != NULL) {
        set_err(err, errsize, "struct %s is used by \"%s\"", id, user);
        return -1;
    }
    struct_free(p->structs[i]);
    ptr_remove_at((void **)p->structs, &p->nstructs, i);
    p->dirty = 1;
    return 0;
}

int project_remove_extern(Project *p, const char *id, char *err, int errsize)
{
    int i;
    const char *user;

    i = index_of((void **)p->externs, p->nexterns, id, offsetof(ExtRoutine, id));
    if (i < 0) {
        set_err(err, errsize, "extern %s not found", id);
        return -1;
    }
    user = find_user(p, id);
    if (user != NULL) {
        set_err(err, errsize, "extern %s is used by \"%s\"", id, user);
        return -1;
    }
    extern_free(p->externs[i]);
    ptr_remove_at((void **)p->externs, &p->nexterns, i);
    p->dirty = 1;
    return 0;
}

int project_remove_module(Project *p, const char *id, char *err, int errsize)
{
    int i;
    int k;

    i = index_of((void **)p->modules, p->nmodules, id, offsetof(Module, id));
    if (i < 0) {
        set_err(err, errsize, "file %s not found", id);
        return -1;
    }
    for (k = 0; k < p->nstructs; k++)
        if (strcmp(p->structs[k]->module_id, id) == 0) goto not_empty;
    for (k = 0; k < p->ndata; k++)
        if (strcmp(p->data[k]->module_id, id) == 0) goto not_empty;
    for (k = 0; k < p->nroutines; k++)
        if (strcmp(p->routines[k]->module_id, id) == 0) goto not_empty;
    for (k = 0; k < p->nexterns; k++)
        if (strcmp(p->externs[k]->module_id, id) == 0) goto not_empty;

    module_free(p->modules[i]);
    ptr_remove_at((void **)p->modules, &p->nmodules, i);
    p->dirty = 1;
    return 0;

not_empty:
    set_err(err, errsize, "file %s is not empty", id);
    return -1;
}

int project_move_to_module(Project *p, const char *id, const char *module_id,
                           char *err, int errsize)
{
    StructDef *s;
    DataItem *d;
    Routine *r;
    ExtRoutine *e;
    int k;

    if (project_find_module(p, module_id) == NULL) {
        set_err(err, errsize, "file %s not found", module_id);
        return -1;
    }
    if ((s = project_find_struct(p, id)) != NULL) {
        str_replace(&s->module_id, module_id);
    } else if ((d = project_find_data(p, id)) != NULL) {
        if (d->scope == SCOPE_ROUTINE) {
            set_err(err, errsize, "local data follows its routine");
            return -1;
        }
        str_replace(&d->module_id, module_id);
    } else if ((r = project_find_routine(p, id)) != NULL) {
        str_replace(&r->module_id, module_id);
        /* ローカルデータもついていく */
        for (k = 0; k < p->ndata; k++) {
            d = p->data[k];
            if (d->scope == SCOPE_ROUTINE && strcmp(d->routine_id, id) == 0)
                str_replace(&d->module_id, module_id);
        }
    } else if ((e = project_find_extern(p, id)) != NULL) {
        str_replace(&e->module_id, module_id);
    } else {
        set_err(err, errsize, "%s cannot be moved", id);
        return -1;
    }
    p->dirty = 1;
    return 0;
}

/* ================================================================
 * 型の大きさ
 * ================================================================ */

static int layout_rec(const Project *p, const TypeRef *t, long *size,
                      long *align, int depth, char *err, int errsize);

/* 構造体の大きさ。メンバのオフセットが必要なら offsets に書く */
static int struct_layout(const Project *p, const StructDef *s, long *size,
                         long *align, long *offsets, int depth,
                         char *err, int errsize)
{
    long off;
    long maxal;
    long ms;
    long ma;
    int i;

    off = 0;
    maxal = 1;
    for (i = 0; i < s->nmembers; i++) {
        if (layout_rec(p, &s->members[i].type, &ms, &ma, depth + 1,
                       err, errsize) != 0) return -1;
        if (off % ma != 0) off += ma - off % ma;
        if (offsets != NULL) offsets[i] = off;
        off += ms;
        if (ma > maxal) maxal = ma;
    }
    if (off % maxal != 0) off += maxal - off % maxal;
    *size = off;
    *align = maxal;
    return 0;
}

static int layout_rec(const Project *p, const TypeRef *t, long *size,
                      long *align, int depth, char *err, int errsize)
{
    const StructDef *s;
    long es;
    long ea;

    if (depth > p->nstructs + 1) {
        set_err(err, errsize, "struct contains itself");
        return -1;
    }
    if (t->base == TY_STRUCT) {
        s = project_find_struct(p, t->struct_id);
        if (s == NULL) {
            set_err(err, errsize, "struct %s not found",
                    t->struct_id ? t->struct_id : "(null)");
            return -1;
        }
        if (struct_layout(p, s, &es, &ea, NULL, depth, err, errsize) != 0)
            return -1;
    } else {
        es = t->bits / 8;
        ea = es;
    }
    *size = es * typeref_element_count(t);
    *align = ea;
    return 0;
}

int project_type_layout(const Project *p, const TypeRef *t,
                        long *size, long *align, char *err, int errsize)
{
    return layout_rec(p, t, size, align, 0, err, errsize);
}

int project_member_offset(const Project *p, const StructDef *s, int index,
                          long *offset, char *err, int errsize)
{
    long *offs;
    long sz;
    long al;
    int rc;

    if (index < 0 || index >= s->nmembers) {
        set_err(err, errsize, "member index out of range");
        return -1;
    }
    offs = (long *)xmalloc(sizeof(long) * (size_t)s->nmembers);
    rc = struct_layout(p, s, &sz, &al, offs, 0, err, errsize);
    if (rc == 0) *offset = offs[index];
    free(offs);
    return rc;
}

/* ================================================================
 * 検証
 * ================================================================ */

/* module_id のファイルから struct_id の構造体が見えるか */
static int struct_visible(const Project *p, const char *struct_id,
                          const char *module_id)
{
    const StructDef *s;

    s = project_find_struct(p, struct_id);
    if (s == NULL) return 0;
    if (s->scope == SCOPE_GLOBAL) return 1;
    return strcmp(s->module_id, module_id) == 0;
}

static void check_name(const char *what, const char *id, const char *name,
                       StrBuf *out, int *count)
{
    if (name == NULL || name[0] == '\0') {
        sb_printf(out, "%s %s: empty name\n", what, id);
        (*count)++;
    } else if (!utf8_is_valid(name)) {
        sb_printf(out, "%s %s: name is not valid UTF-8\n", what, id);
        (*count)++;
    }
}

static void check_type(const Project *p, const char *what, const char *id,
                       const TypeRef *t, const char *module_id,
                       StrBuf *out, int *count)
{
    long sz;
    long al;
    char err[256];

    if (t->base == TY_STRUCT && !struct_visible(p, t->struct_id, module_id)) {
        sb_printf(out, "%s %s: struct %s is not visible here\n",
                  what, id, t->struct_id);
        (*count)++;
        return;
    }
    if (project_type_layout(p, t, &sz, &al, err, (int)sizeof(err)) != 0) {
        sb_printf(out, "%s %s: %s\n", what, id, err);
        (*count)++;
    }
}

/* ルーチン r の中から、識別ID id のデータが見えるか */
static int data_visible(const DataItem *d, const Routine *r)
{
    if (d->scope == SCOPE_GLOBAL) return 1;
    if (d->scope == SCOPE_FILE) return strcmp(d->module_id, r->module_id) == 0;
    return strcmp(d->routine_id, r->id) == 0;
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

static void check_chips(const Project *p, const Routine *r,
                        StrBuf *out, int *count)
{
    int j;
    int k;
    const Chip *c;
    const Operand *o;
    const DataItem *d;
    const Routine *callee;

    for (j = 0; j < r->nchips; j++) {
        c = &r->chips[j];
        if (op_info((OpCode)c->op) == NULL) {
            sb_printf(out, "routine %s line %d: unknown instruction\n", r->id, j + 1);
            (*count)++;
            continue;
        }
        if (c->op == OP_JCC && (c->cond <= COND_NONE || c->cond >= COND__COUNT)) {
            sb_printf(out, "routine %s line %d: condition missing\n", r->id, j + 1);
            (*count)++;
        }
        if (c->op == OP_LABEL) continue;
        for (k = 0; k < CHIP_MAX_OPERANDS; k++) {
            o = &c->opr[k];
            switch (o->kind) {
            case OPK_DATA:
                d = project_find_data(p, o->ref);
                if (d == NULL) {
                    sb_printf(out, "routine %s line %d: data %s not found\n",
                              r->id, j + 1, o->ref);
                    (*count)++;
                } else if (!data_visible(d, r)) {
                    sb_printf(out, "routine %s line %d: data %s is out of scope\n",
                              r->id, j + 1, o->ref);
                    (*count)++;
                }
                break;
            case OPK_LABEL:
                if (!label_in_routine(r, o->ref)) {
                    sb_printf(out, "routine %s line %d: label %s not in this routine\n",
                              r->id, j + 1, o->ref);
                    (*count)++;
                }
                break;
            case OPK_ROUTINE:
                callee = project_find_routine(p, o->ref);
                if (callee == NULL) {
                    sb_printf(out, "routine %s line %d: routine %s not found\n",
                              r->id, j + 1, o->ref);
                    (*count)++;
                } else if (callee->scope == SCOPE_FILE
                           && strcmp(callee->module_id, r->module_id) != 0) {
                    sb_printf(out, "routine %s line %d: routine %s is out of scope\n",
                              r->id, j + 1, o->ref);
                    (*count)++;
                }
                break;
            case OPK_EXTERN:
                if (project_find_extern(p, o->ref) == NULL) {
                    sb_printf(out, "routine %s line %d: extern %s not found\n",
                              r->id, j + 1, o->ref);
                    (*count)++;
                }
                break;
            default:
                break;
            }
        }
    }
}

int project_validate(const Project *p, StrBuf *out)
{
    int count;
    int i;
    int j;

    count = 0;

    for (i = 0; i < p->nmodules; i++)
        check_name("file", p->modules[i]->id, p->modules[i]->name, out, &count);

    for (i = 0; i < p->nstructs; i++) {
        StructDef *s = p->structs[i];
        check_name("struct", s->id, s->name, out, &count);
        if (project_find_module(p, s->module_id) == NULL) {
            sb_printf(out, "struct %s: file %s not found\n", s->id, s->module_id);
            count++;
        }
        for (j = 0; j < s->nmembers; j++) {
            check_name("struct member of", s->id, s->members[j].name, out, &count);
            check_type(p, "struct", s->id, &s->members[j].type, s->module_id,
                       out, &count);
        }
    }

    for (i = 0; i < p->ndata; i++) {
        DataItem *d = p->data[i];
        check_name("data", d->id, d->name, out, &count);
        if (project_find_module(p, d->module_id) == NULL) {
            sb_printf(out, "data %s: file %s not found\n", d->id, d->module_id);
            count++;
        }
        if (d->scope == SCOPE_ROUTINE
            && project_find_routine(p, d->routine_id) == NULL) {
            sb_printf(out, "data %s: routine %s not found\n", d->id,
                      d->routine_id ? d->routine_id : "(null)");
            count++;
        }
        check_type(p, "data", d->id, &d->type, d->module_id, out, &count);
    }

    for (i = 0; i < p->nroutines; i++) {
        Routine *r = p->routines[i];
        check_name("routine", r->id, r->name, out, &count);
        if (project_find_module(p, r->module_id) == NULL) {
            sb_printf(out, "routine %s: file %s not found\n", r->id, r->module_id);
            count++;
        }
        check_chips(p, r, out, &count);
    }

    for (i = 0; i < p->nexterns; i++) {
        ExtRoutine *e = p->externs[i];
        check_name("extern", e->id, e->name, out, &count);
        if (e->symbol == NULL || e->symbol[0] == '\0') {
            sb_printf(out, "extern %s: symbol missing\n", e->id);
            count++;
        }
        if (e->conv == CC_UNKNOWN) {
            /* 外部ルーチンは呼び出し規約を必ず明示する */
            sb_printf(out, "extern %s: calling convention must be set\n", e->id);
            count++;
        }
        for (j = 0; j < e->nparams; j++)
            check_type(p, "extern", e->id, &e->params[j].type, e->module_id,
                       out, &count);
    }
    return count;
}
