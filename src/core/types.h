/*
 * types.h -- データの型 (サイズ・符号・構造体・多次元配列)
 *
 * 型は「基本型 (整数 8/16/32/64bit、符号あり/なし) または 構造体」に、
 * 0 個以上の配列の次元を付けたもの。
 *   例:  s32            … 符号あり 32bit
 *        u8  [16]       … 符号なし 8bit の配列 16 個
 *        構造体 座標 [4][8] … 構造体の 2 次元配列
 *
 * ゲーマー式普通のプログラミングソフト1号 (Gamer's Programming Soft 1)
 * MIT License
 */
#ifndef GPS_TYPES_H
#define GPS_TYPES_H

#include "util.h"

/* 型の土台 */
#define TY_PRIM    0   /* 整数 */
#define TY_STRUCT  1   /* 登録された構造体 */

typedef struct TypeRef {
    int   base;        /* TY_PRIM / TY_STRUCT */
    int   bits;        /* TY_PRIM のとき 8 / 16 / 32 / 64 */
    int   is_signed;   /* TY_PRIM のとき 1 = 符号あり */
    char *struct_id;   /* TY_STRUCT のとき構造体の識別ID */
    int   ndims;       /* 配列の次元数 (0 なら配列ではない) */
    long *dims;        /* 各次元の要素数 (ndims 個、どれも 1 以上) */
} TypeRef;

/* 符号あり 32bit で初期化する */
void typeref_init(TypeRef *t);
void typeref_free(TypeRef *t);
void typeref_copy(TypeRef *dst, const TypeRef *src);

/* 基本型にする (次元は変えない) */
void typeref_set_prim(TypeRef *t, int bits, int is_signed);
/* 構造体型にする (次元は変えない) */
void typeref_set_struct(TypeRef *t, const char *struct_id);
/* 次元を置き換える (ndims = 0 で配列をやめる) */
void typeref_set_dims(TypeRef *t, int ndims, const long *dims);

/* 配列全体の要素数 (配列でなければ 1) */
long typeref_element_count(const TypeRef *t);

/*
 * 保存用の文字列表現
 *   土台:  "s8" "s16" "s32" "s64" "u8" ... "u64" / "struct:<識別ID>"
 *   次元:  "10,20"  (配列でなければ空文字列)
 */
void typeref_base_to_string(const TypeRef *t, StrBuf *out);
void typeref_dims_to_string(const TypeRef *t, StrBuf *out);
/* 成功で 0、失敗で -1 */
int  typeref_parse(TypeRef *t, const char *base, const char *dims);

#endif
