/*
 * output.c -- 実行ファイル・バイナリを作る
 *
 * プロジェクト → 中間表現 (src/ir) → 機械語 (src/backend) → ファイルの形 (image.c)
 * の順に進める。外部のアセンブラ・リンカは使わない。
 *
 * ゲーマー式普通のプログラミングソフト1号 (Gamer's Programming Soft 1)
 * MIT License
 */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <signal.h>
#include <time.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include "../core/util.h"
#include "../core/projfile.h"
#include "../ir/ir.h"
#include "../backend/x86_64/x86_64.h"
#include "image.h"
#include "elflib.h"
#include "output.h"

void build_result_free(BuildResult *r)
{
    free(r->listing);
    free(r->out_path);
    free(r->out_path2);
    memset(r, 0, sizeof(*r));
}

static void split_path(const char *path, StrBuf *dir, StrBuf *base);

/* 出力されるファイルの組み立て (generate に渡す) */
typedef struct GenOut {
    StrBuf     *file;      /* 実行ファイル / .bin / .so / (OUT_STATIC なら .a) */
    StrBuf     *file2;     /* OUT_BOTH のときの .a */
    const char *soname;    /* .so の名前 */
} GenOut;

/*
 * 静的リンクするライブラリ (.a) を読む。パスはプロジェクトファイルのフォルダからの相対。
 * project_path が無ければ (保存前の一覧づくり) 読まずに 0 を返し、*linked を 0 にする。
 */
static int load_statics(const IrProgram *prog, const char *project_path, LibSet *ls,
                        int *linked, DiagList *dl)
{
    StrBuf dir;
    StrBuf name;
    StrBuf path;
    int i;
    int rc = 0;

    *linked = 0;
    if (prog->nstatics == 0) return 0;
    if (project_path == NULL) return 0;
    sb_init(&dir);
    sb_init(&name);
    sb_init(&path);
    split_path(project_path, &dir, &name);
    for (i = 0; i < prog->nstatics; i++) {
        sb_clear(&path);
        if (prog->statics[i][0] == '/') sb_puts(&path, prog->statics[i]);
        else sb_printf(&path, "%s/%s", dir.buf, prog->statics[i]);
        if (libset_load(ls, path.buf, prog->statics[i], dl) != 0) rc = -1;
    }
    sb_free(&dir);
    sb_free(&name);
    sb_free(&path);
    *linked = 1;
    return rc;
}

/* 中間表現を作り、機械語にして、置き場所を決める。成功 0 */
static int generate(const Project *p, const char *project_path, MCode *mc,
                    long long base[SEC__COUNT], const GenOut *go, DiagList *dl)
{
    IrProgram prog;
    LibSet *ls;
    int linked = 0;
    int rc;
    int i;
    StrBuf obj;

    mcode_init(mc);
    memset(base, 0, sizeof(long long) * SEC__COUNT);
    ls = libset_new();
    rc = ir_build(p, &prog, dl);
    if (rc == 0) rc = load_statics(&prog, project_path, ls, &linked, dl);
    if (rc == 0) {
        /* ライブラリが共有ライブラリの関数を使うなら、こちらでも借りる (libc の exit のため) */
        for (i = 0; i < libset_nimports(ls); i++) {
            const char *sym;
            const char *lib;
            libset_import(ls, i, &sym, &lib);
            if (sym != NULL && lib != NULL) ir_add_import(&prog, sym, lib);
        }
        if (p->target == TARGET_X86_64) {
            rc = x86_64_generate(&prog, mc, dl);
        } else {
            diag_add(dl, DG_NOT_YET, NULL, -1, "arm64");
            rc = -1;
        }
    }
    if (rc == 0 && linked)
        rc = libset_link(ls, mc, prog.output != OUT_STATIC, dl) == 0 ? 0 : -3;
    if (rc == 0) {
        if (p->mode == MODE_OS) {
            rc = image_flat(mc, base, NULL);
            if (rc == 0 && mc->boot && image_flat_size(mc, base) > 510) {
                char n[32];
                snprintf(n, sizeof(n), "%lld", image_flat_size(mc, base));
                diag_add(dl, DG_BOOT_TOO_BIG, NULL, -1, n);
                rc = -2;
            } else if (rc == 0 && go != NULL) {
                rc = image_flat(mc, base, go->file);
            }
        } else if (prog.output == OUT_EXEC) {
            rc = image_elf64(mc, base, go ? go->file : NULL, 0, NULL);
        } else {
            /* ライブラリ: .a は番地を決めずに書く (先に作る) */
            if (go != NULL && (prog.output == OUT_STATIC || prog.output == OUT_BOTH)) {
                sb_init(&obj);
                if (elfobj_write(mc, &obj) != 0) rc = -1;
                else archive_write(mc, &obj, prog.output == OUT_BOTH ? go->file2 : go->file);
                sb_free(&obj);
            }
            if (rc == 0 && prog.output != OUT_STATIC)
                rc = image_elf64(mc, base, (go && prog.output != OUT_STATIC) ? go->file : NULL,
                                 1, go ? go->soname : NULL);
            /* .a だけのときの一覧は、各セクションの中の位置で見せる */
        }
        if (rc == -1) diag_add(dl, DG_TOO_FAR, NULL, -1, NULL);
    }
    libset_free(ls);
    ir_free(&prog);
    return rc;
}

