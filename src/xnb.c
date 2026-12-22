// XNB reading. Format: "XNB", platform char, version (4 = XNA 3.1), flags (0x80 = LZX), u32 file
// size, [u32 decompressed size], then: 7-bit-encoded reader count, (reader name, i32 version) each,
// 7-bit shared resource count, then the primary object (7-bit reader index, 1-based, 0 = null).
// Integers are little-endian on every platform; only texture data is big-endian on the Xbox
// [verified 2026-11-18: FNA's ContentReader/Texture2DReader load this game's files that way].
#include "xnb.h"
#include "lzx.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
	const uint8_t *p, *end;
	char platform;
	int bad;
	char **readers;
	int nreaders;
} R;

static void fail(R *r) { r->bad = 1; r->p = r->end; }

static int need(R *r, size_t n)
{
	if ((size_t)(r->end - r->p) < n) { fail(r); return 0; }
	return 1;
}

static uint8_t u8(R *r) { return need(r, 1) ? *r->p++ : 0; }

static int32_t i32(R *r)
{
	if (!need(r, 4)) return 0;
	int32_t v = (int32_t)(r->p[0] | r->p[1] << 8 | r->p[2] << 16 | (uint32_t)r->p[3] << 24);
	r->p += 4;
	return v;
}

static float f32(R *r)
{
	int32_t v = i32(r);
	float f;
	memcpy(&f, &v, 4);
	return f;
}

static int v7(R *r)
{
	int v = 0, shift = 0;
	for (;;) {
		uint8_t b = u8(r);
		v |= (b & 0x7F) << shift;
		if (!(b & 0x80) || r->bad) return v;
		shift += 7;
		if (shift > 28) { fail(r); return 0; }
	}
}

// .NET BinaryReader.ReadString: 7-bit length, UTF-8 bytes. Returns malloc'd, NUL-terminated.
static char *str(R *r)
{
	int n = v7(r);
	if (n < 0 || !need(r, (size_t)n)) return NULL;
	char *s = malloc((size_t)n + 1);
	memcpy(s, r->p, (size_t)n);
	s[n] = 0;
	r->p += n;
	return s;
}

// .NET BinaryReader.ReadChar: one UTF-8 sequence -> UTF-16 unit (fonts here are Latin).
static uint16_t ch(R *r)
{
	uint8_t a = u8(r);
	if (a < 0x80) return a;
	if ((a & 0xE0) == 0xC0) return (uint16_t)((a & 0x1F) << 6 | (u8(r) & 0x3F));
	if ((a & 0xF0) == 0xE0) {
		uint16_t b = u8(r) & 0x3F;
		return (uint16_t)((a & 0x0F) << 12 | b << 6 | (u8(r) & 0x3F));
	}
	fail(r);
	return 0;
}

// Reads a ReadObject type prefix and checks the reader's name contains want. Returns 0 for null.
static int object(R *r, const char *want)
{
	int idx = v7(r);
	if (r->bad || idx == 0) return 0;
	if (idx > r->nreaders || !strstr(r->readers[idx - 1], want)) { fail(r); return 0; }
	return 1;
}

static void close_reader(R *r)
{
	for (int i = 0; i < r->nreaders; i++) free(r->readers[i]);
	free(r->readers);
}

