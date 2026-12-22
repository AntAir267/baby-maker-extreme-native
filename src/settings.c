// See settings.h. One "name = 0" or "name = 1" a line; '#' starts a comment.
#include "settings.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static const struct { const char *name; size_t at; } field[] = {
	{ "fullscreen", offsetof(Settings, fullscreen) }, { "vsync", offsetof(Settings, vsync) }, { "rumble", offsetof(Settings, rumble) },
	{ "own_avatar", offsetof(Settings, own_avatar) }, { "female_avatar", offsetof(Settings, female) } };
enum { FIELDS = sizeof field / sizeof *field };

static bool *value(Settings *s, int i) { return (bool *)((char *)s + field[i].at); }

void settings_read(const char *path, Settings *s)
{
	FILE *f = fopen(path, "r");
	if (!f) return;
	char line[256];
	while (fgets(line, sizeof line, f)) {
		char name[32], v[8], more[2];
		if (sscanf(line, " %31[a-z_] = %7s %1s", name, v, more) != 2 || (strcmp(v, "0") && strcmp(v, "1"))) continue;
		for (int i = 0; i < FIELDS; i++) if (!strcmp(name, field[i].name)) *value(s, i) = v[0] == '1';
	}
	fclose(f);
}

bool settings_write(const char *path, const Settings *s)
{
	char tmp[1100];
	if (snprintf(tmp, sizeof tmp, "%s.new", path) >= (int)sizeof tmp) return false;
	FILE *f = fopen(tmp, "w");
	if (!f) return false;
	Settings c = *s;
	fputs("# Baby Maker Extreme, native: 1 is on, 0 is off\n", f);
	for (int i = 0; i < FIELDS; i++) fprintf(f, "%s = %d\n", field[i].name, *value(&c, i));
	bool ok = !fflush(f) && !ferror(f) && !fsync(fileno(f));
	ok = !fclose(f) && ok;
	if (ok && !rename(tmp, path)) return true;
	remove(tmp);
	return false;
}
