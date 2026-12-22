#!/usr/bin/env bash
# Debug: raw level-0 bytes of the uncompressed textures from the C loader and from FNA, for diffing.
set -uo pipefail
cd "$(dirname "$0")/.."
O=work/runs/texdiff
rm -rf "$O"; mkdir -p "$O/c" "$O/ref"
make -j"${JOBS:-${CMAKE_BUILD_PARALLEL_LEVEL:-4}}" build/assetcheck > "$O/build.log" 2>&1 || { tail -30 "$O/build.log"; exit 1; }
ref/make-ref.sh > work/make-ref.log 2>&1 || { tail -n 30 work/make-ref.log; exit 1; }
build/assetcheck "$HOME/.local/share/babymaker-native/game" --png "$O/c" > /dev/null
rm -f "$O"/c/*.png
tests/run-ref.sh tests/routes/smoke.route 2 "$O/run" --texpng "$O/ref" > "$O/ref.log" 2>&1
ls "$O/c" | wc -l; ls "$O/ref" | wc -l