// Opens the file: checks the header, decompresses into *buf when needed, reads the reader table.
static int open_xnb(const uint8_t *file, size_t size, R *r, uint8_t **buf, char *err, size_t errlen)
{
	memset(r, 0, sizeof *r);
	*buf = NULL;
	if (size < 10 || memcmp(file, "XNB", 3)) { snprintf(err, errlen, "not an .xnb file"); return -1; }
	r->platform = (char)file[3];
	int version = file[4], flags = file[5];
	if (version != 4 && version != 5) { snprintf(err, errlen, "xnb version %d", version); return -1; }
	uint32_t total = file[6] | file[7] << 8 | file[8] << 16 | (uint32_t)file[9] << 24;
	if (total > size) { snprintf(err, errlen, "truncated .xnb"); return -1; }
	if (flags & 0x80) {
		if (size < 14) { snprintf(err, errlen, "truncated .xnb"); return -1; }
		uint32_t dsize = file[10] | file[11] << 8 | file[12] << 16 | (uint32_t)file[13] << 24;
		*buf = malloc(dsize ? dsize : 1);
		if (lzx_xnb_decompress(file + 14, total - 14, *buf, dsize)) {
			free(*buf);
			*buf = NULL;
			snprintf(err, errlen, "LZX data corrupt");
			return -1;
		}
		r->p = *buf;
		r->end = *buf + dsize;
	} else {
		r->p = file + 10;
		r->end = file + total;
	}
	r->nreaders = v7(r);
	if (r->nreaders < 0 || r->nreaders > 64) { snprintf(err, errlen, "bad reader table"); return -1; }
	r->readers = calloc((size_t)r->nreaders + 1, sizeof *r->readers);
	for (int i = 0; i < r->nreaders && !r->bad; i++) {
		r->readers[i] = str(r);
		i32(r);
	}
	v7(r);   // shared resources (none in this game's files)
	if (r->bad) { snprintf(err, errlen, "bad reader table"); return -1; }
	return 0;
}

static void swap16(uint8_t *d, size_t n)
{
	for (size_t i = 0; i + 1 < n; i += 2) { uint8_t t = d[i]; d[i] = d[i + 1]; d[i + 1] = t; }
}

static void swap32(uint8_t *d, size_t n)
{
	for (size_t i = 0; i + 3 < n; i += 4) {
		uint8_t a = d[i], b = d[i + 1];
		d[i] = d[i + 3]; d[i + 1] = d[i + 2]; d[i + 2] = b; d[i + 3] = a;
	}
}

static int read_texture_body(R *r, XnbTexture *t)
{
	memset(t, 0, sizeof *t);
	t->format = i32(r);
	t->width = i32(r);
	t->height = i32(r);
	t->levels = i32(r);
	if (r->bad || t->width <= 0 || t->height <= 0 || t->levels < 1 || t->levels > 16) return -1;
	if (t->format != XNB_COLOR && t->format != XNB_DXT1 && t->format != XNB_DXT3 && t->format != XNB_DXT5)
		return -1;
	for (int l = 0; l < t->levels; l++) {
		int32_t n = i32(r);
		if (n < 0 || !need(r, (size_t)n)) return -1;
		t->data[l] = malloc((size_t)n ? (size_t)n : 1);
		memcpy(t->data[l], r->p, (size_t)n);
		t->size[l] = (size_t)n;
		r->p += n;
		if (r->platform == 'x') {
			// Xbox 360: colour texels are big-endian ARGB words, DXT blocks big-endian 16-bit words.
			if (t->format == XNB_COLOR) swap32(t->data[l], t->size[l]);
			else swap16(t->data[l], t->size[l]);
		}
	}
	return 0;
}

int xnb_texture(const uint8_t *file, size_t size, XnbTexture *out, char *err, size_t errlen)
{
	R r;
	uint8_t *buf;
	if (open_xnb(file, size, &r, &buf, err, errlen)) { close_reader(&r); free(buf); return -1; }
	int rc = -1;
	if (!object(&r, "Texture2DReader")) snprintf(err, errlen, "not a texture");
	else if (read_texture_body(&r, out)) { snprintf(err, errlen, "bad texture data"); xnb_texture_free(out); }
	else rc = 0;
	close_reader(&r);
	free(buf);
	return rc;
}

static int read_rect_list(R *r, XnbRect **out)
{
	if (!object(r, "ListReader")) return -1;
	int n = i32(r);
	if (n < 0 || n > 65536 || r->bad) return -1;
	*out = calloc((size_t)n + 1, sizeof **out);
	for (int i = 0; i < n; i++) {
		(*out)[i].x = i32(r); (*out)[i].y = i32(r); (*out)[i].w = i32(r); (*out)[i].h = i32(r);
	}
	return r->bad ? -1 : n;
}

