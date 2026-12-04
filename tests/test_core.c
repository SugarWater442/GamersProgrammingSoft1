/*
 * test_core.c -- 画面なしで動くコア部分のテスト
 *
 *   make test
 *
 * ゲーマー式普通のプログラミングソフト1号 (Gamer's Programming Soft 1)
 * MIT License
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/core/util.h"
#include "../src/core/ident.h"
#include "../src/core/types.h"
#include "../src/core/chip.h"
#include "../src/core/project.h"
#include "../src/core/projfile.h"
#include "../src/core/edit.h"

static int g_failed = 0;
static int g_passed = 0;

#define CHECK(cond) \
    do { if (cond) { g_passed++; } else { g_failed++; \
         printf("  NG %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

#define CHECK_STR(a, b) \
    do { const char *a_ = (a); const char *b_ = (b); \
         if (a_ != NULL && b_ != NULL && strcmp(a_, b_) == 0) { g_passed++; } \
         else { g_failed++; printf("  NG %s:%d: \"%s\" != \"%s\"\n", __FILE__, \
                __LINE__, a_ ? a_ : "(null)", b_ ? b_ : "(null)"); } } while (0)

static const char *g_srcdir = ".";

/* ---------------------------------------------------------------- */

static void test_ident(void)
{
    char *s;
    char *t;
    int i;

    printf("ident\n");
    CHECK(ident_is_valid("00000"));
    CHECK(ident_is_valid("0a9zz"));
    CHECK(!ident_is_valid("0000"));      /* 短すぎる */
    CHECK(!ident_is_valid("0000A"));     /* 大文字は使わない */
    CHECK(!ident_is_valid("000-0"));

    s = ident_next("00000");  CHECK_STR(s, "00001");  free(s);
    s = ident_next("00009");  CHECK_STR(s, "0000a");  free(s);
    s = ident_next("0000z");  CHECK_STR(s, "00010");  free(s);
    s = ident_next("0zzzz");  CHECK_STR(s, "10000");  free(s);
    s = ident_next("zzzzz");  CHECK_STR(s, "000000"); free(s);
    s = ident_next("zzzzzz"); CHECK_STR(s, "0000000"); free(s);

    CHECK(ident_compare("00001", "00002") < 0);
    CHECK(ident_compare("zzzzz", "000000") < 0);   /* 桁が多いほうが後 */
    CHECK(ident_compare("0000a", "0000a") == 0);

    /* 36 個進めると 1 桁繰り上がる */
    s = xstrdup("00000");
    for (i = 0; i < 36; i++) {
        t = ident_next(s);
        free(s);
        s = t;
    }
    CHECK_STR(s, "00010");
    free(s);
}

static void test_types(void)
{
    TypeRef t;
    StrBuf sb;
    long dims[3];

    printf("types\n");
    typeref_init(&t);
    sb_init(&sb);

    CHECK(typeref_parse(&t, "u16", "") == 0);
    CHECK(t.base == TY_PRIM && t.bits == 16 && !t.is_signed && t.ndims == 0);

    CHECK(typeref_parse(&t, "s64", "3,4,5") == 0);
    CHECK(t.ndims == 3 && t.dims[2] == 5);
    CHECK(typeref_element_count(&t) == 60);
    typeref_base_to_string(&t, &sb);
    sb_putc(&sb, '|');
    typeref_dims_to_string(&t, &sb);
    CHECK_STR(sb.buf, "s64|3,4,5");

    CHECK(typeref_parse(&t, "struct:0000a", "2") == 0);
    CHECK(t.base == TY_STRUCT && strcmp(t.struct_id, "0000a") == 0);

    CHECK(typeref_parse(&t, "s12", NULL) != 0);     /* そのサイズは無い */
    CHECK(typeref_parse(&t, "u8", "0") != 0);       /* 要素数 0 はだめ */
    CHECK(typeref_parse(&t, "u8", "3,,4") != 0);
    CHECK(typeref_parse(&t, "struct:XYZ", NULL) != 0);

    dims[0] = 7;
    typeref_set_prim(&t, 8, 0);
    typeref_set_dims(&t, 1, dims);
    CHECK(typeref_element_count(&t) == 7);

    typeref_free(&t);
    sb_free(&sb);
}

