// src/input.c against controllers the whole PC sees: made through /dev/uinput with the IDs and layouts Linux's
// own drivers give an Xbox 360 pad, a DualSense and a Switch Pro Controller, found by SDL as real ones are.
// Every program running sees them and their presses: run by tests/pads-live.sh on a PC nobody is using.
#include <SDL3/SDL.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <poll.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include "input.h"        // before Linux's own BTN_ names
#include <linux/uinput.h>

typedef struct { int code; uint32_t want; } Button;
typedef struct { const char *name; int vendor, product, version, stick_min, stick_max, ry, trigger_max; Button b[13]; } Kind;
#define SAME { BTN_TL, 256 }, { BTN_TR, 512 }, { BTN_SELECT, 32 }, { BTN_START, 16 }, { BTN_THUMBL, 64 }, { BTN_THUMBR, 128 }
enum { A = 4096, B = 8192, X = 16384, Y = 32768 };   // the game's
static const Kind kind[] = {
	{ "Microsoft X-Box 360 pad", 0x045e, 0x028e, 0x0114, -32768, 32767, 0, 255,
		{ { BTN_SOUTH, A }, { BTN_EAST, B }, { BTN_NORTH, X }, { BTN_WEST, Y }, SAME } },   // xpad.c calls the left one BTN_X, the same code as BTN_NORTH
	{ "DualSense Wireless Controller", 0x054c, 0x0ce6, 0x8111, 0, 255, 0, 255,
		{ { BTN_SOUTH, A }, { BTN_EAST, B }, { BTN_NORTH, Y }, { BTN_WEST, X }, SAME } },
	{ "Nintendo Switch Pro Controller", 0x057e, 0x2009, 0x8111, -32767, 32767, 0, 0,     // its triggers are buttons
		{ { BTN_SOUTH, A }, { BTN_EAST, B }, { BTN_NORTH, Y }, { BTN_WEST, X }, SAME } },
};
enum { KINDS = sizeof kind / sizeof *kind };
static int fd[KINDS], fails, checks;
static volatile int strong[KINDS], weak[KINDS], playing[KINDS];
#define OK(x) do { checks++; if (!(x)) { fails++; printf("%s, line %d: %s\n", k->name, __LINE__, #x); } } while (0)

static void *force(void *arg)   // the driver's side of rumble
{
	int n = (int)(intptr_t)arg, last = -1;
	struct ff_effect fx[16] = { 0 };
	struct input_event e;
	for (;;) {
		struct pollfd p = { fd[n], POLLIN, 0 };
		poll(&p, 1, -1);
		if (read(fd[n], &e, sizeof e) != sizeof e) { if (errno == EAGAIN) continue; return NULL; }
		if (e.type == EV_UINPUT && e.code == UI_FF_UPLOAD) {
			struct uinput_ff_upload u = { .request_id = (__u32)e.value };
			ioctl(fd[n], UI_BEGIN_FF_UPLOAD, &u);
			fx[u.effect.id & 15] = u.effect;
			if ((u.effect.id & 15) == last) { strong[n] = u.effect.u.rumble.strong_magnitude; weak[n] = u.effect.u.rumble.weak_magnitude; }
			u.retval = 0;
			ioctl(fd[n], UI_END_FF_UPLOAD, &u);
		} else if (e.type == EV_UINPUT && e.code == UI_FF_ERASE) {
			struct uinput_ff_erase u = { .request_id = (__u32)e.value };
			ioctl(fd[n], UI_BEGIN_FF_ERASE, &u);
			u.retval = 0;
			ioctl(fd[n], UI_END_FF_ERASE, &u);
		} else if (e.type == EV_FF && e.code < 16) {
			last = e.code;
			playing[n] = e.value;
			strong[n] = fx[last].u.rumble.strong_magnitude;
			weak[n] = fx[last].u.rumble.weak_magnitude;
		}
	}
}

static void emit(int n, int type, int code, int value)
{
	struct input_event e[2] = { { .type = (__u16)type, .code = (__u16)code, .value = value }, { .type = EV_SYN, .code = SYN_REPORT } };
	if (write(fd[n], e, sizeof e) != sizeof e) perror("uinput");
}

static void axis(int n, int code, int min, int max)
{
	struct uinput_abs_setup a = { .code = (__u16)code, .absinfo = { .minimum = min, .maximum = max, .value = min < 0 ? 0 : code == ABS_Z || code == ABS_RZ ? 0 : (max + 1) / 2 } };
	ioctl(fd[n], UI_SET_ABSBIT, code);
	ioctl(fd[n], UI_ABS_SETUP, &a);
}