int xnb_font(const uint8_t *file, size_t size, XnbFont *f, char *err, size_t errlen)
{
	R r;
	uint8_t *buf;
	memset(f, 0, sizeof *f);
	if (open_xnb(file, size, &r, &buf, err, errlen)) { close_reader(&r); free(buf); return -1; }
	int rc = -1;
	if (!object(&r, "SpriteFontReader")) { snprintf(err, errlen, "not a sprite font"); goto done; }
	if (!object(&r, "Texture2DReader") || read_texture_body(&r, &f->tex)) { snprintf(err, errlen, "bad font texture"); goto done; }
	int n = read_rect_list(&r, &f->glyph);
	if (n < 0 || read_rect_list(&r, &f->crop) != n) { snprintf(err, errlen, "bad glyph lists"); goto done; }
	if (!object(&r, "ListReader") || i32(&r) != n) { snprintf(err, errlen, "bad character map (%d glyphs)", n); goto done; }
	f->count = n;
	f->chars = calloc((size_t)n + 1, sizeof *f->chars);
	for (int i = 0; i < n; i++) f->chars[i] = ch(&r);
	if (r.bad) { snprintf(err, errlen, "character map truncated (%d glyphs)", n); goto done; }
	f->line_spacing = i32(&r);
	f->spacing = f32(&r);
	if (!object(&r, "ListReader") || i32(&r) != n) {
		snprintf(err, errlen, "bad kerning list (%d glyphs, line %d, spacing %g, %d bytes left)", n,
			f->line_spacing, f->spacing, (int)(r.end - r.p));
		goto done;
	}
	f->kern = calloc((size_t)n + 1, sizeof *f->kern);
	for (int i = 0; i < n; i++) { f->kern[i][0] = f32(&r); f->kern[i][1] = f32(&r); f->kern[i][2] = f32(&r); }
	// Default character: a raw flag byte and, when set, the char (no reader index)
	// [verified: FNA SpriteFontReader; this game's Font.xnb has one, Font_Large.xnb doesn't].
	f->has_default = u8(&r) != 0;
	if (f->has_default) f->default_char = ch(&r);
	if (r.bad) {
		snprintf(err, errlen, "truncated font (glyphs %d, line %d, spacing %g, kern[0] %g/%g/%g)", n,
			f->line_spacing, f->spacing, n ? f->kern[0][0] : 0, n ? f->kern[0][1] : 0, n ? f->kern[0][2] : 0);
		goto done;
	}
	rc = 0;
done:
	if (rc) xnb_font_free(f);
	close_reader(&r);
	free(buf);
	return rc;
}

int xnb_video(const uint8_t *file, size_t size, XnbVideo *v, char *err, size_t errlen)
{
	R r;
	uint8_t *buf;
	memset(v, 0, sizeof *v);
	if (open_xnb(file, size, &r, &buf, err, errlen)) { close_reader(&r); free(buf); return -1; }
	int rc = -1;
	if (!object(&r, "VideoReader")) { snprintf(err, errlen, "not a video"); goto done; }
	char *s = object(&r, "StringReader") ? str(&r) : NULL;
	if (!s) { snprintf(err, errlen, "bad video path"); goto done; }
	snprintf(v->file, sizeof v->file, "%s", s);
	free(s);
	if (object(&r, "Int32Reader")) v->duration_ms = i32(&r);
	if (object(&r, "Int32Reader")) v->width = i32(&r);
	if (object(&r, "Int32Reader")) v->height = i32(&r);
	if (object(&r, "SingleReader")) v->fps = f32(&r);
	if (object(&r, "Int32Reader")) v->soundtrack = i32(&r);
	if (r.bad) { snprintf(err, errlen, "truncated video descriptor"); goto done; }
	rc = 0;
done:
	close_reader(&r);
	free(buf);
	return rc;
}

void xnb_texture_free(XnbTexture *t)
{
	for (int i = 0; i < 16; i++) free(t->data[i]);
	memset(t, 0, sizeof *t);
}

void xnb_font_free(XnbFont *f)
{
	xnb_texture_free(&f->tex);
	free(f->glyph);
	free(f->crop);
	free(f->chars);
	free(f->kern);
	memset(f, 0, sizeof *f);
}

