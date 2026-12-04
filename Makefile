# ゲーマー式普通のプログラミングソフト1号 (Gamer's Programming Soft 1)
#
#   make          ソフト本体 (build/gps1) を作る
#   make test     画面なしのテストを動かす
#   make run      ソフトを起動する
#   make clean    作ったものを消す

CC       ?= gcc
CFLAGS   ?= -O2 -g
WARN      = -std=c99 -Wall -Wextra
CORE_WARN = $(WARN) -pedantic

GTK_CFLAGS := $(shell pkg-config --cflags gtk4 2>/dev/null)
GTK_LIBS   := $(shell pkg-config --libs gtk4 2>/dev/null)

BUILD = build

CORE_SRC = src/core/util.c \
           src/core/ident.c \
           src/core/types.c \
           src/core/chip.c \
           src/core/project.c \
           src/core/projfile.c \
           src/core/edit.c \
           src/ir/diag.c \
           src/ir/ir.c \
           src/backend/mcode.c \
           src/backend/x86_64/x86_64.c \
           src/output/image.c \
           src/output/elflib.c \
           src/output/output.c

UI_SRC   = src/ui/main.c \
           src/ui/mainwin.c \
           src/ui/theme.c \
           src/ui/i18n.c \
           src/ui/paths.c \
           src/ui/settings.c \
           src/ui/editor.c \
           src/ui/panel.c \
           src/ui/picker.c \
           src/ui/chiptext.c src/ui/buildwin.c

CORE_OBJ = $(CORE_SRC:%.c=$(BUILD)/%.o)
UI_OBJ   = $(UI_SRC:%.c=$(BUILD)/%.o)

.PHONY: all test run clean check-gtk install uninstall

# インストール先 (例: make install PREFIX=$$HOME/.local なら sudo は要らない)
PREFIX  ?= /usr/local
DESTDIR ?=

all: check-gtk $(BUILD)/gps1 $(BUILD)/gps1-build

check-gtk:
	@pkg-config --exists gtk4 || { \
	  echo "GTK 4 が見つかりません。README.ja.md の「必要なもの」を見てください。"; \
	  echo "GTK 4 not found. See \"Requirements\" in README.md."; exit 1; }

$(BUILD)/gps1: $(CORE_OBJ) $(UI_OBJ)
	$(CC) $(CFLAGS) -o $@ $^ $(GTK_LIBS)

# 画面を使わない部分 (コア・中間表現・バックエンド・出力)
HEADERS = src/core/*.h src/ir/*.h src/backend/*.h src/backend/x86_64/*.h src/output/*.h

$(BUILD)/src/core/%.o: src/core/%.c $(HEADERS)
	@mkdir -p $(dir $@)
	$(CC) $(CORE_WARN) $(CFLAGS) -c -o $@ $<

$(BUILD)/src/ir/%.o: src/ir/%.c $(HEADERS)
	@mkdir -p $(dir $@)
	$(CC) $(CORE_WARN) $(CFLAGS) -c -o $@ $<

$(BUILD)/src/backend/%.o: src/backend/%.c $(HEADERS)
	@mkdir -p $(dir $@)
	$(CC) $(CORE_WARN) $(CFLAGS) -c -o $@ $<

$(BUILD)/src/output/%.o: src/output/%.c $(HEADERS)
	@mkdir -p $(dir $@)
	$(CC) $(CORE_WARN) $(CFLAGS) -c -o $@ $<

$(BUILD)/src/ui/%.o: src/ui/%.c src/ui/*.h $(HEADERS)
	@mkdir -p $(dir $@)
	$(CC) $(WARN) -D_DEFAULT_SOURCE $(CFLAGS) $(GTK_CFLAGS) -c -o $@ $<

$(BUILD)/test_core: tests/test_core.c $(CORE_OBJ)
	$(CC) $(CORE_WARN) $(CFLAGS) -o $@ $^

$(BUILD)/test_build: tests/test_build.c $(CORE_OBJ)
	$(CC) $(CORE_WARN) $(CFLAGS) -o $@ $^

# コマンドラインでビルドする道具 (画面なし)
$(BUILD)/gps1-build: tools/gps1-build.c $(CORE_OBJ)
	$(CC) $(CORE_WARN) $(CFLAGS) -o $@ $^

test: $(BUILD)/test_core $(BUILD)/test_build
	./$(BUILD)/test_core .
	./$(BUILD)/test_build .

run: all
	./$(BUILD)/gps1

clean:
	rm -rf $(BUILD)

# bin/ に gps1 と gps1-build、share/gps1/ に画面の文字とテーマ、
# share/applications/ にメニューの項目、share/icons/ にアイコン
install: all
	install -d $(DESTDIR)$(PREFIX)/bin $(DESTDIR)$(PREFIX)/share/gps1/locale \
	           $(DESTDIR)$(PREFIX)/share/gps1/theme $(DESTDIR)$(PREFIX)/share/applications \
	           $(DESTDIR)$(PREFIX)/share/icons/hicolor/scalable/apps
	install -m 755 $(BUILD)/gps1 $(BUILD)/gps1-build $(DESTDIR)$(PREFIX)/bin/
	install -m 644 data/locale/*.txt $(DESTDIR)$(PREFIX)/share/gps1/locale/
	install -m 644 data/theme/* $(DESTDIR)$(PREFIX)/share/gps1/theme/
	install -m 644 dist/gps1.desktop $(DESTDIR)$(PREFIX)/share/applications/
	install -m 644 dist/gps1.svg $(DESTDIR)$(PREFIX)/share/icons/hicolor/scalable/apps/

uninstall:
	rm -f $(DESTDIR)$(PREFIX)/bin/gps1 $(DESTDIR)$(PREFIX)/bin/gps1-build
	rm -rf $(DESTDIR)$(PREFIX)/share/gps1
	rm -f $(DESTDIR)$(PREFIX)/share/applications/gps1.desktop
	rm -f $(DESTDIR)$(PREFIX)/share/icons/hicolor/scalable/apps/gps1.svg
