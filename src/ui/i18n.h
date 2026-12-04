/*
 * i18n.h -- 画面の文字列の日本語/英語切り替え
 *
 * 画面に出す文字列はソースに直書きせず、キーで引く:
 *     gtk_label_set_text(label, tr("menu.file"));
 * 訳は data/locale/ja.txt と data/locale/en.txt に書く (「キー = 訳」の形)。
 * 今の言語に訳が無ければ英語、それも無ければキーそのものを返す。
 *
 * ゲーマー式普通のプログラミングソフト1号 (Gamer's Programming Soft 1)
 * MIT License
 */
#ifndef GPS_I18N_H
#define GPS_I18N_H

/* 言語コード ("ja" / "en") を指定して読み込む。成功 0、失敗 -1 */
int i18n_set_language(const char *lang);

/* 今の言語コード */
const char *i18n_language(void);

/* キーから訳を引く (返り値は次の i18n_set_language まで有効) */
const char *tr(const char *key);

/* 読み込んだ訳をすべて捨てる */
void i18n_shutdown(void);

#endif