static int output_kind(const Project *p)
{
    return p->mode == MODE_APP ? p->output : OUT_EXEC;
}

static void listing_header(const Project *p, const MCode *mc, const long long base[SEC__COUNT],
                           StrBuf *out)
{
    int i;
    int j;

    sb_puts(out, "; Gamer's Programming Soft 1 -- machine code listing\n");
    sb_printf(out, "; project: %s\n", p->name ? p->name : "");
    if (p->mode == MODE_OS)
        sb_printf(out, "; format:  raw binary (.bin), org 0x%llx%s\n", (unsigned long long)mc->org,
                  mc->boot ? ", boot sector (512 bytes, ends with 55 AA)" : "");
    else if (output_kind(p) == OUT_STATIC)
        sb_puts(out, "; format:  static library (.a), addresses are offsets in each section\n");
    else if (output_kind(p) == OUT_SHARED)
        sb_puts(out, "; format:  shared library (.so), loaded at any address\n");
    else if (output_kind(p) == OUT_BOTH)
        sb_puts(out, "; format:  static library (.a) and shared library (.so); addresses are for the .so\n");
    else
        sb_printf(out, "; format:  ELF64 (Linux), entry 0x%llx\n",
                  (unsigned long long)(base[SEC_TEXT] + mc->entry));
    for (i = 0; i < mc->nimports; i++) {
        for (j = 0; j < i; j++)
            if (strcmp(mc->imports[j].library, mc->imports[i].library) == 0) break;
        if (j == i) sb_printf(out, "; library: %s (dynamic link)\n", mc->imports[i].library);
    }
    for (i = 0; i < mc->nexports; i++)
        sb_printf(out, "; export:  %s (%s)\n", mc->exports[i].name,
                  mc->exports[i].is_func ? "routine" : "data");
    sb_puts(out, "; address   bytes                           instruction\n\n");
}

int generate_listing(const Project *p, const char *project_path, StrBuf *out, DiagList *dl)
{
    MCode mc;
    long long base[SEC__COUNT];
    int rc;

    rc = generate(p, project_path, &mc, base, NULL, dl);
    listing_header(p, &mc, base, out);
    mcode_listing(&mc, base, out);
    mcode_free(&mc);
    return rc;
}

/* ================================================================
 * コマンドの実行
 * ================================================================ */

static void sleep_ms(long ms)
{
    struct timespec ts;

    ts.tv_sec = ms / 1000;
    ts.tv_nsec = (ms % 1000) * 1000000L;
    nanosleep(&ts, NULL);
}

