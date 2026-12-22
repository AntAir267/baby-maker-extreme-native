// See save.h. The reader takes what XmlSerializer takes for this type: elements in any order, any
// white space, comments, unknown elements skipped, missing numbers as 0.
#include "save.h"

#include <errno.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

// ----------------------------------------------------------------------------------------- reading
static bool space(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

static size_t utf8(char *o, unsigned long c)
{
	if (c < 0x80) { o[0] = (char)c; return 1; }
	if (c < 0x800) { o[0] = (char)(0xC0 | c >> 6); o[1] = (char)(0x80 | (c & 63)); return 2; }
	if (c < 0x10000) { o[0] = (char)(0xE0 | c >> 12); o[1] = (char)(0x80 | (c >> 6 & 63)); o[2] = (char)(0x80 | (c & 63)); return 3; }
	o[0] = (char)(0xF0 | c >> 18); o[1] = (char)(0x80 | (c >> 12 & 63)); o[2] = (char)(0x80 | (c >> 6 & 63)); o[3] = (char)(0x80 | (c & 63));
	return 4;
}

// Decodes [p, e) into out (always terminated, cut at a whole character). False for a bad entity.
static bool unescape(const char *p, const char *e, char *out, size_t n)
{
	size_t len = 0;
	bool full = false;
	while (p < e) {
		char u[4];
		size_t k = 1;
		if (*p == '&') {
			const char *s = memchr(p, ';', (size_t)(e - p));
			if (!s) return false;
			size_t l = (size_t)(s - p + 1);
			if (l == 4 && !memcmp(p, "&lt;", 4)) u[0] = '<';
			else if (l == 4 && !memcmp(p, "&gt;", 4)) u[0] = '>';
			else if (l == 5 && !memcmp(p, "&amp;", 5)) u[0] = '&';
			else if (l == 6 && !memcmp(p, "&quot;", 6)) u[0] = '"';
			else if (l == 6 && !memcmp(p, "&apos;", 6)) u[0] = '\'';
			else if (l > 3 && p[1] == '#') {
				bool hex = p[2] == 'x';
				char *end;
				unsigned long c = strtoul(p + 2 + hex, &end, hex ? 16 : 10);
				if (end != s || (c < 0x20 && c != 9 && c != 10 && c != 13) || c > 0x10FFFF || (c >= 0xD800 && c < 0xE000)) return false;
				k = utf8(u, c);
			} else return false;
			p = s + 1;
		} else {
			unsigned char c = (unsigned char)*p;
			k = c < 0x80 ? 1 : c >> 5 == 6 ? 2 : c >> 4 == 14 ? 3 : c >> 3 == 30 ? 4 : 0;
			if (!k || (size_t)(e - p) < k) return false;
			if (c < 0x20 && !space(*p)) return false;   // not allowed in XML
			for (size_t i = 1; i < k; i++) if ((p[i] & 0xC0) != 0x80) return false;
			memcpy(u, p, k);
			p += k;
		}
		if (len + k >= n) full = true;
		if (!full) { memcpy(out + len, u, k); len += k; }
	}
	out[len] = 0;
	return true;
}

static bool number(const char *t, int *v)
{
	while (space(*t)) t++;
	char *end;
	errno = 0;
	long l = strtol(t, &end, 10);
	if (end == t || errno || l < INT_MIN || l > INT_MAX) return false;
	while (space(*end)) end++;
	*v = (int)l;
	return !*end;
}

static bool boolean(const char *t, bool *v)
{
	char w[8];
	if (sscanf(t, " %7s", w) != 1) return false;
	*v = !strcmp(w, "true") || !strcmp(w, "1");
	return *v || !strcmp(w, "false") || !strcmp(w, "0");
}

static bool parse(const char *p, OptionSet *o)
{
	enum { DEPTH = 8 };
	char open[DEPTH][32], text[1024];
	int depth = 0, names = 0, scores = 0;
	bool root = false;
	const char *content = NULL;   // where the innermost element's text starts, while it has no children
	if (!strncmp(p, "\xEF\xBB\xBF", 3)) p += 3;
	while (*p) {
		if (*p != '<') {
			if (!depth && !space(*p)) return false;
			p++;
			continue;
		}
		const char *end;
		if (!strncmp(p, "<?", 2)) { if (!(end = strstr(p, "?>"))) return false; p = end + 2; continue; }
		if (!strncmp(p, "<!--", 4)) { if (!(end = strstr(p, "-->"))) return false; p = end + 3; continue; }
		if (p[1] == '!' || !(end = strchr(p, '>'))) return false;
		bool closing = p[1] == '/', empty = !closing && end[-1] == '/';
		const char *n = p + 1 + closing, *ne = n;
		while (ne < end && !space(*ne) && *ne != '/') ne++;
		if (ne == n || ne - n >= 32) return false;
		char name[32];
		memcpy(name, n, (size_t)(ne - n));
		name[ne - n] = 0;
		if (!closing) {
			if (depth == DEPTH || (!depth && (root || strcmp(name, "optionSet")))) return false;
			root = true;
			strcpy(open[depth++], name);
			content = end + 1;
			if (!empty) { p = end + 1; continue; }
		} else if (!depth || strcmp(open[depth - 1], name)) return false;
		// The element is complete: its text, when it had no children.
		text[0] = 0;
		if (content && !empty && !unescape(content, p, text, sizeof text)) return false;
		bool ok = true;
		if (depth == 2 && content && !empty) {
			if (!strcmp(name, "SaveVersion")) ok = number(text, &o->version);
			else if (!strcmp(name, "MusicVol")) ok = number(text, &o->music);
			else if (!strcmp(name, "SFXVol")) ok = number(text, &o->effects);
			else if (!strcmp(name, "MessageDisplayed")) ok = boolean(text, &o->message_displayed);
			else if (!strcmp(name, "MessageDisplayMinute")) ok = number(text, &o->message_minute);
			else if (!strcmp(name, "TimePlayed")) ok = number(text, &o->time_played);
		} else if (depth == 3 && content) {
			if (!strcmp(open[1], "highscoreNames") && !strcmp(name, "string")) {
				if (names < SAVE_SCORES) ok = unescape(content, empty ? content : p, o->names[names], SAVE_NAME);
				names++;
			} else if (!strcmp(open[1], "highscoreNums") && !strcmp(name, "int")) {
				int v;
				ok = number(text, &v);
				if (ok && scores < SAVE_SCORES) o->scores[scores] = v;
				scores++;
			}
		}
		if (!ok) return false;
		depth--;
		content = NULL;
		p = end + 1;
	}
	// The game always has 20 of each; a file with fewer gets the game's own filler, scoring 0.
	for (int i = names; i < SAVE_SCORES; i++) strcpy(o->names[i], "Bob McGee");
	return root && !depth;
}

SaveResult save_read(const char *path, OptionSet *o)
{
	memset(o, 0, sizeof *o);
	FILE *f = fopen(path, "rb");
	if (!f) return errno == ENOENT ? SAVE_NONE : SAVE_DAMAGED;
	enum { MAX = 1 << 20 };
	char *buf = malloc(MAX + 1);
	size_t n = buf ? fread(buf, 1, MAX + 1, f) : 0;
	bool ok = buf && !ferror(f) && n <= MAX;
	fclose(f);
	if (ok) { buf[n] = 0; ok = strlen(buf) == n && parse(buf, o); }
	free(buf);
	// Volumes outside 0..10 can't come from the game.
	return ok && o->version == 1 && o->music >= 0 && o->music <= 10 && o->effects >= 0 && o->effects <= 10 ? SAVE_OK : SAVE_DAMAGED;
}

// ----------------------------------------------------------------------------------------- writing
static void put_text(FILE *f, const char *s)   // as .NET's XmlWriter escapes element text
{
	for (; *s; s++)
		if (*s == '<') fputs("&lt;", f);
		else if (*s == '>') fputs("&gt;", f);
		else if (*s == '&') fputs("&amp;", f);
		else fputc(*s, f);
}

bool save_write(const char *path, const OptionSet *o)
{
	char tmp[1100];
	if (snprintf(tmp, sizeof tmp, "%s.new", path) >= (int)sizeof tmp) return false;
	FILE *f = fopen(tmp, "wb");
	if (!f) return false;
	fprintf(f, "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<optionSet xmlns:xsi=\"http://www.w3.org/2001/XMLSchema-instance\""
		" xmlns:xsd=\"http://www.w3.org/2001/XMLSchema\">\n  <SaveVersion>1</SaveVersion>\n  <MusicVol>%d</MusicVol>\n"
		"  <SFXVol>%d</SFXVol>\n  <highscoreNames>\n", o->music, o->effects);
	for (int i = 0; i < SAVE_SCORES; i++)
		if (o->names[i][0]) { fputs("    <string>", f); put_text(f, o->names[i]); fputs("</string>\n", f); }
		else fputs("    <string />\n", f);
	fputs("  </highscoreNames>\n  <highscoreNums>\n", f);
	for (int i = 0; i < SAVE_SCORES; i++) fprintf(f, "    <int>%d</int>\n", o->scores[i]);
	fprintf(f, "  </highscoreNums>\n  <MessageDisplayed>%s</MessageDisplayed>\n  <MessageDisplayMinute>%d</MessageDisplayMinute>\n"
		"  <TimePlayed>%d</TimePlayed>\n</optionSet>", o->message_displayed ? "true" : "false", o->message_minute, o->time_played);
	bool ok = !fflush(f) && !ferror(f) && !fsync(fileno(f));
	ok = !fclose(f) && ok;
	if (ok && !rename(tmp, path)) return true;
	remove(tmp);
	return false;
}
