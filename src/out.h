// Sound output: the game's plat_sfx_* and plat_song_* calls, played on SDL's default device or
// written to a WAV file.
#pragma once
#include <stdbool.h>

bool out_open_device(void);
bool out_open_wav(const char *path);
void out_update(float effects_volume, float music_volume);   // once after every game update
void out_close(void);
