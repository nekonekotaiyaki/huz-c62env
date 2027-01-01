#!/bin/bash
#---------------------------------------------------------------------------------------------------
# File		: build_rom.sh
# Desc		: ROM のイメージ（1MB）を2つ作る
#			:   build/rom/rom.bin    デバッガの ROM。待ち画面を出して、ホスト（huzdb）を待つ
#			:   build/rom/bios.bin   BIOS の ROM。メニューが出る
#
# 必要なもの:
#   huzcp、huzc、huzas、huzlk
#              PATH にあること（huz-c62dev。ほかの場所なら、環境変数 HUZCP、HUZC、HUZAS、HUZLK）
#   imageconv  PATH にあること（huz-c62tool。ほかの場所なら、環境変数 IMAGECONV）。メニューと待ち画面の絵のため
#   movieconv  PATH にあること（huz-c62tool。ほかの場所なら、環境変数 MOVIECONV）。ロゴの動画のため。ffmpeg と imageconv も、
#              PATH に要る（movieconv が呼ぶ）
#   gcc        フォントのデータを作る道具（tools/mkfont.c）のため（ほかのコンパイラーなら、環境変数 CC）
#
# DOSBox と SDK は、いらない。ソースは UTF-8 のまま渡す。文字列は、huzc と huzas が Shift-JIS にする
#---------------------------------------------------------------------------------------------------
set -e
cd "$(dirname "$0")/.."
OUT=build/rom
HUZCP=${HUZCP:-huzcp}
HUZC=${HUZC:-huzc}
HUZAS=${HUZAS:-huzas}
HUZLK=${HUZLK:-huzlk}
IMAGECONV=${IMAGECONV:-imageconv}
MOVIECONV=${MOVIECONV:-movieconv}
CC=${CC:-gcc}

# 両方の ROM に入るもの。リンクの順番は、LINKFILE で決める
SOURCES="src/rom/startup/startup.s src/rom/monitor/monitor.c src/rom/monitor/pio.c src/rom/bios/piobios.c src/rom/fsys/fsys.c src/rom/fsys/fsdrive.c src/rom/fsys/fsfat.c src/rom/fsys/fsdir.c src/rom/fsys/fsheap.c src/rom/fsys/fsglue.s src/rom/font/romfont.c src/rom/font/fontdata.s src/rom/video/video.c"
# デバッガの ROM だけ
SOURCES_DEBUG="src/rom/monitor/dbgmain.c src/rom/monitor/splash.s"
# BIOS の ROM だけ
SOURCES_BIOS="src/rom/menu/menu.c src/rom/menu/player.c src/rom/menu/files.c src/rom/menu/text.c src/rom/menu/image.s src/rom/logo/logo.c src/rom/logo/logodata.s src/rom/monitor/splash.s src/rom/pad/pad.c src/rom/cd/cd.c src/rom/cd/disc.c src/rom/cd/scsi.c"
INCLUDES="-Isrc/rom/common -Isrc/rom/monitor -Isrc/rom/fsys -Isrc/rom/font -Isrc/rom/video -Isrc/rom/pad -Isrc/rom/cd -Isrc/rom/menu -Isrc/rom/logo"

rm -rf "$OUT"
mkdir -p "$OUT"

"$CC" -std=c99 -O2 -o "$OUT/mkfont" tools/mkfont.c
"$OUT/mkfont" third_party/fonts "$OUT"
"$IMAGECONV" c6272 --bpp=8 --clut -o "$OUT/bg" assets/menu/bg.bmp
"$IMAGECONV" c6270 --bpp=4 --spr --clut -o "$OUT/sprite" assets/menu/sprite.bmp
"$IMAGECONV" c6271 dct --qc=0 -o "$OUT/splash" assets/splash/splash.bmp
(cd "$OUT" && "$MOVIECONV" rmpv --frame=15 -o logo ../../assets/logo/logo.apng)		# 途中のファイルが、カレントにできる

for f in $SOURCES $SOURCES_DEBUG $SOURCES_BIOS; do
	b=$OUT/$(basename "${f%.*}")
	case $f in
	*.s)
		"$HUZAS" -i "$OUT" -o "$b.o" "$f"
		;;
	*.c)
		"$HUZCP" $INCLUDES "$f" "$b.p"
		"$HUZC" -O "$b.p" "$b.s"
		"$HUZAS" -u -o "$b.o" "$b.s"
		;;
	esac
done

# link 名前 ソース...  LINKFILE のものに、ソースのオブジェクトを足して、1つの ROM にする
link() {
	local name=$1 objects="" f
	shift
	for f in "$@"; do
		objects="$objects $(basename "${f%.*}").o"
	done
	"$HUZLK" -v -m -o $name.ex -B$name.bin @../../src/rom/LINKFILE $objects
	local size=$(wc -c < $name.bin)
	[ "$size" -eq 1048576 ] || { echo "$name.bin が 1MB ではありません: $size" >&2; exit 1; }
	echo "$OUT/$name.bin"
}
cd "$OUT"
link rom $SOURCES_DEBUG
link bios $SOURCES_BIOS