/* テスト用の小さなプロジェクトを作る */
typedef struct Sample {
    Project   *p;
    Module    *main_mod;
    Module    *sub_mod;
    StructDef *pos;      /* 座標 { s32 x; s32 y; } */
    StructDef *chara;    /* キャラ { u8 種類; 座標 位置; 座標 軌跡[4][2]; u16 HP; } */
    DataItem  *score;
    DataItem  *map;      /* u8 マップ[20][30] */
    DataItem  *charas;   /* キャラ 敵[8] */
    Routine   *mainr;
    DataItem  *local;
} Sample;

static void make_sample(Sample *s)
{
    TypeRef t;
    long dims[2];

    typeref_init(&t);
    s->p = project_new("テスト", MODE_APP, TARGET_X86_64);
    s->main_mod = project_add_module(s->p, "メイン");
    s->sub_mod  = project_add_module(s->p, "サブ");

    s->pos = project_add_struct(s->p, "座標", s->main_mod->id, SCOPE_GLOBAL);
    typeref_set_prim(&t, 32, 1);
    struct_add_member(s->pos, "x", &t);
    struct_add_member(s->pos, "y", &t);

    s->chara = project_add_struct(s->p, "キャラ", s->main_mod->id, SCOPE_GLOBAL);
    typeref_set_prim(&t, 8, 0);
    struct_add_member(s->chara, "種類", &t);
    typeref_set_struct(&t, s->pos->id);
    struct_add_member(s->chara, "位置", &t);
    dims[0] = 4; dims[1] = 2;
    typeref_set_dims(&t, 2, dims);
    struct_add_member(s->chara, "軌跡", &t);
    typeref_set_prim(&t, 16, 0);
    typeref_set_dims(&t, 0, NULL);
    struct_add_member(s->chara, "HP", &t);

    typeref_set_prim(&t, 32, 0);
    s->score = project_add_data(s->p, "スコア", s->main_mod->id, SCOPE_GLOBAL,
                                NULL, DK_VAR, &t);
    s->score->init = xstrdup("100");

    typeref_set_prim(&t, 8, 0);
    dims[0] = 20; dims[1] = 30;
    typeref_set_dims(&t, 2, dims);
    s->map = project_add_data(s->p, "マップ", s->sub_mod->id, SCOPE_FILE,
                              NULL, DK_VAR, &t);

    typeref_set_struct(&t, s->chara->id);
    dims[0] = 8;
    typeref_set_dims(&t, 1, dims);
    s->charas = project_add_data(s->p, "敵", s->main_mod->id, SCOPE_GLOBAL,
                                 NULL, DK_VAR, &t);

    s->mainr = project_add_routine(s->p, "メイン", s->main_mod->id,
                                   SCOPE_GLOBAL, CC_SYSV);
    typeref_set_prim(&t, 64, 1);
    typeref_set_dims(&t, 0, NULL);
    s->local = project_add_data(s->p, "i", NULL, SCOPE_ROUTINE, s->mainr->id,
                                DK_VAR, &t);
    typeref_free(&t);
}

