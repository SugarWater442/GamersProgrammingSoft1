/*
 * settings.h -- 利用者の設定 (今は表示言語だけ)
 *
 * ~/.config/gps1/settings.ini に保存する。
 *
 * ゲーマー式普通のプログラミングソフト1号 (Gamer's Programming Soft 1)
 * MIT License
 */
#ifndef GPS_SETTINGS_H
#define GPS_SETTINGS_H

/* 保存されている言語。無ければ環境変数 LANG から決める ("ja" / "en") */
const char *settings_language(void);
void        settings_set_language(const char *lang);

#endif
