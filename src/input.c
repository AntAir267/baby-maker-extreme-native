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
static bool had_pad, keyboard_since;

// XNA's default IndependentAxes dead zone: each axis alone, 0.24 of full scale, rescaled to 0..1
// beyond it [guess: XNA 3.1 used XInput's left-stick threshold 7849 with linear rescaling].
static float axis(Sint16 raw, bool flip)
{
	float v = raw / 32767.0f;
	if (v < -1.0f) v = -1.0f;
	const float dz = 7849.0f / 32767.0f;
	float a = fabsf(v);
	if (a < dz) return 0.0f;
	float out = (a - dz) / (1.0f - dz);
	if (out > 1.0f) out = 1.0f;
	if (v < 0) out = -out;
	return flip ? -out : out;
}

// Triggers: XInput's trigger threshold (30 of 255) then 0..1 [guess: XNA 3.1's default].
static float trigger(Sint16 raw)
{
	float v = raw / 32767.0f;
	const float dz = 30.0f / 255.0f;
	if (v <= dz) return 0.0f;
	v = (v - dz) / (1.0f - dz);
	return v > 1.0f ? 1.0f : v;
}

void input_event(const SDL_Event *e)
{
	if (e->type == SDL_EVENT_GAMEPAD_ADDED) {
		if (npads < MAX_PADS) {
			SDL_Gamepad *g = SDL_OpenGamepad(e->gdevice.which);
			if (g) { pads[npads++] = g; had_pad = true; keyboard_since = false; }
		}
	} else if (e->type == SDL_EVENT_GAMEPAD_REMOVED) {
		for (int i = 0; i < npads; i++)
			if (SDL_GetGamepadID(pads[i]) == e->gdevice.which) {
				SDL_CloseGamepad(pads[i]);
				pads[i] = pads[--npads];
				break;
			}
	} else if (e->type == SDL_EVENT_KEY_DOWN) {
		keyboard_since = true;
	}
}

static Vector2 stick(SDL_Gamepad *g, SDL_GamepadAxis x, SDL_GamepadAxis y)
{
	return vec2(axis(SDL_GetGamepadAxis(g, x), false), axis(SDL_GetGamepadAxis(g, y), true));   // +Y is up
}

PadState input_pad(void)
{
	PadState s = { 0 };
	// "Connected" goes false only when the last controller in use is unplugged (the game pauses on
	// it), until another is plugged in or the keyboard is used.
	s.connected = npads > 0 || !had_pad || keyboard_since;
	float best_l = 0.0f, best_r = 0.0f;
	for (int i = 0; i < npads; i++) {
		SDL_Gamepad *g = pads[i];
		static const struct { SDL_GamepadButton b; uint32_t m; } map[] = {
			{ SDL_GAMEPAD_BUTTON_SOUTH, BTN_A }, { SDL_GAMEPAD_BUTTON_EAST, BTN_B }, { SDL_GAMEPAD_BUTTON_WEST, BTN_X },
			{ SDL_GAMEPAD_BUTTON_NORTH, BTN_Y }, { SDL_GAMEPAD_BUTTON_START, BTN_START }, { SDL_GAMEPAD_BUTTON_BACK, BTN_BACK },
			{ SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, BTN_LB }, { SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, BTN_RB },
			{ SDL_GAMEPAD_BUTTON_LEFT_STICK, BTN_LEFT_STICK }, { SDL_GAMEPAD_BUTTON_RIGHT_STICK, BTN_RIGHT_STICK },
			{ SDL_GAMEPAD_BUTTON_DPAD_UP, BTN_DPAD_UP }, { SDL_GAMEPAD_BUTTON_DPAD_DOWN, BTN_DPAD_DOWN },
			{ SDL_GAMEPAD_BUTTON_DPAD_LEFT, BTN_DPAD_LEFT }, { SDL_GAMEPAD_BUTTON_DPAD_RIGHT, BTN_DPAD_RIGHT } };   // (the Guide button belongs to the system, as on the Xbox)
		for (size_t k = 0; k < sizeof map / sizeof *map; k++)
			if (SDL_GetGamepadButton(g, map[k].b)) s.buttons |= map[k].m;
		Vector2 l = stick(g, SDL_GAMEPAD_AXIS_LEFTX, SDL_GAMEPAD_AXIS_LEFTY);
		Vector2 r = stick(g, SDL_GAMEPAD_AXIS_RIGHTX, SDL_GAMEPAD_AXIS_RIGHTY);
		float ml = l.X * l.X + l.Y * l.Y, mr = r.X * r.X + r.Y * r.Y;
		if (ml > best_l) { best_l = ml; s.left = l; }   // the stick pushed furthest wins
		if (mr > best_r) { best_r = mr; s.right = r; }
		float lt = trigger(SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_LEFT_TRIGGER));
		float rt = trigger(SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER));
		if (lt > s.lt) s.lt = lt;
		if (rt > s.rt) s.rt = rt;
	}
	const bool *k = SDL_GetKeyboardState(NULL);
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
	// Arrows (or WASD) also move the left stick, at full tilt, when no controller is pushing it.
	if (best_l == 0.0f) {
		if (k[SDL_SCANCODE_LEFT] || k[SDL_SCANCODE_A]) s.left.X -= 1.0f;
		if (k[SDL_SCANCODE_RIGHT] || k[SDL_SCANCODE_D]) s.left.X += 1.0f;
		if (k[SDL_SCANCODE_UP] || k[SDL_SCANCODE_W]) s.left.Y += 1.0f;
		if (k[SDL_SCANCODE_DOWN] || k[SDL_SCANCODE_S]) s.left.Y -= 1.0f;
	}
	// FNA's GamePadState(sticks, triggers, buttons): triggers past 30/255 also set the trigger buttons.
	if (s.lt > 30.0f / 255.0f) s.buttons |= BTN_LT;
	if (s.rt > 30.0f / 255.0f) s.buttons |= BTN_RT;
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
