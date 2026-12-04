/*
 * gps1-build.c -- 画面を使わずにプロジェクトをビルドする道具
 *
 *   ./build/gps1-build samples/hello.gps1          ビルドする (out/ にできる)
 *   ./build/gps1-build --list samples/hello.gps1   機械語の一覧を画面に出すだけ
 *   ./build/gps1-build --run samples/hello.gps1    ビルドして実行する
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
#include "../src/output/output.h"

static void usage(void)
{
    fprintf(stderr,
            "usage: gps1-build [--list | --run] FILE.gps1\n"
            "  (no option)  build into <folder of FILE>/out/\n"
            "  --list       print the machine code listing\n"
            "  --run        build, then run the program (app mode only)\n");
}

static void print_diags(const DiagList *dl)
{
    StrBuf sb;
    int i;

    sb_init(&sb);
    for (i = 0; i < dl->n; i++) {
        sb_clear(&sb);
        diag_describe(&dl->items[i], &sb);
        fprintf(stderr, "error: %s\n", sb.buf);
    }
    sb_free(&sb);
}

int main(int argc, char **argv)
{
    const char *path = NULL;
    int want_list = 0;
    int want_run = 0;
    int i;
    int rc;
    char err[512];
    Project *p;
    DiagList dl;

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--list") == 0) want_list = 1;
        else if (strcmp(argv[i], "--run") == 0) want_run = 1;
        else if (argv[i][0] == '-') { usage(); return 2; }
        else path = argv[i];
    }
    if (path == NULL) { usage(); return 2; }

    p = project_load(path, err, sizeof(err));
    if (p == NULL) {
        fprintf(stderr, "error: %s\n", err);
        return 1;
    }
    diag_init(&dl);

    if (want_list) {
        StrBuf sb;
        sb_init(&sb);
        rc = generate_listing(p, path, &sb, &dl);
        if (rc == 0) fputs(sb.buf, stdout);
        sb_free(&sb);
    } else {
        BuildResult res;
        rc = build_project(p, path, NULL, &res, &dl);
        if (rc == 0) {
            printf("built: %s (%ld bytes)\n", res.out_path, res.out_size);
            if (res.out_path2 != NULL)
                printf("built: %s (%ld bytes)\n", res.out_path2, res.out_size2);
            if (want_run && p->mode == MODE_APP && p->output != OUT_EXEC)
                printf("(a library cannot be run by itself)\n");
            else if (want_run && p->mode == MODE_APP) {
                StrBuf out;
                char *rargv[2];
                int code;
                sb_init(&out);
                rargv[0] = res.out_path;
                rargv[1] = NULL;
                code = run_command(rargv, &out, 10);
                fputs(out.buf ? out.buf : "", stdout);
                printf("(exit code %d)\n", code);
                sb_free(&out);
            }
        }
        build_result_free(&res);
    }

    print_diags(&dl);
    diag_free(&dl);
    project_free(p);
    return rc == 0 ? 0 : 1;
}
