#include "padtest.h"

#include <SDL3/SDL.h>
#include <math.h>

static SDL_JoystickID id[PADTEST_MAX];
static SDL_Joystick *joy[PADTEST_MAX];
int padtest_rumble[PADTEST_MAX][2];

static bool SDLCALL rumble(void *n, Uint16 left, Uint16 right)
{
	padtest_rumble[(intptr_t)n][0] = left;
	padtest_rumble[(intptr_t)n][1] = right;
	return true;
}

bool padtest_plug(int n)
{
	SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
	SDL_VirtualJoystickDesc d;
	SDL_INIT_INTERFACE(&d);
	d.type = SDL_JOYSTICK_TYPE_GAMEPAD;
	d.naxes = SDL_GAMEPAD_AXIS_COUNT;
	d.nbuttons = SDL_GAMEPAD_BUTTON_DPAD_RIGHT + 1;
	d.name = "Test controller";
	d.userdata = (void *)(intptr_t)n;
	d.Rumble = rumble;
	id[n] = SDL_AttachVirtualJoystick(&d);
	joy[n] = id[n] ? SDL_OpenJoystick(id[n]) : NULL;
	if (!joy[n]) return false;
	padtest_set(n, &(PadState){ 0 });
	return true;
}

void padtest_unplug(int n)
{
	SDL_CloseJoystick(joy[n]);
	SDL_DetachVirtualJoystick(id[n]);
	joy[n] = NULL;
}

void padtest_axis(int n, int axis, int raw) { SDL_SetJoystickVirtualAxis(joy[n], axis, (Sint16)raw); }

void padtest_set(int n, const PadState *p)
{
	static const struct { int b; uint32_t m; } map[] = {
		{ SDL_GAMEPAD_BUTTON_SOUTH, BTN_A }, { SDL_GAMEPAD_BUTTON_EAST, BTN_B }, { SDL_GAMEPAD_BUTTON_WEST, BTN_X },
		{ SDL_GAMEPAD_BUTTON_NORTH, BTN_Y }, { SDL_GAMEPAD_BUTTON_BACK, BTN_BACK }, { SDL_GAMEPAD_BUTTON_START, BTN_START },
		{ SDL_GAMEPAD_BUTTON_LEFT_STICK, BTN_LEFT_STICK }, { SDL_GAMEPAD_BUTTON_RIGHT_STICK, BTN_RIGHT_STICK },
		{ SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, BTN_LB }, { SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, BTN_RB },
		{ SDL_GAMEPAD_BUTTON_DPAD_UP, BTN_DPAD_UP }, { SDL_GAMEPAD_BUTTON_DPAD_DOWN, BTN_DPAD_DOWN },
		{ SDL_GAMEPAD_BUTTON_DPAD_LEFT, BTN_DPAD_LEFT }, { SDL_GAMEPAD_BUTTON_DPAD_RIGHT, BTN_DPAD_RIGHT } };
	for (size_t i = 0; i < sizeof map / sizeof *map; i++) SDL_SetJoystickVirtualButton(joy[n], map[i].b, (p->buttons & map[i].m) != 0);
	const float v[4] = { p->left.X, -p->left.Y, p->right.X, -p->right.Y };
	for (int i = 0; i < 4; i++) padtest_axis(n, i, (int)lroundf(v[i] * 32767.0f));
	padtest_axis(n, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, (int)lroundf(p->lt * 65535.0f) - 32768);
	padtest_axis(n, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, (int)lroundf(p->rt * 65535.0f) - 32768);
}

// Controller 0 is there from the start and never touched; the route's, 1, comes at frame 300 and goes and
// comes back where the route says so.
void padtest_route(int f, PadState p)
{
	static bool in;
	if (!f) padtest_plug(0);
	if (f < 300) return;
	if (p.connected != in) {
		if (p.connected) padtest_plug(1);
		else padtest_unplug(1);
		in = p.connected;
	}
	if (in) padtest_set(1, &p);
}
