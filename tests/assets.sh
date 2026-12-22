#!/usr/bin/env bash
# Builds assetcheck and loads every content file from the unpacked folder and from the original
# package file; the two listings must agree. Writes texture PNGs to work/runs/assets/png.
set -uo pipefail
cd "$(dirname "$0")/.."
O=work/runs/assets
mkdir -p "$O"
make -j"${JOBS:-${CMAKE_BUILD_PARALLEL_LEVEL:-4}}" build/assetcheck > "$O/build.log" 2>&1 || { tail -30 "$O/build.log"; exit 1; }
G=$HOME/.local/share/babymaker-native
build/assetcheck "$G/game" --png "$O/png" > "$O/folder.txt"; a=$?
build/assetcheck "$G/package/"* > "$O/package.txt"; b=$?
tail -1 "$O/folder.txt"; tail -1 "$O/package.txt"
grep FAIL "$O/folder.txt" "$O/package.txt" | head -20
sort "$O/folder.txt" > "$O/f.sorted"; sort "$O/package.txt" > "$O/p.sorted"
cmp -s "$O/f.sorted" "$O/p.sorted" && echo "folder and package agree" || { echo "folder and package DIFFER"; diff "$O/f.sorted" "$O/p.sorted" | head -6; }
exit $((a | b))
