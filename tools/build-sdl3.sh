#!/usr/bin/env bash
# Builds SDL3 3.4.18 from third_party/SDL3-3.4.18.tar.gz into third_party/native.
set -euo pipefail
cd "$(dirname "$0")/.."
NATIVE=$PWD/third_party/native
[ -f "$NATIVE/lib/libSDL3.so.0" ] && exit 0
[ -f third_party/SDL3-3.4.18.tar.gz ] || { echo "put SDL3-3.4.18.tar.gz (SDL's release page) in third_party/ first" >&2; exit 1; }
B=work/build-sdl3
mkdir -p "$B"
tar -xzf third_party/SDL3-3.4.18.tar.gz -C "$B"
cmake -S "$B/SDL3-3.4.18" -B "$B/b" -G Ninja -DCMAKE_BUILD_TYPE=Release \
	-DCMAKE_INSTALL_PREFIX="$NATIVE" -DCMAKE_INSTALL_LIBDIR=lib -DSDL_TESTS=OFF -DSDL_EXAMPLES=OFF
# SDL quietly leaves out what it finds no development files for: stop rather than build a silent game.
conf=$(find "$B/b" -name SDL_build_config.h | head -1)
has() { grep -qE "^#define ($1) 1" "$conf"; }
lacks=
has 'SDL_AUDIO_DRIVER_(PIPEWIRE|PULSEAUDIO|ALSA)' || lacks+=" sound (PipeWire, PulseAudio or ALSA)"
has 'SDL_VIDEO_DRIVER_(X11|WAYLAND)' || lacks+=" a window (X11 or Wayland)"
grep -qE '^#define (HAVE_LIBUDEV_H|SDL_UDEV_DYNAMIC)' "$conf" || lacks+=" controllers (udev)"
if [ -n "$lacks" ]; then
	rm -rf "$B/b"   # or the next try would remember what was missing
	echo "build-sdl3: SDL3 would lack:$lacks. Install the packages README.md lists, then run make again." >&2
	exit 1
fi
cmake --build "$B/b" -j"${JOBS:-${CMAKE_BUILD_PARALLEL_LEVEL:-$(nproc)}}" && cmake --install "$B/b"
