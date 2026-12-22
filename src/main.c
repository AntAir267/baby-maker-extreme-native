// babymaker: Baby Maker Extreme, native (Linux, Vulkan).
//   babymaker [--game PATH] [--windowed|--fullscreen] [--novsync]
//   babymaker --test [--game PATH] [--route FILE] [--frames N] [--seed N] [--shot FRAME FILE]...
//             [--dump FILE] [--drawlog FILE] [--avatar male|female] [--avatar-file FILE] [--hide-avatar] [--window] [--wav FILE] [--save FILE]
// PATH is the player's copy: the Xbox package file (LIVE) or a folder with its unpacked files.
// Without --game it looks in $BABYMAKER_GAME, then ~/.local/share/babymaker-native/game, then
// .../package/<the package file>.
// --test runs a scripted route (tests/routes/) through the real renderer, headless unless --window,
// with the same dump and draw log as babymaker-test, and screenshots for tests/pixels.sh. Test runs are
// silent; --wav writes what would be heard (48 kHz stereo float, 800 samples an update).
// The save file is ~/.local/share/babymaker-native/save/SaveData.sav; test runs use --save FILE or none.
// The avatar in Avatar mode is the player's own (--avatar-file FILE, else ~/.local/share/babymaker-native/
// avatar.glb, a 360sona export) or our stand-in; --avatar sets its body type, --hide-avatar leaves it out.
// Not here yet: the options menu.
#include <SDL3/SDL.h>
#include <dirent.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#include "antavatar/antavatar.h"
#include "assets.h"
#include "drawlog.h"
#include "game1.h"
#include "harness.h"
#include "input.h"
#include "out.h"
#include "vk.h"

static bool test;
static SDL_Window *win;
static struct { bool fullscreen, vsync; } cfg = { false, true };

static void die(const char *fmt, ...)
{
	char msg[512];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(msg, sizeof msg, fmt, ap);
	va_end(ap);
	fprintf(stderr, "babymaker: %s\n", msg);
	if (!test) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Baby Maker Extreme", msg, NULL);
	exit(1);
}

// ------------------------------------------------------------- platform: the harness or the real thing
PadState plat_pad(int player) { return test ? harness_pad(player) : player == 0 ? input_pad() : (PadState){ 0 }; }
bool plat_pad_has_vibration(int player) { return test ? harness_pad_has_vibration(player) : player == 0 && input_has_vibration(); }
void plat_set_vibration(int player, float l, float r)
{
	if (test) harness_rumble(player, l, r);
	else if (player == 0) input_rumble(l, r);
}
void plat_event(const char *fmt, ...)
{
	if (!test) return;
	va_list ap;
	va_start(ap, fmt);
	harness_event_v(fmt, ap);
	va_end(ap);
}

void plat_sb_draw(void *tex, const char *n, Vector2 p, const Rectangle *src, Color c, float rot, Vector2 o, Vector2 s, int fx, float d)
{
	(void)n;
	drawlog_sprite(plat_texture_name(tex), p, src, c, rot, o, s, fx, d);
	vk_sprite(tex, p, src, c, rot, o, s, fx);
}

void plat_sb_draw_string(fonts f, const char *str, Vector2 p, Color c, float rot, Vector2 o, Vector2 s, int fx, float d)
{
	drawlog_string(f, str, p, c, rot, o, s, fx, d);
	vk_text(assets_font(f), str, p, c, rot, o, s, fx);
}

void plat_sb_begin(void) { drawlog_begin(sr_batch_matrix()); vk_begin(sr_batch_matrix()); }
void plat_sb_end(void) { drawlog_end(); vk_end(); }
void plat_sb_clear(Color c) { drawlog_clear(c); vk_clear(c); }
void plat_sb_avatar(const AvatarHandler *a) { drawlog_avatar(a); vk_avatar(a); }

// ---------------------------------------------------------------------------------- the user's folder
static const char *home(void) { const char *h = getenv("HOME"); return h ? h : "."; }

static void data_path(char *out, size_t n, const char *rest)
{
	const char *x = getenv("XDG_DATA_HOME");
	if (x && *x) snprintf(out, n, "%s/babymaker-native%s", x, rest);
	else snprintf(out, n, "%s/.local/share/babymaker-native%s", home(), rest);
}

// -------------------------------------------------------------------------------------- the save file
static const char *save_file;   // --save; NULL in a test run: no save

