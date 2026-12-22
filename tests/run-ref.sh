#!/usr/bin/env bash
# Runs the FNA reference build off-screen on a route (after ref/make-ref.sh).
# Usage: tests/run-ref.sh ROUTE FRAMES OUTDIR [more babymaker-ref arguments, e.g. --shot 600 OUT/600.png]
set -euo pipefail
cd "$(dirname "$0")/.."
route=$1 frames=$2 out=$3; shift 3
mkdir -p "$out"
rm -rf "$out/save"
if [ -n "${REF_SAVE:-}" ]; then mkdir -p "$out/save/BabyMakerStorage" && cp "$REF_SAVE" "$out/save/BabyMakerStorage/SaveData.sav"; fi   # start from this save
D=$(for d in work/dotnet ../*/work/dotnet; do [ -x "$d/dotnet" ] && { echo "$d"; break; }; done)
export DOTNET_ROOT=$PWD/$D PATH=$PWD/$D:$PATH DOTNET_SYSTEM_GLOBALIZATION_INVARIANT=1
[ -n "${REF_WINDOW:-}" ] || export SDL_VIDEODRIVER=offscreen
# The reference draws through FNA3D's OpenGL on Mesa's software renderer (llvmpipe): the same
# pixels on every PC, and NVIDIA can't present an off-screen Vulkan surface anyway.
if [ -z "${REF_GPU:-}" ]; then
	export FNA3D_FORCE_DRIVER=OpenGL LIBGL_ALWAYS_SOFTWARE=1 __GLX_VENDOR_LIBRARY_NAME=mesa
	export LP_NUM_THREADS=${LP_NUM_THREADS:-0}   # llvmpipe threads race the render-target read-back [verified 2026-11-18: threaded runs differed by holes in the loading screen; single-threaded runs identical]
	export __EGL_VENDOR_LIBRARY_FILENAMES=/usr/share/glvnd/egl_vendor.d/50_mesa.json
fi
export SDL_AUDIO_DRIVER=dummy
work/ref-build/bin/babymaker-ref --game "$PWD/game/584E07D1" --route "$route" --frames "$frames" \
	--fields tests/fields.txt --dump "$out/dump.txt" --hash-draw --save "$out/save" "$@"
