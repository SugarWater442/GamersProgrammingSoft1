/*
 * theme.c -- 見た目 (やわらかい緑のテーマ)
 *
 * ゲーマー式普通のプログラミングソフト1号 (Gamer's Programming Soft 1)
 * MIT License
 */
#include <stdlib.h>
#include <gtk/gtk.h>
#include "paths.h"
#include "theme.h"

void theme_apply(void)
{
    GtkCssProvider *css;
    char *path;

    path = paths_data_file("theme", "green.css");
    css = gtk_css_provider_new();
    gtk_css_provider_load_from_path(css, path);
    gtk_style_context_add_provider_for_display(gdk_display_get_default(),
        GTK_STYLE_PROVIDER(css), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(css);
    free(path);
}
