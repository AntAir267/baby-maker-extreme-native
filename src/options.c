// See options.h. Looks and works like the game's pause menu (PauseScreen): its board, fonts, spacing and
// the selected row's red shake. Drawn straight to the renderer, so none of it is in the draw log.
#include "options.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "assets.h"
#include "game1.h"
#include "vk.h"

static const OptionsHost *H;
static struct {
	bool open;
	int row;
	uint32_t prev, hide;       // buttons held last update; buttons the game mustn't see yet
	bool hide_sticks;
	int dir, wait;             // a held direction and the updates until it repeats
	const char *note;
	uint32_t shake;
} O;

void options_init(const OptionsHost *h) { H = h; }
bool options_open(void) { return O.open; }

static void change(int row)
{
	bool *v[OPT_ROWS] = { &H->s->fullscreen, &H->s->vsync, &H->s->rumble, &H->s->own_avatar, &H->s->female };
	*v[row] = row == OPT_AVATAR ? !*H->own_loaded : !*v[row];   // the row shows the avatar in use, not the wish
	O.note = H->changed(row);
}

static int direction(const PadState *p)   // 1 up, 2 down, 3 left, 4 right; the game's own stick threshold
{
	if ((p->buttons & BTN_DPAD_UP) || p->left.Y > 0.25f) return 1;
	if ((p->buttons & BTN_DPAD_DOWN) || p->left.Y < -0.25f) return 2;
	if ((p->buttons & BTN_DPAD_LEFT) || p->left.X < -0.25f) return 3;
	if ((p->buttons & BTN_DPAD_RIGHT) || p->left.X > 0.25f) return 4;
	return 0;
}

static bool centred(const PadState *p)   // or drifting less than the game notices
{
	return fabsf(p->left.X) < 0.25f && fabsf(p->left.Y) < 0.25f && !(p->buttons & (BTN_LT | BTN_RT));
}

PadState options_update(PadState p, bool *waits)
{
	uint32_t pressed = p.buttons & ~O.prev;
	int dir = direction(&p);
	O.prev = p.buttons;
	*waits = true;
	if (!O.open) {
		if (!(pressed & BTN_Y) || !game_options_ready()) {
			*waits = false;
			O.hide &= p.buttons;
			O.hide_sticks = O.hide_sticks && !centred(&p);
			p.buttons &= ~O.hide;
			if (O.hide_sticks) { p.left = p.right = vec2(0.0f, 0.0f); p.lt = p.rt = 0.0f; p.buttons &= ~(uint32_t)(BTN_LT | BTN_RT); }
			return p;
		}
		O.open = true;
		O.row = 0;
		O.note = NULL;
		O.dir = dir;
		O.wait = 42;
		vk_snapshot();
		H->opened(true);
		return p;
	}
	// A held direction repeats as in the game's menus: after 0.7 s, then every 0.2 s.
	bool step = dir && dir != O.dir;
	if (step) O.wait = 42;
	else if (dir && --O.wait <= 0) { step = true; O.wait = 12; }
	O.dir = dir;
	if (pressed & (BTN_B | BTN_BACK | BTN_START | BTN_Y)) {
		O.open = false;
		O.hide = p.buttons;
		O.hide_sticks = true;
		H->opened(false);
	} else if (pressed & BTN_A) change(O.row);
	else if (step && dir <= 2) { O.row = (O.row + (dir == 1 ? OPT_ROWS - 1 : 1)) % OPT_ROWS; O.note = NULL; }
	else if (step) change(O.row);
	return p;
}

// ------------------------------------------------------------------------------------------- drawing
static float width(fonts f, const char *s) { return plat_measure_string(f, s).X; }

static void text(fonts f, const char *s, float x, float y, float scale, Color c)
{
	vk_text(assets_font(f), s, vec2(x, y), c, 0.0f, vec2(0.0f, 0.0f), vec2(scale, scale), 0);
}

static void sprite(const char *name, float x, float y, float scale)   // centred on x, y
{
	int w, h;
	void *t = plat_texture(name, &w, &h);
	vk_sprite(t, vec2(x, y), NULL, C_WHITE, 0.0f, vec2((float)w / 2.0f, (float)h / 2.0f), vec2(scale, scale), 0);
}

static void hint(float x, float y, const char *button, const char *what, Color c)   // x: the right end
{
	x -= width(BASE_FONT, what) * 0.8f;
	if (c.R) text(BASE_FONT, what, x + 2.0f, y + 2.0f, 0.8f, C_BLACK);
	text(BASE_FONT, what, x, y, 0.8f, c);
	sprite(button, x - 30.0f, y + 16.0f, 0.7f);
}

static float shake(void) { O.shake = O.shake * 1103515245u + 12345u; return (float)(O.shake >> 16 & 1023) / 1023.0f * 10.0f - 5.0f; }

void options_draw(void)
{
	static const float identity[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
	if (!O.open) {
		if (!game_options_ready()) return;
		vk_begin(identity);
		hint(1230.0f, 675.0f, "images/controllerButtons/Y", "Options", C_WHITE);
		vk_end();
		return;
	}
	const float cx = VK_GAME_W / 2.0f, cy = VK_GAME_H / 2.0f;
	const Settings *s = H->s;
	vk_clear(C_BLACK);
	vk_begin(identity);
	vk_draw_snapshot(rgba(110, 110, 110, 255));   // the game's last frame, darkened
	sprite("images/pausebg", cx, cy, 1.0f);
	text(BUTTON_FONT, "Options", cx - width(BUTTON_FONT, "Options") / 2.0f, cy - 260.0f, 1.0f, C_BLACK);
	char row[OPT_ROWS][48];
	snprintf(row[OPT_DISPLAY], sizeof *row, "Display: %s", s->fullscreen ? "Full Screen" : "Window");
	snprintf(row[OPT_VSYNC], sizeof *row, "VSync: %s", s->vsync ? "On" : "Off");
	snprintf(row[OPT_RUMBLE], sizeof *row, "Rumble: %s", s->rumble ? "On" : "Off");
	snprintf(row[OPT_AVATAR], sizeof *row, "Avatar: %s", *H->own_loaded ? "My Own" : "Stand-In");
	snprintf(row[OPT_BODY], sizeof *row, "Avatar Body: %s", s->female ? "Female" : "Male");
	for (int i = 0; i < OPT_ROWS; i++) {
		float x = cx - width(BASE_FONT, row[i]) / 2.0f, y = cy - 180.0f + 45.0f * (float)i;
		if (i == O.row) {
			float dx = shake(), dy = shake();
			text(BASE_FONT, row[i], x + dx, y + dy, 1.0f, rgba(255, 0, 0, 100));
		}
		text(BASE_FONT, row[i], x, y, 1.0f, i == O.row ? rgba(255, 0, 0, 255) : C_BLACK);
	}
	static const char *const about[OPT_ROWS] = { [OPT_AVATAR] = "The figure in Avatar Mode.",
		[OPT_BODY] = "Avatar Mode's baby is a boy or\na girl to match." };
	const char *note = O.note ? O.note : about[O.row];
	if (note) text(BASE_FONT, note, cx - width(BASE_FONT, note) * 0.35f, cy + 65.0f, 0.7f, rgba(60, 60, 60, 255));
	hint(cx - 40.0f, cy + 205.0f, "images/controllerButtons/A", "Change", C_BLACK);
	hint(cx + 180.0f, cy + 205.0f, "images/controllerButtons/B", "Back", C_BLACK);
	vk_end();
}
