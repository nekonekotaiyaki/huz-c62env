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
- `src/rom/` ROM のソース。`startup/`（入口表、起動ルーチン、リセットベクタ）、`bios/`（PIO の BIOS）、`monitor/`（ホストの命令で、主メモリの読み書きと実行をするモニタ）、
  `LINKFILE`（セグメントの置き場所）
- `src/lib/` アプリにリンクするもの。`startup.s`（起動コード）、`stack.s`（スタック）
- `tools/build_rom.sh` ROM のイメージを作る
- `tools/build_lib.sh` アプリにリンクするものを作る

## ROM の作り方
```
export PCFX_SDK=/path/to/fxga/bin     # FXCC.EXE、FXAS.EXE、DOS4GW.EXE などがあるフォルダー
bash tools/build_rom.sh               # build/rom/rom.bin（1MB）ができる
```
`dosbox` と `huzlk` が PATH に要ります（ほかの場所なら、環境変数 `DOSBOX`、`HUZLK`）。

## 起動コードの作り方
```
bash tools/build_lib.sh               # build/lib/_startup.o、_stack.o ができる
```
`huzas` が PATH に要ります（ほかの場所なら、環境変数 `HUZAS`）。DOSBox と SDK は要りません。

SDK の `_startup.o`、`_stack.o` と同じ名前なので、LINKFILE のフォルダーを変えるだけで使えます。警告文と10秒の待ちがなく、
命令キャッシュを有効にしてから `main` を呼びます。違いの一覧は、`src/lib/startup.s` の冒頭にあります。

## 予定
1. ROM のモニタ（DBPIO で `huzdb` と話す）
2. 独自のフォント
3. ゲーム用 SDK のソース

## License

GNU General Public License v3.0 (GPLv3)。全文は [`LICENSE`](./LICENSE) を参照してください。

(C)2026 Huz Project
