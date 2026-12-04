/*
 * test_build.c -- コード生成のテスト (外部のツールは使わない)
 *
 *   make test
 *
 * 小さなプログラムを作ってビルドし、実際に動かして
 * 終了コード (exit のシステムコールに渡した値) や出力を確かめる。
 *
 * ゲーマー式普通のプログラミングソフト1号 (Gamer's Programming Soft 1)
 * MIT License
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/core/util.h"
#include "../src/core/project.h"
#include "../src/core/projfile.h"
#include "../src/ir/diag.h"
#include "../src/ir/ir.h"
#include "../src/output/output.h"

static int g_failed = 0;
static int g_passed = 0;

#define CHECK(cond) \
    do { if (cond) { g_passed++; } else { g_failed++; \
         printf("  NG %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

static const char *g_srcdir = ".";
static const char *g_outdir = "build/test_out";
static int g_count = 0;

static void print_diags(const DiagList *dl)
{
    StrBuf sb;
    int i;

    sb_init(&sb);
    for (i = 0; i < dl->n; i++) {
        sb_clear(&sb);
        diag_describe(&dl->items[i], &sb);
        printf("    diag: %s\n", sb.buf);
    }
    sb_free(&sb);
}

/*
 * プロジェクトの文章を組み立てる。
 * data は data 行 (複数行可)、body は 「メイン」ルーチンのチップ行、
 * extra はそのあとに足す行 (ほかのルーチンなど)。
 */
static Project *make_project(int mode, const char *data, const char *body,
                             const char *extra)
{
    StrBuf sb;
    Project *p;
    char err[256];

    sb_init(&sb);
    sb_puts(&sb, "GPS1 format=1\n");
    sb_printf(&sb, "project name=\"t\" mode=%s target=x86_64 next_id=00100\n",
              mode == MODE_OS ? "os" : "app");
    sb_puts(&sb, "module id=00000 name=\"m\"\n");
    sb_puts(&sb, "routine id=00001 name=\"main\" module=00000 scope=global conv=none\n");
    sb_puts(&sb, body);
    sb_puts(&sb, "endroutine\n");
    if (extra) sb_puts(&sb, extra);
    if (data) sb_puts(&sb, data);
    p = project_read(sb.buf, err, sizeof(err));
    if (p == NULL) printf("  read error: %s\n%s", err, sb.buf);
    sb_free(&sb);
    return p;
}

/*
 * ビルドして動かし、終了コードを返す (ビルドに失敗したら -100)。
 * out があれば出力を入れる。
 */
static int build_and_run(Project *p, StrBuf *out)
{
    char path[512];
    BuildResult res;
    DiagList dl;
    int rc;
    StrBuf tmp;
    char *argv[2];

    g_count++;
    snprintf(path, sizeof(path), "%s/t%d.gps1", g_outdir, g_count);
    diag_init(&dl);
    rc = build_project(p, path, g_outdir, &res, &dl);
    if (rc != 0) {
        printf("  build failed (t%d)\n", g_count);
        print_diags(&dl);
        if (res.listing) printf("%s", res.listing);
        build_result_free(&res);
        diag_free(&dl);
        return -100;
    }
    sb_init(&tmp);
    argv[0] = res.out_path;
    argv[1] = NULL;
    rc = run_command(argv, out ? out : &tmp, 10);
    sb_free(&tmp);
    build_result_free(&res);
    diag_free(&dl);
    return rc;
}

/* body の最後に rdi を終了コードにして exit する行を足して動かす */
static int run_exit(const char *data, const char *body, const char *extra)
{
    StrBuf b;
    Project *p;
    int rc;

    sb_init(&b);
    sb_puts(&b, body);
    sb_puts(&b, "chip op=syscall a=\"imm:60\"\n");
    p = make_project(MODE_APP, data, b.buf, extra);
    sb_free(&b);
    if (p == NULL) return -101;
    rc = build_and_run(p, NULL);
    project_free(p);
    return rc;
}

/* ビルド前のチェックで出る最初の診断の番号 (出なければ 0) */
static int first_diag(int mode, const char *data, const char *body)
{
    Project *p;
    StrBuf sb;
    DiagList dl;
    int code;

    p = make_project(mode, data, body, NULL);
    if (p == NULL) return -1;
    sb_init(&sb);
    diag_init(&dl);
    generate_listing(p, NULL, &sb, &dl);
    code = dl.n > 0 ? dl.items[0].code : 0;
    sb_free(&sb);
    diag_free(&dl);
    project_free(p);
    return code;
}

/* ---------------------------------------------------------------- */

static void test_hello(void)
{
    Project *p;
    char path[512];
    char err[256];
    StrBuf out;
    int rc;

    printf("hello\n");
    snprintf(path, sizeof(path), "%s/samples/hello.gps1", g_srcdir);
    p = project_load(path, err, sizeof(err));
    CHECK(p != NULL);
    if (p == NULL) { printf("  %s\n", err); return; }
    sb_init(&out);
    rc = build_and_run(p, &out);
    CHECK(rc == 0);
    CHECK(out.buf != NULL && strcmp(out.buf, "Hello, World!\n") == 0);
    if (out.buf && strcmp(out.buf, "Hello, World!\n") != 0) printf("  out=[%s]\n", out.buf);
    sb_free(&out);
    project_free(p);

    snprintf(path, sizeof(path), "%s/samples/sample.gps1", g_srcdir);
    p = project_load(path, err, sizeof(err));
    CHECK(p != NULL);
    if (p == NULL) { printf("  %s\n", err); return; }
    CHECK(build_and_run(p, NULL) == 0);
    project_free(p);
}

