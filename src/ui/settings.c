/*
 * settings.c -- 利用者の設定
 *
 * ゲーマー式普通のプログラミングソフト1号 (Gamer's Programming Soft 1)
 * MIT License
 */
#include <stdlib.h>
#include <string.h>
#include <glib.h>
#include <glib/gstdio.h>
#include "settings.h"

static char *settings_path(void)
{
    return g_build_filename(g_get_user_config_dir(), "gps1", "settings.ini", NULL);
}

const char *settings_language(void)
{
    static char lang[8];
    GKeyFile *kf;
    char *path;
    char *v;
    const char *env;

    lang[0] = '\0';
    kf = g_key_file_new();
    path = settings_path();
    if (g_key_file_load_from_file(kf, path, G_KEY_FILE_NONE, NULL)) {
        v = g_key_file_get_string(kf, "ui", "language", NULL);
        if (v != NULL && (strcmp(v, "ja") == 0 || strcmp(v, "en") == 0))
            strcpy(lang, v);
        g_free(v);
    }
    g_free(path);
    g_key_file_free(kf);
    if (lang[0] != '\0') return lang;

    /* 決めていなければ英語。日本語の環境 (LANG=ja...) なら日本語 */
    env = getenv("LANG");
    if (env != NULL && strncmp(env, "ja", 2) == 0) return "ja";
    return "en";
}

void settings_set_language(const char *lang)
{
    GKeyFile *kf;
    char *path;
    char *dir;

    kf = g_key_file_new();
    path = settings_path();
    g_key_file_load_from_file(kf, path, G_KEY_FILE_KEEP_COMMENTS, NULL);
    g_key_file_set_string(kf, "ui", "language", lang);
    dir = g_path_get_dirname(path);
    g_mkdir_with_parents(dir, 0700);
    g_key_file_save_to_file(kf, path, NULL);
    g_free(dir);
    g_free(path);
    g_key_file_free(kf);
}
