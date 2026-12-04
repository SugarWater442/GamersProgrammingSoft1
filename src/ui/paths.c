/*
 * paths.c -- データフォルダ (テーマ・翻訳) の場所
 *
 * ゲーマー式普通のプログラミングソフト1号 (Gamer's Programming Soft 1)
 * MIT License
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include "../core/util.h"
#include "paths.h"

static char *g_datadir = NULL;

static int is_dir(const char *path)
{
    struct stat st;

    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

/* dir/sub が「locale」フォルダを持っていれば data フォルダとみなす */
static int try_dir(const char *dir, const char *sub)
{
    StrBuf sb;
    StrBuf chk;
    int ok;

    sb_init(&sb);
    sb_init(&chk);
    sb_puts(&sb, dir);
    if (sub != NULL) {
        sb_putc(&sb, '/');
        sb_puts(&sb, sub);
    }
    sb_printf(&chk, "%s/locale", sb.buf);
    ok = is_dir(chk.buf);
    if (ok) g_datadir = xstrdup(sb.buf);
    sb_free(&sb);
    sb_free(&chk);
    return ok;
}

const char *paths_datadir(void)
{
    char exe[4096];
    ssize_t n;
    char *slash;
    const char *env;

    if (g_datadir != NULL) return g_datadir;

    env = getenv("GPS1_DATADIR");
    if (env != NULL && env[0] != '\0' && try_dir(env, NULL)) return g_datadir;

    n = readlink("/proc/self/exe", exe, sizeof(exe) - 1);
    if (n > 0) {
        exe[n] = '\0';
        slash = strrchr(exe, '/');
        if (slash != NULL) {
            *slash = '\0';                       /* 実行ファイルのフォルダ */
            if (try_dir(exe, "data")) return g_datadir;
            if (try_dir(exe, "../data")) return g_datadir;
            if (try_dir(exe, "../share/gps1")) return g_datadir;   /* make install のあと */
        }
    }
    if (try_dir(".", "data")) return g_datadir;

    g_datadir = xstrdup("data");
    return g_datadir;
}

char *paths_data_file(const char *sub1, const char *sub2)
{
    StrBuf sb;

    sb_init(&sb);
    sb_puts(&sb, paths_datadir());
    sb_putc(&sb, '/');
    sb_puts(&sb, sub1);
    if (sub2 != NULL) {
        sb_putc(&sb, '/');
        sb_puts(&sb, sub2);
    }
    return sb.buf;   /* StrBuf の中身をそのまま返す */
}
