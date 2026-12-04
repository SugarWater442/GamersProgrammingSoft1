# Gamer's Programming Soft 1

[日本語版はこちら (Japanese)](README.ja.md)

A visual programming tool for people who like to know what the machine is doing.
Instead of typing source code, you build a program from **program chips**
(one instruction per line) and pick your variables and routines from lists.
It feels close to BASIC or assembly.

![The routine editor](docs/manual/images/en_main.png)

- Turns program chips **directly into x86-64 machine code**. No assembler, linker
  or compiler is used: the ELF executables, `.a` / `.so` libraries and raw `.bin`
  files are all written by this program itself.
- Two modes: **applications** for Linux (system calls, libc and other shared libraries)
  and **OS development** (16 / 32 / 64-bit code, boot sectors, `INT`, `IN` / `OUT`, ...).
- Structs and multi-dimensional arrays, three scopes (global / file / routine), recursion.
- English and Japanese screens (switch at the top right).
- Written in C with GTK 4. MIT License.

**Website:** https://marktween.neocities.org/

**Manual:** [English](docs/manual/en/index.html) / [日本語](docs/manual/ja/index.html)
(open `docs/manual/en/index.html` in a web browser).

## Requirements

- Linux with GTK 4 (Ubuntu 24.04 is recommended).
- On Windows 10 / 11, use **WSL2** with Ubuntu 24.04. The window opens on the
  Windows desktop by itself (WSLg).
- The programs you make run on x86-64 Linux.

### Windows: install WSL2 (once)

1. Right-click the Start button and open **Terminal (Admin)** or **PowerShell (Admin)**.
2. Type:
   ```
   wsl --install -d Ubuntu-24.04
   ```
3. Restart the PC, then open **Ubuntu 24.04** from the Start menu.
   Choose a user name and a password (the password is asked for by `sudo`).

If you already use WSL, `wsl --version` in PowerShell should show a WSL version.
Run `wsl --update` once if the window does not appear later.

### Install the build tools (once)

In the Ubuntu terminal:

```
sudo apt update
sudo apt install build-essential pkg-config libgtk-4-dev git
```

Add `fonts-noto-cjk` if you want to use the Japanese screens.

## Download

With git:

```
cd ~
git clone https://github.com/SugarWater442/GamersProgrammingSoft1.git
cd GamersProgrammingSoft1
```

Or download the ZIP from the GitHub page (**Code** → **Download ZIP**), then in Ubuntu:

```
cd ~
unzip /mnt/c/Users/YOUR-WINDOWS-NAME/Downloads/GamersProgrammingSoft1-main.zip
cd GamersProgrammingSoft1-main
```

(Windows drives are visible from Ubuntu under `/mnt/c`, `/mnt/d`, ...)

## Build and try it

```
make          # builds build/gps1 and build/gps1-build
make test     # runs the tests; both lines should end with "0 failed"
make run      # starts the program
```

Open a sample and press **Run** (F5):

```
./build/gps1 samples/hello.gps1
```

`Hello, World!` appears in the output window.

## Install

```
sudo make install
```

This puts `gps1` and `gps1-build` in `/usr/local/bin`, the screen texts and theme in
`/usr/local/share/gps1`, and a menu entry with an icon. After that you can start it
by typing `gps1`. On WSL2, "Gamer's Programming Soft 1" also appears in the Windows
Start menu (in the "Ubuntu" folder), usually after a short while.

To install only for yourself, without `sudo`:

```
make install PREFIX=$HOME/.local
```

(Make sure `~/.local/bin` is in your `PATH`; on Ubuntu it is after you log in again.)

To remove it, use the same `PREFIX`:

```
sudo make uninstall
```

## Samples

| File | What it shows |
|---|---|
| `samples/hello.gps1` | Hello World with the `write` system call |
| `samples/libc.gps1` | A recursive routine, and calling `printf` in libc |
| `samples/sample.gps1` | Structs, multi-dimensional arrays and scopes |
| `samples/boot.gps1` | A 16-bit boot sector (run it with QEMU) |
| `samples/mathlib.gps1` | Makes a static library (`.a`) and a shared library (`.so`) |
| `samples/usemath_a.gps1` | Uses the `.a` (build `mathlib` first) |
| `samples/usemath_so.gps1` | Uses the `.so` (build `mathlib` first) |

`samples/ja/` has the same samples with Japanese names and comments.

You can also build without the window:

```
./build/gps1-build samples/hello.gps1          # build into samples/out/
./build/gps1-build --run samples/libc.gps1     # build and run
./build/gps1-build --list samples/hello.gps1   # print the machine code listing
```

Boot sector:

```
sudo apt install qemu-system-x86
./build/gps1-build samples/boot.gps1
qemu-system-i386 -drive format=raw,file=samples/out/boot.bin
```

## Troubleshooting

- **"GTK 4 was not found"** during `make`: install the build tools above again.
- **No window appears on WSL2:** run `wsl --update` in PowerShell, then `wsl --shutdown`,
  and open Ubuntu again.
- **Japanese text shows as boxes:** `sudo apt install fonts-noto-cjk`
- **Building under `/mnt/c` is slow:** copy the folder to your Ubuntu home (`~/`).

## Folders

```
src/core/     project data: IDs, types, data, routines, load/save
src/ir/       intermediate representation and the checks before building
src/backend/  machine code generation (x86_64/ encodes x86-64 directly)
src/output/   ELF executables, .so, .a and .bin writers, and the linker
src/ui/       the GTK 4 screens
tools/        gps1-build (building without the window)
data/         screen texts (locale/) and the theme (theme/green.css)
dist/         menu entry and icon
docs/manual/  the HTML manuals (en / ja)
samples/      sample projects
tests/        tests (test_build makes small programs and runs them)
```

## License

MIT License. Copyright (c) 2026 Mark Tween. See [LICENSE](LICENSE).
