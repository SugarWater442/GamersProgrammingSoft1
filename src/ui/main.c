/*
 * main.c -- ゲーマー式普通のプログラミングソフト1号 の入口
 *
 *   gps1                 新しいプロジェクトで起動
 *   gps1 ファイル.gps1    プロジェクトファイルを開いて起動
 *
 * ゲーマー式普通のプログラミングソフト1号 (Gamer's Programming Soft 1)
 * MIT License
 */
#include <stdio.h>
#include <gtk/gtk.h>
#include "../core/project.h"
#include "../core/projfile.h"
#include "i18n.h"
#include "theme.h"
#include "settings.h"
#include "mainwin.h"

#define APP_ID "io.github.gps1.GamersProgrammingSoft1"

/* 新しいプロジェクト (ファイルを 1 つ持つ) */
static Project *new_project(void)
{
    Project *p;

    p = project_new(tr("default.project"), MODE_APP, TARGET_X86_64);
    project_add_module(p, tr("default.module"));
    p->dirty = 0;
    return p;
}

static void on_activate(GtkApplication *app, gpointer data)
{
    (void)data;
    theme_apply();
    mainwin_open(app, new_project(), NULL);
}

static void on_open(GtkApplication *app, GFile **files, int nfiles,
                    const char *hint, gpointer data)
{
    int i;
    char *path;
    Project *p;
    char err[512];

    (void)hint;
    (void)data;
    theme_apply();
    for (i = 0; i < nfiles; i++) {
        path = g_file_get_path(files[i]);
        if (path == NULL) continue;
        p = project_load(path, err, (int)sizeof(err));
        if (p == NULL) {
            fprintf(stderr, "%s: %s: %s\n", tr("error.open"), path, err);
            p = new_project();
            mainwin_open(app, p, NULL);
        } else {
            mainwin_open(app, p, path);
        }
        g_free(path);
    }
}

int main(int argc, char **argv)
{
    GtkApplication *app;
    int status;

    if (i18n_set_language(settings_language()) != 0) {
        fprintf(stderr, "gps1: data/locale not found. Set GPS1_DATADIR.\n");
    }

    app = gtk_application_new(APP_ID, G_APPLICATION_HANDLES_OPEN
                                      | G_APPLICATION_NON_UNIQUE);
    g_signal_connect(app, "activate", G_CALLBACK(on_activate), NULL);
    g_signal_connect(app, "open", G_CALLBACK(on_open), NULL);
    status = g_application_run(G_APPLICATION(app), argc, argv);
    g_object_unref(app);
    i18n_shutdown();
    return status;
}
