/*
 * paths.h -- データフォルダ (テーマ・翻訳) の場所
 *
 * ゲーマー式普通のプログラミングソフト1号 (Gamer's Programming Soft 1)
 * MIT License
 */
#ifndef GPS_PATHS_H
#define GPS_PATHS_H

/*
 * data フォルダの場所を返す (プログラム終了まで有効)。
 * 探す順番:
 *   1. 環境変数 GPS1_DATADIR
 *   2. 実行ファイルの隣の data、実行ファイルの 1 つ上の data
 *   3. カレントフォルダの data
 */
const char *paths_datadir(void);

/* data フォルダの中のファイルのパスを作る (呼び出し側で free する) */
char *paths_data_file(const char *sub1, const char *sub2);

#endif
