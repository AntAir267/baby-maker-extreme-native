// Controllers and the keyboard as player one's XNA GamePadState.
#pragma once
#include <stdbool.h>

#include "engine.h"

typedef union SDL_Event SDL_Event;
void input_event(const SDL_Event *e);   // feed every SDL event
PadState input_pad(void);
bool input_has_vibration(void);
void input_rumble(float left, float right);
