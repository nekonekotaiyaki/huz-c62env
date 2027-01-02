#!/bin/bash
#---------------------------------------------------------------------------------------------------
# File		: make_huz.sh
# Desc		: 各リポジトリでできたものを集めて、配る形の huz/ フォルダーを作る
#
# 使い方: bash tools/make_huz.sh [出力先]     省略すると、build/huz
#
#   huz/manip     マニピュレータ。ここから起動する
#   huz/bin/      エミュレータとツール。ここに PATH を通すだけで使える
#   huz/rom/      rom.bin（デバッガを待つ）、bios.bin（メニュー）
#   huz/lib/      起動コード、ライブラリ
#   huz/include/  ヘッダー
#   huz/docs/     ライセンス
#   huz/user/     設定とセーブデータ。使う人のものなので、あるファイルには触らない
#
# 同じ場所に作り直すと、user/ のほかは、上書きになる。昔のファイルは、消さない
#
# 必要なもの:
#   huz-c62emu、huz-c62dev、huz-c62tool、huz-c62manip、huz-c62sdk
#              このリポジトリの隣に並べておく（ほかの場所なら、環境変数 REPOS に、親のフォルダー）。
#              emu、dev、tool、manip は、先にビルドしておく（bin/ にできたものを集める）
#   ROM と SDK は、集めた bin/ のツールを使って、ここで作る。gcc と ffmpeg が、PATH に要る（build_rom.sh を参照）
#---------------------------------------------------------------------------------------------------
set -e
OUT=${1:-}
[ -z "$OUT" ] || { mkdir -p "$OUT"; OUT=$(cd "$OUT" && pwd); }	# 移動する前の場所から数える
cd "$(dirname "$0")/.."
[ -n "$OUT" ] || { mkdir -p build/huz; OUT=$(cd build/huz && pwd); }
REPOS=$(cd "${REPOS:-..}" && pwd)

# 集めるもの。リポジトリの bin/ の名前（.exe はなくてよい）
BIN_EMU="huz"
BIN_DEV="huzcp huzc huzcc huzas huzlk huzlib huzdb"
BIN_MANIP="manip"
BIN_TOOL="cdmake imageconv movieconv audioconv modelconv imageviewer"

# 足りないものを、先に全部調べる
MISSING=0
# find_bin リポジトリ 名前  見つけたファイルを FOUND に入れる
find_bin() {
	FOUND=$REPOS/$1/bin/$2.exe
	[ -f "$FOUND" ] || FOUND=$REPOS/$1/bin/$2
	[ -f "$FOUND" ]
}
# check_bin リポジトリ 名前...
check_bin() {
	local repo=$1 name
	shift
	for name in "$@"; do
		find_bin "$repo" "$name" || { echo "make_huz: $name がない（$REPOS/$repo を、先にビルドする）" >&2; MISSING=1; }
	done
}
# copy_bin リポジトリ 名前...
copy_bin() {
	local repo=$1 name
	shift
	for name in "$@"; do
		find_bin "$repo" "$name"
		cp "$FOUND" "$OUT/bin/"
	done
}
check_bin huz-c62emu $BIN_EMU
check_bin huz-c62dev $BIN_DEV
check_bin huz-c62tool $BIN_TOOL
check_bin huz-c62manip $BIN_MANIP
[ -f "$REPOS/huz-c62sdk/tools/build.sh" ] || { echo "make_huz: huz-c62sdk がない（$REPOS）" >&2; MISSING=1; }
[ $MISSING = 0 ] || exit 1

mkdir -p "$OUT/bin" "$OUT/rom" "$OUT/lib" "$OUT/include" "$OUT/docs" "$OUT/user"
copy_bin huz-c62emu $BIN_EMU
copy_bin huz-c62dev $BIN_DEV
copy_bin huz-c62tool $BIN_TOOL
find_bin huz-c62manip $BIN_MANIP
cp "$FOUND" "$OUT/"			# これだけは、bin/ の外に置く

# ROM と SDK は、集めたばかりのツールで作る
PATH="$OUT/bin:$PATH" bash tools/build_rom.sh
cp build/rom/rom.bin build/rom/bios.bin "$OUT/rom/"
PATH="$OUT/bin:$PATH" bash "$REPOS/huz-c62sdk/tools/build.sh"
cp "$REPOS"/huz-c62sdk/build/lib/* "$OUT/lib/"
cp "$REPOS"/huz-c62dev/include/*.h "$OUT/include/"
mkdir -p "$OUT/include/huz"
cp "$REPOS"/huz-c62sdk/include/huz/*.h "$OUT/include/huz/"
mkdir -p "$OUT/include/huzx"
cp "$REPOS"/huz-c62sdk/include/huzx/*.h "$OUT/include/huzx/"

# ライセンス
cp LICENSE "$OUT/docs/LICENSE-GPLv3.txt"
cp "$REPOS/huz-c62sdk/LICENSE" "$OUT/docs/LICENSE-SDK.txt"
cp "$REPOS/huz-c62emu/THIRD_PARTY_LICENSES.txt" "$OUT/docs/THIRD_PARTY_LICENSES-emu.txt"
cp "$REPOS/huz-c62tool/THIRD_PARTY_LICENSES.txt" "$OUT/docs/THIRD_PARTY_LICENSES-tool.txt"
cp "$REPOS/huz-c62manip/THIRD_PARTY_LICENSES.txt" "$OUT/docs/THIRD_PARTY_LICENSES-manip.txt"
cp docs/third-party.md "$OUT/docs/third-party-fonts.md"

# 設定のひな形。もうあるものは、使う人が直したものなので、触らない
for f in play.cfg dev.cfg; do
	[ -f "$OUT/user/$f" ] || cp "assets/user/$f" "$OUT/user/"
done
echo "$OUT"
