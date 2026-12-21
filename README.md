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

## 予定
1. ROM のソース（起動コード `startup.s`、`stack.c`、入口表、モニタ）と、ROM のイメージを作る仕組み
2. 独自のフォント
3. ゲーム用 SDK のソース

## License

GNU General Public License v3.0 (GPLv3)。全文は [`LICENSE`](./LICENSE) を参照してください。

(C)2026 Huz Project
