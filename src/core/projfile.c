/*
 * projfile.c -- プロジェクトファイルの保存と読み込み
 *
 * ゲーマー式普通のプログラミングソフト1号 (Gamer's Programming Soft 1)
 * MIT License
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "util.h"
#include "ident.h"
#include "projfile.h"

/* ================================================================
 * 書き出し
 * ================================================================ */

static void put_quoted(StrBuf *out, const char *s)
{
    sb_putc(out, '"');
    for (; *s; s++) {
        switch (*s) {
        case '"':  sb_puts(out, "\\\""); break;
        case '\\': sb_puts(out, "\\\\"); break;
        case '\n': sb_puts(out, "\\n");  break;
        case '\t': sb_puts(out, "\\t");  break;
        case '\r': sb_puts(out, "\\r");  break;
        default:   sb_putc(out, *s);     break;
        }
    }
    sb_putc(out, '"');
}

static void kv_str(StrBuf *out, const char *key, const char *val)
{
    sb_printf(out, " %s=", key);
    put_quoted(out, val ? val : "");
}

static void kv_bare(StrBuf *out, const char *key, const char *val)
{
    sb_printf(out, " %s=%s", key, val);
}

static void kv_type(StrBuf *out, const char *tkey, const char *dkey,
                    const TypeRef *t)
{
    StrBuf tmp;

    sb_init(&tmp);
    typeref_base_to_string(t, &tmp);
    kv_bare(out, tkey, tmp.buf);
    if (t->ndims > 0) {
        sb_clear(&tmp);
        typeref_dims_to_string(t, &tmp);
        kv_bare(out, dkey, tmp.buf);
    }
    sb_free(&tmp);
}

static void put_operand(StrBuf *out, const char *key, const Operand *o)
{
    StrBuf v;

    if (o->kind == OPK_NONE) return;
    sb_init(&v);
    switch (o->kind) {
    case OPK_DATA:    sb_printf(&v, "data:%s", o->ref); break;
    case OPK_LABEL:   sb_printf(&v, "label:%s", o->ref); break;
    case OPK_ROUTINE: sb_printf(&v, "routine:%s", o->ref); break;
    case OPK_EXTERN:  sb_printf(&v, "extern:%s", o->ref); break;
    case OPK_IMM:     sb_printf(&v, "imm:%lld", o->imm); break;
    case OPK_REG:     sb_printf(&v, "reg:%s", o->text ? o->text : ""); break;
    case OPK_TEXT:    sb_printf(&v, "text:%s", o->text ? o->text : ""); break;
    default: break;
    }
    kv_str(out, key, v.buf);
    sb_free(&v);
}