static const char *save_path(void)
{
	static char path[1024];
	if (save_file || test) return save_file;
	data_path(path, sizeof path, "/save");
	if (!SDL_CreateDirectory(path)) SDL_Log("save folder %s: %s", path, SDL_GetError());
	data_path(path, sizeof path, "/save/SaveData.sav");
	return path;
}

bool plat_load_options(OptionSet *o)
{
	const char *p = save_path();
	SaveResult r = p ? save_read(p, o) : SAVE_NONE;
	if (r == SAVE_DAMAGED) {   // the next save would replace it: keep what was there
		char keep[1100];
		snprintf(keep, sizeof keep, "%s.damaged", p);
		SDL_Log("the save file can't be read; starting afresh, the old one is kept as %s", keep);
		if (rename(p, keep)) SDL_Log("...but it couldn't be renamed");
	}
	return r == SAVE_OK;
}

bool plat_save_options(const OptionSet *o)
{
	const char *p = save_path();
	if (!p) return true;
	bool ok = save_write(p, o);
	if (!ok) SDL_Log("can't save to %s: %s", p, strerror(errno));
	return ok;
}

// ------------------------------------------------------------------------------- finding the game
static const char *find_game(const char *arg)
{
	static char path[1024];
	if (arg) return arg;
	const char *env = getenv("BABYMAKER_GAME");
	if (env && *env) return env;
	struct stat st;
	data_path(path, sizeof path, "/game");
	if (!stat(path, &st)) return path;
	data_path(path, sizeof path, "/package");
	DIR *d = opendir(path);
	if (d) {
		struct dirent *e;
		while ((e = readdir(d)))
			if (e->d_name[0] != '.') {
				size_t l = strlen(path);
				snprintf(path + l, sizeof path - l, "/%s", e->d_name);
				closedir(d);
				return path;
			}
		closedir(d);
	}
	return NULL;
}

// ---------------------------------------------------------------------------------------- the avatar
static ab_avatar *load_avatar(const char *file)   // --avatar-file; the user's folder is not looked at in test runs
{
	static char path[1024];
	struct stat st;
	if (!file && !test) {
		data_path(path, sizeof path, "/avatar.glb");
		if (!stat(path, &st)) file = path;
	}
	if (file) {
		const char *why = "";
		ab_avatar *a = ab_avatar_create_from_glb(file, NULL, &why);
		if (a && ab_avatar_height(a) > 0.01f) { SDL_Log("avatar: %s", file); game_avatar_height = ab_avatar_height(a); return a; }
		if (a) { ab_avatar_destroy(a); why = "it has no height"; }
		char msg[1400];
		snprintf(msg, sizeof msg, "Your avatar can't be used: %s.\n%s\n\nThe stand-in figure will take its place.", why, file);
		SDL_Log("%s", msg);
		if (!test) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, "Baby Maker Extreme", msg, win);
	}
	return ab_avatar_create_standin(&(ab_avatar_desc){ game_avatar_male ? AB_BODY_MALE : AB_BODY_FEMALE, game_avatar_height });
}

// ------------------------------------------------------------------ RGBA -> PNG (stored deflate)
static uint32_t crc32b(uint32_t c, const uint8_t *d, size_t n)
{
	static uint32_t t[256];
	if (!t[1]) for (uint32_t i = 0; i < 256; i++) { uint32_t x = i; for (int k = 0; k < 8; k++) x = x & 1 ? 0xEDB88320u ^ (x >> 1) : x >> 1; t[i] = x; }
	c ^= 0xFFFFFFFFu;
	while (n--) c = t[(c ^ *d++) & 0xFF] ^ (c >> 8);
	return c ^ 0xFFFFFFFFu;
}

