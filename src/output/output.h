/*
 * output.h -- 実行ファイル・バイナリを作る
 *
 * 外部のアセンブラやリンカは使わず、機械語とファイルの形を自分で作る。
 * 出力先は「プロジェクトファイルのあるフォルダ/out/」。
 *   OS内のソフト用: out/<名前>      (Linux の実行ファイル、ELF64)
 *   OS開発用:       out/<名前>.bin  (生のバイナリ)
 *   ライブラリ:     out/lib<名前>.a (スタティック)、out/lib<名前>.so (共有)
 *
 * ゲーマー式普通のプログラミングソフト1号 (Gamer's Programming Soft 1)
 * MIT License
 */
#ifndef GPS_OUTPUT_H
#define GPS_OUTPUT_H

#include "../core/project.h"
#include "../ir/diag.h"

typedef struct BuildResult {
    char *listing;    /* 機械語の一覧 (番地・バイト列・命令。出力を見る用) */
    char *out_path;   /* できあがったファイル */
    long  out_size;   /* そのバイト数 */
    char *out_path2;  /* .a と .so の両方を作るときの .a (それ以外は NULL) */
    long  out_size2;
} BuildResult;

void build_result_free(BuildResult *r);

/*
 * 機械語の一覧だけを作る (保存していなくてよい)。成功 0。
 * project_path はスタティックライブラリ (.a) を探す場所 (NULL ならライブラリは取り込まない)
 */
int generate_listing(const Project *p, const char *project_path, StrBuf *out, DiagList *diags);

/*
 * ビルドする。project_path はプロジェクトファイルのパス (保存済みであること)。
 * out_dir が NULL なら project_path のフォルダの out/ に作る。成功 0
 */
int build_project(const Project *p, const char *project_path,
                  const char *out_dir, BuildResult *res, DiagList *diags);

/*
 * コマンド (できたプログラムなど) を実行して、標準出力と標準エラーを out に入れる。
 * 終了コードを返す。コマンドが見つからなければ -2、その他の失敗は -1。
 * timeout_sec 秒たっても終わらなければ止めて -3。
 */
int run_command(char *const argv[], StrBuf *out, int timeout_sec);

#endif
