// The game's sound: XMA2 effects and WMA songs from the player's copy, decoded with FFmpeg and mixed
// to 48 kHz stereo float. No SDL here: main.c feeds the mix to the device, --wav writes it to a file.
// The mixing side (sound_play, song_swap, song_pause, volumes, mix) needs a lock around each call when
// another thread mixes; loading and opening don't touch it, so they can run outside the lock.
#pragma once
#include <stdbool.h>
#include <stddef.h>

enum { SOUND_RATE = 48000 };

typedef struct {
	float *pcm;          // interleaved, at the effect's own rate
	int channels, rate;
	long frames;
	long want;           // the length its header states (PlayLength)
} SoundWave;

// Decodes an effect (asset name, no extension) if it isn't already. NULL with a reason in err.
const SoundWave *sound_load(const char *name, char *err, size_t errlen);

// SoundEffect.Play: volume 0..1, pitch in octaves (-1..1). False when the effect can't be read.
bool sound_play(const char *name, float volume, float pitch);
void sound_stop_effects(void);

// MediaPlayer: one song at a time, streamed. song_swap makes s the playing song (NULL: silence) and
// returns the one before, for the caller to close outside the lock.
typedef struct SongStream SongStream;
SongStream *song_open(const char *name, char *err, size_t errlen);
SongStream *song_swap(SongStream *s);
void song_close(SongStream *s);
void song_pause(bool paused);

// SoundEffect.MasterVolume and MediaPlayer.Volume; they apply to what is already playing.
void sound_volumes(float effects, float music);

void sound_mix(float *out, int frames);   // overwrites out (stereo)
void sound_shutdown(void);