static void test_arith(void)
{
    printf("arith\n");
    /* 10 + 5 - 3 = 12 */
    CHECK(run_exit(NULL,
        "chip op=copy a=\"reg:rax\" b=\"imm:10\"\n"
        "chip op=add a=\"reg:rax\" b=\"imm:5\"\n"
        "chip op=sub a=\"reg:rax\" b=\"imm:3\"\n"
        "chip op=copy a=\"reg:rdi\" b=\"reg:rax\"\n", NULL) == 12);

    /* s32: -7 * 6 = -42, neg → 42, sext で 64bit に */
    CHECK(run_exit(
        "data id=00010 name=\"x\" module=00000 scope=global kind=var type=s32 init=\"-7\"\n",
        "chip op=mul_s a=\"data:00010\" b=\"imm:6\"\n"
        "chip op=neg a=\"data:00010\"\n"
        "chip op=sext a=\"reg:rdi\" b=\"data:00010\"\n", NULL) == 42);

    /* s64: -100 / 7 = -14 → neg → 14 */
    CHECK(run_exit(
        "data id=00010 name=\"a\" module=00000 scope=global kind=var type=s64 init=\"-100\"\n",
        "chip op=div_s a=\"data:00010\" b=\"imm:7\"\n"
        "chip op=neg a=\"data:00010\"\n"
        "chip op=copy a=\"reg:rdi\" b=\"data:00010\"\n", NULL) == 14);

    /* s64: -100 % 7 = -2 → +10 = 8 */
    CHECK(run_exit(
        "data id=00010 name=\"a\" module=00000 scope=global kind=var type=s64 init=\"-100\"\n",
        "chip op=mod_s a=\"data:00010\" b=\"imm:7\"\n"
        "chip op=add a=\"data:00010\" b=\"imm:10\"\n"
        "chip op=copy a=\"reg:rdi\" b=\"data:00010\"\n", NULL) == 8);

    /* u16: 1000 / 3 = 333 (77 + 256)、 1000 % 7 = 6 */
    CHECK(run_exit(
        "data id=00010 name=\"a\" module=00000 scope=global kind=var type=u16 init=\"1000\"\n",
        "chip op=div_u a=\"data:00010\" b=\"imm:3\"\n"
        "chip op=zext a=\"reg:rdi\" b=\"data:00010\"\n", NULL) == 77);
    CHECK(run_exit(
        "data id=00010 name=\"a\" module=00000 scope=global kind=var type=u8 init=\"200\"\n"
        "data id=00011 name=\"b\" module=00000 scope=global kind=var type=u8 init=\"7\"\n",
        "chip op=mod_u a=\"data:00010\" b=\"data:00011\"\n"
        "chip op=zext a=\"reg:rdi\" b=\"data:00010\"\n", NULL) == 4);

    /* u8 の掛け算: 20 * 3 = 60 */
    CHECK(run_exit(
        "data id=00010 name=\"a\" module=00000 scope=global kind=var type=u8 init=\"20\"\n",
        "chip op=mul_u a=\"data:00010\" b=\"imm:3\"\n"
        "chip op=zext a=\"reg:rdi\" b=\"data:00010\"\n", NULL) == 60);

    /* r8〜r15 と 16bit: 1000 + 234 = 1234 (下位 8bit は 210) */
    CHECK(run_exit(NULL,
        "chip op=copy a=\"reg:r12w\" b=\"imm:1000\"\n"
        "chip op=add a=\"reg:r12w\" b=\"imm:234\"\n"
        "chip op=zext a=\"reg:rdi\" b=\"reg:r12w\"\n", NULL) == 210);

    /* 32bit に入らない数: 5000000000 - 4999999990 = 10 */
    CHECK(run_exit(NULL,
        "chip op=copy a=\"reg:r13\" b=\"imm:5000000000\"\n"
        "chip op=sub a=\"reg:r13\" b=\"imm:4999999990\"\n"
        "chip op=copy a=\"reg:rdi\" b=\"reg:r13\"\n", NULL) == 10);

    /* 8bit レジスタ (sil・r9b) */
    CHECK(run_exit(NULL,
        "chip op=copy a=\"reg:rsi\" b=\"imm:0\"\n"
        "chip op=copy a=\"reg:sil\" b=\"imm:200\"\n"
        "chip op=copy a=\"reg:r9b\" b=\"imm:50\"\n"
        "chip op=add a=\"reg:sil\" b=\"reg:r9b\"\n"
        "chip op=copy a=\"reg:rdi\" b=\"reg:rsi\"\n", NULL) == 250);

    /* レジスタどうしの割り算 (rdx・rax を使う) */
    CHECK(run_exit(NULL,
        "chip op=copy a=\"reg:rbx\" b=\"imm:91\"\n"
        "chip op=copy a=\"reg:rcx\" b=\"imm:7\"\n"
        "chip op=div_u a=\"reg:rbx\" b=\"reg:rcx\"\n"
        "chip op=copy a=\"reg:rdi\" b=\"reg:rbx\"\n", NULL) == 13);
}

static void test_bits(void)
{
    printf("bits\n");
    /* 1 << 5 = 32、 >> 2 (データでビット数) = 8 */
    CHECK(run_exit(
        "data id=00010 name=\"n\" module=00000 scope=global kind=var type=u8 init=\"2\"\n",
        "chip op=copy a=\"reg:rax\" b=\"imm:1\"\n"
        "chip op=shl a=\"reg:rax\" b=\"imm:5\"\n"
        "chip op=shr a=\"reg:rax\" b=\"data:00010\"\n"
        "chip op=copy a=\"reg:rdi\" b=\"reg:rax\"\n", NULL) == 8);

    /* -64 >> 3 (算術) = -8 → neg 8 */
    CHECK(run_exit(NULL,
        "chip op=copy a=\"reg:rdi\" b=\"imm:-64\"\n"
        "chip op=sar a=\"reg:rdi\" b=\"imm:3\"\n"
        "chip op=neg a=\"reg:rdi\"\n", NULL) == 8);

    /* u8 0x81 を左に 1 回転 = 0x03、右に 2 回転 = 0xC0 */
    CHECK(run_exit(
        "data id=00010 name=\"r\" module=00000 scope=global kind=var type=u8 init=\"129\"\n",
        "chip op=rol a=\"data:00010\" b=\"imm:1\"\n"
        "chip op=zext a=\"reg:rdi\" b=\"data:00010\"\n", NULL) == 3);
    CHECK(run_exit(
        "data id=00010 name=\"r\" module=00000 scope=global kind=var type=u8 init=\"3\"\n",
        "chip op=ror a=\"data:00010\" b=\"imm:2\"\n"
        "chip op=zext a=\"reg:rdi\" b=\"data:00010\"\n", NULL) == 0xC0);

    /* (0xF0 and 0x3C) or 0x01 xor 0x10 = 0x30|1 ^ 0x10 = 0x21 */
    CHECK(run_exit(NULL,
        "chip op=copy a=\"reg:rdi\" b=\"imm:240\"\n"
        "chip op=and a=\"reg:rdi\" b=\"imm:60\"\n"
        "chip op=or a=\"reg:rdi\" b=\"imm:1\"\n"
        "chip op=xor a=\"reg:rdi\" b=\"imm:16\"\n", NULL) == 0x21);

    /* not 0xF0 (u8) = 0x0F */
    CHECK(run_exit(
        "data id=00010 name=\"v\" module=00000 scope=global kind=var type=u8 init=\"240\"\n",
        "chip op=not a=\"data:00010\"\n"
        "chip op=zext a=\"reg:rdi\" b=\"data:00010\"\n", NULL) == 0x0F);

    /* bts 3、btr 0、bt 3 で分岐 */
    CHECK(run_exit(
        "data id=00010 name=\"v\" module=00000 scope=global kind=var type=u32 init=\"1\"\n",
        "chip op=bts a=\"data:00010\" b=\"imm:3\"\n"
        "chip op=btr a=\"data:00010\" b=\"imm:0\"\n"
        "chip op=copy a=\"reg:rdi\" b=\"imm:1\"\n"
        "chip op=bt a=\"data:00010\" b=\"imm:3\"\n"
        "chip op=jcc cond=lt_u a=\"label:00050\"\n"
        "chip op=copy a=\"reg:rdi\" b=\"imm:2\"\n"
        "chip op=label a=\"label:00050\" b=\"text:set\"\n"
        "chip op=zext a=\"reg:rsi\" b=\"data:00010\"\n"
        "chip op=add a=\"reg:rdi\" b=\"reg:rsi\"\n", NULL) == 9);

    /* sext: u8 データ 0xFE を s として読む (-2) → neg → 2 */
    CHECK(run_exit(
        "data id=00010 name=\"v\" module=00000 scope=global kind=var type=s8 init=\"-2\"\n",
        "chip op=sext a=\"reg:rdi\" b=\"data:00010\"\n"
        "chip op=neg a=\"reg:rdi\"\n", NULL) == 2);
}