// --- BC1/2/3 decoding (tools; the renderer uploads DXT as is) ---

static void rgb565(uint16_t c, uint8_t *o)
{
	o[0] = (uint8_t)(((c >> 11) & 31) * 255 / 31);
	o[1] = (uint8_t)(((c >> 5) & 63) * 255 / 63);
	o[2] = (uint8_t)((c & 31) * 255 / 31);
}

static void color_block(const uint8_t *b, int dxt1, uint8_t out[16][4])
{
	uint16_t c0 = (uint16_t)(b[0] | b[1] << 8), c1 = (uint16_t)(b[2] | b[3] << 8);
	uint8_t pal[4][4];
	rgb565(c0, pal[0]);
	rgb565(c1, pal[1]);
	pal[0][3] = pal[1][3] = pal[2][3] = 255;
	if (!dxt1 || c0 > c1) {
		for (int k = 0; k < 3; k++) {
			pal[2][k] = (uint8_t)((2 * pal[0][k] + pal[1][k]) / 3);
			pal[3][k] = (uint8_t)((pal[0][k] + 2 * pal[1][k]) / 3);
		}
		pal[3][3] = 255;
	} else {
		for (int k = 0; k < 3; k++) { pal[2][k] = (uint8_t)((pal[0][k] + pal[1][k]) / 2); pal[3][k] = 0; }
		pal[3][3] = 0;
	}
	uint32_t idx = b[4] | b[5] << 8 | b[6] << 16 | (uint32_t)b[7] << 24;
	for (int i = 0; i < 16; i++) memcpy(out[i], pal[(idx >> (2 * i)) & 3], 4);
}

uint8_t *xnb_texture_rgba(const XnbTexture *t)
{
	int w = t->width, h = t->height;
	uint8_t *o = calloc((size_t)w * h, 4);
	const uint8_t *d = t->data[0];
	if (t->format == XNB_COLOR) {
		for (size_t i = 0; i < (size_t)w * h && (i + 1) * 4 <= t->size[0]; i++) {
			o[i * 4 + 0] = d[i * 4 + 2];
			o[i * 4 + 1] = d[i * 4 + 1];
			o[i * 4 + 2] = d[i * 4 + 0];
			o[i * 4 + 3] = d[i * 4 + 3];
		}
		return o;
	}
	int bs = t->format == XNB_DXT1 ? 8 : 16;
	int bw = (w + 3) / 4, bh = (h + 3) / 4;
	if (t->size[0] < (size_t)bw * bh * bs) return o;
	for (int by = 0; by < bh; by++)
		for (int bx = 0; bx < bw; bx++) {
			const uint8_t *b = d + ((size_t)by * bw + bx) * bs;
			uint8_t px[16][4];
			color_block(b + (bs == 16 ? 8 : 0), t->format == XNB_DXT1, px);
			if (t->format == XNB_DXT3) {
				for (int i = 0; i < 16; i++) px[i][3] = (uint8_t)(((b[i / 2] >> ((i & 1) * 4)) & 15) * 17);
			} else if (t->format == XNB_DXT5) {
				uint8_t a[8] = { b[0], b[1] };
				if (a[0] > a[1]) for (int i = 1; i < 7; i++) a[i + 1] = (uint8_t)(((7 - i) * a[0] + i * a[1]) / 7);
				else { for (int i = 1; i < 5; i++) a[i + 1] = (uint8_t)(((5 - i) * a[0] + i * a[1]) / 5); a[6] = 0; a[7] = 255; }
				uint64_t bits = 0;
				for (int i = 0; i < 6; i++) bits |= (uint64_t)b[2 + i] << (8 * i);
				for (int i = 0; i < 16; i++) px[i][3] = a[(bits >> (3 * i)) & 7];
			}
			for (int i = 0; i < 16; i++) {
				int x = bx * 4 + (i & 3), y = by * 4 + (i >> 2);
				if (x < w && y < h) memcpy(o + ((size_t)y * w + x) * 4, px[i], 4);
			}
		}
	return o;
}

