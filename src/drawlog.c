// The draw log (drawlog.h). Line forms are documented in ref/shim/DrawLog.cs; this is the C side.
// Adapted from our other XNA port's src/sprite.c (same canonical forms), kept self-contained so it
// can move into a shared XNA layer later.
#include "drawlog.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool logging;
static char *lines;
static size_t lines_len, lines_cap;
static uint64_t hash = 14695981039346656037ULL;

void drawlog_on(bool on) { logging = on; }

static void add(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void add(const char *fmt, ...)
{
	if (!logging) return;
	char buf[4096];
	va_list ap;
	va_start(ap, fmt);
	int n = vsnprintf(buf, sizeof buf, fmt, ap);
	va_end(ap);
	if (n < 0) return;
	if ((size_t)n >= sizeof buf) n = sizeof buf - 1;
	for (int i = 0; i < n; i++) hash = (hash ^ (uint8_t)buf[i]) * 1099511628211ULL;
	hash = (hash ^ 10) * 1099511628211ULL;
	if (lines_len + (size_t)n + 2 > lines_cap) {
		lines_cap = (lines_len + (size_t)n + 2) * 2;
		lines = realloc(lines, lines_cap);
		if (!lines) abort();
	}
	memcpy(lines + lines_len, buf, (size_t)n);
	lines_len += (size_t)n;
	lines[lines_len++] = '\n';
	lines[lines_len] = 0;
}

const char *drawlog_frame_lines(void) { return lines ? lines : ""; }
uint64_t drawlog_frame_hash(void) { return hash; }
void drawlog_frame_reset(void)
{
	lines_len = 0;
	if (lines) lines[0] = 0;
	hash = 14695981039346656037ULL;
}

static uint32_t fb(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }
static uint32_t packed(Color c) { return (uint32_t)c.R | (uint32_t)c.G << 8 | (uint32_t)c.B << 16 | (uint32_t)c.A << 24; }

void drawlog_sprite(const char *tex_name, Vector2 p, const Rectangle *src, Color c, float rot, Vector2 o, Vector2 s,
	int fx, float d)
{
	char name[256], r[64] = "-";
	snprintf(name, sizeof name, "%s", tex_name ? tex_name : "null");
	for (char *q = name; *q; q++) if (*q == ' ') *q = '_'; else if (*q == '\\') *q = '/';
	if (src) snprintf(r, sizeof r, "%d,%d,%d,%d", src->X, src->Y, src->Width, src->Height);
	add("D %s %08x %08x %s %08x %08x %08x %08x %08x %08x %d %08x", name, fb(p.X), fb(p.Y), r, packed(c), fb(rot),
		fb(o.X), fb(o.Y), fb(s.X), fb(s.Y), fx, fb(d));
}

void drawlog_string(fonts f, const char *str, Vector2 p, Color c, float rot, Vector2 o, Vector2 s, int fx, float d)
{
	add("S %d \"%s\" %08x %08x %08x %08x %08x %08x %08x %08x %d %08x", (int)f, str ? str : "", fb(p.X), fb(p.Y),
		packed(c), fb(rot), fb(o.X), fb(o.Y), fb(s.X), fb(s.Y), fx, fb(d));
}

void drawlog_begin(const float m[16])
{
	add("B %08x %08x %08x %08x %08x %08x %08x %08x %08x %08x %08x %08x %08x %08x %08x %08x", fb(m[0]), fb(m[1]),
		fb(m[2]), fb(m[3]), fb(m[4]), fb(m[5]), fb(m[6]), fb(m[7]), fb(m[8]), fb(m[9]), fb(m[10]), fb(m[11]),
		fb(m[12]), fb(m[13]), fb(m[14]), fb(m[15]));
}

void drawlog_end(void) { add("E"); }
void drawlog_clear(Color c) { add("C %08x", packed(c)); }
void drawlog_avatar(const AvatarHandler *a)
{
	if (!logging) return;
	static const Matrix one = { .M11 = 1.0f, .M22 = 1.0f, .M33 = 1.0f, .M44 = 1.0f };
	char s[4000];
	size_t n = 0;
	const Matrix *m[3] = { &a->world, &a->view, &a->projection };
	for (int i = 0; i < 3 + AVATAR_BONES; i++) {
		const float *f = i < 3 ? &m[i]->M11 : &a->bones[i - 3].M11;
		bool same = i >= 3;
		for (int k = 0; same && k < 16; k++) same = f[k] == (&one.M11)[k];
		if (same || n + 160 > sizeof s) continue;
		if (i >= 3) n += (size_t)snprintf(s + n, sizeof s - n, " %d:", i - 3);
		for (int k = 0; k < 16; k++) n += (size_t)snprintf(s + n, sizeof s - n, " %08x", fb(f[k]));
	}
	add("A%s", s);
}
