// The player's content as the game loads it: textures (sizes, and the data for the renderer),
// sprite fonts (MeasureString) and song durations, read through the package layer (pkg.c).
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "assets.h"
#include "engine.h"
#include "pkg.h"
#include "xnb.h"

static Pkg *pkg;

static void die(const char *what, const char *name, const char *err)
{
	fprintf(stderr, "can't load %s %s: %s\n", what, name, err);
	exit(1);
}

bool assets_open(const char *path, char *err, size_t errlen)
{
	pkg = pkg_open(path, err, errlen);
	return pkg != NULL;
}

uint8_t *assets_read(const char *name, size_t *size) { return pkg_read(pkg, name, size); }

static uint8_t *read_content(const char *asset, const char *ext, size_t *n)
{
	char path[320];
	snprintf(path, sizeof path, "584E07D1/Content/%s%s", asset, ext);
	return pkg_read(pkg, path, n);
}

typedef struct TexEntry { XnbTexture tex; char name[128]; struct TexEntry *next; } TexEntry;
static TexEntry *textures;

// ContentManager caches by asset name ignoring case (FNA: StringComparer.OrdinalIgnoreCase), so a
// texture keeps the spelling it was first loaded with: GameScreen's "images/controllerButtons/B" is
// the same texture as ScoreScreen's "images/controllerbuttons/B" [verified: draw-log lockstep].
void *plat_texture(const char *name, int *w, int *h)
{
	TexEntry *e;
	for (e = textures; e; e = e->next)
		if (!strcasecmp(e->name, name)) break;
	if (!e) {
		size_t n;
		uint8_t *d = read_content(name, ".xnb", &n);
		char err[160] = "missing";
		e = calloc(1, sizeof *e);
		if (!e || !d || xnb_texture(d, n, &e->tex, err, sizeof err)) die("texture", name, err);
		free(d);
		snprintf(e->name, sizeof e->name, "%s", name);
		e->next = textures;
		textures = e;
	}
	*w = e->tex.width;
	*h = e->tex.height;
	return &e->tex;
}

const char *plat_texture_name(const void *tex) { return tex ? ((const TexEntry *)tex)->name : "null"; }

static const char *const font_assets[6] = { "BasicFont", "ButtonFont", "ItemCountFont", "CashCountFont", "MiramonteOutline5", "Grunge1" };
static XnbFont fonts_[6];
static bool font_loaded[6];

static XnbFont *font(fonts f);
const XnbFont *assets_font(fonts f) { return font(f); }

static XnbFont *font(fonts f)
{
	if (!font_loaded[f]) {
		size_t n;
		uint8_t *d = read_content(font_assets[f], ".xnb", &n);
		char err[160] = "missing";
		if (!d || xnb_font(d, n, &fonts_[f], err, sizeof err)) die("font", font_assets[f], err);
		free(d);
		font_loaded[f] = true;
	}
	return &fonts_[f];
}

int assets_glyph(const XnbFont *f, uint32_t c)
{
	int lo = 0, hi = f->count - 1;
	while (lo <= hi) {
		int mid = (lo + hi) / 2;
		if (f->chars[mid] == c) return mid;
		if (f->chars[mid] < c) lo = mid + 1;
		else hi = mid - 1;
	}
	if (f->has_default && f->default_char != c) return assets_glyph(f, f->default_char);
	return -1;
}

// SpriteFont.MeasureString as FNA computes it (see our other XNA port's assets.c). The game's
// strings are ASCII.
Vector2 plat_measure_string(fonts which, const char *text)
{
	XnbFont *f = font(which);
	if (!text || !*text) return vec2(0.0f, 0.0f);
	Vector2 result = vec2(0.0f, 0.0f);
	float cur = 0.0f, final_h = (float)f->line_spacing;
	bool first = true;
	for (const unsigned char *s = (const unsigned char *)text; *s; s++) {
		if (*s == '\r') continue;
		if (*s == '\n') {
			if (cur > result.X) result.X = cur;
			result.Y += (float)f->line_spacing;
			cur = 0.0f;
			final_h = (float)f->line_spacing;
			first = true;
			continue;
		}
		int i = assets_glyph(f, *s);
		if (i < 0) continue;
		const float *k = f->kern[i];
		if (first) { cur += fabsf(k[0]); first = false; }
		else cur += f->spacing + k[0];
		cur += k[1] + k[2];
		if ((float)f->crop[i].h > final_h) final_h = (float)f->crop[i].h;
	}
	if (cur > result.X) result.X = cur;
	result.Y += final_h;
	return result;
}

int plat_song_duration_ms(const char *name)
{
	size_t n;
	uint8_t *d = read_content(name, ".xnb", &n);
	char err[160] = "missing";
	XnbSong s;
	if (!d || xnb_song(d, n, &s, err, sizeof err)) die("song", name, err);
	free(d);
	return s.duration_ms;
}