static void test_flow(void)
{
    printf("flow\n");
    /* 1 から 10 までの合計 = 55 */
    CHECK(run_exit(
        "data id=00010 name=\"i\" module=00000 scope=routine routine=00001 role=local kind=var type=s32\n"
        "data id=00011 name=\"sum\" module=00000 scope=global kind=var type=s64\n",
        "chip op=copy a=\"data:00010\" b=\"imm:1\"\n"
        "chip op=label a=\"label:00050\" b=\"text:loop\"\n"
        "chip op=sext a=\"reg:rax\" b=\"data:00010\"\n"
        "chip op=add a=\"data:00011\" b=\"reg:rax\"\n"
        "chip op=add a=\"data:00010\" b=\"imm:1\"\n"
        "chip op=cmp a=\"data:00010\" b=\"imm:10\"\n"
        "chip op=jcc cond=le_s a=\"label:00050\"\n"
        "chip op=copy a=\"reg:rdi\" b=\"data:00011\"\n", NULL) == 55);

    /* jmp で飛ばす */
    CHECK(run_exit(NULL,
        "chip op=copy a=\"reg:rdi\" b=\"imm:5\"\n"
        "chip op=jmp a=\"label:00050\"\n"
        "chip op=copy a=\"reg:rdi\" b=\"imm:99\"\n"
        "chip op=label a=\"label:00050\" b=\"text:skip\"\n", NULL) == 5);

    /* 符号なし比較: 200 > 100 (u8) */
    CHECK(run_exit(
        "data id=00010 name=\"v\" module=00000 scope=global kind=var type=u8 init=\"200\"\n",
        "chip op=copy a=\"reg:rdi\" b=\"imm:1\"\n"
        "chip op=cmp a=\"data:00010\" b=\"imm:100\"\n"
        "chip op=jcc cond=gt_u a=\"label:00050\"\n"
        "chip op=copy a=\"reg:rdi\" b=\"imm:2\"\n"
        "chip op=label a=\"label:00050\" b=\"text:big\"\n", NULL) == 1);

    /* 別のルーチンを呼ぶ (データを 3 回 7 増やす) */
    CHECK(run_exit(
        "data id=00010 name=\"v\" module=00000 scope=global kind=var type=u64\n",
        "chip op=call_routine a=\"routine:00002\"\n"
        "chip op=call_routine a=\"routine:00002\"\n"
        "chip op=call_routine a=\"routine:00002\"\n"
        "chip op=copy a=\"reg:rdi\" b=\"data:00010\"\n",
        "routine id=00002 name=\"add7\" module=00000 scope=global conv=none\n"
        "chip op=add a=\"data:00010\" b=\"imm:7\"\n"
        "endroutine\n") == 21);

    /* xchg */
    CHECK(run_exit(
        "data id=00010 name=\"v\" module=00000 scope=global kind=var type=u64 init=\"33\"\n",
        "chip op=copy a=\"reg:rdi\" b=\"imm:1\"\n"
        "chip op=xchg a=\"reg:rdi\" b=\"data:00010\"\n", NULL) == 33);
}

static void test_memory(void)
{
    printf("memory\n");
    /* 配列のアドレスを取り、2 番目の要素 (u16) に 300 を書いて読む → 300 = 44 + 256 */
    CHECK(run_exit(
        "data id=00010 name=\"arr\" module=00000 scope=global kind=var type=u16 dims=4\n",
        "chip op=addr a=\"reg:rbx\" b=\"data:00010\"\n"
        "chip op=add a=\"reg:rbx\" b=\"imm:2\"\n"
        "chip op=copy a=\"reg:ax\" b=\"imm:300\"\n"
        "chip op=store_ind a=\"reg:rbx\" b=\"reg:ax\"\n"
        "chip op=copy a=\"reg:rdi\" b=\"imm:0\"\n"
        "chip op=load_ind a=\"reg:di\" b=\"reg:rbx\"\n", NULL) == 44);

    /* 定数と文字列とバイト列 */
    CHECK(run_exit(
        "data id=00010 name=\"c\" module=00000 scope=global kind=const type=u16 init=\"260\"\n",
        "chip op=zext a=\"reg:rdi\" b=\"data:00010\"\n", NULL) == 4);
    CHECK(run_exit(
        "data id=00010 name=\"s\" module=00000 scope=global kind=string type=u8 init=\"AB\"\n",
        "chip op=addr a=\"reg:rbx\" b=\"data:00010\"\n"
        "chip op=add a=\"reg:rbx\" b=\"imm:1\"\n"
        "chip op=copy a=\"reg:rdi\" b=\"imm:0\"\n"
        "chip op=load_ind a=\"reg:dil\" b=\"reg:rbx\"\n", NULL) == 'B');
    CHECK(run_exit(
        "data id=00010 name=\"b\" module=00000 scope=global kind=bytes type=u8 dims=3 init=\"0x05 0x0A 0x7F\"\n",
        "chip op=addr a=\"reg:rbx\" b=\"data:00010\"\n"
        "chip op=add a=\"reg:rbx\" b=\"imm:2\"\n"
        "chip op=copy a=\"reg:rdi\" b=\"imm:0\"\n"
        "chip op=load_ind a=\"reg:dil\" b=\"reg:rbx\"\n", NULL) == 0x7F);
}

static void test_diags(void)
{
    printf("diags\n");
    CHECK(first_diag(MODE_APP,
        "data id=00010 name=\"arr\" module=00000 scope=global kind=var type=u8 dims=4\n",
        "chip op=copy a=\"data:00010\" b=\"imm:0\"\n") == DG_AGGREGATE);
    CHECK(first_diag(MODE_APP,
        "data id=00010 name=\"c\" module=00000 scope=global kind=const type=u8 init=\"1\"\n",
        "chip op=add a=\"data:00010\" b=\"imm:1\"\n") == DG_WRITE_CONST);
    CHECK(first_diag(MODE_APP, NULL, "chip op=hlt\n") == DG_NOT_IN_APP);
    CHECK(first_diag(MODE_APP,
        "data id=00010 name=\"v\" module=00000 scope=global kind=var type=u8 init=\"300\"\n",
        "chip op=ret\n") == DG_BAD_INIT);
    CHECK(first_diag(MODE_APP,
        "data id=00010 name=\"v\" module=00000 scope=global kind=var type=u32\n",
        "chip op=copy a=\"reg:rax\" b=\"data:00010\"\n") == DG_SIZE_MISMATCH);
    CHECK(first_diag(MODE_APP,
        "data id=00010 name=\"v\" module=00000 scope=global kind=var type=u32\n",
        "chip op=load_ind a=\"reg:eax\" b=\"data:00010\"\n") == DG_NEED_64BIT);
    CHECK(first_diag(MODE_APP, NULL,
        "chip op=jcc cond=eq a=\"label:00077\"\n") == DG_CHECK);
    CHECK(first_diag(MODE_APP, NULL,
        "chip op=add a=\"reg:eax\" b=\"imm:9999999999\"\n") == DG_IMM_TOO_BIG);
    CHECK(first_diag(MODE_APP, NULL, "chip op=ret\n") == 0);
}

static void test_os_mode(void)
{
    Project *p;
    char path[512];
    BuildResult res;
    DiagList dl;
    FILE *f;
    unsigned char buf[16];
    size_t n;

    printf("os mode\n");
    p = make_project(MODE_OS,
        "data id=00010 name=\"v\" module=00000 scope=global kind=var type=u16 init=\"513\"\n",
        "chip op=org a=\"imm:31744\"\n"
        "chip op=cli\n"
        "chip op=emit_bytes a=\"text:0x90 0x90\"\n"
        "chip op=push a=\"reg:rax\"\n"
        "chip op=pop a=\"reg:rbx\"\n"
        "chip op=in a=\"reg:al\" b=\"imm:96\"\n"
        "chip op=out a=\"imm:128\" b=\"reg:al\"\n"
        "chip op=int a=\"imm:3\"\n"
        "chip op=sti\n"
        "chip op=align a=\"imm:4\"\n"
        "chip op=hlt\n", NULL);
    CHECK(p != NULL);
    if (p == NULL) return;
    g_count++;
    snprintf(path, sizeof(path), "%s/os%d.gps1", g_outdir, g_count);
    diag_init(&dl);
    CHECK(build_project(p, path, g_outdir, &res, &dl) == 0);
    if (dl.n) print_diags(&dl);
    if (res.out_path) {
        f = fopen(res.out_path, "rb");
        CHECK(f != NULL);
        if (f) {
            n = fread(buf, 1, sizeof(buf), f);
            fclose(f);
            CHECK(n >= 4);
            CHECK(buf[0] == 0xFA);              /* cli */
            CHECK(buf[1] == 0x90 && buf[2] == 0x90);
        }
    }
    build_result_free(&res);
    diag_free(&dl);
    project_free(p);
}

