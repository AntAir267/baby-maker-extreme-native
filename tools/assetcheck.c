// assetcheck: loads every .xnb in the player's copy (package file or folder) with the port's
// loaders (picked by each file's reader name) and prints one line per file with a checksum of what
// it decoded; --png DIR also writes each texture (level 0) as a PNG.
// Usage: assetcheck GAME [--png DIR]
#include "../src/pkg.h"
#include "../src/xnb.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static uint32_t crc_table[256];

static uint32_t crc(uint32_t c, const uint8_t *d, size_t n)
{
	if (!crc_table[1])
		for (uint32_t i = 0; i < 256; i++) {
			uint32_t x = i;
			for (int k = 0; k < 8; k++) x = x & 1 ? 0xEDB88320u ^ (x >> 1) : x >> 1;
			crc_table[i] = x;
		}
	c ^= 0xFFFFFFFFu;
	while (n--) c = crc_table[(c ^ *d++) & 0xFF] ^ (c >> 8);
	return c ^ 0xFFFFFFFFu;
}

static void be32w(uint8_t *p, uint32_t v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }

static void chunk(FILE *f, const char *type, const uint8_t *d, uint32_t n)
{
	uint8_t h[8];
	be32w(h, n);
	memcpy(h + 4, type, 4);
	fwrite(h, 1, 8, f);
	if (n) fwrite(d, 1, n, f);
	uint32_t c = crc(crc(0, (const uint8_t *)type, 4), d, n);
	be32w(h, c);
	fwrite(h, 1, 4, f);
}

// RGBA PNG with stored (uncompressed) deflate blocks: no zlib needed.
static void write_png(const char *path, const uint8_t *rgba, int w, int h)
{
	size_t raw_n = (size_t)h * (1 + (size_t)w * 4);
	uint8_t *raw = malloc(raw_n);
	for (int y = 0; y < h; y++) {
		raw[(size_t)y * (1 + w * 4)] = 0;
		memcpy(raw + (size_t)y * (1 + w * 4) + 1, rgba + (size_t)y * w * 4, (size_t)w * 4);
	}
	size_t nblocks = (raw_n + 65534) / 65535;
	size_t z_n = 2 + raw_n + nblocks * 5 + 4;
	uint8_t *z = malloc(z_n), *p = z;
	*p++ = 0x78; *p++ = 0x01;
	uint32_t a = 1, b = 0;
	for (size_t i = 0; i < raw_n; i++) { a = (a + raw[i]) % 65521; b = (b + a) % 65521; }
	for (size_t off = 0; off < raw_n; off += 65535) {
		size_t n = raw_n - off < 65535 ? raw_n - off : 65535;
		*p++ = off + n == raw_n;
		*p++ = n & 0xFF; *p++ = n >> 8; *p++ = ~n & 0xFF; *p++ = (~n >> 8) & 0xFF;
		memcpy(p, raw + off, n);
		p += n;
	}
	be32w(p, b << 16 | a);
	p += 4;
	FILE *f = fopen(path, "wb");
	if (!f) { perror(path); free(raw); free(z); return; }
	fwrite("\x89PNG\r\n\x1a\n", 1, 8, f);
	uint8_t ihdr[13];
	be32w(ihdr, (uint32_t)w);
	be32w(ihdr + 4, (uint32_t)h);
	ihdr[8] = 8; ihdr[9] = 6; ihdr[10] = ihdr[11] = ihdr[12] = 0;
	chunk(f, "IHDR", ihdr, 13);
	chunk(f, "IDAT", z, (uint32_t)(p - z));
	chunk(f, "IEND", NULL, 0);
	fclose(f);
	free(raw);
	free(z);
}

typedef struct { Pkg *pkg; const char *png; int files, ok, tex, fonts, videos, sounds, songs, custom; } Ctx;

static const char *fmt_name(int f)
{
	return f == XNB_COLOR ? "color" : f == XNB_DXT1 ? "dxt1" : f == XNB_DXT3 ? "dxt3" : f == XNB_DXT5 ? "dxt5" : "?";
}

