/*
 * mainwin.h -- メインウィンドウ
 *
 * ゲーマー式普通のプログラミングソフト1号 (Gamer's Programming Soft 1)
 * MIT License
 */
#ifndef GPS_MAINWIN_H
#define GPS_MAINWIN_H

#include <gtk/gtk.h>
#include "../core/project.h"

/*
 * メインウィンドウを作って表示する。
 *   project : 表示するプロジェクト (ウィンドウが持ち主になり、閉じるときに解放する)
 *   path    : プロジェクトファイルのパス (新規なら NULL)
 */
void mainwin_open(GtkApplication *app, Project *project, const char *path);

#endif
