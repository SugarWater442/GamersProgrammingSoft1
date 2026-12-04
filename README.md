# ゲーマー式普通のプログラミングソフト1号 (Gamer's Programming Soft 1)

[English](#english) は下にあります。

文字でプログラムを書くのではなく、1 行 = 1 命令の「プログラムチップ」を
画面で並べてプログラムを作るソフトです。操作感は BASIC やアセンブラに近く、
変数やルーチンは登録式で、一覧から選んで使います。

- 本体: C 言語 / GUI: GTK 4
- 対象: Linux (Windows では WSL2 の上で動かします)
- ライセンス: MIT

## 今できること (段階 1・2)

- やわらかい緑のテーマのウィンドウ
- 日本語 / English の切り替え (右上。選んだ言語は次回も使われます)
- プロジェクトファイル (`.gps1`) を開いて、ファイル・構造体・データ・ルーチンの一覧と、
  選んだものの性質 (識別ID・型・サイズなど) を表示
- コア部分: 識別ID の割り当て、データ・ルーチンの登録、構造体と多次元配列、
  スコープ、保存と読み込み (画面なしのテスト付き)

ルーチン編集画面は段階 3、コード生成 (ELF の出力) は段階 4 で作ります。

## 必要なもの

Windows の場合は **WSL2 の Ubuntu 24.04** を使います。
(Ubuntu 22.04 の GTK 4 は少し古いので 24.04 をおすすめします)

### 1. WSL2 を入れる (Windows で 1 回だけ)

PowerShell を「管理者として実行」で開いて:

```
wsl --install -d Ubuntu-24.04
```

終わったら PC を再起動し、スタートメニューの「Ubuntu 24.04」を開きます。
最初にユーザー名とパスワードを決めます (このパスワードは `sudo` のときに聞かれます)。

すでに WSL を使っている場合は、PowerShell で `wsl --version` と打って
「WSL バージョン」が表示されれば WSL2 です。

### 2. ビルドに使う道具を入れる (Ubuntu で 1 回だけ)

Ubuntu の画面で:

```
sudo apt update
sudo apt install build-essential pkg-config libgtk-4-dev nasm git fonts-noto-cjk
```

- `build-essential` … C コンパイラ (gcc) と make
- `libgtk-4-dev` … GTK 4 (画面を作るライブラリ)
- `nasm` … アセンブラ (段階 4 から使います)
- `fonts-noto-cjk` … 日本語のフォント

## ビルドと起動

Windows の `C:\Users\a\0Dev\GamersProgrammingSoft1` は、Ubuntu からは
`/mnt/c/Users/a/0Dev/GamersProgrammingSoft1` に見えます。

```
cd /mnt/c/Users/a/0Dev/GamersProgrammingSoft1
make            # build/gps1 ができます
make test       # 画面なしのテスト ("0 failed" と出れば OK)
make run        # ソフトを起動
```

サンプルを開くには:

```
./build/gps1 samples/sample.gps1
```

ウィンドウは Windows の画面にそのまま表示されます (WSLg)。

### うまくいかないとき

- `GTK 4 が見つかりません` と出る → 「2. ビルドに使う道具を入れる」をもう一度。
- ウィンドウが出ない → PowerShell で `wsl --update` を実行し、`wsl --shutdown` のあと
  Ubuntu を開き直してください。
- 日本語が四角になる → `sudo apt install fonts-noto-cjk`
- `/mnt/c` の下だとビルドが少し遅いことがあります。気になる場合は
  Ubuntu 側 (`~/` の下) にフォルダをコピーしてビルドしてください。

## フォルダの中身

```
src/core/    プロジェクトのデータ (識別ID、型、データ・ルーチン、保存/読み込み)
src/ui/      画面 (GTK 4)、テーマ、言語切り替え
data/theme/  見た目 (green.css で色・余白・角丸を調整できます)
data/locale/ 画面の文字 (ja.txt / en.txt)
samples/     サンプルのプロジェクト
tests/       画面なしのテスト
```

## プロジェクトファイル (.gps1)

UTF-8 のテキストで、1 行に 1 つずつ書かれます。Git で差分が見やすい形です。
保存のときは一時ファイルに書いてから置き換えるので、途中で失敗しても元のファイルは壊れません。

```
GPS1 format=1
project name="サンプル" mode=app target=x86_64 next_id=0000c
module id=00000 name="メイン"
data id=00006 name="スコア" module=00000 scope=global kind=var type=u32 init="0"
```

---

<a id="english"></a>
# Gamer's Programming Soft 1 (English)

A visual programming tool. Instead of typing source code, you build a program
from "program chips" (one instruction per line) on screen. It feels close to
BASIC or assembly. Variables and routines are registered and picked from lists.

- Written in C, GUI with GTK 4
- Runs on Linux (on Windows, use WSL2)
- MIT License

## What works now (stages 1 and 2)

- Window with a soft green theme
- Japanese / English switch (top right; remembered for next time)
- Opens a project file (`.gps1`) and shows files, structs, data and routines,
  plus the properties (ID, type, size, ...) of the selected item
- Core: ID allocation, data and routine registration, structs and
  multi-dimensional arrays, scopes, save and load (with headless tests)

The routine editor comes in stage 3, code generation (ELF output) in stage 4.

## Requirements

On Windows, use **Ubuntu 24.04 on WSL2**.

1. In PowerShell (as administrator): `wsl --install -d Ubuntu-24.04`, then restart.
2. In Ubuntu:
   ```
   sudo apt update
   sudo apt install build-essential pkg-config libgtk-4-dev nasm git fonts-noto-cjk
   ```

## Build and run

```
cd /mnt/c/Users/a/0Dev/GamersProgrammingSoft1
make            # builds build/gps1
make test       # headless tests (should print "0 failed")
make run        # starts the program
./build/gps1 samples/sample.gps1
```

The window appears on the Windows desktop (WSLg).