void project_write(const Project *p, StrBuf *out)
{
    int i;
    int j;
    static const char *const okeys[CHIP_MAX_OPERANDS] = { "a", "b", "c" };

    sb_puts(out, "# Gamer's Programming Soft 1 project file\n");
    sb_printf(out, "GPS1 format=%d\n", PROJFILE_FORMAT);

    sb_puts(out, "project");
    kv_str(out, "name", p->name);
    kv_bare(out, "mode", mode_keyword(p->mode));
    kv_bare(out, "target", target_keyword(p->target));
    kv_bare(out, "next_id", p->next_id);
    if (p->entry_id != NULL) kv_bare(out, "entry", p->entry_id);
    if (p->boot) kv_bare(out, "boot", "1");
    if (p->output == OUT_STATIC) kv_bare(out, "output", "static");
    else if (p->output == OUT_SHARED) kv_bare(out, "output", "shared");
    else if (p->output == OUT_BOTH) kv_bare(out, "output", "both");
    sb_putc(out, '\n');

    for (i = 0; i < p->nmodules; i++) {
        sb_puts(out, "module");
        kv_bare(out, "id", p->modules[i]->id);
        kv_str(out, "name", p->modules[i]->name);
        sb_putc(out, '\n');
    }

    for (i = 0; i < p->nstructs; i++) {
        const StructDef *s = p->structs[i];
        sb_puts(out, "struct");
        kv_bare(out, "id", s->id);
        kv_str(out, "name", s->name);
        kv_bare(out, "module", s->module_id);
        kv_bare(out, "scope", scope_keyword(s->scope));
        sb_putc(out, '\n');
        for (j = 0; j < s->nmembers; j++) {
            sb_puts(out, "  member");
            kv_str(out, "name", s->members[j].name);
            kv_type(out, "type", "dims", &s->members[j].type);
            sb_putc(out, '\n');
        }
        sb_puts(out, "endstruct\n");
    }

    for (i = 0; i < p->nexterns; i++) {
        const ExtRoutine *e = p->externs[i];
        sb_puts(out, "extern");
        kv_bare(out, "id", e->id);
        kv_str(out, "name", e->name);
        kv_bare(out, "module", e->module_id);
        kv_str(out, "symbol", e->symbol);
        kv_str(out, "library", e->library);
        kv_bare(out, "conv", conv_keyword(e->conv));
        if (e->variadic) kv_bare(out, "variadic", "1");
        if (e->has_ret) kv_type(out, "ret", "ret_dims", &e->ret);
        sb_putc(out, '\n');
        for (j = 0; j < e->nparams; j++) {
            sb_puts(out, "  param");
            kv_str(out, "name", e->params[j].name);
            kv_type(out, "type", "dims", &e->params[j].type);
            sb_putc(out, '\n');
        }
        sb_puts(out, "endextern\n");
    }

    for (i = 0; i < p->nroutines; i++) {
        const Routine *r = p->routines[i];
        sb_puts(out, "routine");
        kv_bare(out, "id", r->id);
        kv_str(out, "name", r->name);
        kv_bare(out, "module", r->module_id);
        kv_bare(out, "scope", scope_keyword(r->scope));
        kv_bare(out, "conv", conv_keyword(r->conv));
        if (r->uses != NULL && r->uses[0] != '\0') kv_str(out, "uses", r->uses);
        if (r->bits != 64) {
            char bb[8];
            snprintf(bb, sizeof(bb), "%d", r->bits);
            kv_bare(out, "bits", bb);
        }
        sb_putc(out, '\n');
        for (j = 0; j < r->nchips; j++) {
            const Chip *c = &r->chips[j];
            int k;
            sb_puts(out, "  chip");
            kv_bare(out, "op", op_info((OpCode)c->op)->keyword);
            if (c->cond != COND_NONE) kv_bare(out, "cond", cond_keyword(c->cond));
            for (k = 0; k < CHIP_MAX_OPERANDS; k++)
                put_operand(out, okeys[k], &c->opr[k]);
            for (k = 0; k < c->nargs; k++) {
                char akey[16];
                snprintf(akey, sizeof(akey), "arg%d", k + 1);
                put_operand(out, akey, &c->args[k]);
            }
            sb_putc(out, '\n');
        }
        sb_puts(out, "endroutine\n");
    }

    for (i = 0; i < p->ndata; i++) {
        const DataItem *d = p->data[i];
        sb_puts(out, "data");
        kv_bare(out, "id", d->id);
        kv_str(out, "name", d->name);
        kv_bare(out, "module", d->module_id);
        kv_bare(out, "scope", scope_keyword(d->scope));
        if (d->scope == SCOPE_ROUTINE) {
            kv_bare(out, "routine", d->routine_id);
            kv_bare(out, "role", role_keyword(d->role));
        }
        kv_bare(out, "kind", data_kind_keyword(d->kind));
        kv_type(out, "type", "dims", &d->type);
        if (d->init != NULL) kv_str(out, "init", d->init);
        sb_putc(out, '\n');
    }
}

