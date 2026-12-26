#!/bin/bash
#---------------------------------------------------------------------------------------------------
# File		: build_lib.sh
# Desc		: アプリにリンクするもの（build/lib/_startup.o、_stack.o）を作る
#
# 必要なもの:
#   huzas      PATH にあること（huz-c62dev。ほかの場所なら、環境変数 HUZAS）
#
# DOSBox と SDK は、いらない。できたものは、SDK の _startup.o、_stack.o と同じ名前なので、LINKFILE では、
# フォルダーを変えるだけでよい
#---------------------------------------------------------------------------------------------------
set -e
cd "$(dirname "$0")/.."
OUT=build/lib
HUZAS=${HUZAS:-huzas}

mkdir -p "$OUT"
"$HUZAS" -o "$OUT/_startup.o" src/lib/startup.s
"$HUZAS" -o "$OUT/_stack.o" src/lib/stack.s
echo "$OUT/_startup.o"
echo "$OUT/_stack.o"