int run_command(char *const argv[], StrBuf *out, int timeout_sec)
{
    int fds[2];
    pid_t pid;
    char buf[4096];
    ssize_t n;
    int status;
    int flags;
    long waited;
    int done;
    pid_t w;
    int efds[2];      /* exec に失敗したことを知らせる管 (成功すると自動で閉じる) */
    int eno;

    if (pipe(fds) != 0) return -1;
    if (pipe(efds) != 0) {
        close(fds[0]);
        close(fds[1]);
        return -1;
    }
    fcntl(efds[1], F_SETFD, FD_CLOEXEC);
    pid = fork();
    if (pid < 0) {
        close(fds[0]);
        close(fds[1]);
        close(efds[0]);
        close(efds[1]);
        return -1;
    }
    if (pid == 0) {
        /* 子: 出力をパイプへ */
        close(fds[0]);
        close(efds[0]);
        dup2(fds[1], 1);
        dup2(fds[1], 2);
        close(fds[1]);
        execvp(argv[0], argv);
        eno = errno;
        if (write(efds[1], &eno, sizeof(eno)) < 0) { /* 何もできない */ }
        _exit(127);
    }
    close(fds[1]);
    close(efds[1]);
    /* exec が成功すると efds[1] が閉じて 0 バイトで終わる */
    n = read(efds[0], &eno, sizeof(eno));
    close(efds[0]);
    if (n == (ssize_t)sizeof(eno)) {
        close(fds[0]);
        waitpid(pid, &status, 0);
        return eno == ENOENT ? -2 : -1;
    }
    flags = fcntl(fds[0], F_GETFL, 0);
    fcntl(fds[0], F_SETFL, flags | O_NONBLOCK);

    waited = 0;
    done = 0;
    status = 0;
    for (;;) {
        n = read(fds[0], buf, sizeof(buf));
        if (n > 0) {
            sb_putn(out, buf, (size_t)n);
            continue;
        }
        if (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) break;
        if (!done) {
            w = waitpid(pid, &status, WNOHANG);
            if (w == pid) {
                done = 1;
                continue;          /* 残りを読む */
            }
        } else if (n == 0 || n < 0) {
            break;
        }
        if (n == 0 && done) break;
        if (timeout_sec > 0 && waited > (long)timeout_sec * 1000) {
            kill(pid, SIGKILL);
            waitpid(pid, &status, 0);
            close(fds[0]);
            return -3;
        }
        sleep_ms(10);
        waited += 10;
    }
    close(fds[0]);
    if (!done) waitpid(pid, &status, 0);
    if (WIFEXITED(status)) return WEXITSTATUS(status);
    if (WIFSIGNALED(status)) return 128 + WTERMSIG(status);
    return -1;
}

/* ================================================================
 * ビルド
 * ================================================================ */

/* 一時ファイルに書いてから置き換える */
static int write_file(const char *path, const char *bytes, size_t len, int exec)
{
    StrBuf tmp;
    FILE *f;
    int ok;

    sb_init(&tmp);
    sb_printf(&tmp, "%s.tmp", path);
    f = fopen(tmp.buf, "wb");
    if (f == NULL) {
        sb_free(&tmp);
        return -1;
    }
    ok = (len == 0 || fwrite(bytes, 1, len, f) == len);
    if (fclose(f) != 0) ok = 0;
    if (ok && exec) chmod(tmp.buf, 0755);
    if (ok && rename(tmp.buf, path) != 0) ok = 0;
    if (!ok) remove(tmp.buf);
    sb_free(&tmp);
    return ok ? 0 : -1;
}

/* フォルダを作る (途中のフォルダもなければ作る) */
static void make_dirs(const char *path)
{
    char *p;
    char *s;

    p = xstrdup(path);
    for (s = p + 1; *s; s++) {
        if (*s == '/') {
            *s = '\0';
            mkdir(p, 0755);
            *s = '/';
        }
    }
    mkdir(p, 0755);
    free(p);
}

