#!/bin/bash
#---------------------------------------------------------------------------------------------------
# File		: build_rom.sh
# Desc		: ROM のイメージ（build/rom/rom.bin、1MB）を作る
#
# 必要なもの:
#   huzcp、huzc、huzas、huzlk
#              PATH にあること（huz-c62dev。ほかの場所なら、環境変数 HUZCP、HUZC、HUZAS、HUZLK）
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
SOURCES="src/rom/startup/startup.s src/rom/monitor/monitor.c src/rom/monitor/pio.c src/rom/bios/piobios.c"
INCLUDES="-Isrc/rom/monitor"

rm -rf "$OUT"
mkdir -p "$OUT"

for f in $SOURCES; do
	b=$OUT/$(basename "${f%.*}")
	case $f in
	*.s)
		"$HUZAS" -o "$b.o" "$f"
		;;
	*.c)
		"$HUZCP" $INCLUDES "$f" "$b.p"
		"$HUZC" -O "$b.p" "$b.s"
		"$HUZAS" -u -o "$b.o" "$b.s"
		;;
	esac
done

cd "$OUT"
"$HUZLK" -v -m -o rom.ex -Brom.bin @../../src/rom/LINKFILE
SIZE=$(wc -c < rom.bin)
[ "$SIZE" -eq 1048576 ] || { echo "rom.bin が 1MB ではありません: $SIZE" >&2; exit 1; }
echo "$OUT/rom.bin"
