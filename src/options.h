// The port's options screen: Y on the title, "Choose one" and the pause menu. The game stands still while it
// is open (no update, no draw, no random numbers), so opening it changes nothing in the game.
#pragma once
#include "engine.h"
#include "settings.h"

enum { OPT_DISPLAY, OPT_VSYNC, OPT_RUMBLE, OPT_AVATAR, OPT_BODY, OPT_ROWS };

typedef struct {
	Settings *s;
	const bool *own_loaded;                // the avatar drawn is the player's own
	// Apply and save a row whose setting has just been changed; a note to show under the rows, or NULL.
	const char *(*changed)(int row);
	void (*opened)(bool open);
} OptionsHost;

void options_init(const OptionsHost *h);
bool options_open(void);
// Once an update, before the game's: takes the controller, returns what the game may see of it. (Buttons
// still held when the screen closes stay hidden until they are let go.) *waits: the game stands still.
PadState options_update(PadState raw, bool *waits);
void options_draw(void);                       // the screen, or its hint after the game's own frame