int project_save(Project *p, const char *path, char *err, int errsize)
{
    StrBuf text;
    StrBuf tmppath;
    FILE *fp;
    int ok;

    sb_init(&text);
    project_write(p, &text);

    sb_init(&tmppath);
    sb_printf(&tmppath, "%s.tmp", path);

    ok = 0;
    fp = fopen(tmppath.buf, "wb");
    if (fp == NULL) {
        set_err(err, errsize, "cannot write %s", tmppath.buf);
    } else {
        if (fwrite(text.buf, 1, text.len, fp) != text.len) {
            set_err(err, errsize, "write error: %s", tmppath.buf);
            fclose(fp);
        } else if (fclose(fp) != 0) {
            set_err(err, errsize, "write error: %s", tmppath.buf);
        } else if (rename(tmppath.buf, path) != 0) {
            set_err(err, errsize, "cannot replace %s", path);
        } else {
            ok = 1;
        }
        if (!ok) remove(tmppath.buf);
    }

    sb_free(&text);
    sb_free(&tmppath);
    if (!ok) return -1;
    p->dirty = 0;
    return 0;
}

/* ================================================================
 * 読み込み
 * ================================================================ */

/* 1 行を分解したもの */
typedef struct Record {
    char  *keyword;
    char **keys;
    char **vals;
    int    n;
    int    cap;
} Record;

static void record_free(Record *rec)
{
    int i;

    free(rec->keyword);
    for (i = 0; i < rec->n; i++) {
        free(rec->keys[i]);
        free(rec->vals[i]);
    }
    free(rec->keys);
    free(rec->vals);
    rec->keyword = NULL;
    rec->keys = NULL;
    rec->vals = NULL;
    rec->n = 0;
    rec->cap = 0;
}

static const char *rec_get(const Record *rec, const char *key)
{
    int i;

    for (i = 0; i < rec->n; i++) {
        if (strcmp(rec->keys[i], key) == 0) return rec->vals[i];
    }
    return NULL;
}

static int is_space(char c)
{
    return c == ' ' || c == '\t' || c == '\r';
}

static int is_key_char(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'
        || (c >= 'A' && c <= 'Z');
}

/* 1 行を分解する。成功 0、書式エラー -1 */
static int parse_line(const char *line, Record *rec)
{
    const char *p;
    const char *start;
    StrBuf val;
    int cap_vals;

    memset(rec, 0, sizeof(*rec));
    p = line;
    while (is_space(*p)) p++;
    start = p;
    while (is_key_char(*p)) p++;
    if (p == start) return -1;
    rec->keyword = (char *)xmalloc((size_t)(p - start) + 1);
    memcpy(rec->keyword, start, (size_t)(p - start));
    rec->keyword[p - start] = '\0';

    cap_vals = 0;
    for (;;) {
        while (is_space(*p)) p++;
        if (*p == '\0') break;

        start = p;
        while (is_key_char(*p)) p++;
        if (p == start || *p != '=') return -1;

        array_reserve((void **)&rec->keys, &rec->cap, rec->n + 1, sizeof(char *));
        array_reserve((void **)&rec->vals, &cap_vals, rec->n + 1, sizeof(char *));
        rec->keys[rec->n] = (char *)xmalloc((size_t)(p - start) + 1);
        memcpy(rec->keys[rec->n], start, (size_t)(p - start));
        rec->keys[rec->n][p - start] = '\0';
        rec->vals[rec->n] = NULL;
        rec->n++;
        p++;   /* '=' */

        sb_init(&val);
        if (*p == '"') {
            p++;
            for (;;) {
                if (*p == '\0') {
                    sb_free(&val);
                    return -1;          /* 閉じ " がない */
                }
                if (*p == '"') {
                    p++;
                    break;
                }
                if (*p == '\\') {
                    p++;
                    switch (*p) {
                    case 'n':  sb_putc(&val, '\n'); break;
                    case 't':  sb_putc(&val, '\t'); break;
                    case 'r':  sb_putc(&val, '\r'); break;
                    case '"':  sb_putc(&val, '"');  break;
                    case '\\': sb_putc(&val, '\\'); break;
                    default:
                        sb_free(&val);
                        return -1;
                    }
                    p++;
                } else {
                    sb_putc(&val, *p);
                    p++;
                }
            }
            if (*p != '\0' && !is_space(*p)) {
                sb_free(&val);
                return -1;
            }
        } else {
            while (*p != '\0' && !is_space(*p)) {
                sb_putc(&val, *p);
                p++;
            }
        }
        rec->vals[rec->n - 1] = val.buf;   /* StrBuf の中身をそのまま使う */
    }
    return 0;
}

