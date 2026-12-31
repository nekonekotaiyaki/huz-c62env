# huz-c62env

[English](./README.md)

Huz on HuC62 chipset Emulation System for development environment

Huz on HuC62 chipset Emulation System を動かすための材料（ROM、フォント、設定のひな形）と、全部を集めて `huz/` フォルダーを作る道具です。

ファンが作っている、非公式のプロジェクトです。元のハードウェアとソフトウェアの権利を持つ会社とは関係がなく、承認も支援も受けていません。会社名と製品名は、それぞれの持ち主のものです。元の ROM、SDK のバイナリ、マニュアルは、入っていません。
ここにある ROM、フォント、画面の絵は、独自に作ったものか、自由に使えるものです。

## リポジトリの一覧
| リポジトリ | 中身 | ライセンス |
|---|---|---|
| [huz-c62emu](https://github.com/nekonekotaiyaki/huz-c62emu) | エミュレータ `huz` | GPLv3 以降 |
| [huz-c62manip](https://github.com/nekonekotaiyaki/huz-c62manip) | 設定と起動をする、画面付きのアプリ | GPLv3 以降 |
| **huz-c62env** | ROM、設定のひな形、全部を集める `make_huz.sh` | GPLv3 以降 |
| [huz-c62dev](https://github.com/nekonekotaiyaki/huz-c62dev) | 開発ツール（コンパイラー、アセンブラー、リンカー、デバッガー） | GPLv3 以降 |
| [huz-c62sdk](https://github.com/nekonekotaiyaki/huz-c62sdk) | ゲームに入れるライブラリ、ヘッダー、見本のゲーム | zlib |
| [huz-c62tool](https://github.com/nekonekotaiyaki/huz-c62tool) | 画像、音声、動画の変換と、CD のイメージ作り | GPLv3 以降 |

## はじめかた（huz フォルダーの作り方）
Windows の、MSYS2 の UCRT64 のシェルで作ります。先に、必要なものを入れます。

    pacman -S git mingw-w64-ucrt-x86_64-toolchain mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja mingw-w64-ucrt-x86_64-SDL2 mingw-w64-ucrt-x86_64-libsamplerate mingw-w64-ucrt-x86_64-ffmpeg

6つのリポジトリを、同じフォルダーに並べます。

    for r in emu dev tool manip sdk env; do git clone https://github.com/nekonekotaiyaki/huz-c62$r; done

emu、dev、tool、manip をビルドします。

    for r in emu dev tool manip; do cmake -G Ninja -DCMAKE_BUILD_TYPE=Release -S huz-c62$r -B huz-c62$r/build && cmake --build huz-c62$r/build; done

全部を集めて、`huz/` フォルダーを作ります。ROM と SDK も、ここで作ります。

    cd huz-c62env
    bash tools/make_huz.sh                # build/huz/ にできる
    bash tools/make_huz.sh /c/huz         # 場所を決めるとき

できたフォルダーの `manip.exe`（マニピュレータ）を起動すると、CD とパッドの設定、「遊ぶ」と「開発」の起動ができます。
マニピュレータを使わないときは、できたフォルダーで、次のように動かします。
```
bin/huz user/play.cfg                 # 遊ぶ（メニューが出る）
bin/huz user/dev.cfg                  # 開発する（huzdb を待つ）
```
`bin` に PATH を通せば、どのフォルダーでも `huzcc game.c` で `.ex` が作れます。環境変数は要りません。
作り直しても、`user/` にある設定とセーブデータは、そのまま残ります。

## 内容
- `docs/rom-design.md` ROM の設計メモ（外から見える約束と、未確認の点）
- `docs/third-party.md` 他の人が作ったもの（フォントの元データ）の出どころとライセンス
- `src/rom/` ROM のソース。`startup/`（入口表、起動ルーチン、リセットベクタ）、`bios/`（PIO の BIOS）、`fsys/`（バックアップメモリのファイルシステム）、`monitor/`（ホストの命令で、主メモリの読み書きと実行をするモニタ）、
  `font/`（ROM のフォントと `font_adrs`）、`menu/`（BIOS の ROM のメニュー、CD プレーヤー、ファイルメンテナンス）、`logo/`（起動のロゴ）、`cd/`（CD-ROM ドライブ）、`video/`（画面）、`pad/`（パッド）、`LINKFILE`（セグメントの置き場所）
- `assets/menu/` メニューの絵の元データ（BMP）。`bg.bmp` は背景（256×240）、`sprite.bmp` は駅、猫の手、機関車（128×128、16色、0番が透明）
- `assets/logo/` 起動のロゴの元データ。`logo.apng` は、256×240 のアニメーション PNG。1コマ目は、メニューの背景と同じ絵
- `assets/splash/` デバッガの ROM の待ち画面の絵。`splash.bmp`（256×240）。ロゴのコマに、文字を焼き込んだもの
- `assets/user/` 設定ファイルのひな形。`play.cfg`（遊ぶ）、`dev.cfg`（開発する）
- `tools/build_rom.sh` ROM のイメージを作る
- `tools/make_huz.sh` 各リポジトリでできたものを集めて、配る形の `huz/` フォルダーを作る
- `tools/mkfont.c` フォントの元データ（BDF）を、ROM に入れる形にする。`build_rom.sh` が使う

## ROM の作り方
```
bash tools/build_rom.sh               # build/rom/ に、rom.bin と bios.bin（どちらも1MB）ができる
```
`huzcp`、`huzc`、`huzas`、`huzlk` が PATH に要ります（ほかの場所なら、環境変数 `HUZCP`、`HUZC`、`HUZAS`、`HUZLK`）。
フォントのデータを作るのに、`gcc` も使います（ほかのコンパイラーなら、環境変数 `CC`）。メニューの絵には、huz-c62tool の
`imageconv` を使います（PATH にない場所なら、環境変数 `IMAGECONV`）。ロゴには、同じ huz-c62tool の `movieconv`（環境変数
`MOVIECONV`）を使います。`movieconv` が呼ぶ `ffmpeg` と `imageconv` は、PATH に要ります。DOSBox と SDK は要りません。

- `rom.bin` デバッガの ROM。待ち画面を出して、ホスト（`huzdb`）を待ちます。プログラムを始めると、待ち画面は消えます
- `bios.bin` BIOS の ROM。夜空の路線図のメニューが出ます。上と右で次の駅、下と左で前の駅、Ⅰ か RUN で決定です。
  ゲームの駅では、登録ブロック（`REGIST.BIN`）の入った CD のタイトルが出て、決定すると、ロゴが流れてから起動します。プログラムが終わると、メニューに戻ります。
  起動できる CD の作り方は、huz-c62tool の README（`cdmake`）と、`docs/rom-design.md` を見てください。
  CD プレーヤーは、Ⅰ で再生と一時停止、Ⅱ で停止、左右で曲、SELECT でメニューに戻ります。曲が進むと、機関車がレールを走ります。
  ファイルメンテナンスは、セーブデータ（バックアップメモリ）の一覧、コピー、削除、初期化です。上下で選び、左右で内蔵とカードを切り替えます。
  Ⅰ で、することの一覧が出ます。Ⅱ か SELECT で戻ります。初めて使うカードは、ここで初期化してください
  この ROM でも、`huzdb` をつなげば、プログラムを読み込んで動かせます

どちらを使うかは、エミュレータの設定の `rom` の `path` で選びます。

ゲームにリンクする起動コードと SDK は、huz-c62sdk にあります。

## License

GNU General Public License v3.0 以降（GPL-3.0-or-later）。第3版か、それより後の版の、どちらかを選んで、その条件で使えます。無保証です。
全文は [`LICENSE`](./LICENSE) を参照してください。

フォントの元データの出どころとライセンスは、[`docs/third-party.md`](./docs/third-party.md) にあります。

(C)2026 Huz Project