static void test_project(void)
{
    Sample s;
    long size;
    long align;
    long off;
    char err[256];
    StrBuf sb;
    Chip c;
    const char *label;
    char *before;
    DataItem *tmp;
    TypeRef t;

    printf("project\n");
    make_sample(&s);
    sb_init(&sb);
    typeref_init(&t);

    /* ID は作った順に 00000 から */
    CHECK_STR(s.main_mod->id, "00000");
    CHECK_STR(s.sub_mod->id, "00001");
    CHECK_STR(s.pos->id, "00002");
    CHECK(project_entity_kind(s.p, s.score->id) == ENT_DATA);
    CHECK(project_entity_kind(s.p, s.mainr->id) == ENT_ROUTINE);
    CHECK(project_entity_kind(s.p, "zzzzz") == ENT_NONE);

    /* ルーチン内データはルーチンと同じファイルに入る */
    CHECK_STR(s.local->module_id, s.main_mod->id);

    /* 同じ名前を付けても別物 (ID で区別) */
    typeref_set_prim(&t, 32, 0);
    tmp = project_add_data(s.p, "スコア", s.sub_mod->id, SCOPE_FILE, NULL,
                           DK_VAR, &t);
    CHECK(tmp != NULL && strcmp(tmp->id, s.score->id) != 0);

    /* 型の大きさ */
    CHECK(project_type_layout(s.p, &s.score->type, &size, &align, err, 256) == 0);
    CHECK(size == 4 && align == 4);
    CHECK(project_type_layout(s.p, &s.map->type, &size, &align, err, 256) == 0);
    CHECK(size == 600 && align == 1);
    /* キャラ: 種類 u8 @0, 位置 @4 (8), 軌跡 @12 (8*8=64), HP @76 (2) -> 78 -> 80 */
    typeref_set_struct(&t, s.chara->id);
    CHECK(project_type_layout(s.p, &t, &size, &align, err, 256) == 0);
    CHECK(size == 80 && align == 4);
    CHECK(project_member_offset(s.p, s.chara, 1, &off, err, 256) == 0 && off == 4);
    CHECK(project_member_offset(s.p, s.chara, 2, &off, err, 256) == 0 && off == 12);
    CHECK(project_member_offset(s.p, s.chara, 3, &off, err, 256) == 0 && off == 76);
    CHECK(project_type_layout(s.p, &s.charas->type, &size, &align, err, 256) == 0);
    CHECK(size == 640);

    /* 問題なし */
    sb_clear(&sb);
    CHECK(project_validate(s.p, &sb) == 0);
    if (sb.len) printf("%s", sb.buf);

    /* チップを並べる: i = 0 / ループ: / スコア += 5 / i 比較 10 / 条件ジャンプ */
    chip_init(&c, OP_COPY);
    operand_set_ref(&c.opr[0], OPK_DATA, s.local->id);
    operand_set_imm(&c.opr[1], 0);
    routine_append_chip(s.mainr, &c);
    label = routine_append_label(s.p, s.mainr);
    chip_init(&c, OP_ADD);
    operand_set_ref(&c.opr[0], OPK_DATA, s.score->id);
    operand_set_imm(&c.opr[1], 5);
    routine_append_chip(s.mainr, &c);
    chip_init(&c, OP_CMP);
    operand_set_ref(&c.opr[0], OPK_DATA, s.local->id);
    operand_set_imm(&c.opr[1], 10);
    routine_append_chip(s.mainr, &c);
    chip_init(&c, OP_JCC);
    c.cond = COND_LT_S;
    operand_set_ref(&c.opr[0], OPK_LABEL, label);
    routine_append_chip(s.mainr, &c);
    chip_init(&c, OP_COMMENT);
    operand_set_text(&c.opr[0], OPK_TEXT, "説明 \"引用\" \\ と\n改行");
    routine_append_chip(s.mainr, &c);
    CHECK(s.mainr->nchips == 6);
    CHECK(project_entity_kind(s.p, label) == ENT_LABEL);

    sb_clear(&sb);
    CHECK(project_validate(s.p, &sb) == 0);
    if (sb.len) printf("%s", sb.buf);

    /* スコープ違反: 別ファイルのファイルスコープのデータを使う */
    chip_init(&c, OP_COPY);
    operand_set_ref(&c.opr[0], OPK_DATA, s.map->id);
    operand_set_imm(&c.opr[1], 1);
    routine_append_chip(s.mainr, &c);
    sb_clear(&sb);
    CHECK(project_validate(s.p, &sb) == 1);
    CHECK(strstr(sb.buf, "out of scope") != NULL);
    /* そのファイルに移せば見える */
    CHECK(project_move_to_module(s.p, s.map->id, s.main_mod->id, err, 256) == 0);
    sb_clear(&sb);
    CHECK(project_validate(s.p, &sb) == 0);

    /* 使われているものは消せない */
    CHECK(project_remove_data(s.p, s.score->id, err, 256) != 0);
    CHECK(project_remove_struct(s.p, s.pos->id, err, 256) != 0);
    CHECK(project_remove_module(s.p, s.main_mod->id, err, 256) != 0);

    /* 消した ID は再利用されない */
    before = xstrdup(tmp->id);
    CHECK(project_remove_data(s.p, before, err, 256) == 0);
    CHECK(project_find_data(s.p, before) == NULL);
    typeref_set_prim(&t, 8, 0);
    tmp = project_add_data(s.p, "新", s.main_mod->id, SCOPE_GLOBAL, NULL,
                           DK_VAR, &t);
    CHECK(ident_compare(tmp->id, before) > 0);
    free(before);

    /* 自分自身を含む構造体はエラー */
    {
        StructDef *loop = project_add_struct(s.p, "ループ", s.main_mod->id,
                                             SCOPE_GLOBAL);
        typeref_set_struct(&t, loop->id);
        struct_add_member(loop, "自分", &t);
        CHECK(project_type_layout(s.p, &t, &size, &align, err, 256) != 0);
        sb_clear(&sb);
        CHECK(project_validate(s.p, &sb) >= 1);
        CHECK(project_remove_struct(s.p, loop->id, err, 256) != 0); /* 自分が使っている */
    }

    /* ルーチンを消すとローカルデータも消える (まず呼び出し元を作らない) */
    {
        Routine *r2 = project_add_routine(s.p, "サブ", s.sub_mod->id,
                                          SCOPE_FILE, CC_NONE);
        DataItem *l2;
        char *lid;
        typeref_set_prim(&t, 32, 1);
        l2 = project_add_data(s.p, "tmp", NULL, SCOPE_ROUTINE, r2->id, DK_VAR, &t);
        lid = xstrdup(l2->id);
        CHECK(project_remove_routine(s.p, r2->id, err, 256) == 0);
        CHECK(project_find_data(s.p, lid) == NULL);
        free(lid);
    }

    /* 外部ルーチンは呼び出し規約を明示しないとエラー */
    {
        ExtRoutine *e = project_add_extern(s.p, "表示", s.main_mod->id, "puts",
                                           "libc.so.6", CC_UNKNOWN);
        sb_clear(&sb);
        CHECK(project_validate(s.p, &sb) >= 2);
        CHECK(strstr(sb.buf, "calling convention") != NULL);
        e->conv = CC_SYSV;
    }

    typeref_free(&t);
    sb_free(&sb);
    project_free(s.p);
}

