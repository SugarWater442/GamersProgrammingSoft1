# ゲーマー式普通のプログラミングソフト1号 (Gamer's Programming Soft 1)

[English version](README.md)

機械の中で何が起きているかを知りたい人のための、画面で組み立てるプログラミングソフトです。
文字でプログラムを書く代わりに、1 行 = 1 命令の **プログラムチップ** を並べ、
変数やルーチンは一覧から選んで使います。操作感は BASIC やアセンブラに近いです。

![ルーチン編集画面](docs/manual/images/ja_main.png)

- プログラムチップから **x86-64 の機械語を直接作ります**。アセンブラ・リンカ・コンパイラは使いません。
  ELF の実行ファイル、`.a` / `.so` のライブラリ、生の `.bin` ファイルも、このソフトが自分で書き出します。
- 2 つのモード: Linux 用の **OS内のソフト用** (システムコール、libc などの共有ライブラリ) と、
  **OS開発用** (16 / 32 / 64 ビットのコード、ブートセクタ、`INT`、`IN` / `OUT` など)。
- 構造体と多次元配列、3 段階のスコープ (グローバル / ファイル / ルーチン内)、再帰呼び出し。
- 画面は英語と日本語 (右上で切り替え)。
- C 言語と GTK 4 で書かれています。MIT ライセンス。

**紹介ページ (英語):** https://marktween.neocities.org/

**説明書:** [日本語](docs/manual/ja/index.html) / [English](docs/manual/en/index.html)
(`docs/manual/ja/index.html` をブラウザで開いてください)

## 必要なもの

- GTK 4 が使える Linux (Ubuntu 24.04 をおすすめします)。
- Windows 10 / 11 では **WSL2** の Ubuntu 24.04 を使います。ウィンドウはそのまま
  Windows の画面に出ます (WSLg)。
- 作ったプログラムは x86-64 の Linux で動きます。

### Windows: WSL2 を入れる (1 回だけ)

1. スタートボタンを右クリックして **ターミナル (管理者)** か **PowerShell (管理者)** を開きます。
2. 次のように打ちます:
   ```
   wsl --install -d Ubuntu-24.04
   ```
3. PC を再起動し、スタートメニューから **Ubuntu 24.04** を開きます。
   ユーザー名とパスワードを決めます (パスワードは `sudo` のときに聞かれます)。

すでに WSL を使っている場合は、PowerShell で `wsl --version` と打って WSL のバージョンが
出れば大丈夫です。あとでウィンドウが出ないときは `wsl --update` を 1 回実行してください。

### ビルドに使う道具を入れる (1 回だけ)

Ubuntu の画面で:

```
sudo apt update
sudo apt install build-essential pkg-config libgtk-4-dev git fonts-noto-cjk
```

- `build-essential` … C コンパイラと make (このソフト自体を作るために使います)
- `libgtk-4-dev` … GTK 4 (画面を作るライブラリ)
- `fonts-noto-cjk` … 日本語のフォント

## ダウンロード

git を使う場合:

```
cd ~
git clone https://github.com/SugarWater442/GamersProgrammingSoft1.git
cd GamersProgrammingSoft1
```

ZIP の場合は、GitHub のページの **Code** → **Download ZIP** でダウンロードし、Ubuntu で:

```
cd ~
unzip /mnt/c/Users/Windowsのユーザー名/Downloads/GamersProgrammingSoft1-main.zip
cd GamersProgrammingSoft1-main
```

(Windows の C ドライブは Ubuntu からは `/mnt/c` に見えます)

## ビルドして試す

```
make          # build/gps1 と build/gps1-build ができます
make test     # テスト。2 つとも最後が "0 failed" なら OK
make run      # ソフトを起動
```

最初は英語の画面で起動します。右上の「English」を「日本語」に変えると、
次からも日本語で起動します。

サンプルを開いて **実行** (F5) を押してみましょう:

```
./build/gps1 samples/ja/hello.gps1
```

出力のウィンドウに `Hello, World!` と出れば成功です。

## インストール

```
sudo make install
```

`gps1` と `gps1-build` が `/usr/local/bin` に、画面の文字とテーマが `/usr/local/share/gps1` に入り、
アイコン付きのメニュー項目もできます。そのあとは `gps1` と打つだけで起動できます。
WSL2 では、少し待つと Windows のスタートメニューの「Ubuntu」フォルダにも出ることが多いです。

`sudo` を使わずに自分のためだけに入れる場合:

```
make install PREFIX=$HOME/.local
```

(`~/.local/bin` に PATH が通っている必要があります。Ubuntu ではログインし直すと通ります)

取り除くときは、入れたときと同じ PREFIX で:

```
sudo make uninstall
```

## サンプル

| ファイル | 内容 |
|---|---|
| `samples/ja/hello.gps1` | システムコール `write` で Hello World |
| `samples/ja/libc.gps1` | 再帰呼び出しと、libc の `printf` の呼び出し |
| `samples/ja/sample.gps1` | 構造体・多次元配列・スコープ |
| `samples/ja/boot.gps1` | 16 ビットのブートセクタ (QEMU で動かします) |
| `samples/ja/mathlib.gps1` | スタティックライブラリ (`.a`) と共有ライブラリ (`.so`) を作る |
| `samples/ja/usemath_a.gps1` | `.a` を使う (先に `mathlib` をビルド) |
| `samples/ja/usemath_so.gps1` | `.so` を使う (先に `mathlib` をビルド) |

`samples/` には同じサンプルの英語版があります。

画面を使わずにビルドすることもできます:

```
./build/gps1-build samples/ja/hello.gps1          # samples/ja/out/ に作る
./build/gps1-build --run samples/ja/libc.gps1     # 作って動かす
./build/gps1-build --list samples/ja/hello.gps1   # 機械語の一覧を表示する
```

ブートセクタ:

```
sudo apt install qemu-system-x86
./build/gps1-build samples/ja/boot.gps1
qemu-system-i386 -drive format=raw,file=samples/ja/out/boot.bin
```

## うまくいかないとき

- `make` で **「GTK 4 が見つかりません」** と出る → 上の「ビルドに使う道具を入れる」をもう一度。
- **WSL2 でウィンドウが出ない** → PowerShell で `wsl --update`、次に `wsl --shutdown` を実行し、
  Ubuntu を開き直してください。
- **日本語が四角になる** → `sudo apt install fonts-noto-cjk`
- **`/mnt/c` の下だとビルドが遅い** → フォルダを Ubuntu のホーム (`~/`) にコピーしてください。

## フォルダの中身

```
src/core/     プロジェクトのデータ (識別ID、型、データ、ルーチン、保存と読み込み)
src/ir/       中間表現とビルド前のチェック
src/backend/  機械語を作る部分 (x86_64/ が x86-64 の命令を直接作る)
src/output/   ELF 実行ファイル・.so・.a・.bin の書き出しとリンカ
src/ui/       GTK 4 の画面
tools/        gps1-build (画面を使わないビルド)
data/         画面の文字 (locale/) とテーマ (theme/green.css)
dist/         メニュー項目とアイコン
docs/manual/  HTML の説明書 (en / ja)
samples/      サンプルのプロジェクト (ja/ が日本語版)
tests/        テスト (test_build は小さなプログラムを作って実際に動かす)
```

## ライセンス

MIT ライセンス。Copyright (c) 2026 Mark Tween。[LICENSE](LICENSE) を見てください。
