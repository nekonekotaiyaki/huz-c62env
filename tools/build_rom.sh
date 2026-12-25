#!/bin/bash
#---------------------------------------------------------------------------------------------------
# File		: build_rom.sh
# Desc		: ROM のイメージ（build/rom/rom.bin、1MB）を作る
#
# 必要なもの:
#   PCFX_SDK   環境変数。FXCC.EXE、FXCP.EXE、FXC0.EXE、FXC1.EXE、FXAS.EXE、DOS4GW.EXE があるフォルダー
#              （このリポジトリには入っていない）
#   dosbox     PATH にあること（ほかの場所や、DOSBox-X を使うときは、環境変数 DOSBOX）
#   huzlk      PATH にあること（huz-c62dev。ほかの場所なら、環境変数 HUZLK）
#
# ソースは UTF-8。DOS のツールに渡す前に、CP932、CR LF のコピーを build/rom に作る（変換できない文字はエラー）
#---------------------------------------------------------------------------------------------------
set -e
cd "$(dirname "$0")/.."
ROOT=$(pwd)
OUT=$ROOT/build/rom
DOSBOX=${DOSBOX:-dosbox}
HUZLK=${HUZLK:-huzlk}
SOURCES="src/rom/startup/startup.s src/rom/monitor/monitor.c src/rom/monitor/pio.c src/rom/bios/piobios.c"
HEADERS="src/rom/monitor/pio.h"

if [ -z "$PCFX_SDK" ] || [ ! -d "$PCFX_SDK" ]; then
	echo "環境変数 PCFX_SDK に、FXCC.EXE などがあるフォルダーを指定してください" >&2
	exit 1
fi

rm -rf "$OUT"
mkdir -p "$OUT"

# DOS で動かすバッチファイルを作る（DOS16M は、DOS4GW が DOSBox で動くために必要だった）
printf 'set DOS16M=1\r\nset PATH=D:\\\r\n' > "$OUT/build.bat"
for f in $HEADERS $SOURCES; do
	b=$(basename "$f")
	iconv -f UTF-8 -t CP932 "$f" | sed 's/$/\r/' > "$OUT/$b"
	[ "${PIPESTATUS[0]}" = 0 ] || { echo "$f: CP932 にできない文字があります" >&2; exit 1; }
	case $b in
	*.s)	printf 'fxas %s >> build.log\r\n' "$b" >> "$OUT/build.bat" ;;
	*.c)	printf 'fxcc -c -O %s >> build.log\r\n' "$b" >> "$OUT/build.bat" ;;
	esac
done

# MSYS2、Git Bash では、Windows の DOSBox に渡すパスを、Windows の形にする
DOSOUT=$OUT
DOSSDK=$PCFX_SDK
if command -v cygpath > /dev/null; then
	DOSOUT=$(cygpath -w "$OUT")
	DOSSDK=$(cygpath -w "$PCFX_SDK")
fi
# DOSBox-X は、起動時に作業フォルダーを聞くダイアログを出すので、出さない指定を付ける
DOSOPT=
case $(basename "$DOSBOX" | tr A-Z a-z) in
dosbox-x*)	DOSOPT="-nopromptfolder -fastlaunch" ;;
esac
"$DOSBOX" $DOSOPT -c "mount c \"$DOSOUT\"" -c "mount d \"$DOSSDK\" -ro" -c "c:" -c "call build.bat" -c "exit" > "$OUT/dosbox.log" 2>&1

cd "$OUT"
if [ -f BUILD.LOG ]; then mv BUILD.LOG build.tmp; mv build.tmp build.log; fi
[ -f build.log ] && iconv -f CP932 -t UTF-8 build.log
for f in $SOURCES; do
	o=$(basename "${f%.*}").o
	u=$(echo "$o" | tr a-z A-Z)
	# DOS のツールは、大文字の名前で書く。小文字にそろえる
	if [ -f "$u" ]; then mv "$u" "$o.tmp"; mv "$o.tmp" "$o"; fi
	[ -f "$o" ] || { echo "$f: $o ができませんでした（$OUT/build.log、dosbox.log を見てください）" >&2; exit 1; }
done

"$HUZLK" -v -m -o rom.ex -Brom.bin @../../src/rom/LINKFILE
SIZE=$(wc -c < rom.bin)
[ "$SIZE" -eq 1048576 ] || { echo "rom.bin が 1MB ではありません: $SIZE" >&2; exit 1; }
echo "$OUT/rom.bin"
