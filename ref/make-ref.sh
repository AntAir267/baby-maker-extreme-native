#!/usr/bin/env bash
# Builds the FNA reference build from the game's four assemblies
# decompiled from the player's own copy (game/584E07D1) and patched by ref/patch.py.
# Usage: ref/make-ref.sh            (idempotent; each step skips when its output exists)
set -euo pipefail
cd "$(dirname "$0")/.."
P=$PWD
JOBS=${JOBS:-${CMAKE_BUILD_PARALLEL_LEVEL:-$(nproc)}}
GAME=$P/game/584E07D1
export DOTNET_CLI_TELEMETRY_OPTOUT=1 DOTNET_NOLOGO=1 DOTNET_SYSTEM_GLOBALIZATION_INVARIANT=1
export NUGET_PACKAGES=$P/work/nuget

[ -e game ] || ln -sfn "$HOME/.local/share/babymaker-native/game" game
[ -f "$GAME/BabyMaker.exe" ] || { echo "no game program at $GAME" >&2; exit 2; }

# 1-2. Tools: .NET SDK, ILSpy's command-line decompiler, FNA's source, SDL3 + FNA3D + FAudio.
#      .NET (work/dotnet) and ilspycmd (work/tools/ilspy) come from this project's work/ or from a
#      project beside it that has them. Versions used: .NET 10.0.404, ilspycmd 11.2.0.10050,
#      FNA 26.11 (third_party/FNA, with submodules), SDL3 3.4.18. The native libraries are built
#      here from third_party sources when no build exists. It never downloads: with a tool
#      missing it stops.
SIB=$P/work/none
for d in "$P"/../*/; do [ -x "${d}work/dotnet/dotnet" ] && [ -e "${d}third_party/FNA/FNA.Core.csproj" ] && [ ! "$d" -ef "$P" ] && { SIB=${d%/}; break; }; done
pick() { for d in "$@"; do [ -e "$d" ] && { echo "$d"; return 0; }; done; return 0; }
DOTNET_DIR=$(pick "$P/work/dotnet/dotnet" "$SIB/work/dotnet/dotnet"); DOTNET_DIR=${DOTNET_DIR%/dotnet}
ILSPY=$(pick "$P/work/tools/ilspy/ilspycmd" "$SIB/work/tools/ilspy/ilspycmd")
[ -f third_party/FNA/FNA.Core.csproj ] || { [ -f "$SIB/third_party/FNA/FNA.Core.csproj" ] && mkdir -p third_party && rsync -a --exclude obj --exclude bin "$SIB/third_party/FNA/" third_party/FNA/; }
for need in DOTNET_DIR ILSPY; do
	[ -n "${!need}" ] || { echo "make-ref: no $need (put .NET in work/dotnet and ilspycmd in work/tools/ilspy)" >&2; exit 3; }
done
[ -f third_party/FNA/FNA.Core.csproj ] || { echo "make-ref: no FNA source in third_party/FNA" >&2; exit 3; }
export DOTNET_ROOT=$DOTNET_DIR PATH=$DOTNET_DIR:$PATH

# Native libraries: a finished build here or that project's, else build SDL3 3.4.18, FNA3D and
# FAudio from third_party into third_party/native.
NATIVE=$(pick "$P/third_party/native/lib/libFNA3D.so.0" "$SIB/third_party/native/lib/libFNA3D.so.0"); NATIVE=${NATIVE%/lib/libFNA3D.so.0}
if [ -z "$NATIVE" ]; then
	NATIVE=$P/third_party/native
	[ -f third_party/SDL3-3.4.18.tar.gz ] || { echo "make-ref: no third_party/SDL3-3.4.18.tar.gz" >&2; exit 3; }
	if [ ! -f "$NATIVE/lib/libSDL3.so.0" ]; then
		rm -rf work/build-sdl3 && mkdir -p work/build-sdl3
		tar -xzf third_party/SDL3-3.4.18.tar.gz -C work/build-sdl3
		cmake -S work/build-sdl3/SDL3-3.4.18 -B work/build-sdl3/b -G Ninja -DCMAKE_BUILD_TYPE=Release \
			-DCMAKE_INSTALL_PREFIX="$NATIVE" -DCMAKE_INSTALL_LIBDIR=lib -DSDL_TESTS=OFF -DSDL_EXAMPLES=OFF
		cmake --build work/build-sdl3/b -j"$JOBS" && cmake --install work/build-sdl3/b
		rm -rf work/build-sdl3/SDL3-3.4.18
	fi
	for lib in FNA3D FAudio; do
		if [ ! -f "$NATIVE/lib/lib$lib.so.0" ]; then
			cmake -S third_party/FNA/lib/$lib -B work/build-$lib -G Ninja -DCMAKE_BUILD_TYPE=Release \
				-DCMAKE_PREFIX_PATH="$NATIVE" -DBUILD_SDL3=ON -DCMAKE_INSTALL_PREFIX="$NATIVE" \
				-DCMAKE_INSTALL_LIBDIR=lib
			cmake --build work/build-$lib -j"$JOBS"
			mkdir -p "$NATIVE/lib"
			find work/build-$lib -maxdepth 1 -name "lib$lib.so*" -exec cp -a {} "$NATIVE/lib/" \;
		fi
	done
fi

# 3. Game source: decompile the player's four assemblies, then swap the Xbox-only and XNA 3.1
#    APIs for FNA/ref/shim equivalents (ref/patch.py; textual edits only).
mkdir -p work/decomp
for a in BabyMaker.exe RenderLibrary.dll CharImportData.dll FarseerPhysics.dll; do
	n=${a%.*}
	[ -d "work/decomp/$n" ] || DOTNET_ROLL_FORWARD=Major "$ILSPY" -p -o "work/decomp/$n" "$GAME/$a" >> work/decomp.log
done
python3 -I ref/patch.py work/decomp work/ref-src

# 4. Build.
dotnet build ref/BabyMaker.Ref.csproj -c Release -nologo -v quiet -m:"$JOBS"
cp -a "$NATIVE"/lib/lib{SDL3,FNA3D,FAudio}.so* work/ref-build/bin/
echo "built: work/ref-build/bin/babymaker-ref"
