#!/usr/bin/env bash
# Sound: every effect and song decodes to the length its file states (soundcheck), then the program's
# output on a route (--wav) against a separate rebuild of the mix from the dump (tools/soundmix.py).
# Which sounds play when is checked against the original by tests/lockstep.sh.
# Usage: tests/sound.sh ROUTE FRAMES [NAME]   (needs the ffmpeg program and numpy)
set -uo pipefail
cd "$(dirname "$0")/.."
route=$1 frames=$2 name=${3:-$(basename "$route" .route)}
O=work/runs/sound-$name
mkdir -p "$O/wav"
make -j"${JOBS:-${CMAKE_BUILD_PARALLEL_LEVEL:-4}}" build/babymaker build/soundcheck > "$O/build.log" 2>&1 || { grep -E "error|warning" "$O/build.log" | head -30; exit 1; }
build/soundcheck game "$O/wav" > "$O/check.txt" || { grep FAIL "$O/check.txt"; tail -3 "$O/check.txt"; exit 1; }
tail -3 "$O/check.txt"
build/babymaker --test --game game --route "$route" --frames "$frames" --dump "$O/dump.txt" --wav "$O/out.wav" > "$O/run.log" 2>&1 || { tail -20 "$O/run.log"; exit 1; }
python3 -I tools/soundmix.py "$O/dump.txt" "$O/out.wav" "$O/wav" game/584E07D1/Content/sounds/incompetech