/* すべての命令 (OS開発用で使えるもの) がアセンブルできるか */
static void test_all_ops(void)
{
    static const char *body =
        "chip op=comment a=\"text:all\"\n"
        "chip op=label a=\"label:00050\" b=\"text:top\"\n"
        "chip op=copy a=\"data:00010\" b=\"imm:1\"\n"
        "chip op=add a=\"data:00010\" b=\"data:00011\"\n"
        "chip op=sub a=\"reg:eax\" b=\"data:00010\"\n"
        "chip op=mul_s a=\"data:00012\" b=\"data:00012\"\n"
        "chip op=mul_u a=\"reg:bx\" b=\"imm:3\"\n"
        "chip op=div_s a=\"reg:rbx\" b=\"data:00012\"\n"
        "chip op=div_u a=\"data:00013\" b=\"reg:cl\"\n"
        "chip op=mod_s a=\"data:00012\" b=\"imm:5\"\n"
        "chip op=mod_u a=\"reg:r8d\" b=\"reg:r9d\"\n"
        "chip op=neg a=\"data:00012\"\n"
        "chip op=shl a=\"data:00012\" b=\"reg:cl\"\n"
        "chip op=shr a=\"reg:r8\" b=\"data:00013\"\n"
        "chip op=sar a=\"data:00012\" b=\"imm:1\"\n"
        "chip op=rol a=\"reg:ax\" b=\"imm:4\"\n"
        "chip op=ror a=\"data:00013\" b=\"reg:dl\"\n"
        "chip op=and a=\"data:00010\" b=\"imm:15\"\n"
        "chip op=or a=\"data:00010\" b=\"reg:eax\"\n"
        "chip op=xor a=\"reg:rax\" b=\"reg:rax\"\n"
        "chip op=not a=\"reg:r15\"\n"
        "chip op=bt a=\"data:00012\" b=\"imm:2\"\n"
        "chip op=bts a=\"reg:rax\" b=\"reg:rcx\"\n"
        "chip op=btr a=\"data:00010\" b=\"reg:ecx\"\n"
        "chip op=sext a=\"reg:rax\" b=\"data:00013\"\n"
        "chip op=zext a=\"data:00012\" b=\"reg:bl\"\n"
        "chip op=xchg a=\"data:00012\" b=\"data:00014\"\n"
        "chip op=addr a=\"reg:rsi\" b=\"data:00015\"\n"
        "chip op=load_ind a=\"data:00012\" b=\"reg:rsi\"\n"
        "chip op=store_ind a=\"data:00014\" b=\"imm:7\"\n"
        "chip op=cmp a=\"data:00010\" b=\"data:00011\"\n"
        "chip op=jcc cond=ne a=\"label:00050\"\n"
        "chip op=jmp a=\"reg:rax\"\n"
        "chip op=call a=\"label:00050\"\n"
        "chip op=push a=\"data:00012\"\n"
        "chip op=pop a=\"data:00014\"\n"
        "chip op=call_routine a=\"routine:00002\"\n"
        "chip op=nop\n"
        "chip op=emit_bytes a=\"text:0xEB 0xFE\"\n"
        "chip op=align a=\"imm:16\"\n"
        "chip op=int a=\"imm:16\"\n"
        "chip op=cli\n"
        "chip op=sti\n"
        "chip op=hlt\n"
        "chip op=in a=\"reg:ax\" b=\"reg:dx\"\n"
        "chip op=out a=\"reg:dx\" b=\"reg:eax\"\n"
        "chip op=ret\n";
    static const char *data =
        "data id=00010 name=\"a\" module=00000 scope=global kind=var type=u32\n"
        "data id=00011 name=\"b\" module=00000 scope=global kind=const type=u32 init=\"5\"\n"
        "data id=00012 name=\"c\" module=00000 scope=global kind=var type=s64 init=\"-1\"\n"
        "data id=00013 name=\"d\" module=00000 scope=global kind=var type=u8 init=\"255\"\n"
        "data id=00014 name=\"e\" module=00000 scope=global kind=var type=s64\n"
        "data id=00015 name=\"f\" module=00000 scope=global kind=var type=struct:00020 dims=2,3\n"
        "struct id=00020 name=\"P\" module=00000 scope=global\n"
        "member name=\"x\" type=s32\n"
        "member name=\"y\" type=u8\n"
        "endstruct\n";
    Project *p;
    BuildResult res;
    DiagList dl;
    char path[512];

    printf("all ops\n");
    p = make_project(MODE_OS, data, body,
        "routine id=00002 name=\"sub\" module=00000 scope=file conv=none\n"
        "chip op=ret\n"
        "endroutine\n");
    CHECK(p != NULL);
    if (p == NULL) return;
    g_count++;
    snprintf(path, sizeof(path), "%s/all%d.gps1", g_outdir, g_count);
    diag_init(&dl);
    CHECK(build_project(p, path, g_outdir, &res, &dl) == 0);
    if (dl.n) {
        print_diags(&dl);
        if (res.listing) printf("%s", res.listing);
    }
    build_result_free(&res);
    diag_free(&dl);
    project_free(p);
}


/* ---------------------------------------------------------------- */
/* 段階 5: 呼び出し規約 */

/* 引数 a, b を足して返すルーチン (System V) */
#define ADD_ROUTINE \
    "routine id=00002 name=\"add\" module=00000 scope=global conv=sysv\n" \
    "chip op=copy a=\"data:00020\" b=\"data:00021\"\n" \
    "chip op=add a=\"data:00020\" b=\"data:00022\"\n" \
    "endroutine\n" \
    "data id=00021 name=\"a\" module=00000 scope=routine routine=00002 role=param kind=var type=s64\n" \
    "data id=00022 name=\"b\" module=00000 scope=routine routine=00002 role=param kind=var type=s64\n" \
    "data id=00020 name=\"r\" module=00000 scope=routine routine=00002 role=return kind=var type=s64\n"

/* 8 個 (または 7 個) の引数を 2 進数として並べる: r = p1 p2 p3 ... (s32) */
static const char *bits_routine(int n, StrBuf *sb)
{
    int i;

    sb_clear(sb);
    sb_puts(sb, "routine id=00003 name=\"bits\" module=00000 scope=global conv=sysv\n");
    sb_puts(sb, "chip op=copy a=\"data:00030\" b=\"imm:0\"\n");
    for (i = 0; i < n; i++) {
        sb_puts(sb, "chip op=shl a=\"data:00030\" b=\"imm:1\"\n");
        sb_printf(sb, "chip op=add a=\"data:00030\" b=\"data:%05d\"\n", 31 + i);
    }
    sb_puts(sb, "endroutine\n");
    sb_puts(sb, "data id=00030 name=\"r\" module=00000 scope=routine routine=00003 role=return kind=var type=s32\n");
    for (i = 0; i < n; i++)
        sb_printf(sb, "data id=%05d name=\"p%d\" module=00000 scope=routine routine=00003 "
                  "role=param kind=var type=s32\n", 31 + i, i + 1);
    return sb->buf;
}