static void split_path(const char *path, StrBuf *dir, StrBuf *base)
{
    const char *slash;
    const char *name;
    size_t n;
    size_t ext;

    slash = strrchr(path, '/');
    if (slash == NULL) {
        sb_puts(dir, ".");
        name = path;
    } else {
        sb_putn(dir, path, (size_t)(slash - path));
        if (dir->len == 0) sb_puts(dir, "/");
        name = slash + 1;
    }
    n = strlen(name);
    ext = strlen(PROJFILE_EXTENSION);
    if (n > ext && strcmp(name + n - ext, PROJFILE_EXTENSION) == 0) n -= ext;
    sb_putn(base, name, n);
    if (base->len == 0) sb_puts(base, "program");
}

static int write_out(const char *path, const StrBuf *f, int exec, DiagList *dl)
{
    if (write_file(path, f->buf ? f->buf : "", f->len, exec) != 0) {
        diag_add(dl, DG_IO, NULL, -1, path);
        return -1;
    }
    return 0;
}

int build_project(const Project *p, const char *project_path,
                  const char *out_dir, BuildResult *res, DiagList *dl)
{
    MCode mc;
    long long base[SEC__COUNT];
    StrBuf file;
    StrBuf file2;
    StrBuf dir;
    StrBuf name;
    StrBuf out_path;
    StrBuf out_path2;
    StrBuf soname;
    StrBuf listing;
    GenOut go;
    int kind;
    int rc;

    memset(res, 0, sizeof(*res));
    if (project_path == NULL && out_dir == NULL) {
        diag_add(dl, DG_NEED_SAVE, NULL, -1, NULL);
        return -1;
    }
    kind = output_kind(p);

    sb_init(&dir);
    sb_init(&name);
    split_path(project_path ? project_path : "program", &dir, &name);
    if (out_dir != NULL) {
        sb_clear(&dir);
        sb_puts(&dir, out_dir);
    } else {
        sb_puts(&dir, "/out");
    }
    sb_init(&out_path);
    sb_init(&out_path2);
    sb_init(&soname);
    sb_printf(&soname, "lib%s.so", name.buf);
    if (p->mode == MODE_OS) sb_printf(&out_path, "%s/%s.bin", dir.buf, name.buf);
    else if (kind == OUT_STATIC) sb_printf(&out_path, "%s/lib%s.a", dir.buf, name.buf);
    else if (kind == OUT_SHARED || kind == OUT_BOTH) sb_printf(&out_path, "%s/%s", dir.buf, soname.buf);
    else sb_printf(&out_path, "%s/%s", dir.buf, name.buf);
    if (kind == OUT_BOTH) sb_printf(&out_path2, "%s/lib%s.a", dir.buf, name.buf);

    sb_init(&file);
    sb_init(&file2);
    go.file = &file;
    go.file2 = &file2;
    go.soname = soname.buf;
    rc = generate(p, project_path, &mc, base, &go, dl);
    sb_init(&listing);
    listing_header(p, &mc, base, &listing);
    mcode_listing(&mc, base, &listing);
    res->listing = listing.buf;
    mcode_free(&mc);

    if (rc == 0) {
        make_dirs(dir.buf);
        rc = write_out(out_path.buf, &file, p->mode != MODE_OS && kind == OUT_EXEC, dl);
        if (rc == 0) {
            res->out_path = xstrdup(out_path.buf);
            res->out_size = (long)file.len;
        }
        if (rc == 0 && kind == OUT_BOTH) {
            rc = write_out(out_path2.buf, &file2, 0, dl);
            if (rc == 0) {
                res->out_path2 = xstrdup(out_path2.buf);
                res->out_size2 = (long)file2.len;
            }
        }
    } else {
        rc = -1;
    }

    sb_free(&file);
    sb_free(&file2);
    sb_free(&dir);
    sb_free(&name);
    sb_free(&out_path);
    sb_free(&out_path2);
    sb_free(&soname);
    return rc;
}
