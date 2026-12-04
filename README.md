# ゲーマー式普通のプログラミングソフト1号 (Gamer's Programming Soft 1)

[English](#english) は下にあります。

文字でプログラムを書くのではなく、1 行 = 1 命令の「プログラムチップ」を
画面で並べてプログラムを作るソフトです。操作感は BASIC やアセンブラに近く、
変数やルーチンは登録式で、一覧から選んで使います。

- 本体: C 言語 / GUI: GTK 4
- プログラムチップから**機械語を直接作ります**。アセンブラやリンカなど、
  ほかの言語の道具は使いません
- 対象: Linux (Windows では WSL2 の上で動かします)
- ライセンス: MIT

## 今できること (段階 1〜7)

- やわらかい緑のテーマのウィンドウ、日本語 / English の切り替え (右上)
- プロジェクトの新規作成 (OS内のソフト用 / OS開発用)、開く、保存 (`.gps1`)
- **ルーチン編集画面**
  - 行 (プログラムチップ) をクリックすると、その行を編集できます
  - 行と行の間をクリックすると、そこに新しい行を入れられます
    (マウスを乗せると行間がだんだん色付きます)
  - 命令は一覧から選びます。検索欄に「加算」や「add」と打つと絞り込めます
  - データ・ラベル・ルーチンは名前を打つと絞り込まれる一覧から選びます
    (例: `v` と打つと `v` で始まる名前が先、`v` を含む名前が後に並びます)。
    数値 (`10`、`0x1F`、`-3`) やレジスタ (`rax` など) もそのまま打てます
  - 行をドラッグして行間に落とすと並べ替え
  - Shift+クリックで複数行を選択、Ctrl+C / Ctrl+X / Ctrl+V でコピー・切り取り・貼り付け、
    Delete で削除、↑↓ で選択を移動、Insert で行間を選択
  - Ctrl+Z で元に戻す、Ctrl+Y (Ctrl+Shift+Z) でやり直す
  - おかしな行 (未設定のオペランド、スコープの外のデータなど) には ⚠ が付きます
- 左の「＋」から、ルーチン・データ・ファイルを登録できます。
  選ぶと下のパネルで名前・型・配列の要素数・スコープなどを変えられます
- 識別ID はいつでも一覧と下のパネルで確認できます

- **ビルドと実行** (段階 4)
  - 上の「ビルド」(F7) で実行ファイルを作ります。変更があれば先に保存します。
    x86-64 の機械語と ELF ファイルは、このソフトが自分で作ります (nasm や ld は使いません)
  - 「実行」(F5) でビルドしてから動かし、プログラムが画面に出した文字と
    終了コードを「出力を見る」ウィンドウに表示します (10 秒で止まります)
  - 「出力を見る」で、問題の一覧 (クリックするとその行へ移ります) と、
    作られた機械語の一覧 (番地・バイト列・命令) を見られます
  - できたファイルはプロジェクトファイルと同じフォルダの `out/` に入ります
    - OS内のソフト用: `out/名前` (Linux の実行ファイル、ELF64)
    - OS開発用: `out/名前.bin` (生のバイナリ。動かすには QEMU などを使います)
  - ルーチンのパネルの「始まり」にチェックを入れたルーチンからプログラムが始まります
    (どれにも入れていなければ一覧の最初のルーチン)。一覧には「▶始まり」と出ます

- **ルーチンの呼び出し・外部ルーチン** (段階 5)
  - 「ルーチン呼び出し」「外部ルーチン呼び出し」の行では、パネルで**引数**を「＋ 引数を足す」から並べ、
    「×」で消せます。呼ぶ先の引数の名前と型が横に出ます。**戻り値の入れ先**も選べます
  - ルーチンの引数・戻り値は、そのルーチンに所属するデータ (スコープ「ルーチン内」) の
    「役割」を「引数」「戻り値」にして作ります。引数は登録した順です。
    呼び出し規約を「LinuxAPI 用 (System V ABI)」か「システムコール」にしたルーチンで使えます
  - ルーチン内のデータ (ローカル・引数・戻り値) は**スタック**に置かれ、呼ぶたびに新しくなります
    (初期値もそのたびに入ります)。なので再帰呼び出しもできます。
    呼び出し規約が「オリジナル」のルーチンでは、今までどおり固定の場所に置かれます
  - 「保存するレジスタ」(Uses) に書いたレジスタ (例: `rbx,r12`) は、入口で保存し、戻るときに元に戻します
  - 左の「＋」→「外部ルーチンを登録」で、共有ライブラリの関数 (例: libc.so.6 の `printf`) を登録できます。
    シンボル名・ライブラリ・呼び出し規約 (System V にします)・戻り値・引数・可変長を設定します
  - 外部ルーチンを使うと、実行ファイルに動的リンクの情報をこのソフトが自分で書きます
    (ld は使いません)。実行すると Linux の動的リンカがライブラリを読み込みます
  - 「始まり」のルーチンに戻り値があると、それが終了コードになります

- **OS開発用モード・ブートセクタ** (段階 6)
  - ルーチンのパネルの「コードの大きさ」で 16 / 32 / 64 ビットを選べます
    (OS開発用の新しいルーチンは 16 ビット)。ブートセクタは 16 ビットで書きます
  - 16 / 32 ビットでは `ax` `eax` などを使います (`rax` や `r8` などはありません)。
    メモリ同士の計算などはできないので、いったんレジスタに入れてください (⚠ で教えてくれます)
  - 16 ビットで「間接読み込み・書き込み」に使えるレジスタは `bx` `si` `di` `bp` です
  - 何も選んでいないときのパネル (プロジェクトの設定) の「ブートセクタにする」に
    チェックを入れると、出力を 512 バイトにして最後に `55 AA` を付けます (510 バイトを超えるとエラー)
  - サンプル `samples/boot.gps1` は、電源を入れると画面に文字を出すブートセクタです

- **ライブラリの出力と利用** (段階 7)
  - プロジェクトの設定の「出力」で、実行ファイル・スタティックライブラリ (`.a`)・
    共有ライブラリ (`.so`)・その両方を選べます (OS内のソフト用)
  - スコープが「グローバル」のルーチン (`.a` ではデータも) が、外から使える記号になります。
    記号の名前はルーチン・データの名前です (C 言語から呼ぶなら英数字の名前にします)
  - `.a` は `out/lib名前.a`、`.so` は `out/lib名前.so` にできます。どちらも Linux の標準の形で、
    このソフトが自分で書き出します (ar や ld は使いません)。C 言語のプログラムからも使えます
  - 使う側では「外部ルーチン」を登録し、ライブラリ欄に
    - `.a` なら、プロジェクトファイルからの場所 (例: `out/libmathlib.a`)。ビルドのときに中身を取り込みます
    - `.so` なら名前 (例: `libmathlib.so`)。実行するとき、実行ファイルと同じフォルダから読み込まれます
  - 取り込める `.a` は、このソフトで作ったものだけです (ほかのツールの `.a` はエラーになります)
  - 共有ライブラリで外に見せるのはルーチンだけです (データは `.a` だけ)

構造体の編集画面はまだありません (サンプルの構造体を表示できます)。

### コード生成で知っておくこと

- `r11` と `r10` はいつも作業用に使うので、値が壊れます。
  乗算・除算・余りでは `rax` と `rdx`、シフト・ローテートのビット数がデータやレジスタのときは `rcx` も使います
- 配列・構造体のデータはそのままでは使えません。「アドレス」命令で場所をレジスタに入れ、
  「間接読み込み」「間接書き込み」で 1 つずつ読み書きします
- OS開発用の .bin は ORG の番地から、命令・定数・データ・初期値なしのデータ (0 で埋めたもの) の順に並びます。
  ルーチンごとに 16 / 32 / 64 ビットの命令を作ります。16 / 32 ビットのコードでは作業用レジスタを使いません
- 間接書き込みに数値をそのまま書くと 8 バイト (qword) 書き込みます。
  1 バイトだけ書くときは `al` などの小さいレジスタを使ってください
- プログラムは「始まり」のルーチンが終わると、終了コード 0 (戻り値があればその値) で終わります。
  libc を使うときは libc の `exit` で終わるので、`printf` の出力もきちんと出ます
- 引数の受け渡し (System V ABI): 1〜6 個目は `rdi rsi rdx rcx r8 r9`
  (システムコール規約では 4 個目が `r10`)、7 個目からはスタック、戻り値は `rax` です。
  配列・構造体・文字列のデータを引数にすると、その**アドレス**を渡します
- C の関数に文字列を渡すときは、最後に 0 が入るように、文字列データの配列の要素数を
  文字数より 1 つ以上多くしてください (例: `Hello` なら要素数 6 以上)

### キー操作

| キー | 動き |
|---|---|
| ↑ / ↓ | 選んでいる行を動かす (Shift で範囲を広げる) |
| Insert | 選んでいる行の前の行間を選ぶ |
| Delete | 選んでいる行を削除 |
| Ctrl+C / Ctrl+X / Ctrl+V | 行のコピー / 切り取り / 貼り付け |
| Ctrl+Z / Ctrl+Y | 元に戻す / やり直す |
| Ctrl+S / Ctrl+Shift+S | 保存 / 名前を付けて保存 |
| Ctrl+O | 開く |
| F7 (Ctrl+B) | ビルド |
| F5 | ビルドして実行 |
| Esc | 選択をやめる |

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
sudo apt install build-essential pkg-config libgtk-4-dev git fonts-noto-cjk
```

- `build-essential` … C コンパイラ (gcc) と make (このソフト自体を作るために使います)
- `libgtk-4-dev` … GTK 4 (画面を作るライブラリ)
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

### Hello World を動かす

```
./build/gps1 samples/hello.gps1
```

開いたら上の「実行」を押します (F5 でも同じ)。
「プログラムの出力」に `Hello, World!` と出れば成功です。

できたプログラムは Ubuntu から直接動かすこともできます:

```
./samples/out/hello
```

画面を使わずにビルドする道具もあります:

```
./build/gps1-build samples/hello.gps1          # out/ に作る
./build/gps1-build --run samples/hello.gps1    # 作って動かす
./build/gps1-build --list samples/hello.gps1   # 機械語の一覧を表示するだけ
```

### libc の printf を呼ぶ例

```
./build/gps1-build --run samples/libc.gps1
```

「階乗」ルーチン (引数 n、戻り値 答え、再帰) を 1〜10 で呼び、`printf` で `10! = 3628800` などと出します。

### ブートセクタを QEMU で動かす

QEMU (PC のエミュレータ) を 1 回だけ入れます:

```
sudo apt install qemu-system-x86
```

作って動かします:

```
./build/gps1-build samples/boot.gps1
qemu-system-i386 -drive format=raw,file=samples/out/boot.bin
```

QEMU のウィンドウに `Hello from the boot sector!` と出れば成功です (閉じるときはウィンドウの × で)。

### ライブラリを作って使う

```
./build/gps1-build samples/mathlib.gps1             # out/libmathlib.a と out/libmathlib.so を作る
./build/gps1-build --run samples/usemath_a.gps1     # .a を取り込んだ実行ファイル
./build/gps1-build --run samples/usemath_so.gps1    # .so を読み込む実行ファイル
```

どちらも `value = 49` と `value = 50` を出します。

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
src/ir/      中間表現 (CPU に依存しない形) とビルド前のチェック、診断
src/backend/ CPU ごとのコード生成 (x86_64/ … x86-64 の機械語を直接作る)
src/output/  番地を決めて ELF64 実行ファイル / .so / .a / .bin を書き出す (リンカに当たる部分も自前)
src/ui/      画面 (GTK 4)、テーマ、言語切り替え
tools/       gps1-build (画面を使わないビルド)
data/theme/  見た目 (green.css で色・余白・角丸を調整できます)
data/locale/ 画面の文字 (ja.txt / en.txt)
samples/     サンプルのプロジェクト
tests/       画面なしのテスト (test_build は小さなプログラムを作って実際に動かす)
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
- Generates machine code directly from program chips; no assembler, linker or other language tools are used
- Runs on Linux (on Windows, use WSL2)
- MIT License

## What works now (stages 1 to 7)

- Soft green window, Japanese / English switch (top right)
- New project (applications on an OS / OS development), open, save (`.gps1`)
- **Routine editor**
  - Click a line (program chip) to edit it; click between lines to insert a new one
    (the gap slowly lights up when you hover it)
  - Pick instructions from a searchable palette ("add" etc.)
  - Pick data, labels and routines from an incremental-search list
    (names starting with what you typed come first, then names containing it).
    Numbers (`10`, `0x1F`, `-3`) and registers (`rax`) can be typed directly
  - Drag a line onto a gap to move it
  - Shift+click for ranges, Ctrl+C / Ctrl+X / Ctrl+V, Delete, arrow keys, Insert
  - Ctrl+Z undo, Ctrl+Y (Ctrl+Shift+Z) redo
  - Lines with problems (missing operands, data out of scope, ...) get a ⚠ mark
- Register routines, data and files with the "+" button and edit them in the bottom panel
- IDs are always visible in the list and the bottom panel

- **Build and run** (stage 4)
  - "Build" (F7) makes the executable; the project is saved first if changed.
    The x86-64 machine code and the ELF file are written by this program itself (no nasm / ld)
  - "Run" (F5) builds, runs the program and shows its output and exit code (stopped after 10 seconds)
  - "Output" shows the problem list (click to jump to the line) and a machine code listing (address, bytes, instruction)
  - Files go to `out/` next to the project file: `out/NAME` (ELF64) for applications,
    `out/NAME.bin` (raw binary) for OS development
  - The program starts from the routine marked "Start" in its panel (default: the first routine)

- **Calls and external routines** (stage 5)
  - On "call routine" / "call external routine" lines the panel lists the **arguments**
    ("+ Add argument", "×" to remove; the callee's parameter names and types are shown)
    and the **result destination**
  - A routine's arguments and return value are its own data items (scope "routine") with the
    role "argument" / "return value", in registration order. They need the System V or syscall convention
  - Routine data (locals, arguments, return value) lives on the **stack** and is fresh on every call
    (so recursion works). With the "original" convention it stays in fixed places as before
  - Registers listed in "saved registers" (Uses, e.g. `rbx,r12`) are saved on entry and restored on return
  - "+" → "Add external routine" registers a shared library function (e.g. `printf` in libc.so.6):
    symbol, library, calling convention (System V), return type, arguments, variadic
  - The executable then gets dynamic link information written by this program itself (no ld)
  - If the start routine has a return value, it becomes the exit code
  - Try `./build/gps1-build --run samples/libc.gps1`

- **OS development mode and boot sectors** (stage 6)
  - Each routine has a "code size" of 16, 32 or 64 bits (new routines in OS mode are 16-bit)
  - 16/32-bit code uses `ax`, `eax` and so on (no `rax`, `r8`, ...). It has no scratch registers,
    so memory-to-memory operations need a register (a ⚠ diagnostic tells you)
  - In 16-bit code, pointers for indirect load/store must be `bx`, `si`, `di` or `bp`
  - "Make a boot sector" in the project settings (shown when nothing is selected) pads the output
    to 512 bytes ending with `55 AA` (an error if the code is over 510 bytes)
  - `samples/boot.gps1` prints text from a boot sector. Run it with
    `sudo apt install qemu-system-x86`, then
    `./build/gps1-build samples/boot.gps1` and
    `qemu-system-i386 -drive format=raw,file=samples/out/boot.bin`

- **Libraries** (stage 7)
  - "Output" in the project settings chooses an executable, a static library (`.a`),
    a shared library (`.so`) or both (applications only)
  - Routines with global scope (and, in a `.a`, data too) become symbols other programs can use.
    The symbol name is the item's name (use ASCII names if C code will call it)
  - Files go to `out/libNAME.a` and `out/libNAME.so`. Both are standard Linux formats written by
    this program itself (no ar / ld), so C programs can use them too
  - To use one, register an external routine and write as its library
    the `.a` path relative to the project file (e.g. `out/libmathlib.a`; its code is copied in when building)
    or the `.so` name (e.g. `libmathlib.so`; loaded at run time from the executable's folder)
  - Only `.a` files made by this software can be linked in (others give an error)
  - A shared library exports routines only (data only in a `.a`)
  - Try `./build/gps1-build samples/mathlib.gps1`, then
    `./build/gps1-build --run samples/usemath_a.gps1` and `./build/gps1-build --run samples/usemath_so.gps1`

There is no struct editor yet.

Code generation notes: `r11` and `r10` are always used as scratch registers; `rax`/`rdx`
are used by multiply/divide/modulo and `rcx` by shifts with a non-constant count.
Arrays and structs are accessed through "address" + indirect load/store. Storing an
immediate through a pointer writes 8 bytes; use a small register such as `al` to write one byte.
Arguments follow the System V ABI (`rdi rsi rdx rcx r8 r9`, then the stack; `r10` instead of `rcx`
with the syscall convention); arrays, structs and strings are passed by address. Strings passed to C
functions need a terminating 0, so make the string array at least one element longer than the text.

## Requirements

On Windows, use **Ubuntu 24.04 on WSL2**.

1. In PowerShell (as administrator): `wsl --install -d Ubuntu-24.04`, then restart.
2. In Ubuntu:
   ```
   sudo apt update
   sudo apt install build-essential pkg-config libgtk-4-dev git fonts-noto-cjk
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

Hello World: open `samples/hello.gps1` and press "Run" (F5). Or without the GUI:

```
./build/gps1-build --run samples/hello.gps1
./samples/out/hello
```