static void test_calls(void)
{
    StrBuf sb;

    printf("calls\n");
    sb_init(&sb);

    /* 引数 2 つ・戻り値 */
    CHECK(run_exit(NULL,
        "chip op=call_routine a=\"routine:00002\" b=\"reg:rdi\" arg1=\"imm:30\" arg2=\"imm:12\"\n",
        ADD_ROUTINE) == 42);
    /* 戻り値をデータに、引数にデータとレジスタ */
    CHECK(run_exit(
        "data id=00010 name=\"x\" module=00000 scope=global kind=var type=s64 init=\"-8\"\n"
        "data id=00011 name=\"y\" module=00000 scope=global kind=var type=s64\n",
        "chip op=copy a=\"reg:rbx\" b=\"imm:50\"\n"
        "chip op=call_routine a=\"routine:00002\" b=\"data:00011\" arg1=\"data:00010\" arg2=\"reg:rbx\"\n"
        "chip op=copy a=\"reg:rdi\" b=\"data:00011\"\n",
        ADD_ROUTINE) == 42);

    /* 7 個目からはスタックで渡す (8 個 = 偶数、7 個 = 奇数で詰め物あり) */
    CHECK(run_exit(NULL,
        "chip op=call_routine a=\"routine:00003\" b=\"reg:edi\" arg1=\"imm:1\" arg2=\"imm:0\" "
        "arg3=\"imm:1\" arg4=\"imm:1\" arg5=\"imm:0\" arg6=\"imm:0\" arg7=\"imm:1\" arg8=\"imm:1\"\n",
        bits_routine(8, &sb)) == 179);
    CHECK(run_exit(NULL,
        "chip op=call_routine a=\"routine:00003\" b=\"reg:edi\" arg1=\"imm:1\" arg2=\"imm:0\" "
        "arg3=\"imm:1\" arg4=\"imm:1\" arg5=\"imm:0\" arg6=\"imm:0\" arg7=\"imm:1\"\n",
        bits_routine(7, &sb)) == 89);

    /* 再帰 (ローカルがスタックにあるので呼ぶたびに別): 5! = 120 */
    CHECK(run_exit(NULL,
        "chip op=call_routine a=\"routine:00004\" b=\"reg:rdi\" arg1=\"imm:5\"\n",
        "routine id=00004 name=\"fact\" module=00000 scope=global conv=sysv\n"
        "chip op=copy a=\"data:00040\" b=\"imm:1\"\n"
        "chip op=cmp a=\"data:00041\" b=\"imm:1\"\n"
        "chip op=jcc cond=le_u a=\"label:00045\"\n"
        "chip op=copy a=\"data:00042\" b=\"data:00041\"\n"
        "chip op=sub a=\"data:00042\" b=\"imm:1\"\n"
        "chip op=call_routine a=\"routine:00004\" b=\"data:00040\" arg1=\"data:00042\"\n"
        "chip op=mul_u a=\"data:00040\" b=\"data:00041\"\n"
        "chip op=label a=\"label:00045\" b=\"text:done\"\n"
        "chip op=ret\n"
        "endroutine\n"
        "data id=00041 name=\"n\" module=00000 scope=routine routine=00004 role=param kind=var type=u64\n"
        "data id=00040 name=\"r\" module=00000 scope=routine routine=00004 role=return kind=var type=u64\n"
        "data id=00042 name=\"t\" module=00000 scope=routine routine=00004 role=local kind=var type=u64\n")
        == 120);

    /* Uses: 呼ばれた側が rbx・r12 を壊しても元に戻る */
    CHECK(run_exit(NULL,
        "chip op=copy a=\"reg:rbx\" b=\"imm:5\"\n"
        "chip op=copy a=\"reg:r12\" b=\"imm:7\"\n"
        "chip op=call_routine a=\"routine:00005\"\n"
        "chip op=copy a=\"reg:rdi\" b=\"reg:rbx\"\n"
        "chip op=add a=\"reg:rdi\" b=\"reg:r12\"\n",
        "routine id=00005 name=\"clobber\" module=00000 scope=global conv=none uses=\"rbx, r12\"\n"
        "chip op=copy a=\"reg:rbx\" b=\"imm:100\"\n"
        "chip op=copy a=\"reg:r12\" b=\"imm:100\"\n"
        "endroutine\n") == 12);

    /* ローカルの初期値は呼ぶたびに入る (40 + 2 を 2 回呼んでも 42) */
    CHECK(run_exit(NULL,
        "chip op=call_routine a=\"routine:00006\" b=\"reg:rdi\"\n"
        "chip op=call_routine a=\"routine:00006\" b=\"reg:rdi\"\n",
        "routine id=00006 name=\"f\" module=00000 scope=global conv=sysv\n"
        "chip op=add a=\"data:00061\" b=\"imm:2\"\n"
        "chip op=copy a=\"data:00060\" b=\"data:00061\"\n"
        "endroutine\n"
        "data id=00060 name=\"r\" module=00000 scope=routine routine=00006 role=return kind=var type=s32\n"
        "data id=00061 name=\"v\" module=00000 scope=routine routine=00006 role=local kind=var type=s32 init=\"40\"\n")
        == 42);

    /* 戻り値の符号拡張: s8 の -1 を s64 に入れて +43 = 42 */
    CHECK(run_exit(
        "data id=00010 name=\"y\" module=00000 scope=global kind=var type=s64\n",
        "chip op=call_routine a=\"routine:00007\" b=\"data:00010\"\n"
        "chip op=copy a=\"reg:rdi\" b=\"data:00010\"\n"
        "chip op=add a=\"reg:rdi\" b=\"imm:43\"\n",
        "routine id=00007 name=\"m1\" module=00000 scope=global conv=sysv\n"
        "endroutine\n"
        "data id=00070 name=\"r\" module=00000 scope=routine routine=00007 role=return kind=var type=s8 init=\"-1\"\n")
        == 42);

    /* 大きなローカル (128 バイトより大) も毎回 0 になる */
    CHECK(run_exit(NULL,
        "chip op=call_routine a=\"routine:00008\"\n"
        "chip op=call_routine a=\"routine:00009\" b=\"reg:rdi\"\n",
        "routine id=00008 name=\"dirty\" module=00000 scope=global conv=none\n"
        "chip op=addr a=\"reg:rax\" b=\"data:00080\"\n"
        "chip op=add a=\"reg:rax\" b=\"imm:160\"\n"
        "chip op=store_ind a=\"reg:rax\" b=\"imm:-1\"\n"
        "endroutine\n"
        "routine id=00009 name=\"read\" module=00000 scope=global conv=sysv\n"
        "chip op=addr a=\"reg:rax\" b=\"data:00090\"\n"
        "chip op=add a=\"reg:rax\" b=\"imm:160\"\n"
        "chip op=load_ind a=\"data:00091\" b=\"reg:rax\"\n"
        "endroutine\n"
        "data id=00080 name=\"arr\" module=00000 scope=routine routine=00008 role=local kind=var type=u64 dims=30\n"
        "data id=00090 name=\"arr\" module=00000 scope=routine routine=00009 role=local kind=var type=u64 dims=30\n"
        "data id=00091 name=\"r\" module=00000 scope=routine routine=00009 role=return kind=var type=u64\n")
        == 0);

    /* ローカルの文字列を write で出す */
    {
        Project *p = make_project(MODE_APP, NULL,
            "chip op=call_routine a=\"routine:00002\"\n",
            "routine id=00002 name=\"say\" module=00000 scope=global conv=none\n"
            "chip op=copy a=\"reg:rdi\" b=\"imm:1\"\n"
            "chip op=addr a=\"reg:rsi\" b=\"data:00020\"\n"
            "chip op=copy a=\"reg:rdx\" b=\"imm:9\"\n"
            "chip op=syscall a=\"imm:1\"\n"
            "endroutine\n"
            "data id=00020 name=\"s\" module=00000 scope=routine routine=00002 role=local kind=string type=u8 dims=12 init=\"on stack\\n\"\n");
        StrBuf out;
        CHECK(p != NULL);
        if (p != NULL) {
            sb_init(&out);
            CHECK(build_and_run(p, &out) == 0);
            CHECK(out.buf != NULL && strcmp(out.buf, "on stack\n") == 0);
            sb_free(&out);
            project_free(p);
        }
    }
    sb_free(&sb);
}