// ---- Baby Maker Extreme additions (not in our other XNA port's copy) ----------------------
// Layouts: from the decompiled readers and FNA's
// SoundEffectReader/SongReader. Integers and floats are little-endian here too [verified: the
// FNA reference build loads these files without swapping and plays the game].

static int16_t i16(R *r)
{
	if (!need(r, 2)) return 0;
	int16_t v = (int16_t)(r->p[0] | r->p[1] << 8);
	r->p += 2;
	return v;
}

static XnbVec2 v2(R *r) { XnbVec2 v; v.x = f32(r); v.y = f32(r); return v; }

static void strcopy(char *dst, size_t n, char *src)
{
	snprintf(dst, n, "%s", src ? src : "");
	free(src);
}

// Opens the file and checks its primary object comes from a reader whose name contains want.
static int open_typed(const uint8_t *file, size_t size, R *r, uint8_t **buf, const char *want,
                      char *err, size_t errlen)
{
	if (open_xnb(file, size, r, buf, err, errlen)) return -1;
	if (!object(r, want)) {
		snprintf(err, errlen, "not a %s object", want);
		close_reader(r);
		free(*buf);
		return -1;
	}
	return 0;
}

static int finish(R *r, uint8_t *buf, char *err, size_t errlen)
{
	int bad = r->bad;
	close_reader(r);
	free(buf);
	if (bad) snprintf(err, errlen, "truncated data");
	return bad ? -1 : 0;
}

static uint16_t sw16(int se, uint16_t v) { return se ? (uint16_t)(v >> 8 | v << 8) : v; }
static uint32_t sw32(int se, uint32_t v)
{
	return se ? (v >> 24 | (v >> 8 & 0xFF00) | (v << 8 & 0xFF0000) | v << 24) : v;
}

int xnb_sound(const uint8_t *file, size_t size, XnbSound *s, char *err, size_t errlen)
{
	R r;
	uint8_t *buf;
	memset(s, 0, sizeof *s);
	if (open_typed(file, size, &r, &buf, "SoundEffectReader", err, errlen)) return -1;
	int se = r.platform == 'x';   // the glued-in fmt chunk is big-endian on the Xbox (as FNA swaps it)
	uint32_t flen = (uint32_t)i32(&r);
	if (flen < 16 || !need(&r, flen)) { fail(&r); return finish(&r, buf, err, errlen); }
	const uint8_t *f = r.p;
	s->tag = sw16(se, (uint16_t)(f[0] | f[1] << 8));
	s->channels = sw16(se, (uint16_t)(f[2] | f[3] << 8));
	s->rate = (int)sw32(se, (uint32_t)(f[4] | f[5] << 8 | f[6] << 16 | (uint32_t)f[7] << 24));
	s->avg_bytes = (int)sw32(se, (uint32_t)(f[8] | f[9] << 8 | f[10] << 16 | (uint32_t)f[11] << 24));
	s->block_align = sw16(se, (uint16_t)(f[12] | f[13] << 8));
	s->bits = sw16(se, (uint16_t)(f[14] | f[15] << 8));
	s->extra_size = flen > 18 ? (int)(flen - 18 < sizeof s->extra ? flen - 18 : sizeof s->extra) : 0;
	if (s->extra_size) memcpy(s->extra, f + 18, (size_t)s->extra_size);   // still in file byte order
	r.p += flen;
	int32_t n = i32(&r);
	if (n < 0 || !need(&r, (size_t)n)) { fail(&r); return finish(&r, buf, err, errlen); }
	s->data = malloc(n ? (size_t)n : 1);
	memcpy(s->data, r.p, (size_t)n);
	s->size = (size_t)n;
	r.p += n;
	s->loop_start = i32(&r);
	s->loop_length = i32(&r);
	s->duration_ms = i32(&r);
	int rc = finish(&r, buf, err, errlen);
	if (rc) xnb_sound_free(s);
	return rc;
}

void xnb_sound_free(XnbSound *s) { free(s->data); s->data = NULL; }

