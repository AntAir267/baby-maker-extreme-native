// The save file: Game1.optionSet as the original's XmlSerializer writes it (SaveData.sav), so a save
// from an Xbox and one from the port are the same file.
#pragma once
#include <stdbool.h>
#include <stddef.h>

enum { SAVE_SCORES = 20, SAVE_NAME = 64 };

typedef struct {
	int version;                              // 1
	int music, effects;                       // volumes, 0..10
	char names[SAVE_SCORES][SAVE_NAME];       // UTF-8
	int scores[SAVE_SCORES];
	bool message_displayed;
	int message_minute, time_played;          // minutes; milliseconds
} OptionSet;

typedef enum { SAVE_OK, SAVE_NONE, SAVE_DAMAGED } SaveResult;

SaveResult save_read(const char *path, OptionSet *o);          // DAMAGED: unreadable, malformed or another version
bool save_write(const char *path, const OptionSet *o);         // replaces the file in one step, or leaves it alone