static uint32_t fnv(uint32_t h, const void *d, size_t n)
{
	const uint8_t *p = d;
	if (!h) h = 2166136261u;
	while (n--) { h ^= *p++; h *= 16777619u; }
	return h;
}

// For 16-bit PCM: average step between neighbouring samples read little- and big-endian. Real
// audio is smooth in its true byte order and noisy in the other.
static void pcm_order(const XnbSound *s, double *le, double *be)
{
	size_t n = s->size / 2;
	double a = 0, b = 0;
	int pl = 0, pb = 0;
	for (size_t i = 0; i < n; i++) {
		int l = (int16_t)(s->data[2 * i] | s->data[2 * i + 1] << 8);
		int g = (int16_t)(s->data[2 * i] << 8 | s->data[2 * i + 1]);
		if (i) { a += abs(l - pl); b += abs(g - pb); }
		pl = l; pb = g;
	}
	*le = n > 1 ? a / (double)(n - 1) : 0;
	*be = n > 1 ? b / (double)(n - 1) : 0;
}

static void each(const char *path, size_t size, void *ud)
{
	Ctx *c = ud;
	size_t n = strlen(path);
	if (n < 4 || strcasecmp(path + n - 4, ".xnb")) return;
	c->files++;
	size_t len;
	uint8_t *d = pkg_read(c->pkg, path, &len);
	if (!d) { printf("FAIL  %s: unreadable\n", path); return; }
	char err[128] = "", reader[256] = "";
	if (xnb_reader_name(d, len, reader, sizeof reader)) { printf("FAIL  %s: no reader table\n", path); free(d); return; }
	const char *rd = strrchr(reader, '.') ? strrchr(reader, '.') + 1 : reader;
	int ok = 0;
	if (!strcmp(rd, "Texture2DReader")) {
		XnbTexture t;
		if (!(ok = !xnb_texture(d, len, &t, err, sizeof err))) goto bad;
		uint32_t h = 0;
		for (int l = 0; l < t.levels; l++) h = fnv(h, t.data[l], t.size[l]);
		printf("tex   %-56s %4dx%-4d %-5s levels=%d hash=%08x\n", path, t.width, t.height, fmt_name(t.format), t.levels, h);
		if (c->png) {
			char out[1024], name[512];
			snprintf(name, sizeof name, "%s", path);
			for (char *q = name; *q; q++) if (*q == '/' || *q == ' ') *q = '_';
			snprintf(out, sizeof out, "%s/%s.png", c->png, name);
			uint8_t *rgba = xnb_texture_rgba(&t);
			write_png(out, rgba, t.width, t.height);
			free(rgba);
			if (t.format == XNB_COLOR) {   // raw level 0 as stored after conversion (B,G,R,A)
				snprintf(out, sizeof out, "%s/%s.raw", c->png, name);
				FILE *rf = fopen(out, "wb");
				if (rf) { fwrite(t.data[0], 1, t.size[0], rf); fclose(rf); }
			}
		}
		xnb_texture_free(&t);
		c->tex++;
	} else if (!strcmp(rd, "SpriteFontReader")) {
		XnbFont f;
		if (!(ok = !xnb_font(d, len, &f, err, sizeof err))) goto bad;
		uint32_t h = fnv(0, f.tex.data[0], f.tex.size[0]);
		printf("font  %-56s glyphs=%d line=%d spacing=%g default=%d tex=%dx%d %s hash=%08x\n", path, f.count,
			f.line_spacing, f.spacing, f.has_default ? f.default_char : -1, f.tex.width, f.tex.height,
			fmt_name(f.tex.format), h);
		xnb_font_free(&f);
		c->fonts++;
	} else if (!strcmp(rd, "SoundEffectReader")) {
		XnbSound s;
		if (!(ok = !xnb_sound(d, len, &s, err, sizeof err))) goto bad;
		double le = 0, be = 0;
		if (s.tag == 1 && s.bits == 16) pcm_order(&s, &le, &be);
		printf("sound %-56s tag=%#x ch=%d rate=%d bits=%d align=%d bytes=%zu loop=%d+%d %dms step-le=%.0f step-be=%.0f hash=%08x\n",
			path, s.tag, s.channels, s.rate, s.bits, s.block_align, s.size, s.loop_start, s.loop_length,
			s.duration_ms, le, be, fnv(0, s.data, s.size));
		xnb_sound_free(&s);
		c->sounds++;
	} else if (!strcmp(rd, "SongReader")) {
		XnbSong s;
		if (!(ok = !xnb_song(d, len, &s, err, sizeof err))) goto bad;
		printf("song  %-56s file=%s %dms\n", path, s.file, s.duration_ms);
		c->songs++;
	} else if (!strcmp(rd, "SkeletonReader")) {
		XnbSkeleton s;
		if (!(ok = !xnb_skeleton(d, len, &s, err, sizeof err))) goto bad;
		printf("skel  %-56s joints=%d hash=%08x\n", path, s.count, fnv(0, s.joint, (size_t)s.count * sizeof *s.joint));
		xnb_skeleton_free(&s);
		c->custom++;
	} else if (!strcmp(rd, "CostumeReader")) {
		XnbCostume s;
		if (!(ok = !xnb_costume(d, len, &s, err, sizeof err))) goto bad;
		printf("cost  %-56s parts=%d page=%s\n", path, s.count, s.count ? s.part[0].page : "-");
		xnb_costume_free(&s);
		c->custom++;
	} else if (!strcmp(rd, "AnimReader")) {
		XnbAnim s;
		if (!(ok = !xnb_anim(d, len, &s, err, sizeof err))) goto bad;
		int keys = 0, last = 0;
		for (int b = 0; b < s.bones; b++) {
			keys += s.keys[b];
			if (s.keys[b] && s.key[b][s.keys[b] - 1].time_ms > last) last = s.key[b][s.keys[b] - 1].time_ms;
		}
		printf("anim  %-56s bones=%d keys=%d last=%dms\n", path, s.bones, keys, last);
		xnb_anim_free(&s);
		c->custom++;
	} else if (!strcmp(rd, "MouthReader")) {
		XnbMouth s;
		if (!(ok = !xnb_mouth(d, len, &s, err, sizeof err))) goto bad;
		int frames = 0;
		for (int i = 0; i < s.anims; i++) frames += s.frames[i];
		printf("mouth %-56s anims=%d frames=%d\n", path, s.anims, frames);
		xnb_mouth_free(&s);
		c->custom++;
	} else if (!strcmp(rd, "OutfitReader")) {
		XnbOutfit s;
		if (!(ok = !xnb_outfit(d, len, &s, err, sizeof err))) goto bad;
		printf("outft %-56s skel=%s costume=%s anims=%d:", path, s.skeleton, s.costume, s.anims);
		for (int i = 0; i < s.anims; i++) printf(" %s", s.anim[i]);
		printf("\n");
		xnb_outfit_free(&s);
		c->custom++;
	} else {
		snprintf(err, sizeof err, "no loader for %s", reader);
		goto bad;
	}
	c->ok++;
	free(d);
	(void)size;
	return;
bad:
	printf("FAIL  %s (%s): %s\n", path, rd, err);
	free(d);
}

int main(int argc, char **argv)
{
	if (argc < 2) { fprintf(stderr, "usage: assetcheck GAME [--png DIR]\n"); return 2; }
	Ctx c = { 0 };
	if (argc >= 4 && !strcmp(argv[2], "--png")) { c.png = argv[3]; mkdir(c.png, 0755); }
	char err[128] = "";
	c.pkg = pkg_open(argv[1], err, sizeof err);
	if (!c.pkg) { fprintf(stderr, "%s: %s\n", argv[1], err); return 1; }
	pkg_list(c.pkg, each, &c);
	printf("total %d .xnb: %d loaded (%d textures, %d fonts, %d sounds, %d songs, %d custom), %d failed\n",
		c.files, c.ok, c.tex, c.fonts, c.sounds, c.songs, c.custom, c.files - c.ok);
	pkg_close(c.pkg);
	return c.ok == c.files ? 0 : 1;
}