static void test_save_load(void)
{
    Sample s;
    StrBuf a;
    StrBuf b;
    Project *q;
    char err[256];
    char path[512];
    Chip c;
    ExtRoutine *e;
    TypeRef t;
    const char *label;

    printf("save/load\n");
    make_sample(&s);
    typeref_init(&t);

    label = routine_append_label(s.p, s.mainr);
    chip_init(&c, OP_JCC);
    c.cond = COND_GE_U;
    operand_set_ref(&c.opr[0], OPK_LABEL, label);
    routine_append_chip(s.mainr, &c);
    chip_init(&c, OP_COMMENT);
    operand_set_text(&c.opr[0], OPK_TEXT, "説明 \"引用\" \\ と\n改行\tタブ");
    routine_append_chip(s.mainr, &c);
    chip_init(&c, OP_COPY);
    operand_set_text(&c.opr[0], OPK_REG, "rax");
    operand_set_imm(&c.opr[1], -9223372036854775807LL - 1);
    routine_append_chip(s.mainr, &c);
    s.mainr->uses = xstrdup("rbx,r12");

    e = project_add_extern(s.p, "表示", s.main_mod->id, "printf", "libc.so.6",
                           CC_SYSV);
    e->variadic = 1;
    e->has_ret = 1;
    typeref_set_prim(&e->ret, 32, 1);
    typeref_set_prim(&t, 64, 0);
    extern_add_param(e, "書式", &t);

    s.local->role = DROLE_PARAM;

    sb_init(&a);
    sb_init(&b);
    project_write(s.p, &a);

    q = project_read(a.buf, err, 256);
    CHECK(q != NULL);
    if (q == NULL) {
        printf("  %s\n", err);
    } else {
        project_write(q, &b);
        CHECK_STR(a.buf, b.buf);                  /* 書く → 読む → 書く で同じ */
        CHECK_STR(q->next_id, s.p->next_id);
        project_free(q);
    }

    /* ファイルに保存して読み直す */
    snprintf(path, sizeof(path), "%s/build/test_save.gps1", g_srcdir);
    CHECK(project_save(s.p, path, err, 256) == 0);
    q = project_load(path, err, 256);
    CHECK(q != NULL);
    if (q != NULL) {
        Routine *r = project_find_routine(q, s.mainr->id);
        DataItem *d = project_find_data(q, s.local->id);
        CHECK(r != NULL && r->nchips == 4);
        if (r != NULL && r->nchips == 4) {
            CHECK(r->chips[1].cond == COND_GE_U);
            CHECK_STR(r->chips[2].opr[0].text, "説明 \"引用\" \\ と\n改行\tタブ");
            CHECK(r->chips[3].opr[1].imm == -9223372036854775807LL - 1);
            CHECK_STR(r->uses, "rbx,r12");
        }
        CHECK(d != NULL && d->role == DROLE_PARAM);
        CHECK(project_find_extern(q, e->id) != NULL
              && project_find_extern(q, e->id)->variadic == 1);
        project_free(q);
    }
    remove(path);

    sb_free(&a);
    sb_free(&b);
    typeref_free(&t);
    project_free(s.p);
}