static bool plug(int n)
{
	const Kind *k = &kind[n];
	fd[n] = open("/dev/uinput", O_RDWR | O_NONBLOCK);
	if (fd[n] < 0) { perror("/dev/uinput"); return false; }
	ioctl(fd[n], UI_SET_EVBIT, EV_KEY);
	ioctl(fd[n], UI_SET_EVBIT, EV_ABS);
	ioctl(fd[n], UI_SET_EVBIT, EV_FF);
	ioctl(fd[n], UI_SET_FFBIT, FF_RUMBLE);
	for (int i = 0; i < 10; i++) ioctl(fd[n], UI_SET_KEYBIT, k->b[i].code);
	ioctl(fd[n], UI_SET_KEYBIT, BTN_MODE);
	if (n) { ioctl(fd[n], UI_SET_KEYBIT, BTN_TL2); ioctl(fd[n], UI_SET_KEYBIT, BTN_TR2); }
	if (!k->trigger_max) ioctl(fd[n], UI_SET_KEYBIT, 0x135);   // BTN_Z: capture
	axis(n, ABS_X, k->stick_min, k->stick_max); axis(n, ABS_Y, k->stick_min, k->stick_max);
	axis(n, ABS_RX, k->stick_min, k->stick_max); axis(n, ABS_RY, k->stick_min, k->stick_max);
	if (k->trigger_max) { axis(n, ABS_Z, 0, k->trigger_max); axis(n, ABS_RZ, 0, k->trigger_max); }
	axis(n, ABS_HAT0X, -1, 1); axis(n, ABS_HAT0Y, -1, 1);
	struct uinput_setup s = { .id = { BUS_USB, (__u16)k->vendor, (__u16)k->product, (__u16)k->version }, .ff_effects_max = 16 };
	snprintf(s.name, sizeof s.name, "%s", k->name);
	if (ioctl(fd[n], UI_DEV_SETUP, &s) || ioctl(fd[n], UI_DEV_CREATE)) { perror("uinput"); return false; }
	pthread_t t;
	pthread_create(&t, NULL, force, (void *)(intptr_t)n);
	pthread_detach(t);
	return true;
}

static PadState poll_pad(void)
{
	SDL_Event e;
	while (SDL_PollEvent(&e)) input_event(&e);
	return input_pad();
}

static PadState settle(void) { SDL_Delay(12); return poll_pad(); }

static bool wait_pads(int want)
{
	for (int i = 0; i < 300; i++) {
		int n = 0;
		SDL_free(SDL_GetGamepads(&n));
		poll_pad();
		if (n == want) return true;
		SDL_Delay(10);
	}
	return false;
}

int main(void)
{
	static bool keys[SDL_SCANCODE_COUNT];
	input_keys = keys;
	SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
	if (!SDL_Init(SDL_INIT_GAMEPAD)) { printf("SDL: %s\n", SDL_GetError()); return 1; }
	int had = 0;
	SDL_free(SDL_GetGamepads(&had));
	for (int n = 0; n < KINDS; n++) {   // each plugged in while the program runs
		const Kind *k = &kind[n];
		if (!plug(n)) return 1;
		OK(wait_pads(had + n + 1));
		SDL_Delay(100);
		OK(!settle().buttons);
		for (int i = 0; i < 10; i++) {
			emit(n, EV_KEY, k->b[i].code, 1);
			uint32_t got = settle().buttons;
			if (got != k->b[i].want) printf("%s: button %#x gave %#x\n", k->name, k->b[i].code, got);
			OK(got == k->b[i].want);
			emit(n, EV_KEY, k->b[i].code, 0);
			OK(!settle().buttons);
		}
		static const struct { int axis, v; uint32_t want; } hat[4] = { { ABS_HAT0Y, -1, 1 }, { ABS_HAT0Y, 1, 2 }, { ABS_HAT0X, -1, 4 }, { ABS_HAT0X, 1, 8 } };
		for (int i = 0; i < 4; i++) { emit(n, EV_ABS, hat[i].axis, hat[i].v); OK(settle().buttons == hat[i].want); emit(n, EV_ABS, hat[i].axis, 0); settle(); }
		const int mid = k->stick_min < 0 ? 0 : 128;
		static const int code[4] = { ABS_X, ABS_Y, ABS_RX, ABS_RY };
		for (int a = 0; a < 4; a++)
			for (int end = 0; end < 2; end++) {
				emit(n, EV_ABS, code[a], end ? k->stick_max : k->stick_min);
				PadState p = settle();
				const float got[4] = { p.left.X, p.left.Y, p.right.X, p.right.Y };
				for (int i = 0; i < 4; i++) OK(i == a ? fabsf(got[i] - ((end != 0) != (a & 1) ? 1.0f : -1.0f)) < 0.01f : fabsf(got[i]) < 0.02f);
				emit(n, EV_ABS, code[a], mid);
				settle();
			}
		for (int side = 0; side < 2; side++) {
			int type = k->trigger_max ? EV_ABS : EV_KEY, c = k->trigger_max ? (side ? ABS_RZ : ABS_Z) : side ? BTN_TR2 : BTN_TL2;
			emit(n, type, c, k->trigger_max ? k->trigger_max : 1);
			PadState p = settle();
			OK((side ? p.rt : p.lt) > 0.99f && (side ? p.lt : p.rt) < 0.01f && p.buttons == (side ? 4194304u : 8388608u));
			emit(n, type, c, 0);
			OK(!settle().buttons);
		}
		input_rumble(1.0f, 0.5f);
		SDL_Delay(60); poll_pad();
		OK(playing[n] && strong[n] > 60000 && weak[n] > 30000 && weak[n] < 35000);
		input_rumble(0.0f, 0.0f);
		SDL_Delay(60); poll_pad();
		OK(!playing[n] || (!strong[n] && !weak[n]));
		printf("%s: every control checked\n", k->name);
	}
	// The one used last goes: player one's is gone, until another is used.
	const Kind *k = &kind[KINDS - 1];
	OK(poll_pad().connected);
	ioctl(fd[KINDS - 1], UI_DEV_DESTROY);
	OK(wait_pads(had + KINDS - 1));
	OK(!settle().connected);
	k = &kind[0];
	emit(0, EV_KEY, BTN_START, 1);
	{ PadState p = settle(); OK(p.connected && p.buttons == 16); }
	emit(0, EV_KEY, BTN_START, 0);
	settle();
	for (int n = 0; n < KINDS - 1; n++) ioctl(fd[n], UI_DEV_DESTROY);
	OK(wait_pads(had));
	printf("controllers through Linux: %d checks, %d wrong\n", checks, fails);
	fflush(stdout);
	_exit(fails != 0);
}
