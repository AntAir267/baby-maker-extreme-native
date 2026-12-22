// The test harness (harness.h): scripted routes in, the reference's dump format out. Shared by
// babymaker-test (headless, src/testmain.c) and babymaker --test (the real renderer, src/main.c).
#include "harness.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "drawlog.h"
#include "game1.h"

// ------------------------------------------------------------------------------------ route
typedef struct { int frame; PadState pad; } Step;
static Step *steps;
static int nsteps;
typedef struct { int frame; bool connected; } Plug;
static Plug plugs[64];
static int nplugs;
static int frame;
static bool started;
static FILE *dump, *draws;
static char *line;
static size_t line_size;

static void die(const char *a, const char *b)
{
	fprintf(stderr, "harness: %s%s\n", a, b ? b : "");
	exit(1);
}

void harness_load_route(const char *path)
{
	FILE *f = fopen(path, "r");
	if (!f) die("can't open route ", path);
	char line[512];
	while (fgets(line, sizeof line, f)) {
		char *hash = strchr(line, '#');
		if (hash) *hash = 0;
		char *w[32];
		int n = 0;
		for (char *t = strtok(line, " \t\r\n"); t && n < 32; t = strtok(NULL, " \t\r\n")) w[n++] = t;
		if (!n) continue;
		if (!strcmp(w[0], "unplug") || !strcmp(w[0], "plug")) {
			if (n < 2 || nplugs == 64) die("bad plug line", NULL);
			plugs[nplugs++] = (Plug){ atoi(w[1]), w[0][0] == 'p' };
			continue;
		}
		PadState p = { .connected = true };
		for (int i = 1; i < n; i++) {
			char *t = w[i];
			if (!strcmp(t, "-")) continue;
			char *eq = strchr(t, '=');
			if (eq) {
				float v = strtof(eq + 1, NULL);
				*eq = 0;
				if (!strcmp(t, "LX")) p.left.X = v;
				else if (!strcmp(t, "LY")) p.left.Y = v;
				else if (!strcmp(t, "RX")) p.right.X = v;
				else if (!strcmp(t, "RY")) p.right.Y = v;
				else if (!strcmp(t, "LT")) p.lt = v;
				else if (!strcmp(t, "RT")) p.rt = v;
				else die("route: unknown axis ", t);
				continue;
			}
			static const struct { const char *n; uint32_t b; } names[] = {
				{ "A", BTN_A }, { "B", BTN_B }, { "X", BTN_X }, { "Y", BTN_Y }, { "Start", BTN_START }, { "Back", BTN_BACK },
				{ "LB", BTN_LB }, { "RB", BTN_RB }, { "LS", BTN_LEFT_STICK }, { "RS", BTN_RIGHT_STICK },
				{ "Up", BTN_DPAD_UP }, { "Down", BTN_DPAD_DOWN }, { "Left", BTN_DPAD_LEFT }, { "Right", BTN_DPAD_RIGHT },
			};
			size_t k;
			for (k = 0; k < sizeof names / sizeof *names; k++)
				if (!strcmp(t, names[k].n)) { p.buttons |= names[k].b; break; }
			if (k == sizeof names / sizeof *names) die("route: unknown button ", t);
		}
		// FNA's GamePadState(sticks, triggers, buttons): triggers past 30/255 also set the trigger buttons.
		if (p.lt > 30.0f / 255.0f) p.buttons |= BTN_LT;
		if (p.rt > 30.0f / 255.0f) p.buttons |= BTN_RT;
		steps = realloc(steps, sizeof *steps * (size_t)(nsteps + 1));
		if (!steps) abort();
		steps[nsteps++] = (Step){ atoi(w[0]), p };
	}
	fclose(f);
	// stable sort by frame (routes are written in order anyway)
	for (int i = 1; i < nsteps; i++)
		for (int j = i; j > 0 && steps[j - 1].frame > steps[j].frame; j--) { Step t = steps[j]; steps[j] = steps[j - 1]; steps[j - 1] = t; }
}

static PadState pad_for(int f)
{
	PadState s = { .connected = true };   // new GamePadState(zero sticks, 0, 0, no buttons)
	for (int i = 0; i < nsteps && steps[i].frame <= f; i++) s = steps[i].pad;
	bool c = true;
	for (int i = 0; i < nplugs; i++) if (plugs[i].frame <= f) c = plugs[i].connected;
	if (!c) memset(&s, 0, sizeof s);
	return s;
}

PadState harness_pad(int player)
{
	PadState none = { 0 };
	if (player != 0 || !started) return none;   // before the first update: default(GamePadState)
	return pad_for(frame);
}