static void put32(FILE *f, uint32_t v) { uint8_t b[4] = { (uint8_t)(v >> 24), (uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v }; fwrite(b, 1, 4, f); }

static void png_chunk(FILE *f, const char *type, const uint8_t *d, uint32_t n)
{
	put32(f, n);
	fwrite(type, 1, 4, f);
	if (n) fwrite(d, 1, n, f);
	put32(f, crc32b(crc32b(0, (const uint8_t *)type, 4), d, n));
}

static void write_png(const char *path, const uint8_t *rgba, int w, int h)
{
	size_t raw_n = (size_t)h * (1 + (size_t)w * 4), nb = (raw_n + 65534) / 65535;
	uint8_t *z = malloc(2 + raw_n + nb * 5 + 4), *p = z;
	*p++ = 0x78; *p++ = 0x01;
	uint32_t a = 1, b = 0;
	size_t done = 0;
	uint8_t *raw = malloc(raw_n);
	for (int y = 0; y < h; y++) { raw[(size_t)y * (1 + w * 4)] = 0; memcpy(raw + (size_t)y * (1 + w * 4) + 1, rgba + (size_t)y * w * 4, (size_t)w * 4); }
	for (size_t i = 0; i < raw_n; i++) { a = (a + raw[i]) % 65521; b = (b + a) % 65521; }
	while (done < raw_n) {
		size_t n = raw_n - done < 65535 ? raw_n - done : 65535;
		*p++ = done + n == raw_n;
		*p++ = (uint8_t)n; *p++ = (uint8_t)(n >> 8); *p++ = (uint8_t)~n; *p++ = (uint8_t)(~n >> 8);
		memcpy(p, raw + done, n);
		p += n;
		done += n;
	}
	p[0] = (uint8_t)(b >> 8); p[1] = (uint8_t)b; p[2] = (uint8_t)(a >> 8); p[3] = (uint8_t)a;
	p += 4;
	FILE *f = fopen(path, "wb");
	if (f) {
		fwrite("\x89PNG\r\n\x1a\n", 1, 8, f);
		uint8_t ih[13] = { (uint8_t)(w >> 24), (uint8_t)(w >> 16), (uint8_t)(w >> 8), (uint8_t)w, (uint8_t)(h >> 24), (uint8_t)(h >> 16),
			(uint8_t)(h >> 8), (uint8_t)h, 8, 6, 0, 0, 0 };
		png_chunk(f, "IHDR", ih, 13);
		png_chunk(f, "IDAT", z, (uint32_t)(p - z));
		png_chunk(f, "IEND", NULL, 0);
		fclose(f);
	}
	free(raw);
	free(z);
}

// ------------------------------------------------------------------------------------------ main
int main(int argc, char **argv)
{
	const char *game_arg = NULL, *route = NULL, *dump_path = NULL, *draws_path = NULL, *wav_path = NULL, *avatar_file = NULL;
	int frames = 0, seed = 1;
	bool window_test = false, hide_avatar = false;
	struct { int frame; const char *file; } shots[64];
	int nshots = 0;
	for (int i = 1; i < argc; i++) {
		const char *a = argv[i], *v = i + 1 < argc ? argv[i + 1] : NULL;
		if (!strcmp(a, "--test")) test = true;
		else if (!strcmp(a, "--game") && v) { game_arg = v; i++; }
		else if (!strcmp(a, "--windowed")) cfg.fullscreen = false;
		else if (!strcmp(a, "--fullscreen")) cfg.fullscreen = true;
		else if (!strcmp(a, "--novsync")) cfg.vsync = false;
		else if (!strcmp(a, "--window")) window_test = true;
		else if (!strcmp(a, "--route") && v) { route = v; i++; test = true; }
		else if (!strcmp(a, "--frames") && v) { frames = atoi(v); i++; }
		else if (!strcmp(a, "--seed") && v) { seed = atoi(v); i++; }
		else if (!strcmp(a, "--dump") && v) { dump_path = v; i++; test = true; }
		else if (!strcmp(a, "--drawlog") && v) { draws_path = v; i++; test = true; }
		else if (!strcmp(a, "--save") && v) { save_file = v; i++; }
		else if (!strcmp(a, "--wav") && v) { wav_path = v; i++; test = true; }
		else if (!strcmp(a, "--avatar") && v) { game_avatar_male = strcmp(v, "female") != 0; i++; }
		else if (!strcmp(a, "--avatar-file") && v) { avatar_file = v; i++; }
		else if (!strcmp(a, "--hide-avatar")) hide_avatar = true;
		else if (!strcmp(a, "--shot") && i + 2 < argc && nshots < 64) { shots[nshots].frame = atoi(argv[i + 1]); shots[nshots].file = argv[i + 2]; nshots++; i += 2; test = true; }
		else die("unknown argument %s", a);
	}
	if (test && !frames) frames = 600;
	const char *game = find_game(game_arg);
	if (!game) die("Can't find the game. Put your copy (the Xbox package file or its unpacked folder) in "
		"~/.local/share/babymaker-native, or start with --game PATH.");
	bool live = !test || window_test;
	SDL_SetHint(SDL_HINT_APP_ID, "babymaker-native");
	SDL_SetHint(SDL_HINT_APP_NAME, "Baby Maker Extreme");
	if (!SDL_Init(live ? SDL_INIT_VIDEO | SDL_INIT_GAMEPAD : SDL_INIT_EVENTS)) die("SDL: %s", SDL_GetError());
	if (!test) out_open_device();   // no device: the game plays on, silent
	else if (wav_path && !out_open_wav(wav_path)) die("can't write %s", wav_path);
	if (live) {
		SDL_WindowFlags flags = SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
		if (cfg.fullscreen) flags |= SDL_WINDOW_FULLSCREEN;
		win = SDL_CreateWindow("Baby Maker Extreme", VK_GAME_W, VK_GAME_H, flags);
		if (!win) die("can't open a window: %s", SDL_GetError());
		SDL_SetWindowMinimumSize(win, 320, 180);
	}
	char err[256] = "";
	if (vk_init(win, cfg.vsync, err, sizeof err)) die("graphics: %s", err);
	ab_avatar *avatar = hide_avatar ? NULL : load_avatar(avatar_file);
	// The game keeps AvatarRenderer's default light, whose values aren't documented; this one shines from
	// the upper left on the game's side of the figure (its camera looks along +Z).
	if (avatar) ab_avatar_set_light(avatar, (float[]){ 0.5f, 0.5f, 0.5f }, (float[]){ -0.4f, -0.6f, 0.7f }, (float[]){ 0.6f, 0.6f, 0.6f });
	if (vk_avatar_load(avatar)) die("graphics: no memory for the avatar");
	if (!assets_open(game, err, sizeof err)) die("%s: %s", game, err);
	size_t exe_size;
	uint8_t *exe = assets_read("584E07D1/BabyMaker.exe", &exe_size);
	if (!exe) die("%s doesn't hold the game's program (584E07D1/BabyMaker.exe)", game);
	if (!props_load_tables(exe, exe_size, err, sizeof err)) die("reading the game's program: %s", err);
	free(exe);
	if (test) {
		SDL_Log("babymaker: %s on %s", win ? "window" : "headless", vk_device_name());
		if (route) harness_load_route(route);
		harness_open(dump_path, draws_path);
	} else {
		// The Xbox seeded System.Random from the clock; any start-up value will do.
		seed = (int)((unsigned)time(NULL) ^ (unsigned)SDL_GetTicks());
	}

	game_init(seed, true);
	const Uint64 step = SDL_NS_PER_SECOND / 60;
	Uint64 next = SDL_GetTicksNS();
	uint8_t *shot = nshots ? malloc((size_t)VK_GAME_W * VK_GAME_H * 4) : NULL;
	bool quit = false;
	for (int f = 0; !quit; f++) {
		SDL_Event e;
		while (SDL_PollEvent(&e)) {
			if (e.type == SDL_EVENT_QUIT) quit = true;
			else if (e.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED) vk_window_resized();
			else if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat && win &&
				(e.key.key == SDLK_F11 || (e.key.key == SDLK_RETURN && (e.key.mod & SDL_KMOD_ALT)))) {
				cfg.fullscreen = !cfg.fullscreen;
				SDL_SetWindowFullscreen(win, cfg.fullscreen);
				continue;
			}
			input_event(&e);
		}
		if (test) harness_frame(f);
		game_update(16);   // XNA's fixed step: ElapsedGameTime.Milliseconds of 1/60 s
		mp_tick();
		out_update(snd_master_volume, mp_volume());
		if (test && f + 1 == frames) break;
		if (game_exit_called()) break;
		if (test) harness_before_draw(f);
		game_draw(16);
		vk_frame_end();
		if (test) harness_after_draw(f);
		for (int i = 0; i < nshots; i++)
			if (shots[i].frame == f && !vk_read_frame(shot)) write_png(shots[i].file, shot, VK_GAME_W, VK_GAME_H);
		if (test && !window_test) continue;
		// Fixed 60 updates a second, one frame each (XNA's fixed time step).
		next += step;
		Uint64 now = SDL_GetTicksNS();
		if (next > now) SDL_DelayPrecise(next - now);
		else if (now - next > step * 10) next = now;   // fell far behind (a stall): don't race to catch up
	}
	if (test) harness_close();
	else game_save_on_quit();
	free(shot);
	out_close();
	vk_shutdown();
	ab_avatar_destroy(avatar);
	SDL_Quit();
	return 0;
}