/* libc の関数を呼ぶ (動的リンク) */
static void test_extern(void)
{
    Project *p;
    StrBuf out;
    char path[512];
    char err[256];

    printf("extern (libc)\n");
    p = make_project(MODE_APP,
        "data id=00010 name=\"msg\" module=00000 scope=global kind=string type=u8 dims=16 init=\"hello libc\"\n"
        "data id=00011 name=\"fmt\" module=00000 scope=global kind=string type=u8 dims=32 init=\"%d + %d = %ld\\n\"\n"
        "data id=00012 name=\"x\" module=00000 scope=global kind=var type=s64 init=\"42\"\n"
        "data id=00013 name=\"n\" module=00000 scope=global kind=var type=s32\n",
        "chip op=call_extern a=\"extern:00020\" b=\"data:00013\" arg1=\"data:00010\"\n"
        "chip op=call_extern a=\"extern:00021\" arg1=\"data:00011\" arg2=\"imm:40\" arg3=\"imm:2\" arg4=\"data:00012\"\n"
        "chip op=ret\n",
        "extern id=00020 name=\"puts\" module=00000 symbol=\"puts\" library=\"libc.so.6\" conv=sysv ret=s32\n"
        "  param name=\"s\" type=u64\n"
        "endextern\n"
        "extern id=00021 name=\"printf\" module=00000 symbol=\"printf\" library=\"libc.so.6\" conv=sysv variadic=1 ret=s32\n"
        "  param name=\"format\" type=u64\n"
        "endextern\n");
    CHECK(p != NULL);
    if (p != NULL) {
        sb_init(&out);
        CHECK(build_and_run(p, &out) == 0);
        CHECK(out.buf != NULL && strcmp(out.buf, "hello libc\n40 + 2 = 42\n") == 0);
        if (out.buf && strcmp(out.buf, "hello libc\n40 + 2 = 42\n") != 0) printf("  out=[%s]\n", out.buf);
        sb_free(&out);
        project_free(p);
    }

    /* 始まりのルーチンの戻り値が終了コードになる */
    p = make_project(MODE_APP, NULL, "",
        "routine id=00002 name=\"seven\" module=00000 scope=global conv=sysv\n"
        "endroutine\n"
        "data id=00030 name=\"r\" module=00000 scope=routine routine=00002 role=return kind=var type=s32 init=\"7\"\n");
    if (p != NULL) {
        free(p->entry_id);
        p->entry_id = xstrdup("00002");
        CHECK(build_and_run(p, NULL) == 7);
        project_free(p);
    }

    /* サンプル */
    snprintf(path, sizeof(path), "%s/samples/libc.gps1", g_srcdir);
    p = project_load(path, err, sizeof(err));
    CHECK(p != NULL);
    if (p == NULL) { printf("  %s\n", err); return; }
    sb_init(&out);
    CHECK(build_and_run(p, &out) == 0);
    CHECK(out.buf != NULL && strstr(out.buf, "10! = 3628800") != NULL);
    if (out.buf && strstr(out.buf, "10! = 3628800") == NULL) printf("  out=[%s]\n", out.buf);
    sb_free(&out);
    project_free(p);
}

static void test_call_diags(void)
{
    printf("call diags\n");
    CHECK(first_diag(MODE_OS, NULL,
        "chip op=call_extern a=\"extern:00020\"\n"
        "endroutine\n"
        "extern id=00020 name=\"f\" module=00000 symbol=\"f\" library=\"libc.so.6\" conv=sysv\n"
        "endextern\n"
        "routine id=00002 name=\"x\" module=00000 scope=global conv=none\n") == DG_EXTERN_IN_OS);
    CHECK(first_diag(MODE_APP, NULL,
        "chip op=call_extern a=\"extern:00020\"\n"
        "endroutine\n"
        "extern id=00020 name=\"f\" module=00000 symbol=\"f\" library=\"libc.so.6\" conv=unknown\n"
        "endextern\n"
        "routine id=00002 name=\"x\" module=00000 scope=global conv=none\n") == DG_EXTERN_CONV);
    CHECK(first_diag(MODE_APP, NULL,
        "chip op=call_extern a=\"extern:00020\"\n"
        "endroutine\n"
        "extern id=00020 name=\"f\" module=00000 symbol=\"\" library=\"libc.so.6\" conv=sysv\n"
        "endextern\n"
        "routine id=00002 name=\"x\" module=00000 scope=global conv=none\n") == DG_NO_SYMBOL);
    CHECK(first_diag(MODE_APP,
        "data id=00010 name=\"p\" module=00000 scope=routine routine=00001 role=param kind=var type=s32\n",
        "chip op=ret\n") == DG_NEED_CONV);
    CHECK(first_diag(MODE_APP,
        "data id=00010 name=\"p\" module=00000 scope=routine routine=00002 role=param kind=var type=s32 dims=4\n",
        "chip op=ret\n"
        "endroutine\n"
        "routine id=00002 name=\"x\" module=00000 scope=global conv=sysv\n") == DG_BAD_PARAM);
    {
        Project *p = make_project(MODE_APP, NULL, "chip op=ret\n", NULL);
        if (p != NULL) {
            StrBuf sb;
            DiagList dl;
            p->routines[0]->uses = xstrdup("rbx, rsp");
            sb_init(&sb);
            diag_init(&dl);
            generate_listing(p, NULL, &sb, &dl);
            CHECK(dl.n > 0 && dl.items[0].code == DG_BAD_USES);
            sb_free(&sb);
            diag_free(&dl);
            project_free(p);
        }
    }
    /* 引数の数が違う */
    CHECK(first_diag(MODE_APP, NULL,
        "chip op=call_routine a=\"routine:00002\" arg1=\"imm:1\"\n"
        "endroutine\n"
        "routine id=00002 name=\"x\" module=00000 scope=global conv=none\n") == DG_CHECK);
}

/* ルーチンのコードの大きさを bits にしてビルドし、最初の診断の番号を返す */
static int narrow_diag(int bits, const char *data, const char *body, int boot)
{
    Project *p;
    StrBuf sb;
    DiagList dl;
    int code;

    p = make_project(MODE_OS, data, body, NULL);
    if (p == NULL) return -1;
    p->routines[0]->bits = bits;
    p->boot = boot;
    sb_init(&sb);
    diag_init(&dl);
    generate_listing(p, NULL, &sb, &dl);
    code = dl.n > 0 ? dl.items[0].code : 0;
    if (code != 0 && getenv("GPS1_TEST_VERBOSE")) print_diags(&dl);
    sb_free(&sb);
    diag_free(&dl);
    project_free(p);
    return code;
}

