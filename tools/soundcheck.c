// Decodes every effect and song and prints what came out against what the files' headers state.
//   soundcheck GAME [WAVDIR]     (WAVDIR: also write each effect as a float WAV, for listening)
// Lines: effect name rate channels frames stated peak rms; then the total and the decoding time.
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "../src/assets.h"
#include "../src/pkg.h"
#include "../src/sound.h"

static char names[256][200];
static int n;
static char songs[8][200];
static int nsongs;

static void add(const char *path, size_t size, void *ud)
{
	(void)size; (void)ud;
	const char *p = strstr(path, "Content/");
	size_t l = strlen(path);
	if (!p || l < 4 || strcmp(path + l - 4, ".xnb")) return;
	size_t fn;
	char kind[128];
	uint8_t *f = assets_read(path, &fn);
	if (!f || xnb_reader_name(f, fn, kind, sizeof kind)) { free(f); return; }
	free(f);
	p += 8;
	if (strstr(kind, "SoundEffectReader") && n < 256) snprintf(names[n++], 200, "%.*s", (int)strlen(p) - 4, p);
	if (strstr(kind, "SongReader") && nsongs < 8) snprintf(songs[nsongs++], 200, "%.*s", (int)strlen(p) - 4, p);
}

static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + (double)t.tv_nsec / 1e9; }

static void wav(const char *dir, const char *name, const SoundWave *w)
{
	char path[600], flat[200];
	snprintf(flat, sizeof flat, "%.199s", name);
	for (char *c = flat; *c; c++) if (*c == '/' || *c == ' ') *c = '_';
	snprintf(path, sizeof path, "%s/%s.wav", dir, flat);
	FILE *f = fopen(path, "wb");
	if (!f) return;
	uint32_t bytes = (uint32_t)(w->frames * w->channels * 4), v32;
	uint16_t v16;
#define P32(x) (v32 = (uint32_t)(x), fwrite(&v32, 4, 1, f))
#define P16(x) (v16 = (uint16_t)(x), fwrite(&v16, 2, 1, f))
	fwrite("RIFF", 1, 4, f); P32(36 + bytes); fwrite("WAVEfmt ", 1, 8, f); P32(16); P16(3); P16(w->channels); P32(w->rate);
	P32(w->rate * w->channels * 4); P16(w->channels * 4); P16(32); fwrite("data", 1, 4, f); P32(bytes);
	fwrite(w->pcm, 4, (size_t)(w->frames * w->channels), f);
	fclose(f);
}

int main(int argc, char **argv)
{
	char err[200];
	if (argc < 2 || !assets_open(argv[1], err, sizeof err)) { fprintf(stderr, "usage: soundcheck GAME [WAVDIR]\n"); return 2; }
	Pkg *p = pkg_open(argv[1], err, sizeof err);
	pkg_list(p, add, NULL);
	int bad = 0;
	double t0 = now(), worst = 0;
	for (int i = 0; i < n; i++) {
		double t = now();
		const SoundWave *w = sound_load(names[i], err, sizeof err);
		if (now() - t > worst) worst = now() - t;
		if (!w) { printf("FAIL %s: %s\n", names[i], err); bad++; continue; }
		double peak = 0, sum = 0;
		for (long k = 0; k < w->frames * w->channels; k++) { double a = fabs(w->pcm[k]); if (a > peak) peak = a; sum += a * a; }
		printf("%s %d %d %ld %ld %.4f %.4f\n", names[i], w->rate, w->channels, w->frames, w->want, peak, sqrt(sum / (double)(w->frames * w->channels)));
		if (w->frames > w->want || w->want - w->frames > 128) bad++;   // FFmpeg drops a last partial block (up to 64 samples)
		if (argc > 2) wav(argv[2], names[i], w);
	}
	printf("total %d effects, %d bad; decoding %.0f ms, slowest %.1f ms\n", n, bad, (now() - t0) * 1000, worst * 1000);
	for (int i = 0; i < nsongs; i++) {
		static float buf[4800 * 2];
		sound_volumes(1, 1);
		double t = now();
		SongStream *s = song_open(songs[i], err, sizeof err);
		if (!s) { printf("FAIL song %s: %s\n", songs[i], err); bad++; continue; }
		song_close(song_swap(s));
		double open = now() - t, peak = 0, slow = 0;
		long last = 0, at = 0, want = plat_song_duration_ms(songs[i]);
		for (; at < (want + 2000) * 48; at += 4800) {
			t = now();
			sound_mix(buf, 4800);
			if (now() - t > slow) slow = now() - t;
			for (int k = 0; k < 9600; k++) if (buf[k] != 0) { last = at + k / 2; if (fabsf(buf[k]) > peak) peak = fabsf(buf[k]); }
		}
		printf("song %s: %.0f ms heard, %ld stated, peak %.3f, opening %.1f ms, slowest 100 ms block %.1f ms\n", songs[i], last / 48.0, want, peak, open * 1000, slow * 1000);
	}
	sound_shutdown();
	return bad != 0;
}
