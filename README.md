# huz-c62env
Huz on HuC62 chipset Emulation System for development environment

Huz Project の、Huz on HuC62 chipset Emulation System 向けの開発環境です。
ROM、フォント、起動コード、ゲーム用 SDK のソースなど、「動かすための材料」を置きます。

- ツール（リンカ、デバッガなど）は、huz-c62dev にあります。このリポジトリは、それらのバイナリが PATH にあることだけを前提にします
  （`huzlk` など。ソースやライブラリへの依存はありません）
- エミュレータは huz-c62emu です。このリポジトリで作った ROM を、読み込んで動かします
- 実機の ROM の中身、SDK のバイナリ、ヘッダーの文面は、入れません。フォントや画面の絵は、独自に作ったものだけを置きます

## 内容
- `docs/rom-design.md` ROM の設計メモ（外から見える約束と、未確認の点）
- `docs/third-party.md` 他の人が作ったもの（フォントの元データ）の出どころとライセンス
- `src/rom/` ROM のソース。`startup/`（入口表、起動ルーチン、リセットベクタ）、`bios/`（PIO の BIOS）、`fsys/`（バックアップメモリのファイルシステム）、`monitor/`（ホストの命令で、主メモリの読み書きと実行をするモニタ）、
  `font/`（ROM のフォントと `font_adrs`）、`menu/`（BIOS の ROM のメニュー、CD プレーヤー、ファイルメンテナンス）、`logo/`（起動のロゴ）、`cd/`（CD-ROM ドライブ）、`video/`（画面）、`pad/`（パッド）、`LINKFILE`（セグメントの置き場所）
- `src/lib/` アプリにリンクするもの。`startup.s`（起動コード）、`stack.s`（スタック）
- `assets/menu/` メニューの絵の元データ（BMP）。`bg.bmp` は背景（256×240）、`sprite.bmp` は駅、猫の手、機関車（128×128、16色、0番が透明）
- `assets/logo/` 起動のロゴの元データ。`logo.apng` は、256×240 のアニメーション PNG。1コマ目は、メニューの背景と同じ絵
- `tools/build_rom.sh` ROM のイメージを作る
- `tools/mkfont.c` フォントの元データ（BDF）を、ROM に入れる形にする。`build_rom.sh` が使う
- `tools/build_lib.sh` アプリにリンクするものを作る

## ROM の作り方
```
bash tools/build_rom.sh               # build/rom/ に、rom.bin と bios.bin（どちらも1MB）ができる
```
`huzcp`、`huzc`、`huzas`、`huzlk` が PATH に要ります（ほかの場所なら、環境変数 `HUZCP`、`HUZC`、`HUZAS`、`HUZLK`）。
フォントのデータを作るのに、`gcc` も使います（ほかのコンパイラーなら、環境変数 `CC`）。メニューの絵には、huz-c62tool の
`imageconv` を使います（PATH にない場所なら、環境変数 `IMAGECONV`）。ロゴには、同じ huz-c62tool の `movieconv`（環境変数
`MOVIECONV`）を使います。`movieconv` が呼ぶ `ffmpeg` と `imageconv` は、PATH に要ります。DOSBox と SDK は要りません。

- `rom.bin` デバッガの ROM。画面は使わず、ホスト（`huzdb`）を待ちます
- `bios.bin` BIOS の ROM。夜空の路線図のメニューが出ます。上と右で次の駅、下と左で前の駅、Ⅰ か RUN で決定です。
  ゲームの駅では、登録ブロック（`REGIST.BIN`）の入った CD のタイトルが出て、決定すると、ロゴが流れてから起動します。プログラムが終わると、メニューに戻ります。
  起動できる CD の作り方は、huz-c62tool の README（`cdmake`）と、`docs/rom-design.md` を見てください。
  CD プレーヤーは、Ⅰ で再生と一時停止、Ⅱ で停止、左右で曲、SELECT でメニューに戻ります。曲が進むと、機関車がレールを走ります。
  ファイルメンテナンスは、セーブデータ（バックアップメモリ）の一覧、コピー、削除、初期化です。上下で選び、左右で内蔵とカードを切り替えます。
  Ⅰ で、することの一覧が出ます。Ⅱ か SELECT で戻ります。初めて使うカードは、ここで初期化してください
  この ROM でも、`huzdb` をつなげば、プログラムを読み込んで動かせます

どちらを使うかは、エミュレータの設定の `rom` の `path` で選びます。

## 起動コードの作り方
```
bash tools/build_lib.sh               # build/lib/_startup.o、_stack.o ができる
```
`huzas` が PATH に要ります（ほかの場所なら、環境変数 `HUZAS`）。DOSBox と SDK は要りません。

SDK の `_startup.o`、`_stack.o` と同じ名前なので、LINKFILE のフォルダーを変えるだけで使えます。警告文と10秒の待ちがなく、
命令キャッシュを有効にしてから `main` を呼びます。違いの一覧は、`src/lib/startup.s` の冒頭にあります。

## 予定
1. ゲーム用 SDK のソース

## License

GNU General Public License v3.0 (GPLv3)。全文は [`LICENSE`](./LICENSE) を参照してください。

(C)2026 Huz Project
