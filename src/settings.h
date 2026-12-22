// The port's own settings (~/.config/babymaker-native/settings.ini). The game's are in its save file (save.h).
#pragma once
#include <stdbool.h>

typedef struct {
	bool fullscreen, vsync, rumble;
	bool own_avatar;   // use the player's avatar.glb when there is one
	bool female;       // the avatar's body type, which the game takes the baby's sex from
} Settings;

#define SETTINGS_DEFAULT { .vsync = true, .rumble = true, .own_avatar = true }

void settings_read(const char *path, Settings *s);          // lines it can't use leave the value as it was
bool settings_write(const char *path, const Settings *s);   // errno says why not
