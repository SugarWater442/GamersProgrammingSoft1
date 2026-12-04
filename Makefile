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
           src/core/edit.c

UI_SRC   = src/ui/main.c \
           src/ui/mainwin.c \
           src/ui/theme.c \
           src/ui/i18n.c \
           src/ui/paths.c \
           src/ui/settings.c \
           src/ui/editor.c \
           src/ui/panel.c \
           src/ui/picker.c \
           src/ui/chiptext.c

CORE_OBJ = $(CORE_SRC:%.c=$(BUILD)/%.o)
UI_OBJ   = $(UI_SRC:%.c=$(BUILD)/%.o)

.PHONY: all test run clean check-gtk

all: check-gtk $(BUILD)/gps1

check-gtk:
	@pkg-config --exists gtk4 || { \
	  echo "GTK 4 が見つかりません。README.md の「必要なもの」を見てください。"; \
	  echo "GTK 4 not found. See \"Requirements\" in README.md."; exit 1; }

$(BUILD)/gps1: $(CORE_OBJ) $(UI_OBJ)
	$(CC) -o $@ $^ $(GTK_LIBS)

$(BUILD)/src/core/%.o: src/core/%.c src/core/*.h
	@mkdir -p $(dir $@)
	$(CC) $(CORE_WARN) $(CFLAGS) -c -o $@ $<

$(BUILD)/src/ui/%.o: src/ui/%.c src/ui/*.h src/core/*.h
	@mkdir -p $(dir $@)
	$(CC) $(WARN) -D_DEFAULT_SOURCE $(CFLAGS) $(GTK_CFLAGS) -c -o $@ $<

$(BUILD)/test_core: tests/test_core.c $(CORE_OBJ)
	$(CC) $(CORE_WARN) $(CFLAGS) -o $@ $^

test: $(BUILD)/test_core
	./$(BUILD)/test_core .

run: all
	./$(BUILD)/gps1

clean:
	rm -rf $(BUILD)
