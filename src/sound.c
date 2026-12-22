// Effect and song decoding and the mixer: see sound.h.
// Volumes are plain amplitude factors and pitch is a rate factor of 2^pitch, as FNA does (XAudio2's
// SetVolume and SetFrequencyRatio). For songs that is a [guess]: Microsoft's XNA page describes
// MediaPlayer.Volume as a decibel scale with 0.0 = -96 dB, but by that rule this game's own default
// music volume (0.4) would be -58 dB, too quiet to hear.
#include "sound.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libswresample/swresample.h>

#include "assets.h"

enum { MAX_WAVES = 128, MAX_VOICES = 300 };   // XNA's Xbox limit is 300 playing instances [guess: from its documentation]

// ------------------------------------------------------------------------------- FFmpeg from memory
typedef struct { const uint8_t *d; size_t n, pos; } MemIO;

typedef struct {
	MemIO io;
	AVFormatContext *fmt;
	AVCodecContext *cc;
	AVPacket *pkt;
	AVFrame *fr;
	SwrContext *swr;
	int stream;
	bool draining, done;
} Decoder;

static int mem_read(void *opaque, uint8_t *buf, int size)
{
	MemIO *m = opaque;
	size_t left = m->n - m->pos;
	if (!left) return AVERROR_EOF;
	if ((size_t)size > left) size = (int)left;
	memcpy(buf, m->d + m->pos, (size_t)size);
	m->pos += (size_t)size;
	return size;
}

static int64_t mem_seek(void *opaque, int64_t off, int whence)
{
	MemIO *m = opaque;
	if (whence & AVSEEK_SIZE) return (int64_t)m->n;
	whence &= ~AVSEEK_FORCE;
	int64_t p = whence == SEEK_SET ? off : whence == SEEK_CUR ? (int64_t)m->pos + off : (int64_t)m->n + off;
	if (p < 0 || p > (int64_t)m->n) return -1;
	m->pos = (size_t)p;
	return p;
}

static void dec_close(Decoder *d)
{
	swr_free(&d->swr);
	av_frame_free(&d->fr);
	av_packet_free(&d->pkt);
	avcodec_free_context(&d->cc);
	if (d->fmt) {
		AVIOContext *pb = d->fmt->pb;
		avformat_close_input(&d->fmt);   // leaves our own pb alone
		if (pb) { av_freep(&pb->buffer); avio_context_free(&pb); }
	}
	memset(d, 0, sizeof *d);
}

// Opens the audio stream in data (which must outlive the decoder). d must not move afterwards.
static bool dec_open(Decoder *d, const uint8_t *data, size_t n, char *err, size_t errlen)
{
	av_log_set_level(AV_LOG_FATAL);   // its notes on odd-length waves mean nothing to a player
	memset(d, 0, sizeof *d);
	d->io = (MemIO){ data, n, 0 };
	uint8_t *iobuf = av_malloc(32768);
	AVIOContext *pb = iobuf ? avio_alloc_context(iobuf, 32768, 0, &d->io, mem_read, NULL, mem_seek) : NULL;
	d->fmt = avformat_alloc_context();
	d->pkt = av_packet_alloc();
	d->fr = av_frame_alloc();
	if (!pb || !d->fmt || !d->pkt || !d->fr) { snprintf(err, errlen, "out of memory"); goto bad; }
	d->fmt->pb = pb;
	if (avformat_open_input(&d->fmt, NULL, NULL, NULL) < 0) {   // frees fmt on failure, not pb
		snprintf(err, errlen, "FFmpeg can't read it");
		goto bad;
	}
	const AVCodec *codec = NULL;
	if (avformat_find_stream_info(d->fmt, NULL) < 0
		|| (d->stream = av_find_best_stream(d->fmt, AVMEDIA_TYPE_AUDIO, -1, -1, &codec, 0)) < 0 || !codec) {
		snprintf(err, errlen, "this FFmpeg has no decoder for it");
		goto bad;
	}
	d->cc = avcodec_alloc_context3(codec);
	if (!d->cc || avcodec_parameters_to_context(d->cc, d->fmt->streams[d->stream]->codecpar) < 0
		|| avcodec_open2(d->cc, codec, NULL) < 0) {
		snprintf(err, errlen, "FFmpeg can't open its decoder");
		goto bad;
	}
	return true;
bad:
	if (!d->fmt && pb) { av_freep(&pb->buffer); avio_context_free(&pb); }
	dec_close(d);
	return false;
}

