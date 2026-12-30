# 他の人が作ったもの（third_party）

このリポジトリに含まれる、他の人が作ったデータの、出どころとライセンスです。
どれも、再配布、改変、商用利用ができます。GPLv3 の本体と、組み合わせて使えます。

## 東雲フォント（`third_party/fonts/shinonome/`）

- 配布元: The Electronic Font Open Laboratory（/efont/）。`shinonome-0.9.11p1`（原作: 古川泰之さん）
- ライセンス: パブリックドメイン。日本では著作権の放棄が法的にできないため、`AUTHORS` に挙げられた作者が、
  権利を行使しないと宣言することで、実質的なパブリックドメインとする。自由な改造、他形式への変換、
  組み込み、再配布ができる。無保証（`LICENSE`）
- 使うもの（ゴシック体、BDF）:
  | ファイル | 内容 | 使い道（`fontset`） |
  |---|---|---|
  | `shnmk16.bdf` | 漢字 16×16（JIS X 0208） | 0 |
  | `shnmk12.bdf` | 漢字 12×12（JIS X 0208） | 1 |
  | `shnm8x16r.bdf` | ANK 8×16（JIS X 0201。円記号と半角カナを含む） | 2 |
  | `shnm6x12r.bdf` | ANK 6×12（JIS X 0201） | 3、5 |
- `LICENSE`、`AUTHORS`、`README` は、元のまま（EUC-JP）。読みやすいように、UTF-8 に変換したもの（`*.utf8.txt`）を添える

## 美咲フォント（`third_party/fonts/misaki/`）

- 作者: Num Kadoma（Copyright (C) 2002-2021）。2021-05-05 版
- ライセンス: 改変の有無に関わらず、商用でも、自由に使用、複製、再配布ができる。無保証（`misaki.txt`）
- 使うもの: `misaki_gothic.bdf`（8×8 の全角。ANK 8×8（`fontset` 4）の字に使う）
- 全角の英数字、カタカナを、ANK の字として使う（半角は 4 ドット幅で、8 ドットの枠に合わないため）

## Cinzel、Cinzel Decorative（絵の中の文字だけ）

- 作者: Natanael Gama、The Cinzel Project Authors。Google Fonts で配布
- ライセンス: SIL Open Font License 1.1。フォントで描いた絵には、条件が付かない
- 使うもの: デバッガの ROM の待ち画面（`assets/splash/splash.bmp`）の文字。絵に焼き込んであって、フォントのファイルは入っていない

## 加工について

`fontset` 5（ANK 8×12）は、`shnm6x12r.bdf` を、1 ドットずらして重ねて太らせ、8 ドット幅の枠に入れて作る。
`tools/mkfont.c` が、ROM を作るときに行う。PC-98 の罫線は、プログラムで描く予定（まだない）。