/* 読み込み中の状態 */
typedef struct Loader {
    Project    *p;
    StructDef  *cur_struct;
    Routine    *cur_routine;
    ExtRoutine *cur_extern;
    int         lineno;
    char       *err;
    int         errsize;
} Loader;

static int fail(Loader *ld, const char *msg, const char *detail)
{
    if (detail != NULL)
        set_err(ld->err, ld->errsize, "line %d: %s (%s)", ld->lineno, msg, detail);
    else
        set_err(ld->err, ld->errsize, "line %d: %s", ld->lineno, msg);
    return -1;
}

/* 必須のキー */
static const char *need(Loader *ld, const Record *rec, const char *key, int *bad)
{
    const char *v;

    v = rec_get(rec, key);
    if (v == NULL && !*bad) {
        fail(ld, "missing key", key);
        *bad = 1;
    }
    return v;
}

static const char *need_id(Loader *ld, const Record *rec, const char *key, int *bad)
{
    const char *v;

    v = need(ld, rec, key, bad);
    if (v != NULL && !ident_is_valid(v) && !*bad) {
        fail(ld, "bad id", v);
        *bad = 1;
        return NULL;
    }
    return v;
}

static int need_enum(Loader *ld, const Record *rec, const char *key,
                     int (*conv)(const char *), int *bad)
{
    const char *v;
    int r;

    v = need(ld, rec, key, bad);
    if (v == NULL) return 0;
    r = conv(v);
    if (r < 0 && !*bad) {
        fail(ld, "bad value", v);
        *bad = 1;
        return 0;
    }
    return r;
}

static int read_type(Loader *ld, const Record *rec, const char *tkey,
                     const char *dkey, TypeRef *t)
{
    const char *tv;

    tv = rec_get(rec, tkey);
    if (tv == NULL) return fail(ld, "missing key", tkey);
    if (typeref_parse(t, tv, rec_get(rec, dkey)) != 0)
        return fail(ld, "bad type", tv);
    return 0;
}

static int read_operand(Loader *ld, const char *v, Operand *o)
{
    const char *colon;
    size_t n;
    char *end;
    long long imm;

    colon = strchr(v, ':');
    if (colon == NULL) return fail(ld, "bad operand", v);
    n = (size_t)(colon - v);

    if (n == 3 && strncmp(v, "imm", 3) == 0) {
        imm = strtoll(colon + 1, &end, 10);
        if (end == colon + 1 || *end != '\0') return fail(ld, "bad number", v);
        operand_set_imm(o, imm);
    } else if (n == 3 && strncmp(v, "reg", 3) == 0) {
        operand_set_text(o, OPK_REG, colon + 1);
    } else if (n == 4 && strncmp(v, "text", 4) == 0) {
        operand_set_text(o, OPK_TEXT, colon + 1);
    } else {
        int kind;
        if (n == 4 && strncmp(v, "data", 4) == 0) kind = OPK_DATA;
        else if (n == 5 && strncmp(v, "label", 5) == 0) kind = OPK_LABEL;
        else if (n == 7 && strncmp(v, "routine", 7) == 0) kind = OPK_ROUTINE;
        else if (n == 6 && strncmp(v, "extern", 6) == 0) kind = OPK_EXTERN;
        else return fail(ld, "bad operand", v);
        if (!ident_is_valid(colon + 1)) return fail(ld, "bad id", colon + 1);
        operand_set_ref(o, kind, colon + 1);
    }
    return 0;
}

static int in_block(const Loader *ld)
{
    return ld->cur_struct != NULL || ld->cur_routine != NULL
        || ld->cur_extern != NULL;
}

