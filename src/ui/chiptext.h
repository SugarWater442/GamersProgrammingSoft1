/*
 * chiptext.h -- プログラムチップを画面に出す文字列にする
 *
 * 書式は data/locale/ja.txt などの「fmt.<命令>」で決める。
 *   例  fmt.add = {a} += {b}
 * {a} {b} {c} はオペランド、{cond} は条件、{name} はラベルの名前に置き換わる。
 *
 * ゲーマー式普通のプログラミングソフト1号 (Gamer's Programming Soft 1)
 * MIT License
 */
#ifndef GPS_CHIPTEXT_H
#define GPS_CHIPTEXT_H

#include "../core/project.h"
#include "../ir/diag.h"

/* 命令の表示名 (例「加算」) */
const char *op_display_name(int op);
/* 条件の表示名 (例「等しい」) */
const char *cond_display_name(int cond);
/* オペランドの欄の名前 (例「コピー先」)。無ければ「オペランド 1」など */
void operand_field_name(int op, int index, StrBuf *out);

/* オペランドを表示用にする (未設定なら「(未設定)」) */
void operand_display(const Project *p, const Operand *o, StrBuf *out);

/* チップ 1 行を表示用にする */
void chip_display(const Project *p, const Chip *c, StrBuf *out);

/* チェック結果の説明 */
void chip_check_text(const Project *p, int code, const char *id, int arg,
                     StrBuf *out);

/* ビルドの診断の説明 (どのルーチンの何行目かも付ける) */
void diag_text(const Project *p, const Diag *d, StrBuf *out);

/* 命令の分類 (表示の色分け用 CSS クラス名) */
const char *op_css_class(int op);

#endif
