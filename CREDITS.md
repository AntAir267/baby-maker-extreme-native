# Credits

- **Baby Maker Extreme** is by Daniel Steger (Stegersaurus Games, www.stegersaurus.com), released on Xbox Live Indie
  Games in 2010. This is an unofficial fan project, not made or endorsed by the author. None of the game's files are in
  this repository. The music is by Kevin MacLeod (incompetech.com); the full credits for music, photograph and sound
  effects are on the game's own credits screen, which the port shows as the original does.
- **Farseer Physics** 2.1.2: `src/farseer/` is a C port of the part the game uses. Microsoft Public License, in
  `src/farseer/LICENSE`; those files stay under it.
- **[FNA](https://github.com/FNA-XNA/FNA)** (Ethan Lee and the MonoGame Team): `src/xmath.h` follows its vector and
  matrix code, and `src/vk.c` its SpriteBatch corner maths. Microsoft Public License, in `licenses/FNA.txt`, with
  MonoXNA's notice in `licenses/MonoXNA.txt`; `src/xmath.h` stays under it. FNA is also what the reference build in
  `ref/` runs on.
- **antavatar** (`src/antavatar/`): the avatar skeleton, stand-in figure and `.glb` reader, copied unchanged from
  AntBox 360, our Xbox 360 toolkit. Its licence is in `src/antavatar/LICENSE`; those files stay under it.
  `stb_image.h` in the same folder is Sean Barrett's (public domain or MIT, at its end).
- [SDL3](https://github.com/libsdl-org/SDL) (zlib licence): window, input, controllers.
- [FFmpeg](https://ffmpeg.org) (LGPL 2.1 or later; the system's own libraries): decodes the game's XMA2 effects and WMA
  songs.
- [ILSpy](https://github.com/icsharpcode/ILSpy) (MIT) makes the reference build's source from the player's own copy.
- Vulkan: the system's loader and driver.

If you made something here and want it credited differently or taken out, open an issue and it will be done.
