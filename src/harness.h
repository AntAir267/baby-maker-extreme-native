// The test harness: a scripted route (tests/routes/*.route) as player one's pad, and the
// reference's dump format (ref/RefMain.cs): a state line per update with the draw log's hash, then
// the frame's events. A frame: harness_frame(f); game_update; mp_tick; harness_before_draw(f);
// game_draw; harness_after_draw(f).
#pragma once
#include <stdarg.h>
#include <stdbool.h>

#include "engine.h"

void harness_load_route(const char *path);
void harness_open(const char *dump_path, const char *draws_path);   // either may be NULL
void harness_frame(int f);
void harness_before_draw(int f);
void harness_after_draw(int f);
void harness_close(void);

PadState harness_pad(int player);
bool harness_pad_has_vibration(int player);
void harness_event_v(const char *fmt, va_list ap);
void harness_rumble(int player, float left, float right);