int xnb_song(const uint8_t *file, size_t size, XnbSong *s, char *err, size_t errlen)
{
	R r;
	uint8_t *buf;
	memset(s, 0, sizeof *s);
	if (open_typed(file, size, &r, &buf, "SongReader", err, errlen)) return -1;
	strcopy(s->file, sizeof s->file, str(&r));
	// XNA 3.1 writes the duration as an object: a reader index (Int32Reader) then the int.
	// [verified: read that way, both songs match ffprobe's durations to the millisecond]
	if (object(&r, "Int32Reader")) s->duration_ms = i32(&r);
	return finish(&r, buf, err, errlen);
}

// SkeletonImportData(ContentReader) + JointImportData.ReadData, flattened: each joint records its
// parent (-1 for the root) and depth, in the order the file lists them.
static int skel_read(R *r, XnbSkeleton *s, int parent, int next_level, int level)
{
	while (next_level > level && !r->bad) {
		int me = s->count++;
		s->joint = realloc(s->joint, (size_t)s->count * sizeof *s->joint);
		s->joint[me].id = i32(r);
		s->joint[me].pos = v2(r);
		s->joint[me].box_offset = v2(r);
		s->joint[me].box_size = v2(r);
		s->joint[me].parent = parent;
		s->joint[me].level = level + 1;
		next_level = i32(r);
		if (next_level > level + 1) next_level = skel_read(r, s, me, next_level, level + 1);
		if (s->count > 4096) fail(r);
	}
	return next_level;
}

int xnb_skeleton(const uint8_t *file, size_t size, XnbSkeleton *s, char *err, size_t errlen)
{
	R r;
	uint8_t *buf;
	memset(s, 0, sizeof *s);
	if (open_typed(file, size, &r, &buf, "SkeletonReader", err, errlen)) return -1;
	i32(&r);   // read and ignored by the game (joint count [guess])
	s->count = 1;
	s->joint = calloc(1, sizeof *s->joint);
	s->joint[0].id = i32(&r);
	s->joint[0].pos = v2(&r);
	s->joint[0].box_offset = v2(&r);
	s->joint[0].box_size = v2(&r);
	s->joint[0].parent = -1;
	skel_read(&r, s, 0, i32(&r), 0);
	int rc = finish(&r, buf, err, errlen);
	if (rc) xnb_skeleton_free(s);
	return rc;
}

void xnb_skeleton_free(XnbSkeleton *s) { free(s->joint); s->joint = NULL; s->count = 0; }

int xnb_costume(const uint8_t *file, size_t size, XnbCostume *c, char *err, size_t errlen)
{
	R r;
	uint8_t *buf;
	memset(c, 0, sizeof *c);
	if (open_typed(file, size, &r, &buf, "CostumeReader", err, errlen)) return -1;
	int n = i32(&r);
	if (n < 0 || n > 4096) fail(&r);
	else {
		c->count = n;
		c->part = calloc((size_t)n + 1, sizeof *c->part);
		for (int i = 0; i < n && !r.bad; i++) {
			c->part[i].joint = i32(&r);
			strcopy(c->part[i].page, sizeof c->part[i].page, str(&r));
			c->part[i].x = i32(&r);
			c->part[i].y = i32(&r);
			c->part[i].w = i32(&r);
			c->part[i].h = i32(&r);
			c->part[i].scale = v2(&r);
			XnbVec2 dr = v2(&r);   // stored as one Vector2: x = depth, y = rotation
			c->part[i].depth = dr.x;
			c->part[i].rotation = dr.y;
			c->part[i].offset = v2(&r);
			c->part[i].type = i32(&r);
		}
	}
	int rc = finish(&r, buf, err, errlen);
	if (rc) xnb_costume_free(c);
	return rc;
}

void xnb_costume_free(XnbCostume *c) { free(c->part); c->part = NULL; c->count = 0; }

