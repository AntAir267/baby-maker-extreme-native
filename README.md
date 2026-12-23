# Baby Maker Extreme, native

Baby Maker Extreme (Stegersaurus Games, Xbox Live Indie Games, 2010) running natively on Linux with SDL3 and Vulkan.
Breathe, push, and launch the baby through a hospital for distance.

The game was written in C# for XNA, so nothing here is emulated or machine-translated: its logic is rewritten as C and
checked against the original program, frame by frame.

**No game files are in this repository.** You need your own copy of the game; the port reads its pictures, sounds,
fonts and prop shapes from it when it starts.

## Where it stands: early alpha

Works:
- The whole game, in Baby mode and Avatar mode, title to score screen, with the pause menu, outfits and credits. On four scripted
  routes (15,000 frames) every game value, random number and draw call is the same as the original program running on
  FNA; sampled screenshots match it to within 3 of 255 colour levels.
- All the sound effects and music.
- High scores and volume settings are saved, in `~/.local/share/babymaker-native/save/SaveData.sav`. It is the original's
  own save format.
- Avatar mode, with a plain stand-in figure, or your own avatar: export it from 360sona as a `.glb` with "Numbered" bones
  and put it at `~/.local/share/babymaker-native/avatar.glb`. The options screen's body type changes the stand-in,
  and the baby's sex with it. No Microsoft avatar files are included.
- Any controller, plugged in at any time, with rumble, several at once if you like; and the keyboard. Buttons go by
  where they sit, as on an Xbox pad: A is the bottom one, whatever is printed on it. Unplugging the controller you are using
  pauses the game. If yours isn't recognised, put a
  [gamecontrollerdb.txt](https://github.com/mdqinc/SDL_GameControllerDB) in `~/.local/share/babymaker-native/`.
- An options screen of the port's own: press Y on the title, at "Choose one" or on the pause menu. Full screen, VSync,
  rumble, which avatar to use and its body type; kept in `~/.config/babymaker-native/settings.ini`. (Music and effects
  volume are in the game's own pause menu.)

Not there yet:
- Linux only (x86-64).

It has been played by scripts far more than by people, so expect rough edges, and please report them.

## What you need

- Your own copy of Baby Maker Extreme: the package file as an Xbox 360 stores it (a `LIVE` file), or its unpacked
  folder. The one this was made with is 19,824,640 bytes, sha256
  `5ff88530106820d3cf300ff97e2645ec45ab31108027b230e5fcc70680bcc94d`.
- gcc or clang, make, cmake, ninja, pkg-config, `glslangValidator`, the Vulkan headers and loader, and FFmpeg 5.1 or
  later with its development files. On Ubuntu:

      sudo apt install build-essential cmake ninja-build pkg-config glslang-tools libvulkan-dev \
          libavformat-dev libavcodec-dev libavutil-dev libswresample-dev \
          libasound2-dev libpulse-dev libpipewire-0.3-dev libudev-dev libdbus-1-dev \
          libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxfixes-dev libxi-dev libxss-dev libxtst-dev \
          libwayland-dev libdecor-0-dev libxkbcommon-dev libdrm-dev libgbm-dev libegl1-mesa-dev libgles2-mesa-dev

  The last three lines are for SDL3, which is built from source: sound, controllers, X11 and Wayland. For other
  distributions, SDL's
  [README-linux.md](https://github.com/libsdl-org/SDL/blob/release-3.4.18/docs/README-linux.md) lists their names. The
  build stops if SDL3 would come out without sound, a window or controllers.

## Building

1. Put [SDL3-3.4.18.tar.gz](https://github.com/libsdl-org/SDL/releases/download/release-3.4.18/SDL3-3.4.18.tar.gz) in
   `third_party/`.
2. `make`
3. Put the package file in `~/.local/share/babymaker-native/package/`, or the unpacked folder at
   `~/.local/share/babymaker-native/game`.
4. `build/babymaker`, or `build/babymaker --game /path/to/your/copy`.

### On a Steam Deck

SteamOS has no compiler, so build in a container (for example an Ubuntu 26.04 one made with `distrobox`, which SteamOS
includes); the program that comes out runs on SteamOS itself, outside the container. It fills the 1280x800 screen with thin
black bars above and below and keeps 60 frames a second. That was tested on a hidden screen with scripted controllers:
nobody has yet played it on a Deck in Gaming Mode.

## Controls

| Xbox pad | Keyboard | |
|---|---|---|
| A | Enter or Space | choose; dive |
| B | Backspace | back; push |
| X | X | boost |
| LT or LB, RT or RB | Z or Q, C or E | breathe |
| Left stick, D-pad | arrows (WASD: stick) | move |
| Y | Y | the port's options (on the title, at "Choose one", paused); restart (score screen) |
| Start | P or Tab | pause |
| Back | Esc | back |

F11 or Alt+Enter switches full screen. `--windowed`, `--fullscreen`, `--novsync` and `--avatar male|female` hold for one run, whatever
the options say.

## How it is checked

`ref/` builds the original program, decompiled on your own machine from your own copy, on
[FNA](https://github.com/FNA-XNA/FNA). `tests/lockstep.sh` plays a scripted route through both and compares every
frame; `tests/pixels.sh` compares screenshots; `tests/sound.sh` checks the sound, `tests/save.sh` the save file,
`tests/options.sh` that the options screen leaves the game itself alone, and `tests/pads.sh` the controllers. [DESIGN.md](DESIGN.md) explains the game, the port and the checks.

## Licence

This project's own code is in the public domain ([LICENSE](LICENSE)), except `src/farseer/` and `src/xmath.h`, which are
under the Microsoft Public License. That covers the code written here, not the game, which belongs to its author. See
[CREDITS.md](CREDITS.md).