/* bits のルーチンを .bin にして、中身を buf に読む (長さを返す、失敗は -1) */
static long narrow_bytes(int bits, const char *data, const char *body, int boot,
                         unsigned char *buf, long size)
{
    Project *p;
    char path[512];
    BuildResult res;
    DiagList dl;
    FILE *f;
    long n = -1;

    p = make_project(MODE_OS, data, body, NULL);
    if (p == NULL) return -1;
    p->routines[0]->bits = bits;
    p->boot = boot;
    g_count++;
    snprintf(path, sizeof(path), "%s/nb%d.gps1", g_outdir, g_count);
    diag_init(&dl);
    if (build_project(p, path, g_outdir, &res, &dl) == 0 && res.out_path != NULL) {
        f = fopen(res.out_path, "rb");
        if (f != NULL) {
            n = (long)fread(buf, 1, (size_t)size, f);
            fclose(f);
        }
    } else {
        print_diags(&dl);
    }
    build_result_free(&res);
    diag_free(&dl);
    project_free(p);
    return n;
}

static void test_narrow(void)
{
    unsigned char buf[1024];
    long n;
    Project *p;
    StrBuf sb;
    char err[256];
    char path[512];

    printf("16/32-bit code, boot sector\n");
    /* 16 ビット: mov ax,0x1234 / mov eax,1 (66) / mov al,[bx] / jmp rel16 */
    n = narrow_bytes(16, NULL,
        "chip op=copy a=\"reg:ax\" b=\"imm:4660\"\n"
        "chip op=copy a=\"reg:eax\" b=\"imm:1\"\n"
        "chip op=load_ind a=\"reg:al\" b=\"reg:bx\"\n"
        "chip op=copy a=\"reg:cr0\" b=\"reg:eax\"\n", 0, buf, sizeof(buf));
    CHECK(n == 15);
    if (n == 15) {
        CHECK(buf[0] == 0xB8 && buf[1] == 0x34 && buf[2] == 0x12);
        CHECK(buf[3] == 0x66 && buf[4] == 0xB8 && buf[5] == 1 && buf[8] == 0);
        CHECK(buf[9] == 0x8A && buf[10] == 0x07);
        CHECK(buf[11] == 0x0F && buf[12] == 0x22 && buf[13] == 0xC0);
    }
    /* 32 ビット: mov ax,1 (66) / mov eax,1 */
    n = narrow_bytes(32, NULL,
        "chip op=copy a=\"reg:ax\" b=\"imm:1\"\n"
        "chip op=copy a=\"reg:eax\" b=\"imm:1\"\n", 0, buf, sizeof(buf));
    CHECK(n == 10);                     /* 最後に ret (C3) が付く */
    if (n == 10) {
        CHECK(buf[0] == 0x66 && buf[1] == 0xB8);
        CHECK(buf[4] == 0xB8 && buf[5] == 1);
    }
    /* ブートセクタ: 512 バイトで 55 AA で終わる */
    n = narrow_bytes(16, NULL, "chip op=hlt\n", 1, buf, sizeof(buf));
    CHECK(n == 512);
    if (n == 512) CHECK(buf[0] == 0xF4 && buf[510] == 0x55 && buf[511] == 0xAA);
    CHECK(narrow_diag(16, NULL, "chip op=emit_bytes a=\"text:"
        "0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0\"\n"
        "chip op=align a=\"imm:512\"\n"
        "chip op=hlt\n", 1) == DG_BOOT_TOO_BIG);

    /* 診断 */
    CHECK(narrow_diag(16, NULL, "chip op=copy a=\"reg:rax\" b=\"imm:1\"\n", 0) == DG_REG_64ONLY);
    CHECK(narrow_diag(32, NULL, "chip op=copy a=\"reg:r8d\" b=\"imm:1\"\n", 0) == DG_REG_64ONLY);
    CHECK(narrow_diag(16, NULL, "chip op=load_ind a=\"reg:al\" b=\"reg:ax\"\n", 0) == DG_BAD_POINTER);
    CHECK(narrow_diag(16, NULL, "chip op=syscall a=\"imm:60\"\n", 0) == DG_NOT_IN_BITS);
    CHECK(narrow_diag(16,
        "data id=00010 name=\"v\" module=00000 scope=global kind=var type=u16\n"
        "data id=00011 name=\"w\" module=00000 scope=global kind=var type=u16\n",
        "chip op=copy a=\"data:00010\" b=\"data:00011\"\n", 0) == DG_NEED_REG);
    CHECK(narrow_diag(32, NULL, "chip op=copy a=\"reg:eax\" b=\"reg:eax\"\n", 0) == 0);
    {
        int c;
        p = make_project(MODE_APP, NULL, "chip op=ret\n", NULL);
        if (p != NULL) {
            DiagList dl;
            p->routines[0]->bits = 16;
            sb_init(&sb);
            diag_init(&dl);
            generate_listing(p, NULL, &sb, &dl);
            c = dl.n > 0 ? dl.items[0].code : 0;
            CHECK(c == DG_BITS_IN_APP);
            sb_free(&sb);
            diag_free(&dl);
            project_free(p);
        }
        CHECK(narrow_diag(16,
            "data id=00010 name=\"x\" module=00000 scope=routine routine=00001 role=local kind=var type=u16\n",
            "chip op=ret\n", 0) == DG_FRAME_BITS
            || narrow_diag(16,
            "data id=00010 name=\"x\" module=00000 scope=routine routine=00001 role=local kind=var type=u16\n",
            "chip op=ret\n", 0) == DG_NEED_CONV);
    }

    /* 保存と読み込みで bits と boot が残る */
    p = make_project(MODE_OS, NULL, "chip op=hlt\n", NULL);
    if (p != NULL) {
        Project *q;
        p->routines[0]->bits = 32;
        p->boot = 1;
        sb_init(&sb);
        project_write(p, &sb);
        q = project_read(sb.buf, err, sizeof(err));
        CHECK(q != NULL);
        if (q != NULL) {
            CHECK(q->boot == 1);
            CHECK(q->routines[0]->bits == 32);
            project_free(q);
        }
        sb_free(&sb);
        project_free(p);
    }

    /* サンプル */
    snprintf(path, sizeof(path), "%s/samples/boot.gps1", g_srcdir);
    p = project_load(path, err, sizeof(err));
    CHECK(p != NULL);
    if (p != NULL) {
        BuildResult res;
        DiagList dl;
        FILE *f;
        g_count++;
        snprintf(path, sizeof(path), "%s/boot%d.gps1", g_outdir, g_count);
        diag_init(&dl);
        CHECK(build_project(p, path, g_outdir, &res, &dl) == 0);
        if (dl.n) print_diags(&dl);
        if (res.out_path != NULL && (f = fopen(res.out_path, "rb")) != NULL) {
            n = (long)fread(buf, 1, sizeof(buf), f);
            fclose(f);
            CHECK(n == 512 && buf[510] == 0x55 && buf[511] == 0xAA);
        } else {
            CHECK(0);
        }
        build_result_free(&res);
        diag_free(&dl);
        project_free(p);
    } else {
        printf("  %s\n", err);
    }
}

/* ビルドして最初の診断の番号を返す (ライブラリを g_outdir から探す) */
static int build_diag(Project *p)
{
    char path[512];
    BuildResult res;
    DiagList dl;
    int code;

    g_count++;
    snprintf(path, sizeof(path), "%s/bd%d.gps1", g_outdir, g_count);
    diag_init(&dl);
    build_project(p, path, g_outdir, &res, &dl);
    code = dl.n > 0 ? dl.items[0].code : 0;
    build_result_free(&res);
    diag_free(&dl);
    return code;
}

