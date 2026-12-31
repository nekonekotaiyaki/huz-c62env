#!/bin/bash
#---------------------------------------------------------------------------------------------------
# File		: setup.sh
# Desc		: 初めての人のための、まとめて作る道具。ほかのリポジトリを取ってきて、ビルドして、huz/ フォルダーを作る
#
# 使い方: bash tools/setup.sh /c/huz     最後が、作る場所（/c/huz は C:\huz）。省略すると、このリポジトリの build/huz
#
# すること:
#   1. 必要なパッケージを入れる（pacman がある所だけ。もうあるものは、飛ばす）
#   2. ほかの5つのリポジトリを、このリポジトリの隣に取ってくる。もうあるものには、触らない（更新もしない）
#   3. emu、dev、tool、manip をビルドする（それぞれの build/setup/ で。できたものは bin/）
#   4. make_huz.sh で、huz/ フォルダーを作る
#
# 途中で失敗したら、直してから、同じコマンドをもう一度打つ。終わったところは飛ばして、続きから始まる
#
# 取ってくる場所は、このリポジトリを取ってきた場所の隣（https なら https、ssh なら ssh）。ほかの場所なら、環境変数 HUZ_URL に、
# リポジトリの名前より前のところを入れる（例: HUZ_URL=git@github.com:nekonekotaiyaki/）
#---------------------------------------------------------------------------------------------------
set -e
OUT=${1:-}
[ -z "$OUT" ] || { mkdir -p "$OUT"; OUT=$(cd "$OUT" && pwd); }	# 移動する前の場所から数える
cd "$(dirname "$0")/.."
ENV_DIR=$(pwd)
REPOS=$(cd "${REPOS:-..}" && pwd)
export REPOS

BUILDS="huz-c62emu huz-c62dev huz-c62tool huz-c62manip"
PACKAGES="git"
for name in toolchain cmake ninja SDL2 libsamplerate directxmath ffmpeg; do
	PACKAGES="$PACKAGES mingw-w64-ucrt-x86_64-$name"
done

# 作る場所を、始める前に見せる。Windows では、エクスプローラーで開ける形にする
PLACE=${OUT:-$ENV_DIR/build/huz}
! command -v cygpath > /dev/null || PLACE=$(cygpath -w "$PLACE")
echo "作る場所: $PLACE"
[ -n "$OUT" ] || echo "（変えるときは、CTRL+C で止めて、bash tools/setup.sh /c/huz のように、場所を付けて打つ）"

STEP="準備"
# 失敗したときに、どこで止まったかと、続け方を出す
on_exit() {
	[ $? = 0 ] || echo "setup: 「$STEP」で止まりました。直してから、同じコマンドをもう一度打つと、続きから始まります" >&2
}
trap on_exit EXIT

# 1. パッケージ
if command -v pacman > /dev/null; then
	[ "${MSYSTEM:-}" = UCRT64 ] || { echo "setup: MSYS2 の UCRT64 のシェルで動かしてください（今は ${MSYSTEM:-不明}）" >&2; exit 1; }
	STEP="パッケージを入れる"
	pacman -S --needed $PACKAGES
fi

# 2. リポジトリ
URL=${HUZ_URL:-}
if [ -z "$URL" ]; then
	URL=$(git remote get-url origin 2> /dev/null || true)
	URL=${URL%/}
	URL=${URL%.git}
	URL=${URL%huz-c62env}
fi
for repo in $BUILDS huz-c62sdk; do
	[ ! -f "$REPOS/$repo/README.md" ] || continue
	STEP="$repo を取ってくる"
	[ -n "$URL" ] || { echo "setup: 取ってくる場所が分からない。環境変数 HUZ_URL に入れる" >&2; exit 1; }
	echo "== $STEP"
	git clone "$URL$repo" "$REPOS/$repo"
done

# 3. ビルド
for repo in $BUILDS; do
	STEP="$repo をビルドする"
	echo "== $STEP"
	cmake -G Ninja -DCMAKE_BUILD_TYPE=Release -S "$REPOS/$repo" -B "$REPOS/$repo/build/setup"
	cmake --build "$REPOS/$repo/build/setup"
done

# 4. huz/ フォルダー
STEP="huz フォルダーを作る"
echo "== $STEP"
bash "$ENV_DIR/tools/make_huz.sh" ${OUT:+"$OUT"}
echo "できました。$PLACE の manip を起動してください"