// The next decoded block in d->fr; false at the end.
static bool dec_next(Decoder *d)
{
	while (!d->done) {
		int rc = avcodec_receive_frame(d->cc, d->fr);
		if (rc >= 0) return true;
		if (rc != AVERROR(EAGAIN) || d->draining) { d->done = true; break; }
		do {
			av_packet_unref(d->pkt);
			rc = av_read_frame(d->fmt, d->pkt);
		} while (rc >= 0 && d->pkt->stream_index != d->stream);
		if (rc < 0) { d->draining = true; avcodec_send_packet(d->cc, NULL); }
		else { avcodec_send_packet(d->cc, d->pkt); av_packet_unref(d->pkt); }   // a bad packet is skipped
	}
	return false;
}

// Appends d->fr (or, with flush, what the converter still holds) to *buf as interleaved float at rate.
static bool dec_append(Decoder *d, bool flush, int channels, int rate, float **buf, long *frames, long *cap)
{
	if (!d->swr) {
		if (flush) return true;
		AVChannelLayout out;
		av_channel_layout_default(&out, channels);
		if (swr_alloc_set_opts2(&d->swr, &out, AV_SAMPLE_FMT_FLT, rate, &d->fr->ch_layout, d->fr->format, d->fr->sample_rate, 0, NULL) < 0
			|| swr_init(d->swr) < 0) return false;
	}
	int in = flush ? 0 : d->fr->nb_samples, room = swr_get_out_samples(d->swr, in);
	if (room < 0) return false;
	if (*frames + room > *cap) {
		long c = (*frames + room) * 3 / 2;
		float *p = realloc(*buf, (size_t)c * (size_t)channels * sizeof(float));
		if (!p) return false;
		*buf = p;
		*cap = c;
	}
	uint8_t *o = (uint8_t *)(*buf + *frames * channels);
	int got = swr_convert(d->swr, &o, room, flush ? NULL : (const uint8_t **)d->fr->extended_data, in);
	if (got < 0) return false;
	*frames += got;
	return true;
}

// ----------------------------------------------------------------------------------------- effects
typedef struct { char name[160]; SoundWave w; bool ok; char why[96]; } Entry;
static Entry *waves[MAX_WAVES];
static int nwaves;