/* usemath と同じ呼び出しをするプロジェクト (library は .a か .so) */
static Project *use_math(const char *library, const char *square_symbol)
{
    StrBuf ex;
    Project *p;

    sb_init(&ex);
    sb_printf(&ex,
        "extern id=00021 name=\"square\" module=00000 symbol=\"%s\" library=\"%s\" conv=sysv ret=u64\n"
        "  param name=\"x\" type=u64\n"
        "endextern\n"
        "extern id=00022 name=\"add\" module=00000 symbol=\"add\" library=\"%s\" conv=sysv ret=u64\n"
        "  param name=\"a\" type=u64\n"
        "  param name=\"b\" type=u64\n"
        "endextern\n"
        "extern id=00023 name=\"show\" module=00000 symbol=\"show\" library=\"%s\" conv=sysv\n"
        "  param name=\"v\" type=u64\n"
        "endextern\n", square_symbol, library, library, library);
    p = make_project(MODE_APP,
        "data id=00010 name=\"v\" module=00000 scope=global kind=var type=u64\n",
        "chip op=call_extern a=\"extern:00021\" b=\"data:00010\" arg1=\"imm:7\"\n"
        "chip op=call_extern a=\"extern:00023\" arg1=\"data:00010\"\n"
        "chip op=call_extern a=\"extern:00022\" b=\"data:00010\" arg1=\"data:00010\" arg2=\"imm:1\"\n"
        "chip op=call_extern a=\"extern:00023\" arg1=\"data:00010\"\n"
        "chip op=ret\n", ex.buf);
    sb_free(&ex);
    return p;
}

static void test_libs(void)
{
    Project *p;
    char path[512];
    char err[256];
    BuildResult res;
    DiagList dl;
    StrBuf out;
    FILE *f;
    char magic[8];

    printf("libraries (.a / .so)\n");
    snprintf(path, sizeof(path), "%s/samples/mathlib.gps1", g_srcdir);
    p = project_load(path, err, sizeof(err));
    CHECK(p != NULL);
    if (p == NULL) { printf("  %s\n", err); return; }
    CHECK(p->output == OUT_BOTH);
    diag_init(&dl);
    CHECK(build_project(p, path, g_outdir, &res, &dl) == 0);
    if (dl.n) print_diags(&dl);
    CHECK(res.out_path != NULL && strstr(res.out_path, "libmathlib.so") != NULL);
    CHECK(res.out_path2 != NULL && strstr(res.out_path2, "libmathlib.a") != NULL);
    if (res.out_path2 != NULL && (f = fopen(res.out_path2, "rb")) != NULL) {
        CHECK(fread(magic, 1, 8, f) == 8 && memcmp(magic, "!<arch>\n", 8) == 0);
        fclose(f);
    }
    build_result_free(&res);
    diag_free(&dl);

    /* 保存と読み込みで output が残る */
    {
        StrBuf sb;
        Project *q;
        sb_init(&sb);
        project_write(p, &sb);
        q = project_read(sb.buf, err, sizeof(err));
        CHECK(q != NULL && q->output == OUT_BOTH);
        if (q) project_free(q);
        sb_free(&sb);
    }
    project_free(p);

    /* .a を取り込む・.so を実行時に読み込む */
    p = use_math("libmathlib.a", "square");
    if (p != NULL) {
        sb_init(&out);
        CHECK(build_and_run(p, &out) == 0);
        CHECK(out.buf != NULL && strcmp(out.buf, "value = 49\nvalue = 50\n") == 0);
        if (out.buf && strcmp(out.buf, "value = 49\nvalue = 50\n") != 0) printf("  out=[%s]\n", out.buf);
        sb_free(&out);
        project_free(p);
    }
    p = use_math("libmathlib.so", "square");
    if (p != NULL) {
        sb_init(&out);
        CHECK(build_and_run(p, &out) == 0);
        CHECK(out.buf != NULL && strcmp(out.buf, "value = 49\nvalue = 50\n") == 0);
        if (out.buf && strcmp(out.buf, "value = 49\nvalue = 50\n") != 0) printf("  out=[%s]\n", out.buf);
        sb_free(&out);
        project_free(p);
    }

    /* 診断 */
    p = use_math("nothing.a", "square");
    if (p != NULL) { CHECK(build_diag(p) == DG_LIB_OPEN); project_free(p); }
    p = use_math("libmathlib.a", "cube");
    if (p != NULL) { CHECK(build_diag(p) == DG_UNDEF_SYMBOL); project_free(p); }
    p = use_math("libmathlib.so", "square");
    if (p != NULL) {
        /* .so を .a として読もうとしたら */
        free(p->externs[0]->library);
        p->externs[0]->library = xstrdup("libmathlib.so.a");
        CHECK(build_diag(p) == DG_LIB_OPEN);
        project_free(p);
    }
    {
        /* .a ではないファイル */
        snprintf(path, sizeof(path), "%s/fake.a", g_outdir);
        f = fopen(path, "wb");
        if (f) { fputs("!<arch>\nnot really\n", f); fclose(f); }
        p = use_math("fake.a", "square");
        if (p != NULL) { CHECK(build_diag(p) == DG_LIB_FORMAT); project_free(p); }
    }
    p = make_project(MODE_APP, NULL, "chip op=ret\n",
        "routine id=00002 name=\"two words\" module=00000 scope=global conv=sysv\n"
        "endroutine\n");
    if (p != NULL) { p->output = OUT_STATIC; CHECK(build_diag(p) == DG_BAD_EXPORT); project_free(p); }
    p = make_project(MODE_APP,
        "data id=00010 name=\"main\" module=00000 scope=global kind=var type=u64\n",
        "chip op=ret\n", NULL);
    if (p != NULL) { p->output = OUT_SHARED; CHECK(build_diag(p) == DG_DUP_EXPORT); project_free(p); }
    /* ライブラリには始まりのルーチンが要らない (ルーチンが無くてもよい) */
    p = make_project(MODE_APP,
        "data id=00010 name=\"table\" module=00000 scope=global kind=var type=u64 init=\"5\"\n",
        "chip op=ret\n", NULL);
    if (p != NULL) { p->output = OUT_STATIC; CHECK(build_diag(p) == 0); project_free(p); }
}

/* サンプルが全部 (英語版・日本語版とも) 機械語にできるか */
static void test_samples(void)
{
    static const char *const names[] = {
        "hello", "sample", "libc", "boot", "mathlib", "usemath_a", "usemath_so", NULL
    };
    static const char *const dirs[] = { "samples", "samples/ja", NULL };
    char path[512];
    char err[256];
    Project *p;
    StrBuf sb;
    DiagList dl;
    int i;
    int k;

    printf("samples\n");
    for (k = 0; dirs[k] != NULL; k++) {
        for (i = 0; names[i] != NULL; i++) {
            snprintf(path, sizeof(path), "%s/%s/%s.gps1", g_srcdir, dirs[k], names[i]);
            p = project_load(path, err, sizeof(err));
            CHECK(p != NULL);
            if (p == NULL) { printf("  %s: %s\n", path, err); continue; }
            sb_init(&sb);
            diag_init(&dl);
            CHECK(generate_listing(p, NULL, &sb, &dl) == 0);
            if (dl.n) { printf("  %s\n", path); print_diags(&dl); }
            sb_free(&sb);
            diag_free(&dl);
            project_free(p);
        }
    }
}

int main(int argc, char **argv)
{
    if (argc > 1) g_srcdir = argv[1];

    test_hello();
    test_arith();
    test_bits();
    test_flow();
    test_memory();
    test_diags();
    test_os_mode();
    test_all_ops();
    test_calls();
    test_extern();
    test_call_diags();
    test_narrow();
    test_libs();
    test_samples();

    printf("\n%d passed, %d failed\n", g_passed, g_failed);
    return g_failed ? 1 : 0;
}
