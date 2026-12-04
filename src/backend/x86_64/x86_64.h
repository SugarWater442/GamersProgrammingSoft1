/*
 * x86_64.h -- Intel64 (x86-64) 用のコード生成
 *
 * 中間表現から x86-64 の機械語を直接作る (外部のアセンブラは使わない)。
 *   OS内のソフト用 … 先頭に _start (始まりのルーチンを呼び、終わったら exit(0))
 *   OS開発用       … 始まりのルーチンを先頭に置く (生のバイナリ用)
 *
 * ゲーマー式普通のプログラミングソフト1号 (Gamer's Programming Soft 1)
 * MIT License
 */
#ifndef GPS_X86_64_H
#define GPS_X86_64_H

#include "../../ir/ir.h"
#include "../mcode.h"

/*
 * 機械語を mc に作る (mc は mcode_init しておく)。問題があれば diags に足して -1。
 *
 * 作業用に使うレジスタ (プログラムの中では値が壊れる):
 *   r11, r10            … いつも
 *   rax, rdx            … 乗算・除算・割った余り
 *   rcx                 … シフト・ローテートのビット数がデータやレジスタのとき
 */
int x86_64_generate(const IrProgram *prog, MCode *mc, DiagList *diags);

/* レジスタの大きさ (ビット)。知らないレジスタなら 0 */
int x86_64_reg_bits(const char *name);

#endif
