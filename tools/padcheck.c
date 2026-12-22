// src/input.c against made-up controllers (src/padtest.c); run by tests/pads.sh.
#include <SDL3/SDL.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "input.h"
#include "padtest.h"

static int fails, checks;
static bool keys[SDL_SCANCODE_COUNT];
#define OK(x) do { checks++; if (!(x)) { fails++; printf("line %d: %s\n", __LINE__, #x); } } while (0)

static PadState now(void)
{
	SDL_Event e;
	SDL_UpdateJoysticks();
	while (SDL_PollEvent(&e)) input_event(&e);
	return input_pad();
}

static void key(int k, bool down)
{
	keys[k] = down;
	SDL_Event e = { .type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP };
	e.key.scancode = (SDL_Scancode)k;
	input_event(&e);
}

static void press(int n, uint32_t b) { padtest_set(n, &(PadState){ .buttons = b }); }
static bool near(float a, float b) { return fabsf(a - b) < 0.0001f; }

int main(void)
{
	static const uint32_t all[] = { BTN_A, BTN_B, BTN_X, BTN_Y, BTN_START, BTN_BACK, BTN_LB, BTN_RB, BTN_LEFT_STICK, BTN_RIGHT_STICK,
		BTN_DPAD_UP, BTN_DPAD_DOWN, BTN_DPAD_LEFT, BTN_DPAD_RIGHT };
	SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
	SDL_SetHint(SDL_HINT_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT, "0x0000/0x0000");   // only ours, not the PC's own
	if (!SDL_Init(SDL_INIT_GAMEPAD)) { printf("SDL: %s\n", SDL_GetError()); return 1; }
	input_keys = keys;

	OK(now().connected && !now().buttons && !input_has_vibration());   // nothing plugged in: the game still runs
	key(SDL_SCANCODE_SPACE, true); OK(now().buttons == BTN_A); key(SDL_SCANCODE_SPACE, false);

	// Every button, on each of three controllers: there first, second, and plugged in later.
	OK(padtest_plug(0)); OK(padtest_plug(1)); now();
	OK(padtest_plug(2)); now();
	OK(input_has_vibration());
	for (int n = 0; n < 3; n++)
		for (size_t i = 0; i < sizeof all / sizeof *all; i++) { press(n, all[i]); OK(now().buttons == all[i]); press(n, 0); OK(!now().buttons); }
	press(0, BTN_A); press(1, BTN_DPAD_LEFT); press(2, BTN_RB); OK(now().buttons == (BTN_A | BTN_DPAD_LEFT | BTN_RB));
	for (int n = 0; n < 3; n++) press(n, 0);

	// Sticks as they are, no dead zone, up positive; every value over the range as FNA gives it.
	for (int raw = -32768; raw <= 32767; raw += 257) {
		float v = fmaxf((float)raw / 32767.0f, -1.0f), up = fminf((float)raw / -32767.0f, 1.0f);
		for (int a = 0; a < 4; a++) {
			padtest_axis(1, a, raw);
			PadState p = now();
			const float got[4] = { p.left.X, p.left.Y, p.right.X, p.right.Y };
			for (int b = 0; b < 4; b++) OK(got[b] == (b != a ? 0.0f : a & 1 ? up : v));
			padtest_axis(1, a, 0);
		}
	}
	// The one pushed furthest wins, whichever controller it is; a drifting one doesn't shut out the keyboard.
	padtest_axis(0, 0, 3000); padtest_axis(2, 0, -20000); OK(near(now().left.X, -20000 / 32767.0f));
	padtest_axis(2, 0, 0); key(SDL_SCANCODE_LEFT, true); OK(now().left.X == -1.0f && now().buttons == BTN_DPAD_LEFT); key(SDL_SCANCODE_LEFT, false);
	OK(near(now().left.X, 3000 / 32767.0f)); padtest_axis(0, 0, 0);
	// Triggers: raw, and a button past 30/255.
	for (int i = 0; i <= 255; i++) {
		padtest_set(2, &(PadState){ .lt = i / 255.0f, .rt = (255 - i) / 255.0f });
		PadState p = now();
		OK(near(p.lt, i / 255.0f) && near(p.rt, (255 - i) / 255.0f));
		if (i != 30) OK(!!(p.buttons & BTN_LT) == (i > 30));
		if (255 - i != 30) OK(!!(p.buttons & BTN_RT) == (255 - i > 30));
	}
	press(2, 0); now();

	// Rumble reaches every controller, and stops.
	input_rumble(1.0f, 0.5f);
	for (int n = 0; n < 3; n++) OK(padtest_rumble[n][0] == 65535 && padtest_rumble[n][1] == 32767);
	input_rumble(0.0f, 0.0f);
	for (int n = 0; n < 3; n++) OK(!padtest_rumble[n][0] && !padtest_rumble[n][1]);

	// Unplugging: the one in use counts as gone although others are there; one not in use doesn't.
	press(1, BTN_A); now(); press(1, 0); now();
	padtest_unplug(0); OK(now().connected);
	padtest_unplug(1); OK(!now().connected); OK(!now().connected);
	padtest_axis(2, 0, 4000); OK(!now().connected); padtest_axis(2, 0, 0);   // drift takes nothing over
	press(2, BTN_START); { PadState p = now(); OK(p.connected && p.buttons == BTN_START); } press(2, 0);
	OK(now().connected);
	padtest_unplug(2); OK(!now().connected); OK(!input_has_vibration());
	OK(padtest_plug(0)); OK(now().connected);                               // swapped for another
	press(0, BTN_X); OK(now().buttons == BTN_X); padtest_unplug(0); OK(!now().connected && !now().buttons);   // held while pulled
	key(SDL_SCANCODE_P, true); OK(now().connected && now().buttons == BTN_START); key(SDL_SCANCODE_P, false);
	OK(padtest_plug(1)); key(SDL_SCANCODE_X, true); now(); key(SDL_SCANCODE_X, false); press(1, BTN_A); now(); press(1, 0); now();
	padtest_unplug(1); OK(!now().connected);                                // a key pressed earlier doesn't hide it
	OK(padtest_plug(1)); now(); key(SDL_SCANCODE_X, true); now(); key(SDL_SCANCODE_X, false); padtest_unplug(1); OK(now().connected);   // playing on keys

	// Alt+Enter is full screen, not A.
	keys[SDL_SCANCODE_LALT] = keys[SDL_SCANCODE_RETURN] = true; OK(!now().buttons); keys[SDL_SCANCODE_LALT] = false; OK(now().buttons == BTN_A);
	keys[SDL_SCANCODE_RETURN] = false;

	// More controllers than there is room for, plugged in and out many times.
	for (int round = 0; round < 50; round++) {
		for (int n = 0; n < PADTEST_MAX; n++) OK(padtest_plug(n));
		now(); press(3, BTN_Y); OK(now().buttons == BTN_Y);
		for (int n = 0; n < PADTEST_MAX; n++) padtest_unplug(n);
		OK(!now().connected);
	}
	OK(padtest_plug(5)); now(); press(5, BTN_B); OK(now().connected && now().buttons == BTN_B);
	SDL_Quit();
	printf("input.c: %d checks, %d wrong\n", checks, fails);
	return fails != 0;
}