/* 1 レコードを処理する */
static int handle_record(Loader *ld, const Record *rec)
{
    Project *p;
    const char *kw;
    int bad;

    p = ld->p;
    kw = rec->keyword;
    bad = 0;

    /* ---- ブロックの中身 ---- */
    if (strcmp(kw, "member") == 0) {
        Member *m;
        if (ld->cur_struct == NULL) return fail(ld, "member outside struct", NULL);
        array_reserve((void **)&ld->cur_struct->members, &ld->cur_struct->cap,
                      ld->cur_struct->nmembers + 1, sizeof(Member));
        m = &ld->cur_struct->members[ld->cur_struct->nmembers];
        m->name = xstrdup(rec_get(rec, "name"));
        typeref_init(&m->type);
        ld->cur_struct->nmembers++;
        return read_type(ld, rec, "type", "dims", &m->type);
    }
    if (strcmp(kw, "endstruct") == 0) {
        if (ld->cur_struct == NULL) return fail(ld, "unexpected endstruct", NULL);
        ld->cur_struct = NULL;
        return 0;
    }
    if (strcmp(kw, "param") == 0) {
        Member *m;
        if (ld->cur_extern == NULL) return fail(ld, "param outside extern", NULL);
        array_reserve((void **)&ld->cur_extern->params, &ld->cur_extern->pcap,
                      ld->cur_extern->nparams + 1, sizeof(Member));
        m = &ld->cur_extern->params[ld->cur_extern->nparams];
        m->name = xstrdup(rec_get(rec, "name"));
        typeref_init(&m->type);
        ld->cur_extern->nparams++;
        return read_type(ld, rec, "type", "dims", &m->type);
    }
    if (strcmp(kw, "endextern") == 0) {
        if (ld->cur_extern == NULL) return fail(ld, "unexpected endextern", NULL);
        ld->cur_extern = NULL;
        return 0;
    }
    if (strcmp(kw, "chip") == 0) {
        Chip c;
        const char *v;
        int op;
        int k;
        static const char *const okeys[CHIP_MAX_OPERANDS] = { "a", "b", "c" };

        if (ld->cur_routine == NULL) return fail(ld, "chip outside routine", NULL);
        v = need(ld, rec, "op", &bad);
        if (bad) return -1;
        op = op_from_keyword(v);
        if (op < 0) return fail(ld, "unknown instruction", v);
        chip_init(&c, op);
        v = rec_get(rec, "cond");
        if (v != NULL) {
            c.cond = cond_from_keyword(v);
            if (c.cond < 0) return fail(ld, "bad condition", v);
        }
        for (k = 0; k < CHIP_MAX_OPERANDS; k++) {
            v = rec_get(rec, okeys[k]);
            if (v != NULL && read_operand(ld, v, &c.opr[k]) != 0) {
                chip_free(&c);
                return -1;
            }
        }
        /* 引数 arg1, arg2, ... (途中で抜けたらそこまで) */
        for (k = 0; k < CHIP_MAX_ARGS; k++) {
            char akey[16];
            Operand o;
            snprintf(akey, sizeof(akey), "arg%d", k + 1);
            v = rec_get(rec, akey);
            if (v == NULL) break;
            o.kind = OPK_NONE;
            o.ref = NULL;
            o.imm = 0;
            o.text = NULL;
            if (read_operand(ld, v, &o) != 0) {
                chip_free(&c);
                return -1;
            }
            chip_add_arg(&c, &o);
            operand_clear(&o);
        }
        routine_append_chip(ld->cur_routine, &c);
        return 0;
    }
    if (strcmp(kw, "endroutine") == 0) {
        if (ld->cur_routine == NULL) return fail(ld, "unexpected endroutine", NULL);
        ld->cur_routine = NULL;
        return 0;
    }

    /* ---- ここから下はブロックの外でしか書けない ---- */
    if (in_block(ld)) return fail(ld, "block not closed before", kw);

    if (strcmp(kw, "project") == 0) {
        const char *v;
        str_replace(&p->name, rec_get(rec, "name"));
        p->mode = need_enum(ld, rec, "mode", mode_from_keyword, &bad);
        p->target = need_enum(ld, rec, "target", target_from_keyword, &bad);
        v = need_id(ld, rec, "next_id", &bad);
        if (bad) return -1;
        str_replace(&p->next_id, v);
        v = rec_get(rec, "entry");
        if (v != NULL && ident_is_valid(v)) str_replace(&p->entry_id, v);
        v = rec_get(rec, "boot");
        p->boot = (v != NULL && strcmp(v, "1") == 0);
        v = rec_get(rec, "output");
        p->output = OUT_EXEC;
        if (v != NULL) {
            if (strcmp(v, "static") == 0) p->output = OUT_STATIC;
            else if (strcmp(v, "shared") == 0) p->output = OUT_SHARED;
            else if (strcmp(v, "both") == 0) p->output = OUT_BOTH;
            else if (strcmp(v, "exec") != 0) return fail(ld, "bad output", v);
        }
        return 0;
    }
    if (strcmp(kw, "module") == 0) {
        Module *m;
        const char *id = need_id(ld, rec, "id", &bad);
        if (bad) return -1;
        m = (Module *)xcalloc(1, sizeof(Module));
        m->id = xstrdup(id);
        m->name = xstrdup(rec_get(rec, "name"));
        array_reserve((void **)&p->modules, &p->cap_modules, p->nmodules + 1,
                      sizeof(Module *));
        p->modules[p->nmodules++] = m;
        return 0;
    }
    if (strcmp(kw, "struct") == 0) {
        StructDef *s;
        const char *id  = need_id(ld, rec, "id", &bad);
        const char *mod = need_id(ld, rec, "module", &bad);
        int scope = need_enum(ld, rec, "scope", scope_from_keyword, &bad);
        if (bad) return -1;
        s = (StructDef *)xcalloc(1, sizeof(StructDef));
        s->id = xstrdup(id);
        s->name = xstrdup(rec_get(rec, "name"));
        s->module_id = xstrdup(mod);
        s->scope = scope;
        array_reserve((void **)&p->structs, &p->cap_structs, p->nstructs + 1,
                      sizeof(StructDef *));
        p->structs[p->nstructs++] = s;
        ld->cur_struct = s;
        return 0;
    }
    if (strcmp(kw, "extern") == 0) {
        ExtRoutine *e;
        const char *v;
        const char *id  = need_id(ld, rec, "id", &bad);
        const char *mod = need_id(ld, rec, "module", &bad);
        int conv = need_enum(ld, rec, "conv", conv_from_keyword, &bad);
        if (bad) return -1;
        e = (ExtRoutine *)xcalloc(1, sizeof(ExtRoutine));
        e->id = xstrdup(id);
        e->name = xstrdup(rec_get(rec, "name"));
        e->module_id = xstrdup(mod);
        e->symbol = xstrdup(rec_get(rec, "symbol"));
        e->library = xstrdup(rec_get(rec, "library"));
        e->conv = conv;
        v = rec_get(rec, "variadic");
        e->variadic = (v != NULL && strcmp(v, "1") == 0);
        typeref_init(&e->ret);
        array_reserve((void **)&p->externs, &p->cap_externs, p->nexterns + 1,
                      sizeof(ExtRoutine *));
        p->externs[p->nexterns++] = e;
        if (rec_get(rec, "ret") != NULL) {
            e->has_ret = 1;
            if (read_type(ld, rec, "ret", "ret_dims", &e->ret) != 0) return -1;
        }
        ld->cur_extern = e;
        return 0;
    }
    if (strcmp(kw, "routine") == 0) {
        Routine *r;
        const char *id  = need_id(ld, rec, "id", &bad);
        const char *mod = need_id(ld, rec, "module", &bad);
        int scope = need_enum(ld, rec, "scope", scope_from_keyword, &bad);
        int conv  = need_enum(ld, rec, "conv", conv_from_keyword, &bad);
        if (bad) return -1;
        r = (Routine *)xcalloc(1, sizeof(Routine));
        r->id = xstrdup(id);
        r->name = xstrdup(rec_get(rec, "name"));
        r->module_id = xstrdup(mod);
        r->scope = scope;
        r->conv = conv;
        r->uses = xstrdup_or_null(rec_get(rec, "uses"));
        {
            const char *bv = rec_get(rec, "bits");
            r->bits = 64;
            if (bv != NULL) {
                if (strcmp(bv, "16") == 0) r->bits = 16;
                else if (strcmp(bv, "32") == 0) r->bits = 32;
                else if (strcmp(bv, "64") != 0) return fail(ld, "bad bits", bv);
            }
        }
        array_reserve((void **)&p->routines, &p->cap_routines, p->nroutines + 1,
                      sizeof(Routine *));
        p->routines[p->nroutines++] = r;
        ld->cur_routine = r;
        return 0;
    }
    if (strcmp(kw, "data") == 0) {
        DataItem *d;
        const char *id  = need_id(ld, rec, "id", &bad);
        const char *mod = need_id(ld, rec, "module", &bad);
        int scope = need_enum(ld, rec, "scope", scope_from_keyword, &bad);
        int kind  = need_enum(ld, rec, "kind", data_kind_from_keyword, &bad);
        const char *rid = NULL;
        int role = DROLE_LOCAL;
        if (!bad && scope == SCOPE_ROUTINE) {
            rid  = need_id(ld, rec, "routine", &bad);
            role = need_enum(ld, rec, "role", role_from_keyword, &bad);
        }
        if (bad) return -1;
        d = (DataItem *)xcalloc(1, sizeof(DataItem));
        d->id = xstrdup(id);
        d->name = xstrdup(rec_get(rec, "name"));
        d->module_id = xstrdup(mod);
        d->scope = scope;
        d->routine_id = xstrdup_or_null(rid);
        d->role = role;
        d->kind = kind;
        d->init = xstrdup_or_null(rec_get(rec, "init"));
        typeref_init(&d->type);
        array_reserve((void **)&p->data, &p->cap_data, p->ndata + 1,
                      sizeof(DataItem *));
        p->data[p->ndata++] = d;
        return read_type(ld, rec, "type", "dims", &d->type);
    }

    /* 知らないレコードは、後の版で増えたものとして読み飛ばす */
    return 0;
}