int xnb_anim(const uint8_t *file, size_t size, XnbAnim *a, char *err, size_t errlen)
{
	R r;
	uint8_t *buf;
	memset(a, 0, sizeof *a);
	if (open_typed(file, size, &r, &buf, "AnimReader", err, errlen)) return -1;
	int bones = i32(&r);
	if (bones < 0 || bones > 4096) fail(&r);
	else {
		a->bones = bones;
		a->keys = calloc((size_t)bones + 1, sizeof *a->keys);
		a->key = calloc((size_t)bones + 1, sizeof *a->key);
		for (int b = 0; b < bones && !r.bad; b++) {
			int k = i32(&r);
			if (k < 0 || k > 65536) { fail(&r); break; }
			a->keys[b] = k;
			a->key[b] = calloc((size_t)k + 1, sizeof **a->key);
			for (int i = 0; i < k && !r.bad; i++) {
				a->key[b][i].time_ms = i32(&r);
				a->key[b][i].rotation = f32(&r);
				a->key[b][i].offset = v2(&r);   // offset is stored before scale
				a->key[b][i].scale = v2(&r);
			}
		}
	}
	int rc = finish(&r, buf, err, errlen);
	if (rc) xnb_anim_free(a);
	return rc;
}

void xnb_anim_free(XnbAnim *a)
{
	for (int b = 0; a->key && b < a->bones; b++) free(a->key[b]);
	free(a->key);
	free(a->keys);
	a->key = NULL;
	a->keys = NULL;
	a->bones = 0;
}

int xnb_mouth(const uint8_t *file, size_t size, XnbMouth *m, char *err, size_t errlen)
{
	R r;
	uint8_t *buf;
	memset(m, 0, sizeof *m);
	if (open_typed(file, size, &r, &buf, "MouthReader", err, errlen)) return -1;
	int n = i32(&r);
	if (n < 0 || n > 4096) fail(&r);
	else {
		m->anims = n;
		m->frames = calloc((size_t)n + 1, sizeof *m->frames);
		m->frame = calloc((size_t)n + 1, sizeof *m->frame);
		for (int i = 0; i < n && !r.bad; i++) {
			int k = i32(&r);
			if (k < 0 || k > 65536) { fail(&r); break; }
			m->frames[i] = k;
			m->frame[i] = calloc((size_t)k + 1, sizeof **m->frame);
			for (int j = 0; j < k && !r.bad; j++) {
				m->frame[i][j].time_ms = i32(&r);
				m->frame[i][j].index = i32(&r);
			}
		}
	}
	int rc = finish(&r, buf, err, errlen);
	if (rc) xnb_mouth_free(m);
	return rc;
}

void xnb_mouth_free(XnbMouth *m)
{
	for (int i = 0; m->frame && i < m->anims; i++) free(m->frame[i]);
	free(m->frame);
	free(m->frames);
	m->frame = NULL;
	m->frames = NULL;
	m->anims = 0;
}

int xnb_outfit(const uint8_t *file, size_t size, XnbOutfit *o, char *err, size_t errlen)
{
	R r;
	uint8_t *buf;
	memset(o, 0, sizeof *o);
	if (open_typed(file, size, &r, &buf, "OutfitReader", err, errlen)) return -1;
	strcopy(o->skeleton, sizeof o->skeleton, str(&r));
	strcopy(o->costume, sizeof o->costume, str(&r));
	int n = i16(&r);
	if (n < 0) fail(&r);
	else {
		o->anims = n;
		o->anim = calloc((size_t)n + 1, sizeof *o->anim);
		for (int i = 0; i < n && !r.bad; i++) strcopy(o->anim[i], sizeof o->anim[i], str(&r));
	}
	int rc = finish(&r, buf, err, errlen);
	if (rc) xnb_outfit_free(o);
	return rc;
}

void xnb_outfit_free(XnbOutfit *o) { free(o->anim); o->anim = NULL; o->anims = 0; }

int xnb_reader_name(const uint8_t *file, size_t size, char *out, size_t outlen)
{
	R r;
	uint8_t *buf;
	char err[64];
	if (open_xnb(file, size, &r, &buf, err, sizeof err)) return -1;
	int idx = v7(&r);
	int rc = -1;
	if (!r.bad && idx >= 1 && idx <= r.nreaders) {
		snprintf(out, outlen, "%s", r.readers[idx - 1]);
		char *comma = strchr(out, ',');
		if (comma) *comma = 0;
		rc = 0;
	}
	close_reader(&r);
	free(buf);
	return rc;
}