static uint16_t be16(const uint8_t *p) { return (uint16_t)(p[0] << 8 | p[1]); }
static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
static void le16w(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void le32w(uint8_t *p, uint32_t v) { le16w(p, v); le16w(p + 2, v >> 16); }

// XMA2: the .xnb holds the whole XMA2WAVEFORMATEX, so put it back in front of the data as a RIFF
// file (little-endian) for FFmpeg's demuxer and xma2 decoder.
static bool decode_xma2(const XnbSound *s, SoundWave *w, char *err, size_t errlen)
{
	if (s->tag != 0x166 || s->extra_size < 34) { snprintf(err, errlen, "not XMA2 (format 0x%x)", (unsigned)s->tag); return false; }
	const uint8_t *x = s->extra;
	size_t n = 12 + 8 + 52 + 8 + s->size;
	uint8_t *riff = calloc(1, n + AV_INPUT_BUFFER_PADDING_SIZE), *f = riff + 20;
	if (!riff) { snprintf(err, errlen, "out of memory"); return false; }
	memcpy(riff, "RIFF", 4); le32w(riff + 4, (uint32_t)n - 8); memcpy(riff + 8, "WAVEfmt ", 8); le32w(riff + 16, 52);
	le16w(f, 0x166); le16w(f + 2, (uint32_t)s->channels); le32w(f + 4, (uint32_t)s->rate); le32w(f + 8, (uint32_t)s->avg_bytes);
	le16w(f + 12, (uint32_t)s->block_align); le16w(f + 14, (uint32_t)s->bits); le16w(f + 16, 34);
	le16w(f + 18, be16(x));                                                  // NumStreams
	for (int i = 0; i < 7; i++) le32w(f + 20 + i * 4, be32(x + 2 + i * 4));   // ChannelMask, SamplesEncoded, BytesPerBlock, PlayBegin, PlayLength, LoopBegin, LoopLength
	f[48] = x[30]; f[49] = x[31]; le16w(f + 50, be16(x + 32));               // LoopCount, EncoderVersion, BlockCount
	memcpy(f + 52, "data", 4); le32w(f + 56, (uint32_t)s->size); memcpy(f + 60, s->data, s->size);
	long begin = (long)be32(x + 14), length = (long)be32(x + 18), cap = 0;

	Decoder d;
	bool ok = dec_open(&d, riff, n, err, errlen);
	if (ok) {
		w->channels = s->channels; w->rate = s->rate;
		while (ok && dec_next(&d)) ok = dec_append(&d, false, w->channels, w->rate, &w->pcm, &w->frames, &cap);
		ok = ok && dec_append(&d, true, w->channels, w->rate, &w->pcm, &w->frames, &cap) && w->frames > begin;
		if (!ok) snprintf(err, errlen, "it doesn't decode");
		dec_close(&d);
	}
	if (ok) {   // only PlayBegin..PlayBegin + PlayLength is heard
		w->want = length;
		if (begin) memmove(w->pcm, w->pcm + begin * w->channels, (size_t)(w->frames - begin) * (size_t)w->channels * sizeof(float));
		w->frames -= begin;
		if (length > 0 && w->frames > length) w->frames = length;
		// The Xbox's decoder writes 16-bit samples, so anything over full scale is cut off there.
		for (long i = 0; i < w->frames * w->channels; i++) w->pcm[i] = fminf(fmaxf(w->pcm[i], -1.0f), 1.0f);
	} else {
		free(w->pcm);
		memset(w, 0, sizeof *w);
	}
	free(riff);
	return ok;
}

static Entry *entry(const char *name)
{
	for (int i = 0; i < nwaves; i++) if (!strcmp(waves[i]->name, name)) return waves[i];
	if (nwaves == MAX_WAVES) return NULL;
	Entry *e = calloc(1, sizeof *e);
	if (!e) return NULL;
	waves[nwaves++] = e;
	snprintf(e->name, sizeof e->name, "%s", name);
	char path[320];
	snprintf(path, sizeof path, "584E07D1/Content/%s.xnb", name);
	size_t n;
	uint8_t *file = assets_read(path, &n);
	XnbSound s;
	if (!file) snprintf(e->why, sizeof e->why, "not in the game's files");
	else if (!xnb_sound(file, n, &s, e->why, sizeof e->why)) {
		e->ok = decode_xma2(&s, &e->w, e->why, sizeof e->why);
		xnb_sound_free(&s);
	}
	free(file);
	return e;
}

const SoundWave *sound_load(const char *name, char *err, size_t errlen)
{
	Entry *e = entry(name);
	if (e && e->ok) return &e->w;
	snprintf(err, errlen, "%s", e ? e->why : "too many sounds");
	return NULL;
}

typedef struct { const SoundWave *w; double pos, step; float volume; } Voice;
static Voice voices[MAX_VOICES];
static int nvoices;   // voices[0..nvoices) are playing
static float effects_volume = 1.0f, music_volume = 1.0f, music_now = 1.0f;

bool sound_play(const char *name, float volume, float pitch)
{
	Entry *e = entry(name);
	if (!e || !e->ok) return false;
	if (nvoices == MAX_VOICES) return true;   // XNA drops the sound
	voices[nvoices++] = (Voice){ &e->w, 0.0, e->w.rate * pow(2.0, pitch) / SOUND_RATE, volume };
	return true;
}

void sound_stop_effects(void) { nvoices = 0; }

// Adds one voice; false when it has ended. Four-point (Catmull-Rom) interpolation between samples.
static bool mix_voice(Voice *v, float *out, int frames)
{
	const SoundWave *w = v->w;
	const int ch = w->channels;
	const float g = v->volume * effects_volume;
	for (int i = 0; i < frames; i++) {
		long k = (long)v->pos;
		if (k >= w->frames) return false;
		float t = (float)(v->pos - (double)k), s[2] = { 0 };
		for (int c = 0; c < ch && c < 2; c++) {
			float p1 = w->pcm[k * ch + c];
			float p0 = k > 0 ? w->pcm[(k - 1) * ch + c] : 0.0f;
			float p2 = k + 1 < w->frames ? w->pcm[(k + 1) * ch + c] : 0.0f;
			float p3 = k + 2 < w->frames ? w->pcm[(k + 2) * ch + c] : 0.0f;
			s[c] = p1 + 0.5f * t * (p2 - p0 + t * (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3 + t * (3.0f * (p1 - p2) + p3 - p0)));
		}
		if (ch == 1) s[1] = s[0];   // a mono effect plays at full level on both sides (XAudio2's default)
		out[i * 2] += s[0] * g;
		out[i * 2 + 1] += s[1] * g;
		v->pos += v->step;
	}
	return true;
}

// ------------------------------------------------------------------------------------------- songs
struct SongStream {
	Decoder d;
	uint8_t *file;
	float *buf;          // decoded, not yet played: frames [at, have)
	long at, have, cap;
	bool paused, ended;
};
static SongStream *song;

void song_close(SongStream *s)
{
	if (!s) return;
	dec_close(&s->d);
	free(s->file);
	free(s->buf);
	free(s);
}

SongStream *song_open(const char *name, char *err, size_t errlen)
{
	char path[600];
	snprintf(path, sizeof path, "584E07D1/Content/%s.xnb", name);
	size_t n;
	uint8_t *x = assets_read(path, &n);
	XnbSong info;
	if (!x) { snprintf(err, errlen, "not in the game's files"); return NULL; }
	int bad = xnb_song(x, n, &info, err, errlen);
	free(x);
	if (bad) return NULL;
	const char *slash = strrchr(name, '/');   // the music file sits beside the .xnb
	snprintf(path, sizeof path, "584E07D1/Content/%.*s%s", slash ? (int)(slash - name + 1) : 0, name, info.file);
	SongStream *s = calloc(1, sizeof *s);
	if (!s) { snprintf(err, errlen, "out of memory"); return NULL; }
	s->file = assets_read(path, &n);
	if (!s->file) snprintf(err, errlen, "%s is missing", info.file);
	else if (dec_open(&s->d, s->file, n, err, errlen)) return s;
	song_close(s);
	return NULL;
}

SongStream *song_swap(SongStream *s)
{
	SongStream *old = song;
	song = s;
	music_now = music_volume;
	return old;
}

void song_pause(bool paused) { if (song) song->paused = paused; }

static void mix_song(SongStream *s, float *out, int frames)
{
	if (!s || s->paused) return;
	while (s->have - s->at < frames && !s->ended) {
		if (s->at) {
			memmove(s->buf, s->buf + s->at * 2, (size_t)(s->have - s->at) * 2 * sizeof(float));
			s->have -= s->at;
			s->at = 0;
		}
		bool more = dec_next(&s->d);
		if (!dec_append(&s->d, !more, 2, SOUND_RATE, &s->buf, &s->have, &s->cap) || !more) s->ended = true;
	}
	int n = s->have - s->at < frames ? (int)(s->have - s->at) : frames;
	const float *in = s->buf + s->at * 2;
	// The game sets the volume once a frame (its fades): glide to it over the block, so it can't click.
	float g = music_now, dg = (music_volume - music_now) / (float)frames;
	for (int i = 0; i < n; i++) {
		g += dg;
		out[i * 2] += in[i * 2] * g;
		out[i * 2 + 1] += in[i * 2 + 1] * g;
	}
	music_now = music_volume;
	s->at += n;
}

void sound_volumes(float effects, float music) { effects_volume = effects; music_volume = music; }

void sound_mix(float *out, int frames)
{
	memset(out, 0, (size_t)frames * 2 * sizeof(float));
	mix_song(song, out, frames);
	int keep = 0;
	for (int i = 0; i < nvoices; i++)
		if (mix_voice(&voices[i], out, frames)) voices[keep++] = voices[i];
	nvoices = keep;
}

void sound_shutdown(void)
{
	sound_stop_effects();
	song_close(song_swap(NULL));
	for (int i = 0; i < nwaves; i++) { free(waves[i]->w.pcm); free(waves[i]); }
	nwaves = 0;
}