/* ---- 読み込み後のチェック: 識別ID の重複とカウンタ ---- */

typedef struct IdList {
    const char **ids;
    int n;
    int cap;
} IdList;

static void idlist_add(IdList *l, const char *id)
{
    array_reserve((void **)&l->ids, &l->cap, l->n + 1, sizeof(char *));
    l->ids[l->n++] = id;
}

static int cmp_ident(const void *a, const void *b)
{
    return ident_compare(*(const char *const *)a, *(const char *const *)b);
}

static int check_ids(Project *p, char *err, int errsize)
{
    IdList l;
    int i;
    int j;
    int rc;

    memset(&l, 0, sizeof(l));
    for (i = 0; i < p->nmodules; i++)  idlist_add(&l, p->modules[i]->id);
    for (i = 0; i < p->nstructs; i++)  idlist_add(&l, p->structs[i]->id);
    for (i = 0; i < p->ndata; i++)     idlist_add(&l, p->data[i]->id);
    for (i = 0; i < p->nexterns; i++)  idlist_add(&l, p->externs[i]->id);
    for (i = 0; i < p->nroutines; i++) {
        Routine *r = p->routines[i];
        idlist_add(&l, r->id);
        for (j = 0; j < r->nchips; j++) {
            if (r->chips[j].op == OP_LABEL) {
                if (r->chips[j].opr[0].kind != OPK_LABEL) {
                    free(l.ids);
                    set_err(err, errsize, "label without id in routine %s", r->id);
                    return -1;
                }
                idlist_add(&l, r->chips[j].opr[0].ref);
            }
        }
    }

    rc = 0;
    if (l.n > 0) {
        qsort((void *)l.ids, (size_t)l.n, sizeof(char *), cmp_ident);
        for (i = 1; i < l.n; i++) {
            if (strcmp(l.ids[i - 1], l.ids[i]) == 0) {
                set_err(err, errsize, "duplicate id %s", l.ids[i]);
                rc = -1;
                break;
            }
        }
        /* カウンタが既存の ID より後になっていなければ直す (ID を再利用しないため) */
        if (rc == 0 && ident_compare(p->next_id, l.ids[l.n - 1]) <= 0) {
            char *n = ident_next(l.ids[l.n - 1]);
            free(p->next_id);
            p->next_id = n;
        }
    }
    free(l.ids);
    return rc;
}

