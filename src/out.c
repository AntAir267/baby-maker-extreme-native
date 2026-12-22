// See out.h. An update's calls are queued and applied together with the volumes the update ended
// with: the game starts a song and only then sets its fade-in's volume to 0, and applying them one by
// one could let a moment of full-volume music through.
#include "out.h"

#include <SDL3/SDL.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "engine.h"
#include "sound.h"

enum { PER_UPDATE = SOUND_RATE / 60, MAX_CALLS = 256 };

static SDL_AudioStream *stream;
static FILE *wav;
static uint32_t wav_frames;

enum { SFX, SONG, PAUSE };
static struct { int what; const char *name; float volume, pitch; SongStream *song; bool paused; } call[MAX_CALLS];
static int ncalls;

static bool on(void) { return stream || wav; }

static void SDLCALL feed(void *ud, SDL_AudioStream *s, int additional, int total)
{
	(void)ud; (void)total;
	static float buf[1024 * 2];
	for (int left = additional / 8; left > 0; ) {   // SDL holds the stream's lock here
		int n = left < 1024 ? left : 1024;
		sound_mix(buf, n);
		SDL_PutAudioStreamData(s, buf, n * 8);
		left -= n;
	}
}

bool out_open_device(void)
{
	SDL_AudioSpec spec = { SDL_AUDIO_F32, 2, SOUND_RATE };
	SDL_SetHint(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES, "512");   // about 11 ms
	if (SDL_InitSubSystem(SDL_INIT_AUDIO)) stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, feed, NULL);
	if (!stream) { SDL_Log("no sound: %s", SDL_GetError()); return false; }
	SDL_ResumeAudioStreamDevice(stream);
	return true;
}

static void w32(uint32_t v) { uint8_t b[4] = { (uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24) }; fwrite(b, 1, 4, wav); }

static void wav_header(void)
{
	uint32_t bytes = wav_frames * 8;
	fwrite("RIFF", 1, 4, wav); w32(36 + bytes); fwrite("WAVEfmt ", 1, 8, wav); w32(16); w32(3 | 2 << 16);   // float, stereo
	w32(SOUND_RATE); w32(SOUND_RATE * 8); w32(8 | 32 << 16); fwrite("data", 1, 4, wav); w32(bytes);
}

bool out_open_wav(const char *path)
{
	wav = fopen(path, "wb");
	if (wav) wav_header();
	return wav != NULL;
}

void plat_sfx_load(const char *name)
{
	char err[128];
	if (on() && !sound_load(name, err, sizeof err)) SDL_Log("sound %s: %s", name, err);
}

void plat_sfx_play(const char *name, float volume, float pitch)
{
	if (!on() || ncalls == MAX_CALLS) return;
	call[ncalls].what = SFX; call[ncalls].name = name; call[ncalls].volume = volume; call[ncalls++].pitch = pitch;   // name lives in the game's SoundEffect
}

static void song_call(SongStream *s) { if (ncalls < MAX_CALLS) { call[ncalls].what = SONG; call[ncalls++].song = s; } else song_close(s); }

void plat_song_play(const char *name)
{
	if (!on()) return;
	char err[128];
	SongStream *s = song_open(name, err, sizeof err);
	if (!s) SDL_Log("music %s: %s", name, err);
	song_call(s);
}

void plat_song_stop(void) { if (on()) song_call(NULL); }
void plat_song_pause(bool paused) { if (on() && ncalls < MAX_CALLS) { call[ncalls].what = PAUSE; call[ncalls++].paused = paused; } }

void out_update(float effects_volume, float music_volume)
{
	if (!on()) return;
	if (stream) SDL_LockAudioStream(stream);
	sound_volumes(effects_volume, music_volume);
	for (int i = 0; i < ncalls; i++) {
		if (call[i].what == SFX) sound_play(call[i].name, call[i].volume, call[i].pitch);
		else if (call[i].what == SONG) call[i].song = song_swap(call[i].song);
		else song_pause(call[i].paused);
	}
	if (stream) SDL_UnlockAudioStream(stream);
	for (int i = 0; i < ncalls; i++) if (call[i].what == SONG) song_close(call[i].song);
	ncalls = 0;
	if (wav) {
		float buf[PER_UPDATE * 2];
		sound_mix(buf, PER_UPDATE);
		fwrite(buf, 8, PER_UPDATE, wav);
		wav_frames += PER_UPDATE;
	}
}

void out_close(void)
{
	if (stream) SDL_DestroyAudioStream(stream);
	stream = NULL;
	if (wav) { rewind(wav); wav_header(); fclose(wav); }
	wav = NULL;
	sound_shutdown();
}