static void test_load_errors(void)
{
    Project *q;
    char err[256];

    printf("load errors\n");

    q = project_read("hello\n", err, 256);
    CHECK(q == NULL);

    q = project_read("GPS1 format=99\n", err, 256);
    CHECK(q == NULL && strstr(err, "newer") != NULL);

    /* 重複 ID */
    q = project_read("GPS1 format=1\n"
                     "project name=\"x\" mode=app target=x86_64 next_id=00005\n"
                     "module id=00000 name=\"a\"\n"
                     "module id=00000 name=\"b\"\n", err, 256);
    CHECK(q == NULL && strstr(err, "duplicate") != NULL);

    /* ブロックが閉じていない */
    q = project_read("GPS1 format=1\n"
                     "project name=\"x\" mode=app target=x86_64 next_id=00005\n"
                     "module id=00000 name=\"a\"\n"
                     "routine id=00001 name=\"r\" module=00000 scope=global conv=none\n",
                     err, 256);
    CHECK(q == NULL);

    /* 閉じ " がない */
    q = project_read("GPS1 format=1\n"
                     "project name=\"x mode=app\n", err, 256);
    CHECK(q == NULL && strstr(err, "line 2") != NULL);

    /* 知らないキー・レコードは読み飛ばす。カウンタが古ければ直す */
    q = project_read("\xEF\xBB\xBF# comment\n"
                     "GPS1 format=1\n"
                     "project name=\"x\" mode=os target=x86_64 next_id=00000 future=1\n"
                     "module id=00003 name=\"a\" color=green\n"
                     "someday_feature foo=\"bar\"\n", err, 256);
    CHECK(q != NULL);
    if (q != NULL) {
        CHECK(q->mode == MODE_OS);
        CHECK_STR(q->next_id, "00004");
        project_free(q);
    }
}

static void test_sample_file(void)
{
    Project *q;
    char err[256];
    char path[512];
    StrBuf sb;

    printf("samples\n");
    snprintf(path, sizeof(path), "%s/samples/sample.gps1", g_srcdir);
    q = project_load(path, err, 256);
    CHECK(q != NULL);
    if (q == NULL) {
        printf("  %s\n", err);
        return;
    }
    sb_init(&sb);
    CHECK(project_validate(q, &sb) == 0);
    if (sb.len) printf("%s", sb.buf);
    sb_free(&sb);
    project_free(q);
}

/* r の行を命令の名前で並べた文字列にする ("copy,label,add") */
static void ops_string(const Routine *r, StrBuf *sb)
{
    int i;

    sb_clear(sb);
    for (i = 0; i < r->nchips; i++) {
        if (i > 0) sb_putc(sb, ',');
        sb_puts(sb, op_info((OpCode)r->chips[i].op)->keyword);
    }
}

