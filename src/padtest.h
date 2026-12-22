// Made-up controllers for the tests (SDL's virtual joysticks), read back through input.c like real ones.
#pragma once
#include "engine.h"

enum { PADTEST_MAX = 20 };
bool padtest_plug(int n);                          // n: our own number for it
void padtest_unplug(int n);
void padtest_set(int n, const PadState *p);        // buttons, sticks and triggers from now on
void padtest_axis(int n, int sdl_axis, int raw);   // one axis, -32768..32767 (triggers rest at -32768)
extern int padtest_rumble[PADTEST_MAX][2];         // the last rumble sent: left, right (0..65535)
void padtest_route(int frame, PadState p);         // main.c --pads
