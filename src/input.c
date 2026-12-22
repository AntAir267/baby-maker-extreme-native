// Player one's GamePadState from every connected controller and the keyboard together
// (GAME-GOALS: any controller, plugged in any time; keyboard always works too). Adapted from
// our other XNA port's src/input.c for this game's pad (both sticks, triggers, rumble).
#include "input.h"

#include <SDL3/SDL.h>
#include <math.h>
#include <string.h>

enum { MAX_PADS = 16 };
static SDL_Gamepad *pads[MAX_PADS];
static int npads;
static SDL_JoystickID in_use;   // the controller last used; 0: the keyboard, or nothing yet
static bool lost;               // the controller in use was unplugged, and nothing has taken over yet
const bool *input_keys;         // tests: key states instead of SDL's

// The game asks for GamePadDeadZone.None and has its own thresholds (a quarter and half way), so sticks
// and triggers go to it as they are. FNA's arithmetic.
static float axis(Sint16 raw, float full) { return fminf(fmaxf(raw / full, -1.0f), 1.0f); }

void input_init(const char *mappings)
{
	if (mappings && SDL_AddGamepadMappingsFromFile(mappings) >= 0) SDL_Log("controller mappings: %s", mappings);
}

void input_event(const SDL_Event *e)
{
	if (e->type == SDL_EVENT_GAMEPAD_ADDED) {
		for (int i = 0; i < npads; i++) if (SDL_GetGamepadID(pads[i]) == e->gdevice.which) return;
		SDL_Gamepad *g = npads < MAX_PADS ? SDL_OpenGamepad(e->gdevice.which) : NULL;
		if (g) { pads[npads++] = g; lost = false; }
	} else if (e->type == SDL_EVENT_JOYSTICK_ADDED) {
		if (!SDL_IsGamepad(e->jdevice.which)) {
			char id[33];
			SDL_GUIDToString(SDL_GetJoystickGUIDForID(e->jdevice.which), id, sizeof id);
			SDL_Log("no button layout is known for %s (%s): see gamecontrollerdb.txt in the README", SDL_GetJoystickNameForID(e->jdevice.which), id);
		}
	} else if (e->type == SDL_EVENT_GAMEPAD_REMOVED) {
		for (int i = 0; i < npads; i++)
			if (SDL_GetGamepadID(pads[i]) == e->gdevice.which) {
				SDL_CloseGamepad(pads[i]);
				pads[i] = pads[--npads];
				break;
			}
		if (in_use == e->gdevice.which) { in_use = 0; lost = true; }
	} else if (e->type == SDL_EVENT_KEY_DOWN) {
		in_use = 0;
		lost = false;
	}
}

static Vector2 stick(SDL_Gamepad *g, SDL_GamepadAxis x, SDL_GamepadAxis y)
{
	return vec2(axis(SDL_GetGamepadAxis(g, x), 32767.0f), axis(SDL_GetGamepadAxis(g, y), -32767.0f));   // +Y is up
}