static void add_op(Routine *r, int op)
{
    Chip c;

    chip_init(&c, op);
    routine_append_chip(r, &c);
}

static void test_edit(void)
{
    Sample s;
    Routine *r;
    StrBuf sb;
    Chip c;
    Chip *copied;
    ChipCheck chk;
    int dest;
    const char *lname;
    const Routine *owner;

    printf("edit\n");
    make_sample(&s);
    sb_init(&sb);
    r = project_add_routine(s.p, "編集", s.main_mod->id, SCOPE_GLOBAL, CC_NONE);

    add_op(r, OP_NOP);   /* 0 */
    add_op(r, OP_RET);   /* 1 */
    chip_init(&c, OP_ADD);
    routine_insert_chip(r, 1, &c);                  /* nop,add,ret */
    chip_init(&c, OP_SUB);
    routine_insert_chip(r, 0, &c);                  /* sub,nop,add,ret */
    ops_string(r, &sb);
    CHECK_STR(sb.buf, "sub,nop,add,ret");

    dest = routine_move_chips(r, 0, 1, 4);          /* sub を末尾へ */
    ops_string(r, &sb);
    CHECK_STR(sb.buf, "nop,add,ret,sub");
    CHECK(dest == 3);
    dest = routine_move_chips(r, 2, 2, 0);          /* ret,sub を先頭へ */
    ops_string(r, &sb);
    CHECK_STR(sb.buf, "ret,sub,nop,add");
    CHECK(dest == 0);
    CHECK(routine_move_chips(r, 1, 2, 2) == -1);    /* 自分の中には動かせない */

    routine_delete_chips(r, 1, 2);
    ops_string(r, &sb);
    CHECK_STR(sb.buf, "ret,add");

    /* ラベル付きの塊をコピーして貼ると、ラベルとジャンプ先が新しい ID になる */
    routine_delete_chips(r, 0, r->nchips);
    chip_make_label(s.p, &c, "ループ");
    routine_append_chip(r, &c);
    chip_init(&c, OP_JMP);
    operand_set_ref(&c.opr[0], OPK_LABEL, r->chips[0].opr[0].ref);
    routine_append_chip(r, &c);
    copied = routine_copy_chips(r, 0, 2);
    routine_paste_chips(s.p, r, 2, copied, 2);
    free_chip_array(copied, 2);
    CHECK(r->nchips == 4);
    CHECK(strcmp(r->chips[0].opr[0].ref, r->chips[2].opr[0].ref) != 0);
    CHECK_STR(r->chips[3].opr[0].ref, r->chips[2].opr[0].ref);
    CHECK_STR(r->chips[1].opr[0].ref, r->chips[0].opr[0].ref);
    lname = project_label_name(s.p, r->chips[2].opr[0].ref, &owner);
    CHECK_STR(lname, "ループ");
    CHECK(owner == r);

    /* 行ごとのチェック */
    project_check_chip(s.p, r, 1, &chk);
    CHECK(chk.code == CHK_OK);
    chip_init(&c, OP_COPY);
    operand_set_ref(&c.opr[0], OPK_DATA, s.score->id);
    routine_append_chip(r, &c);                     /* 2 つ目が無い */
    project_check_chip(s.p, r, 4, &chk);
    CHECK(chk.code == CHK_MISSING_OPERAND && chk.arg == 1);
    operand_set_ref(&r->chips[4].opr[1], OPK_LABEL, r->chips[0].opr[0].ref);
    project_check_chip(s.p, r, 4, &chk);
    CHECK(chk.code == CHK_BAD_OPERAND_KIND);       /* コピーにラベルは使えない */
    operand_set_ref(&r->chips[4].opr[1], OPK_DATA, s.local->id);
    project_check_chip(s.p, r, 4, &chk);
    CHECK(chk.code == CHK_DATA_OUT_OF_SCOPE);       /* 別のルーチンのローカル */
    operand_set_text(&r->chips[4].opr[1], OPK_REG, "rzz");
    project_check_chip(s.p, r, 4, &chk);
    CHECK(chk.code == CHK_BAD_REGISTER);
    operand_set_text(&r->chips[4].opr[1], OPK_REG, "rax");
    project_check_chip(s.p, r, 4, &chk);
    CHECK(chk.code == CHK_OK);
    chip_init(&c, OP_JCC);
    operand_set_ref(&c.opr[0], OPK_LABEL, r->chips[0].opr[0].ref);
    routine_append_chip(r, &c);
    project_check_chip(s.p, r, 5, &chk);
    CHECK(chk.code == CHK_NO_COND);

    sb_free(&sb);
    project_free(s.p);
}

