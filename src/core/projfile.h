/*
 * projfile.h -- プロジェクトファイルの保存と読み込み
 *
 * 形式: UTF-8 (BOM なし) のテキスト。1 行 = 1 レコード。
 *   レコード名 キー=値 キー=値 ...
 * 値は空白を含まなければそのまま、含みうるものは "..." で囲む
 * (\" \\ \n \t でエスケープ)。
 * 知らないキーは読み飛ばすので、後の版で項目を増やしても古い版で開ける。
 * 先頭の "GPS1 format=N" が形式のバージョン。
 *
 * ゲーマー式普通のプログラミングソフト1号 (Gamer's Programming Soft 1)
 * MIT License
 */
#ifndef GPS_PROJFILE_H
#define GPS_PROJFILE_H

#include "project.h"

#define PROJFILE_FORMAT     1
#define PROJFILE_EXTENSION  ".gps1"

/* 文字列に書き出す */
void project_write(const Project *p, StrBuf *out);

/*
 * ファイルに保存する。いったん "<path>.tmp" に書いてから置き換えるので、
 * 途中で失敗しても元のファイルは壊れない。成功 0、失敗 -1。
 */
int project_save(Project *p, const char *path, char *err, int errsize);

/* 文字列から読む。失敗したら NULL と理由 */
Project *project_read(const char *text, char *err, int errsize);

/* ファイルから読む。失敗したら NULL と理由 */
Project *project_load(const char *path, char *err, int errsize);

#endif