Project *project_read(const char *text, char *err, int errsize)
{
    Loader ld;
    const char *line;
    const char *nl;
    StrBuf buf;
    Record rec;
    int seen_header;
    int rc;

    memset(&ld, 0, sizeof(ld));
    ld.p = project_new("", MODE_APP, TARGET_X86_64);
    ld.err = err;
    ld.errsize = errsize;

    /* BOM が付いていたら読み飛ばす */
    if ((unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB
        && (unsigned char)text[2] == 0xBF) text += 3;

    if (!utf8_is_valid(text)) {
        set_err(err, errsize, "file is not valid UTF-8");
        project_free(ld.p);
        return NULL;
    }

    sb_init(&buf);
    seen_header = 0;
    rc = 0;
    line = text;
    while (*line != '\0' && rc == 0) {
        const char *q;

        ld.lineno++;
        nl = strchr(line, '\n');
        sb_clear(&buf);
        sb_putn(&buf, line, nl ? (size_t)(nl - line) : strlen(line));
        line = nl ? nl + 1 : line + strlen(line);

        q = buf.buf;
        while (is_space(*q)) q++;
        if (*q == '\0' || *q == '#') continue;   /* 空行・コメント */

        if (parse_line(buf.buf, &rec) != 0) {
            record_free(&rec);
            rc = fail(&ld, "syntax error", NULL);
            break;
        }
        if (!seen_header) {
            const char *v = rec_get(&rec, "format");
            if (strcmp(rec.keyword, "GPS1") != 0 || v == NULL) {
                rc = fail(&ld, "not a GPS1 project file", NULL);
            } else if (atoi(v) > PROJFILE_FORMAT) {
                rc = fail(&ld, "file was made by a newer version", v);
            }
            seen_header = 1;
        } else {
            rc = handle_record(&ld, &rec);
        }
        record_free(&rec);
    }
    sb_free(&buf);

    if (rc == 0 && !seen_header) {
        set_err(err, errsize, "empty file");
        rc = -1;
    }
    if (rc == 0 && in_block(&ld)) {
        set_err(err, errsize, "unexpected end of file (block not closed)");
        rc = -1;
    }
    if (rc == 0) rc = check_ids(ld.p, err, errsize);

    if (rc != 0) {
        project_free(ld.p);
        return NULL;
    }
    ld.p->dirty = 0;
    return ld.p;
}

Project *project_load(const char *path, char *err, int errsize)
{
    FILE *fp;
    StrBuf text;
    char chunk[4096];
    size_t n;
    Project *p;

    fp = fopen(path, "rb");
    if (fp == NULL) {
        set_err(err, errsize, "cannot open %s", path);
        return NULL;
    }
    sb_init(&text);
    while ((n = fread(chunk, 1, sizeof(chunk), fp)) > 0) sb_putn(&text, chunk, n);
    fclose(fp);

    if (strlen(text.buf) != text.len) {
        set_err(err, errsize, "file contains NUL bytes");
        sb_free(&text);
        return NULL;
    }
    p = project_read(text.buf, err, errsize);
    sb_free(&text);
    return p;
}
