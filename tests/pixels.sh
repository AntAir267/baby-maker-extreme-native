#!/usr/bin/env bash
# The renderer against the reference: the same route through the FNA reference (llvmpipe OpenGL)
# and babymaker --test (Vulkan, headless, on lavapipe unless PIX_GPU=hw), screenshots at FRAMES,
# PSNR per shot (tools/imgdiff.py). The reference has no avatar to draw, so the port hides its own. Usage: tests/pixels.sh ROUTE "F1 F2 ..." [NAME]
set -uo pipefail
cd "$(dirname "$0")/.."
route=$1 frames=$2 name=${3:-$(basename "$route" .route)}
O="work/runs/pixels-$name"
mkdir -p "$O/ref" "$O/c"
rm -f "$O"/ref/*.png "$O"/c/*.png "$O"/diff-*.png
ref/make-ref.sh > work/make-ref.log 2>&1 || { tail -30 work/make-ref.log; exit 1; }
make -j"${JOBS:-4}" build/babymaker > "$O/build.log" 2>&1 || { grep -E "error|warning" "$O/build.log" | head -40; exit 1; }
last=0; rs=(); cs=()
for f in $frames; do rs+=(--shot "$f" "$O/ref/$f.png"); cs+=(--shot "$f" "$O/c/$f.png"); [ "$f" -gt "$last" ] && last=$f; done
tests/run-ref.sh "$route" $((last + 2)) "$O/ref" "${rs[@]}" > "$O/ref.log" 2>&1 || { tail -20 "$O/ref.log"; exit 1; }
[ "${PIX_GPU:-}" = hw ] || export VK_DRIVER_FILES=/usr/share/vulkan/icd.d/lvp_icd.json
build/babymaker --test --hide-avatar --game game --route "$route" --frames $((last + 2)) --dump "$O/c/dump.txt" "${cs[@]}" > "$O/c.log" 2>&1 || { tail -20 "$O/c.log"; exit 1; }
grep -o 'headless on .*' "$O/c.log" | head -1
for f in $frames; do echo "frame $f: $(python3 -I tools/imgdiff.py "$O/ref/$f.png" "$O/c/$f.png" "$O/diff-$f.png")"; done
