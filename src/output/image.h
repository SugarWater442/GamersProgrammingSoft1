/*
 * image.h -- 機械語を実行ファイル・バイナリの形にまとめる (自前のリンカ)
 *
 * 外部のリンカ (ld) は使わない。バックエンドが作った MCode の
 * 各セクションの置き場所 (番地) を決め、相対アドレスを書き込み、
 * ファイルの中身を作る。
 *
 *   ELF64 … Linux の実行ファイル。読み込む単位 (プログラムヘッダ) は
 *            「命令 + 定数」(読み・実行) と「データ + bss」(読み書き) の 2 つ。
 *            外部ルーチン (共有ライブラリの関数) を使うときは、動的リンクの情報
 *            (INTERP・DYNAMIC・関数名の表・GOT への書き込み指示) も自前で書く。
 *   .so   … 共有ライブラリ (shared = 1)。番地 0 から始まり、外に見せる記号を dynsym に書く。
 *   .bin  … 生のバイナリ。ORG の番地から命令、定数、データ、bss (0 で埋める) の順。
 *
 * ゲーマー式普通のプログラミングソフト1号 (Gamer's Programming Soft 1)
 * MIT License
 */
#ifndef GPS_IMAGE_H
#define GPS_IMAGE_H

#include "../backend/mcode.h"

#define ELF_BASE  0x400000LL   /* ELF の読み込み先の番地 */

/*
 * 置き場所を決めて base[] に入れ、再配置を当てはめ、ファイルの中身を file に作る。
 * file が NULL なら置き場所を決めるだけ (一覧を作るとき)。
 * 成功 0、相対アドレスが届かないとき -1。
 */
int image_elf64(MCode *mc, long long base[SEC__COUNT], StrBuf *file, int shared,
                const char *soname);
int image_flat(MCode *mc, long long base[SEC__COUNT], StrBuf *file);
/* image_flat で置き場所を決めたあとの、.bin の中身の大きさ (ブートセクタの印は含まない) */
long long image_flat_size(const MCode *mc, const long long base[SEC__COUNT]);

#endif