bool harness_pad_has_vibration(int player) { return player == 0 && pad_for(frame).connected; }

static char events[8192];
static size_t events_len;

static void event_add(const char *e)
{
	size_t n = strlen(e);
	if (events_len + n + 4 >= sizeof events) return;
	if (events_len) { memcpy(events + events_len, " | ", 3); events_len += 3; }
	memcpy(events + events_len, e, n + 1);
	events_len += n;
}

void harness_event_v(const char *fmt, va_list ap)
{
	char buf[512];
	vsnprintf(buf, sizeof buf, fmt, ap);
	event_add(buf);
}

static uint32_t fbits(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }

void harness_rumble(int player, float l, float r)
{
	if (l != 0.0f || r != 0.0f) {
		char buf[64];
		snprintf(buf, sizeof buf, "rumble %d %08x %08x", player, fbits(l), fbits(r));
		event_add(buf);
	}
}

// ------------------------------------------------------------------------------ the dump
static void put_f(FILE *f, float v) { fprintf(f, "%08x", fbits(v)); }
static void put_v(FILE *f, Vector2 v) { put_f(f, v.X); fputc(',', f); put_f(f, v.Y); }

static void state_line(FILE *f, int n)
{
	char music[256];
	mp_state_text(music, sizeof music);
	fprintf(f, "%d screens=[", n);
	for (int i = 0; i < game_screen_count(); i++) fprintf(f, "%s%s", i ? "," : "", game_screen(i)->name);
	fprintf(f, "] music=%s rand=%ld", music, rl_rand_calls);
	GameScreen *g = (GameScreen *)game_screen(0);
	Player *b = g->m_scene.m_baby;
	fprintf(f, " m_state=%d m_iStartTimer=%d startSim=%d m_fTimePassed=", g->m_state, g->m_iStartTimer, g->startSim);
	put_f(f, g->m_Contractions.m_fTimePassed);
	fprintf(f, " m_iDir=%d m_fPow=", g->m_Contractions.m_iDir);
	put_f(f, g->m_Pushes.m_fPow);
	fprintf(f, " m_fTime=");
	put_f(f, g->m_Pushes.m_fTime);
	fprintf(f, " m_iPushPrequel=%d m_sex=\"%s\" m_bAvatar=%d m_bBabyLaunched=%d m_bBabyStopped=%d m_bCanLeap=%d m_bCanDive=%d"
		" m_iLeapTimer=%d m_iDiveTimer=%d m_iLastScore=%d DistanceTravelled=%d Position=",
		g->m_Pushes.m_iPushPrequel, b->m_sex, b->m_bAvatar, b->m_bBabyLaunched, b->m_bBabyStopped, b->m_bCanLeap, b->m_bCanDive,
		b->m_iLeapTimer, b->m_iDiveTimer, b->m_iLastScore, player_distance(b));
	put_v(f, pr_position(b->m_objs[0]));
	fprintf(f, " LinearVelocity=");
	put_v(f, pr_velocity(b->m_objs[0]));
	fprintf(f, " m_iRoomsCreated=%d m_lastRoomType=%d m_iTimePlayed=%d\n", g->m_scene.m_roomManager.m_iRoomsCreated,
		g->m_scene.m_roomManager.m_lastRoomType, game1_time_played());
}

void harness_open(const char *dump_path, const char *draws_path)
{
	dump = dump_path ? fopen(dump_path, "w") : NULL;
	if (dump_path && !dump) die("can't write ", dump_path);
	draws = draws_path ? fopen(draws_path, "w") : NULL;
	if (draws_path && !draws) die("can't write ", draws_path);
	drawlog_on(draws != NULL);
}

void harness_frame(int f) { frame = f; started = true; }

void harness_before_draw(int f)
{
	// The state after the update, written once the frame is drawn (with the draw log's hash).
	FILE *ls = open_memstream(&line, &line_size);
	state_line(ls, f);
	fclose(ls);
	drawlog_frame_reset();
}

void harness_after_draw(int f)
{
	if (draws) fprintf(draws, "F %d\n%s", f, drawlog_frame_lines());
	if (dump) {
		size_t n = strlen(line);
		if (n && line[n - 1] == '\n') line[--n] = 0;
		if (draws) fprintf(dump, "%s dl=%016llx\n", line, (unsigned long long)drawlog_frame_hash());
		else fprintf(dump, "%s\n", line);
	}
	if (dump && events_len) fprintf(dump, "%d events: %s\n", f, events);
	events_len = 0;
	events[0] = 0;
}

void harness_close(void)
{
	if (dump) fclose(dump);
	if (draws) fclose(draws);
	free(line);
	dump = draws = NULL;
}
