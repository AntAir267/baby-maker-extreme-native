// babymaker-test: runs the C game headless on a scripted route and writes the reference's dump
// format (ref/RefMain.cs: state line per update, then the frame's events), for tests/lockstep.sh.
//   babymaker-test --game DIR [--route FILE] [--frames N] [--seed N] [--dump FILE] [--drawlog FILE]
//                  [--avatar male|female] [--save FILE]
// --drawlog writes "F <frame>" and the frame's draw lines (src/drawlog.h) and adds dl=<hash> to the
// dump's state lines, as the reference's --drawlog does.
// DIR is the package file or the unpacked folder (holding 584E07D1/).
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "assets.h"
#include "drawlog.h"
#include "game1.h"
#include "harness.h"

static void die(const char *a, const char *b)
{
	fprintf(stderr, "babymaker-test: %s%s\n", a, b ? b : "");
	exit(1);
}

// ------------------------------------------------------------------------------ platform
PadState plat_pad(int player) { return harness_pad(player); }
bool plat_pad_has_vibration(int player) { return harness_pad_has_vibration(player); }
void plat_set_vibration(int player, float l, float r) { harness_rumble(player, l, r); }
void plat_event(const char *fmt, ...) { va_list ap; va_start(ap, fmt); harness_event_v(fmt, ap); va_end(ap); }

// SpriteBatch: logged only (--drawlog); no renderer in test runs.
void plat_sb_draw(void *tex, const char *n, Vector2 p, const Rectangle *src, Color c, float rot, Vector2 o, Vector2 s, int fx, float d)
{
	(void)n;   // the page name; the log names the texture, as the reference does
	drawlog_sprite(plat_texture_name(tex), p, src, c, rot, o, s, fx, d);
}

void plat_sb_draw_string(fonts f, const char *str, Vector2 p, Color c, float rot, Vector2 o, Vector2 s, int fx, float d)
{
	drawlog_string(f, str, p, c, rot, o, s, fx, d);
}

void plat_sb_begin(void) { drawlog_begin(sr_batch_matrix()); }
void plat_sb_end(void) { drawlog_end(); }
void plat_sb_clear(Color c) { drawlog_clear(c); }
void plat_sb_avatar(const AvatarHandler *a) { drawlog_avatar(a); }
void plat_sfx_load(const char *n) { (void)n; }   // the events above are compared; nothing is heard
void plat_sfx_play(const char *n, float v, float p) { (void)n; (void)v; (void)p; }
void plat_song_play(const char *n) { (void)n; }
void plat_song_pause(bool p) { (void)p; }
void plat_song_stop(void) {}
static const char *save_file;   // --save; without it a run starts with no save and writes none
bool plat_load_options(OptionSet *o) { return save_file && save_read(save_file, o) == SAVE_OK; }
bool plat_save_options(const OptionSet *o) { return !save_file || save_write(save_file, o); }

int main(int argc, char **argv)
{
	const char *game = NULL, *route = NULL, *dump_path = NULL, *draws_path = NULL;
	int frames = 600, seed = 1;
	for (int i = 1; i < argc; i++) {
		if (!strcmp(argv[i], "--game") && i + 1 < argc) game = argv[++i];
		else if (!strcmp(argv[i], "--route") && i + 1 < argc) route = argv[++i];
		else if (!strcmp(argv[i], "--frames") && i + 1 < argc) frames = atoi(argv[++i]);
		else if (!strcmp(argv[i], "--seed") && i + 1 < argc) seed = atoi(argv[++i]);
		else if (!strcmp(argv[i], "--dump") && i + 1 < argc) dump_path = argv[++i];
		else if (!strcmp(argv[i], "--drawlog") && i + 1 < argc) draws_path = argv[++i];
		else if (!strcmp(argv[i], "--save") && i + 1 < argc) save_file = argv[++i];
		else if (!strcmp(argv[i], "--avatar") && i + 1 < argc) game_avatar_male = strcmp(argv[++i], "female") != 0;
		else die("unknown argument ", argv[i]);
	}
	if (!game) die("usage: babymaker-test --game DIR [--route FILE] [--frames N] [--seed N] [--dump FILE]", NULL);
	char err[256];
	if (!assets_open(game, err, sizeof err)) die("can't open the game: ", err);
	size_t exe_size;
	uint8_t *exe = assets_read("584E07D1/BabyMaker.exe", &exe_size);
	if (!exe) die("no 584E07D1/BabyMaker.exe in ", game);
	if (!props_load_tables(exe, exe_size, err, sizeof err)) die("prop tables: ", err);
	free(exe);
	if (route) harness_load_route(route);
	harness_open(dump_path, draws_path);

	game_init(seed, true);
	for (int frame = 0; frame < frames; frame++) {
		harness_frame(frame);
		game_update(16);
		mp_tick();
		if (frame + 1 == frames) break;
		if (game_exit_called()) break;   // [guess] FNA's Game.Exit ends the run before this frame draws
		harness_before_draw(frame);
		game_draw(16);
		harness_after_draw(frame);
	}
	harness_close();
	return 0;
}