PadState input_pad(void)
{
	PadState s = { 0 };
	const float used = 0.25f, pulled = 30.0f / 255.0f;   // past the game's thresholds, not a worn stick's drift
	float best_l = 0.0f, best_r = 0.0f;
	for (int i = 0; i < npads; i++) {
		SDL_Gamepad *g = pads[i];
		uint32_t down = 0;
		static const struct { SDL_GamepadButton b; uint32_t m; } map[] = {
			{ SDL_GAMEPAD_BUTTON_SOUTH, BTN_A }, { SDL_GAMEPAD_BUTTON_EAST, BTN_B }, { SDL_GAMEPAD_BUTTON_WEST, BTN_X },
			{ SDL_GAMEPAD_BUTTON_NORTH, BTN_Y }, { SDL_GAMEPAD_BUTTON_START, BTN_START }, { SDL_GAMEPAD_BUTTON_BACK, BTN_BACK },
			{ SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, BTN_LB }, { SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, BTN_RB },
			{ SDL_GAMEPAD_BUTTON_LEFT_STICK, BTN_LEFT_STICK }, { SDL_GAMEPAD_BUTTON_RIGHT_STICK, BTN_RIGHT_STICK },
			{ SDL_GAMEPAD_BUTTON_DPAD_UP, BTN_DPAD_UP }, { SDL_GAMEPAD_BUTTON_DPAD_DOWN, BTN_DPAD_DOWN },
			{ SDL_GAMEPAD_BUTTON_DPAD_LEFT, BTN_DPAD_LEFT }, { SDL_GAMEPAD_BUTTON_DPAD_RIGHT, BTN_DPAD_RIGHT } };   // (the Guide button belongs to the system, as on the Xbox)
		for (size_t k = 0; k < sizeof map / sizeof *map; k++)
			if (SDL_GetGamepadButton(g, map[k].b)) down |= map[k].m;
		Vector2 l = stick(g, SDL_GAMEPAD_AXIS_LEFTX, SDL_GAMEPAD_AXIS_LEFTY);
		Vector2 r = stick(g, SDL_GAMEPAD_AXIS_RIGHTX, SDL_GAMEPAD_AXIS_RIGHTY);
		float ml = l.X * l.X + l.Y * l.Y, mr = r.X * r.X + r.Y * r.Y;
		if (ml > best_l) { best_l = ml; s.left = l; }   // the stick pushed furthest wins
		if (mr > best_r) { best_r = mr; s.right = r; }
		float lt = fmaxf(axis(SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_LEFT_TRIGGER), 32767.0f), 0.0f);
		float rt = fmaxf(axis(SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER), 32767.0f), 0.0f);
		s.buttons |= down;
		if (down || ml > used * used || mr > used * used || lt > pulled || rt > pulled) { in_use = SDL_GetGamepadID(g); lost = false; }
		if (lt > s.lt) s.lt = lt;
		if (rt > s.rt) s.rt = rt;
	}
	const bool *k = input_keys ? input_keys : SDL_GetKeyboardState(NULL);
	const bool alt = k[SDL_SCANCODE_LALT] || k[SDL_SCANCODE_RALT];   // Alt+Enter is full screen, not A
	if ((k[SDL_SCANCODE_RETURN] && !alt) || k[SDL_SCANCODE_SPACE] || k[SDL_SCANCODE_KP_ENTER]) s.buttons |= BTN_A;
	if (k[SDL_SCANCODE_BACKSPACE]) s.buttons |= BTN_B;
	if (k[SDL_SCANCODE_X]) s.buttons |= BTN_X;
	if (k[SDL_SCANCODE_Y]) s.buttons |= BTN_Y;
	if (k[SDL_SCANCODE_P] || k[SDL_SCANCODE_TAB]) s.buttons |= BTN_START;
	if (k[SDL_SCANCODE_ESCAPE]) s.buttons |= BTN_BACK;
	if (k[SDL_SCANCODE_Q]) s.buttons |= BTN_LB;
	if (k[SDL_SCANCODE_E]) s.buttons |= BTN_RB;
	if (k[SDL_SCANCODE_UP]) s.buttons |= BTN_DPAD_UP;
	if (k[SDL_SCANCODE_DOWN]) s.buttons |= BTN_DPAD_DOWN;
	if (k[SDL_SCANCODE_LEFT]) s.buttons |= BTN_DPAD_LEFT;
	if (k[SDL_SCANCODE_RIGHT]) s.buttons |= BTN_DPAD_RIGHT;
	if (k[SDL_SCANCODE_Z]) s.lt = 1.0f;
	if (k[SDL_SCANCODE_C]) s.rt = 1.0f;
	// Arrows (or WASD) also move the left stick, at full tilt, unless a controller pushes it as far.
	Vector2 key = { (float)((k[SDL_SCANCODE_RIGHT] || k[SDL_SCANCODE_D]) - (k[SDL_SCANCODE_LEFT] || k[SDL_SCANCODE_A])),
		(float)((k[SDL_SCANCODE_UP] || k[SDL_SCANCODE_W]) - (k[SDL_SCANCODE_DOWN] || k[SDL_SCANCODE_S])) };
	if (key.X * key.X + key.Y * key.Y > best_l) s.left = key;
	// FNA's GamePadState(sticks, triggers, buttons): triggers past 30/255 also set the trigger buttons.
	if (s.lt > pulled) s.buttons |= BTN_LT;
	if (s.rt > pulled) s.buttons |= BTN_RT;
	// Unplugging the controller in use counts as player one's (the game pauses on it), even with others
	// still there, as a handheld's own always is; until one is plugged in, or another or a key is used.
	s.connected = !lost;
	return s;
}

bool input_has_vibration(void) { return npads > 0; }

// GamePad.SetVibration: every controller rumbles (left = low frequency, right = high). XNA keeps
// the motors at the last value; SDL's rumble stops after its duration, so it is refreshed per call.
void input_rumble(float left, float right)
{
	for (int i = 0; i < npads; i++)
		SDL_RumbleGamepad(pads[i], (Uint16)(fminf(fmaxf(left, 0.0f), 1.0f) * 65535.0f),
			(Uint16)(fminf(fmaxf(right, 0.0f), 1.0f) * 65535.0f), left > 0.0f || right > 0.0f ? 1000 : 0);
}