static void test_search(void)
{
    Sample s;
    SearchHit *hits;
    int n;
    TypeRef t;

    printf("search\n");
    make_sample(&s);
    typeref_init(&t);
    project_add_data(s.p, "velocity", s.main_mod->id, SCOPE_GLOBAL, NULL, DK_VAR, &t);
    project_add_data(s.p, "Vx", s.main_mod->id, SCOPE_GLOBAL, NULL, DK_VAR, &t);
    project_add_data(s.p, "max_v", s.main_mod->id, SCOPE_GLOBAL, NULL, DK_VAR, &t);
    project_add_data(s.p, "スコア表示", s.main_mod->id, SCOPE_GLOBAL, NULL, DK_VAR, &t);

    /* "v" で始まるものが先、"v" を含むものが後 */
    n = project_search(s.p, "v", SK_DATA, NULL, &hits);
    CHECK(n == 3);
    if (n == 3) {
        CHECK_STR(hits[0].name, "Vx");          /* 大文字小文字は区別しない */
        CHECK_STR(hits[1].name, "velocity");
        CHECK_STR(hits[2].name, "max_v");
        CHECK(hits[2].rank == 2);
    }
    free(hits);

    /* 日本語 */
    n = project_search(s.p, "スコア", SK_DATA, NULL, &hits);
    CHECK(n == 2);
    free(hits);
    n = project_search(s.p, "表示", SK_DATA, NULL, &hits);
    CHECK(n == 1 && hits[0].rank == 2);
    free(hits);

    /* ID でも探せる */
    n = project_search(s.p, s.score->id, SK_DATA, NULL, &hits);
    CHECK(n >= 1 && strcmp(hits[0].id, s.score->id) == 0);
    free(hits);

    /* ルーチンの中から見えるものだけ: ファイルスコープのマップ (サブ) は見えない */
    n = project_search(s.p, "マップ", SK_DATA, s.mainr, &hits);
    CHECK(n == 0);
    free(hits);
    n = project_search(s.p, "i", SK_DATA, s.mainr, &hits);
    CHECK(n >= 1 && strcmp(hits[0].id, s.local->id) == 0);
    free(hits);

    /* 空の検索は全部 */
    n = project_search(s.p, "", SK_ROUTINE | SK_DATA, NULL, &hits);
    CHECK(n == s.p->ndata + s.p->nroutines);
    free(hits);

    CHECK(name_match("velocity", "VEL") == 0);
    CHECK(name_match("max_v", "v") == 1);
    CHECK(name_match("abc", "x") == -1);

    typeref_free(&t);
    project_free(s.p);
}

/* 文字列の初期値を 1 行の入力欄で扱うための \n などの変換 */
static void test_escape(void)
{
    StrBuf sb;
    char *s;

    sb_init(&sb);
    sb_put_escaped(&sb, "a\tb\\c\n");
    CHECK_STR(sb.buf, "a\\tb\\\\c\\n");
    s = str_unescape(sb.buf);
    CHECK_STR(s, "a\tb\\c\n");
    free(s);
    s = str_unescape("%d\\x\\");
    CHECK_STR(s, "%d\\x\\");
    free(s);
    s = str_unescape("");
    CHECK_STR(s, "");
    free(s);
    sb_free(&sb);
}

int main(int argc, char **argv)
{
    if (argc > 1) g_srcdir = argv[1];

    test_ident();
    test_types();
    test_project();
    test_save_load();
    test_load_errors();
    test_edit();
    test_search();
    test_sample_file();
    test_escape();

    printf("\n%d passed, %d failed\n", g_passed, g_failed);
    return g_failed ? 1 : 0;
}
