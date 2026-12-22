// Screens/ScoreScreen.cs, PauseScreen.cs, CreditScreen.cs and GenericErrScreen.cs, one to one.
// Trial mode is off in the port (Game1.IsTrial is false), so PauseScreen has no "Purchase Game"
// entry and none of its trial-only particle code.
#include "game1.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void *scr_alloc(size_t n)
{
	void *p = calloc(1, n);
	if (!p) abort();
	return p;
}

static void scr_init(Screen *s, const char *name, bool up, bool dp, bool ip)   // Screen(bool, bool, bool): pushes itself
{
	s->name = name;
	s->m_bUpdateParentScreen = up;
	s->m_bDrawParentScreen = dp;
	s->m_bHandleInputParentScreen = ip;
	game_push_screen(s);
}

static void no_update(Screen *s, const TimeTracker *t) { (void)s; (void)t; }

// ------------------------------------------------------------------------- GenericErrScreen
typedef struct {
	Screen base;
	RenderSprite *m_bg, *m_bgbehind;
	char text[512];
	int index;
} GenericErrScreen;

static void err_draw(Screen *s, const TimeTracker *t)
{
	(void)t;
	GenericErrScreen *e = (GenericErrScreen *)s;
	e->m_bgbehind->dc.m_vPosition = sr_camera_position();
	spr_draw(e->m_bgbehind);
	e->m_bg->dc.m_vPosition = sr_camera_position();
	spr_draw(e->m_bg);
	sr_draw_string(BASE_FONT, e->text, vec2_sub(e->m_bg->dc.m_vPosition, vec2(e->m_bg->dc.m_vSurfaceScale.X / 2.0f - 50.0f, 70.0f)),
		C_BLACK, TEXT_DEPTH);
}

static void err_handle_input(Screen *s, const TimeTracker *t)
{
	(void)t;
	GenericErrScreen *e = (GenericErrScreen *)s;
	if (cm_pressed_activate(e->index) || cm_pressed_start(e->index)) game_pop_screen("");
}

void generic_err_screen_new(int controller_index, const char *str)
{
	GenericErrScreen *e = scr_alloc(sizeof *e);
	e->base.update = no_update;
	e->base.draw = err_draw;
	e->base.handle_input = err_handle_input;
	scr_init(&e->base, "GenericErrScreen", false, false, false);
	e->index = controller_index;
	e->m_bg = sm_get_sprite("images/pausebg", vec2_sub(vec2_div(sr_screen_dim(), 2.0f), vec2(0.0f, 100.0f)), 100.0f);
	spr_set_width_scale(e->m_bg, spr_width_scale(e->m_bg) * 1.3f);
	e->m_bgbehind = sm_get_sprite("images/whitesquare", vec2_div(sr_screen_dim(), 2.0f), 0.0f);
	e->m_bgbehind->dc.m_cTint = C_BLACK;
	e->m_bgbehind->dc.m_vSurfaceScale = vec2(1280.0f, 1280.0f);
	snprintf(e->text, sizeof e->text, "%s\n\nPress A to Continue", str);
}

// ------------------------------------------------------------------------------ CreditScreen
static const char *const credit_base[] = { "Design and Development", "Daniel Steger", "www.stegersaurus.com" };
static const char *const credit_music[] = { "Music", "Kevin MacLeod", "www.incompetech.com",
	"Licensed under Creative Commons \"Attribution 3.0\"", "creativecommons.org/licenses/by/3.0/" };
static const char *const credit_free_sound[] = {
	"Cover Photograph", "From Meagan Jean via flickr", "www.flickr.com/people/meaganjean/",
	"www.meaganjeanphotography.com", "Licensed under Creative Commons \"Attribution 2.0 Generic\"",
	"creativecommons.org/licenses/by/2.0/deed.en_CA", "", "", "Freesound.org SFX Samples",
	"Licensed under Creative Commons \"Sampling Plus 1.0\"", "creativecommons.org/licenses/sampling+/1.0/", "",
	"from Robinhood76 (userid: 321967)", "00767 baby laugh 2 (id: 65895)", "",
	"from bennstir (userid: 16052)", "Baby laugh1 (id: 81211)", "",
	"from pfly (userid: 33854)", "babybabblebit01 (id: 14264)", "",
	"from reinsamba (userid: 18799)", "baby_voice16 (id: 47375)", "baby_voice15 (id: 47374)",
	"baby_laugh2 (id: 47371)", "baby_laugh3 (id: 47372)", "baby_laugh1 (id: 47370)", "",
	"from Corsica_S (userid: 7037)", "baby_giggle (id: 65929)", "",
	"from Erdie (userid: 118241)", "Lena-laughes09 (id: 59460)", "Lena-laughes03 (id: 59459)", "",
	"from dobroide (userid: 8043)", "20090102.street.noise (id: 65929)", "",
	"from Halleck (userid: 6281)", "curtain_call-16 (id: 18666)", "",
	"from hanstimm (userid: 96)", "z1 (id: 7805)", "",
	"from pitx (userid: 40665)", "Grito 07 (id: 15921)", "",
	"from SpeedY (userid: 6479)", "Dist_Chr_Gmin_2strs_12th (id: 11790)", "Dist_Chr_Dmin_2strs_12th (id: 11782)",
	"Dist_Chr_D&G_strs_12th (id: 11780)", "Dist_Chr_B&E_strs_12th (id: 11770)",
	"Dist_Chr_Amj_2strs_12th_up (id: 11767)", "Dist_Chr_A_oct (id: 11925)", "Dist_Chr_A5th_up (id: 11923)",
	"Dist_PickSlideup (id: 11806)", "",
	"from sleep (userid: 838)", "GTRBND (id: 928)", "string_whip (id: 1408)", "",
};
#define NELEM(a) ((int)(sizeof(a) / sizeof((a)[0])))

typedef struct {
	Screen base;
	float m_fOffset, m_fFadeTimer;
	RenderSprite *m_bg;
	bool m_bExit;
	float m_fExitPos;
} CreditScreen;

static void credit_lines(CreditScreen *c, fonts f, const char *const *lines, int n, Color white, float *num, float step)
{
	for (int i = 0; i < n; i++) {
		Vector2 pos = vec2_add(sr_camera_position(), vec2((0.0f - sr_string_width(f, lines[i])) / 2.0f, 0.0f - c->m_fOffset + *num));
		sr_draw_string(f, lines[i], pos, white, c->m_bg->dc.m_fDepth + 1.0f);
		*num += step;
	}
}

static void credit_draw(Screen *s, const TimeTracker *t)
{
	(void)t;
	CreditScreen *c = (CreditScreen *)s;
	c->m_bg->dc.m_vPosition = sr_camera_position();
	spr_draw(c->m_bg);
	Color white = C_WHITE;
	white.A = conv_u1(255.0f * c->m_bg->dc.m_fAlpha);
	float num = 400.0f;
	credit_lines(c, ITEM_COUNT_FONT, credit_base, NELEM(credit_base), white, &num, 70.0f);
	num += 40.0f;
	credit_lines(c, CASH_COUNT_FONT, credit_music, NELEM(credit_music), white, &num, 40.0f);
	num += 40.0f;
	credit_lines(c, CASH_COUNT_FONT, credit_free_sound, NELEM(credit_free_sound), white, &num, 40.0f);
	c->m_fExitPos = num + 720.0f;
}

static void credit_update(Screen *s, const TimeTracker *t)
{
	CreditScreen *c = (CreditScreen *)s;
	c->m_fOffset += t->m_fFractionOfSec * 60.0f;
	if (c->m_fOffset > c->m_fExitPos && !c->m_bExit) {
		c->m_bExit = true;
		c->m_fFadeTimer = 1.0f;
	}
	if (c->m_bExit) c->m_fFadeTimer -= t->m_fFractionOfSec;
	else c->m_fFadeTimer += t->m_fFractionOfSec;
	spr_set_alpha(c->m_bg, fminf(fmaxf(c->m_fFadeTimer, 0.0f), 1.0f));
	if (c->m_fFadeTimer < 0.0f) game_pop_screen("");
}

static void credit_handle_input(Screen *s, const TimeTracker *t)
{
	(void)t;
	CreditScreen *c = (CreditScreen *)s;
	if (cm_pressed_back(cm_active_menu_index) || cm_pressed_button(cm_active_menu_index, BTN_B)) {
		c->m_bExit = true;
		c->m_fFadeTimer = 1.0f;
	}
}

static void credit_screen_new(void)
{
	CreditScreen *c = scr_alloc(sizeof *c);
	c->base.update = credit_update;
	c->base.draw = credit_draw;
	c->base.handle_input = credit_handle_input;
	scr_init(&c->base, "CreditScreen", false, true, false);
	c->m_bg = sm_get_sprite("images/whitesquare", vec2(0.0f, 0.0f), FADE_DEPTH);
	c->m_bg->dc.m_cTint = C_BLACK;
	c->m_bg->dc.m_vSurfaceScale = vec2(1280.0f, 1280.0f);
	c->m_fOffset = 0.0f;
	c->m_fFadeTimer = 0.0f;
	c->m_bExit = false;
	c->m_fExitPos = 5000.0f;
}

// ------------------------------------------------------------------------------ ScoreScreen
typedef struct {
	Screen base;
	int m_iEnterTimer;
	RenderSprite *m_spr;
	Vector2 m_vStartScale;
	int m_iParticleSpawnTime;
	char m_text[4][96];
	int ntext;
	RenderSprite *m_awards[16];
	char m_typeCounts[16][16];
	int nawards;
	struct TransitionHelper *m_trans;
	bool m_bReset;
	int m_iPage;
	RenderSprite *m_NextPageButton, *m_ShareButton, *m_RestartButton, *m_HighScoreButton, *m_dysfunc;
	char m_finalScoreString[48];
	const char *m_sex;
	int m_iScore, m_iDist;
	RenderSprite *m_sprTips;
	char m_tip[160];
	bool m_bHighScores;
	char m_scoreNums[20][16];
} ScoreScreen;

static int m_iNumRuns;

static const char *generate_tip(Player *p, int tip)
{
	if (p) tip = p->m_bBadBreathing ? 1 : (!p->m_bBadPushing ? conv_i4(rl_get_rand(0.0f, 9.0f)) : 0);
	switch (tip) {
	case 0: return "When pushing mash the B\nbutton as fast as possible\nto get a stronger launch.";
	case 1: return "Controlling your breathing by\nmatching the triggers gives\nyou more time to push.";
	case 2: return "Aim for glowing targets with\nyour dives to get a boost\nback into the air";
	case 3: return "If you use dives to reach\nglowing targets your bounce\nback can be higher.";
	case 4: return "Hitting non-glowing objects\n can slow you down or stop you\ncompletely.";
	case 5: return "Try to avoid hitting ceilings\n as they will also slow you down.";
	case 6: return "Boost gives you a small\nhorizontal and vertical boost.";
	case 7: return "Glowing objects give you a\nsmall horizontal boost in\nspeed.";
	case 8: return "Learn the room colors and\ntheir targets to better\npredict dangers.";
	}
	return "";
}

static void score_play_baby_sound(void)
{
	static const char *const names[11] = {
		"14264__pfly__babybabblebit01", "18275__Corsica_S__baby_giggle", "47370__reinsamba__baby_laugh1",
		"47371__reinsamba__baby_laugh2", "47372__reinsamba__baby_laugh3", "47374__reinsamba__baby_voice15",
		"47375__reinsamba__baby_voice16", "59459__Erdie__Lena_laughes03", "59460__Erdie__Lena_laughes09",
		"65895__Robinhood76", "81211__bennstir__Baby_laugh1",
	};
	int num = conv_i4(rl_get_rand(0.0f, 11.0f));
	char path[160];
	snprintf(path, sizeof path, "sounds/freesound/babies/%s", num >= 0 && num < 11 ? names[num] : "");
	snd_add_to_play(snd_get(path), 1.0f, 0.0f, 0);
}

static void score_spawn_particle(Vector2 lo, Vector2 hi)   // one of the four border particles
{
	AnimateParticle *pa = pm_get_particle();
	SpriteImage *img = gpi_get_particle();
	float x = rl_get_rand(lo.X, hi.X), y = rl_get_rand(lo.Y, hi.Y);
	Vector2 pos = vec2_add(sr_camera_position(), vec2(x, y));
	float depth = rl_get_rand(-2.0f, -1.0f);
	int life = conv_i4(rl_get_rand(700.0f, 2000.0f));
	float rot = rl_get_rand(0.0f, 3.14f);
	particle_init(pa, img, pos, depth, life, vec2(0.0f, 0.0f), true, C_BLACK, C_BLACK, 20.0f, 200.0f, false, vec2(0.0f, 0.0f), rot, 0.0f, vec2(0.0f, 0.0f));
}

static void score_update(Screen *s, const TimeTracker *t)
{
	ScoreScreen *sc = (ScoreScreen *)s;
	float dt = t->m_fFractionOfSec;
	sc->m_iEnterTimer += t->m_iElapsedMilli;
	th_update(sc->m_trans, t);
	if (sc->m_iEnterTimer > 500) sc->m_iEnterTimer = 500;
	sc->m_spr->dc.m_vSurfaceScale = vec2_mul(sc->m_vStartScale,
		(float)(sin((double)(1.65f * ((float)sc->m_iEnterTimer / 400.0f))) / sin(2.0624999701976776)));
	sc->m_iParticleSpawnTime += t->m_iElapsedMilli;
	while (sc->m_iParticleSpawnTime > 400) {
		sc->m_iParticleSpawnTime -= 400;
		score_spawn_particle(vec2(-350.0f, -320.0f), vec2(350.0f, -260.0f));
		score_spawn_particle(vec2(-350.0f, 260.0f), vec2(350.0f, 320.0f));
		score_spawn_particle(vec2(-320.0f, -350.0f), vec2(-260.0f, 350.0f));
		score_spawn_particle(vec2(260.0f, -350.0f), vec2(320.0f, 350.0f));
	}
	if (th_is_in(sc->m_trans)) {
		game_pop_screen("Restart");
		game_save_global_options();
	}
	for (int i = 0; i < sc->nawards; i++) {
		RenderSprite *a = sc->m_awards[i];
		if (sc->m_iPage != i / 4 || sc->m_bHighScores) spr_set_alpha(a, a->dc.m_fAlpha - dt / 0.2f);
		else spr_set_alpha(a, a->dc.m_fAlpha + dt / 0.2f);
		if (a->dc.m_fAlpha > 1.0f) spr_set_alpha(a, 1.0f);
		else if (a->dc.m_fAlpha < 0.0f) spr_set_alpha(a, 0.0f);
	}
	if (sc->nawards == 0) {
		RenderSprite *d = sc->m_dysfunc;
		if (sc->m_bHighScores) spr_set_alpha(d, d->dc.m_fAlpha - dt / 0.2f);
		else spr_set_alpha(d, d->dc.m_fAlpha + dt / 0.2f);
		if (d->dc.m_fAlpha > 1.0f) spr_set_alpha(d, 1.0f);
		else if (d->dc.m_fAlpha < 0.0f) spr_set_alpha(d, 0.0f);
	}
}

static void score_handle_input(Screen *s, const TimeTracker *t)
{
	(void)t;
	ScoreScreen *sc = (ScoreScreen *)s;
	int a = cm_active_menu_index;
	if (sc->m_bReset || sc->m_iEnterTimer < 500) return;
	if (sc->m_bHighScores) {
		if (cm_pressed_button(a, BTN_X) || cm_pressed_activate(a) || cm_pressed_button(a, BTN_B) || cm_pressed_button(a, BTN_Y))
			sc->m_bHighScores = !sc->m_bHighScores;
		return;
	}
	if (cm_pressed_activate(a)) {   // SwapAwards
		sc->m_iPage++;
		if (sc->m_iPage > (sc->nawards - 1) / 4) sc->m_iPage = 0;
	}
	if (cm_pressed_button(a, BTN_Y) && !sc->m_bReset) {
		th_transition_in(sc->m_trans);
		mmp_fade_out(0.1f);
		sc->m_bReset = true;
	}
	if (cm_pressed_button(a, BTN_B))
		// Game1.SendMessageToFriend: the profile is not on Xbox Live, so the game shows its error screen.
		generic_err_screen_new(cm_active_menu_index, "The controller you are\ntrying to use is not using\nan account that can message\nother users.\nPlease use an XBox Live account\ncapable of messaging.");
	if (cm_pressed_button(a, BTN_X)) sc->m_bHighScores = !sc->m_bHighScores;
}

static void score_draw(Screen *s, const TimeTracker *t)
{
	(void)t;
	ScoreScreen *sc = (ScoreScreen *)s;
	Vector2 cam = sr_camera_position();
	sc->m_spr->dc.m_vPosition = vec2_sub(cam, vec2(0.0f, 60.0f));
	spr_draw(sc->m_spr);
	float num = sc->m_spr->dc.m_vSurfaceScale.X / sc->m_vStartScale.X;
	spr_set_width_scale(sc->m_sprTips, num * (float)sc->m_spr->m_pImage->page->width);
	sc->m_sprTips->dc.m_vPosition = vec2_add(cam, vec2(0.0f, 260.0f));
	spr_draw(sc->m_sprTips);
	sr_draw_string(GRUNGE_FONT, sc->m_tip, vec2_add(sc->m_sprTips->dc.m_vPosition, vec2_mul(vec2(-200.0f, -50.0f), num)), C_BLACK, sc->m_sprTips->dc.m_fDepth + 1.0f);
	Vector2 sp = sc->m_spr->dc.m_vPosition;
	float d1 = sc->m_spr->dc.m_fDepth + 1.0f;
	if (sc->m_bHighScores) {
		Color black = C_BLACK;
		if (sc->nawards > 0) black.A = conv_u1(255.0f * (1.0f - sc->m_awards[sc->m_iPage * 4]->dc.m_fAlpha));
		else black.A = conv_u1(255.0f * (1.0f - sc->m_dysfunc->dc.m_fAlpha));
		const char *hs = "High Scores";
		sr_draw_string_size(BUTTON_FONT, hs, vec2_add(sp, vec2_mul(vec2((0.0f - sr_string_width(BUTTON_FONT, hs)) / 2.0f, -260.0f), num)),
			black, vec2(num, num), false, d1);
		for (int i = 0; i < 20; i++) {
			sr_draw_string_size(BASE_FONT, game_high_score_names[i], vec2_add(sp, vec2_mul(vec2(-200.0f, (float)(-200 + i * 20)), num)), black, vec2(num * 0.7f, num * 0.7f), false, d1);
			sr_draw_string_size(BASE_FONT, sc->m_scoreNums[i], vec2_add(sp, vec2_mul(vec2(100.0f, (float)(-200 + i * 20)), num)), black, vec2(num * 0.7f, num * 0.7f), false, d1);
		}
	} else {
		for (int j = 0; j < sc->ntext; j++)
			sr_draw_string_size(GRUNGE_FONT, sc->m_text[j], vec2_sub(sp, vec2_mul(vec2(sr_string_width(GRUNGE_FONT, sc->m_text[j]) / 2.0f, (float)(250 - j * 30)), num)),
				C_BLACK, vec2(num, num), false, d1);
		for (int k = 0; k < sc->nawards; k++) {
			sc->m_awards[k]->dc.m_vPosition = vec2_sub(sp, vec2_mul(vec2((float)(130 - k % 4 / 2 * 200), (float)(70 - k % 4 % 2 * 130)), num));
			spr_draw(sc->m_awards[k]);
			Color b2 = C_BLACK;
			b2.A = conv_u1(255.0f * sc->m_awards[k]->dc.m_fAlpha);
			sr_draw_string_size(GRUNGE_FONT, sc->m_typeCounts[k], vec2_sub(sp, vec2_mul(vec2((float)(70 - k % 4 / 2 * 200), (float)(100 - k % 4 % 2 * 130)), num)),
				b2, vec2(num, num), false, d1);
		}
		if (sc->nawards == 0) {
			sc->m_dysfunc->dc.m_vPosition = sp;
			spr_draw(sc->m_dysfunc);
		}
		sc->m_HighScoreButton->dc.m_vPosition = vec2_add(sp, vec2_mul(vec2(-210.0f, 230.0f), num));
		sc->m_ShareButton->dc.m_vPosition = vec2_add(sp, vec2_mul(vec2(30.0f, 230.0f), num));
		sc->m_RestartButton->dc.m_vPosition = vec2_add(sp, vec2_mul(vec2(30.0f, 190.0f), num));
		sc->m_NextPageButton->dc.m_vPosition = vec2_add(sp, vec2_mul(vec2(30.0f, 150.0f), num));
		spr_draw(sc->m_HighScoreButton);
		spr_draw(sc->m_ShareButton);
		spr_draw(sc->m_RestartButton);
		float sd = sc->m_ShareButton->dc.m_fDepth;
		Vector2 off = vec2_mul(vec2(40.0f, -20.0f), num);
		if ((sc->nawards - 1) / 4 > 0) {
			spr_draw(sc->m_NextPageButton);
			sr_draw_string_size(GRUNGE_FONT, "Next Page", vec2_add(sc->m_NextPageButton->dc.m_vPosition, off), C_BLACK, vec2(num, num), false, sd);
		}
		sr_draw_string_size(GRUNGE_FONT, "High Scores", vec2_add(sc->m_HighScoreButton->dc.m_vPosition, off), C_BLACK, vec2(num, num), false, sd);
		sr_draw_string_size(GRUNGE_FONT, "Share", vec2_add(sc->m_ShareButton->dc.m_vPosition, off), C_BLACK, vec2(num, num), false, sd);
		sr_draw_string_size(GRUNGE_FONT, "Restart", vec2_add(sc->m_RestartButton->dc.m_vPosition, off), C_BLACK, vec2(num, num), false, sd);
		sr_draw_string_size(GRUNGE_FONT, sc->m_finalScoreString, vec2_add(sp, vec2_mul(vec2(-200.0f, 130.0f), num)), C_BLACK, vec2(num, num), false, sd);
	}
	th_draw(sc->m_trans);
}

void score_screen_new(Player *p)
{
	ScoreScreen *sc = calloc(1, sizeof *sc);
	if (!sc) abort();
	sc->base.name = "ScoreScreen";
	sc->base.m_bUpdateParentScreen = true;
	sc->base.m_bDrawParentScreen = true;
	sc->base.update = score_update;
	sc->base.draw = score_draw;
	sc->base.handle_input = score_handle_input;
	game_push_screen(&sc->base);
	score_play_baby_sound();
	sc->m_sex = p->m_sex;
	if (p->m_bAvatar) sc->m_sex = game_avatar_male_now() ? "boy" : "girl";
	bool boy = !strcmp(sc->m_sex, "boy");
	sc->m_spr = sm_get_sprite(boy ? "images/boyScore" : "images/girlScore", vec2(0.0f, 0.0f), SCORE_DEPTH);
	sc->m_sprTips = sm_get_sprite(boy ? "images/boyTips" : "images/girlTips", vec2(0.0f, 0.0f), SCORE_DEPTH + 0.1f);
	sc->m_sprTips->dc.m_vSurfaceScale = vec2(sc->m_sprTips->dc.m_vSurfaceScale.X, sc->m_sprTips->dc.m_vSurfaceScale.Y * 0.8f);
	float r = rl_get_rand(0.0f, 1.0f);
	m_iNumRuns++;
	sc->m_iDist = player_distance(p);
	char item[32];
	snprintf(item, sizeof item, "%d %s", sc->m_iDist, sc->m_iDist == 1 ? "foot" : "feet");
	char (*tx)[96] = sc->m_text;
	if (r < 0.5f || m_iNumRuns == 1) {
		snprintf(tx[0], 96, "Your bouncing baby %s flew", sc->m_sex);
		snprintf(tx[1], 96, "%s", item);
		snprintf(tx[2], 96, "before tumbling down.");
		sc->ntext = 3;
	} else if (r < 0.65f) {
		snprintf(tx[0], 96, "Your baby %s followed the", sc->m_sex);
		snprintf(tx[1], 96, "cow and spoon over the moon and flew");
		snprintf(tx[2], 96, "%s", item);
		sc->ntext = 3;
	} else if (r < 0.83f) {
		snprintf(tx[0], 96, "Your baby %s's daring escape", sc->m_sex);
		snprintf(tx[1], 96, "made it to ");
		snprintf(tx[2], 96, "%s", item);
		snprintf(tx[3], 96, "until gravity caught up with %s.", boy ? "him" : "her");
		sc->ntext = 4;
	} else {
		snprintf(tx[0], 96, "Your baby %s started", sc->m_sex);
		snprintf(tx[1], 96, "%s extreme sports career flying", boy ? "his" : "her");
		snprintf(tx[2], 96, "out of the womb for");
		snprintf(tx[3], 96, "%s", item);
		sc->ntext = 4;
	}
	sc->m_vStartScale = sc->m_spr->dc.m_vSurfaceScale;
	static const struct { PropType a, b; const char *img; } aw[] = {
		{ RECEPTION_DESK, PROP_MAX_TYPE, "blonds" }, { DOCTOR, SURGEON, "docBlock" }, { LUNCHLADY, PROP_MAX_TYPE, "eatingOut" },
		{ CRAB_MEAL, PROP_MAX_TYPE, "gotCrabs" }, { GURNEY, PROP_MAX_TYPE, "onBottom" }, { CRUTCHES, PROP_MAX_TYPE, "tripod" },
		{ LAB_MICROSCOPE_TABLE, PROP_MAX_TYPE, "enlargement" }, { BEDSIDE_TABLE_FLOWER, PROP_MAX_TYPE, "deflower" },
		{ SURGERY_LIGHT, PROP_MAX_TYPE, "lightsout" }, { BYPASS_MACHINE, PROP_MAX_TYPE, "pumpIt" }, { LAB_PILL_TABLE, PROP_MAX_TYPE, "pill" },
		{ SKELETON, PROP_MAX_TYPE, "ridebones" }, { LIMB_TABLE, PROP_MAX_TYPE, "strapon" }, { DEAD_BODY, PROP_MAX_TYPE, "stiffy" },
		{ XRAY, PROP_MAX_TYPE, "seeinside" }, { WALL, PROP_MAX_TYPE, "brokenprotect" },
	};
	int num = 0;
	for (size_t i = 0; i < sizeof aw / sizeof *aw; i++) {
		int c = p->m_typeCounts[aw[i].a] + (aw[i].b != PROP_MAX_TYPE ? p->m_typeCounts[aw[i].b] : 0);
		if (c > 0) {
			char img[64];
			snprintf(img, sizeof img, "images/trophies/%s", aw[i].img);
			sc->m_awards[sc->nawards] = sm_get_sprite(img, vec2(0.0f, 0.0f), sc->m_spr->dc.m_fDepth + 1.0f);
			snprintf(sc->m_typeCounts[sc->nawards], 16, "x%d", c);
			sc->nawards++;
			num += c;
		}
	}
	for (int i = 0; i < sc->nawards; i++) spr_set_width_scale(sc->m_awards[i], spr_width_scale(sc->m_awards[i]) / 2.0f);
	sc->m_trans = th_new();
	sc->m_bReset = false;
	Vector2 sp = sc->m_spr->dc.m_vPosition;
	sc->m_NextPageButton = sm_get_sprite("images/controllerbuttons/A", vec2_add(sp, vec2(30.0f, 150.0f)), SCORE_DEPTH + 0.01f);
	sc->m_RestartButton = sm_get_sprite("images/controllerbuttons/Y", vec2_add(sp, vec2(30.0f, 190.0f)), SCORE_DEPTH + 0.02f);
	sc->m_ShareButton = sm_get_sprite("images/controllerbuttons/B", vec2_add(sp, vec2(30.0f, 230.0f)), SCORE_DEPTH + 0.03f);
	sc->m_HighScoreButton = sm_get_sprite("images/controllerbuttons/X", vec2_add(sp, vec2(30.0f, 270.0f)), SCORE_DEPTH + 0.04f);
	sc->m_iScore = player_score(p);
	snprintf(sc->m_finalScoreString, sizeof sc->m_finalScoreString, "Final Score\n%d", sc->m_iScore);
	snprintf(sc->m_tip, sizeof sc->m_tip, "Tip!!! %s", generate_tip(p, 0));
	sc->m_bHighScores = false;
	game_add_high_score(game_player_name(), sc->m_iScore);
	for (int j = 0; j < 20; j++) snprintf(sc->m_scoreNums[j], 16, "%d", game_high_scores[j]);
	if (num == 0) {
		sc->m_dysfunc = sm_get_sprite("images/trophies/projectileDysfunc", vec2(0.0f, 0.0f), sc->m_spr->dc.m_fDepth + 1.0f);
		spr_set_width_scale(sc->m_dysfunc, spr_width_scale(sc->m_dysfunc) * 0.8f);
		spr_set_alpha(sc->m_dysfunc, 0.0f);
	}
}

// ------------------------------------------------------------------------------ PauseScreen
enum { PB_RESUME, PB_RESTART, PB_OUTFITS, PB_TIPS, PB_MUSIC, PB_SFX, PB_CREDITS, PB_EXIT, PB_OTHER, PB_COUNT };
enum { OP_AVATAR, OP_DIAPER, OP_SHOES, OP_VEST, OP_GLOVES, OP_GLASSES, OP_HELMET, OP_TATTOO, OP_SCUBA, OP_COUNT };
static const char *const outfit_piece_names[OP_COUNT] = { "Avatar Mode", "Diaper", "Shoes", "Vest", "Gloves",
	"Glasses", "Helmet", "Tattoo", "Scuba" };

typedef struct {
	Screen base;
	int m_buttonEvents[PB_COUNT];   // the ActivateEvent list, as button ids
	char m_buttonText[PB_COUNT][48];
	int nbuttons;
	const char *m_pauseText, *m_tipsText, *m_outfitsText;
	int m_iIndex;
	bool m_bTips;
	const char *m_tips[9];
	RenderSprite *m_pauseBg;
	int m_iTipsOffset;
	bool m_bIsTrial;
	int m_iParticleTimer;
	RenderSprite *m_outfitSprites[5];
	RenderSprite *m_propDecor[10];
	bool m_bChangeOutfit;
	Player *m_player;
	bool *m_enabledDecor;           // the player's own list (GetEnabledDecor)
	int m_iOutfitIndex;
	char m_outfitPieceButtons[OP_COUNT][4];
	RenderSprite *m_otherGames[2];
	int m_iOtherGame;
	bool m_bOtherGames;
	TransitionHelper *m_trans;
	bool m_bReset;
} PauseScreen;

static void volume_text(char *out, size_t n, const char *what, float v)
{
	// (int)Math.Round(v * 10f) * 10: the float product rounded half to even as a double
	snprintf(out, n, "%s Volume: %d%%", what, (int)rint((double)(v * 10.0f)) * 10);
}

static void set_x(PauseScreen *ps, bool on) { snprintf(ps->m_outfitPieceButtons[ps->m_iOutfitIndex], 4, "%s", on ? "X" : ""); }

static void outfit_activate(PauseScreen *ps, int piece)   // SetAvatar .. SetScuba
{
	bool *d = ps->m_enabledDecor;
	switch (piece) {
	case OP_AVATAR:
		player_set_avatar(ps->m_player, !ps->m_player->m_bAvatar);
		set_x(ps, ps->m_player->m_bAvatar);
		break;
	case OP_DIAPER: d[6] = !d[6]; set_x(ps, d[6]); break;
	case OP_SHOES: d[8] = !d[8]; d[9] = !d[9]; set_x(ps, d[8]); break;
	case OP_VEST: d[7] = !d[7]; set_x(ps, d[7]); break;
	case OP_GLOVES: d[5] = !d[5]; set_x(ps, d[5]); break;
	case OP_HELMET:
		if (d[0] || d[1]) { d[0] = false; d[1] = false; }
		else if (!strcmp(ps->m_player->m_sex, "boy")) d[0] = true;
		else d[1] = true;
		set_x(ps, d[0] || d[1]);
		break;
	case OP_TATTOO: d[4] = !d[4]; set_x(ps, d[4]); break;
	case OP_GLASSES: d[2] = !d[2]; set_x(ps, d[2]); break;
	case OP_SCUBA: d[3] = !d[3]; set_x(ps, d[3]); break;
	}
}

static void create_outfit(PauseScreen *ps)   // PauseScreen.CreateOutfit
{
	static const struct { int x, y, w, h; float dd, ox, oy; } up[5] = {
		{ 164, 1495, 100, 106, 0.02f, 9.6f, 0.0f }, { 67, 1405, 82, 84, 0.03f, 11.2f, 51.19999f },
		{ 163, 1404, 83, 89, 0.04f, -22.4f, -9.6f }, { 55, 1499, 92, 76, 0.05f, 8.0f, 8.0f },
		{ 161, 1405, 83, 87, 0.01f, -16.0f, -3.2f },
	};
	for (int i = 0; i < 5; i++) {
		ps->m_outfitSprites[i] = sm_get_sprite_rect("images/bodypartsUpper", rect(up[i].x, up[i].y, up[i].w, up[i].h),
			vec2(0.0f, 0.0f), PAUSE_DEPTH + up[i].dd);
		ps->m_outfitSprites[i]->m_vOrigin = vec2(up[i].ox, up[i].oy);
	}
	ps->m_enabledDecor = ps->m_player->m_propDecorEnabled;
	static const struct { int x, y, w, h; int part; float dd; } dec[10] = {
		{ 25, 5, 82, 84, 1, 0.005f }, { 296, 5, 82, 84, 1, 0.005f }, { 112, 5, 82, 84, 1, 0.004f },
		{ 204, 5, 82, 84, 1, 0.006f }, { 13, 99, 92, 76, 3, 0.001f }, { 13, 181, 92, 76, 3, 0.001f },
		{ 122, 95, 100, 106, 0, 0.001f }, { 122, 211, 100, 106, 0, 0.001f }, { 230, 105, 83, 89, 2, 0.001f },
		{ 228, 106, 83, 87, 4, 0.001f },
	};
	for (int i = 0; i < 10; i++) {
		RenderSprite *part = ps->m_outfitSprites[dec[i].part];
		ps->m_propDecor[i] = sm_get_sprite_rect("images/babyProps", rect(dec[i].x, dec[i].y, dec[i].w, dec[i].h),
			vec2(0.0f, 0.0f), part->dc.m_fDepth + dec[i].dd);
		ps->m_propDecor[i]->m_vOrigin = part->m_vOrigin;
	}
	for (int i = 0; i < OP_COUNT; i++) {
		ps->m_outfitPieceButtons[i][0] = 0;
		ps->m_iOutfitIndex = i;
		if (i != 0) {
			outfit_activate(ps, i);
			outfit_activate(ps, i);
		}
	}
	snprintf(ps->m_outfitPieceButtons[0], 4, "%s", ps->m_player->m_bAvatar ? "X" : "");
	ps->m_iOutfitIndex = 0;
}

static void pause_pose_avatar(float depth)
{
	AvatarHandler *a = game_get_avatar();
	if (a) avatar_set_rotations(a, -1.0f, 0.0f, 0.5f, 0.0f, vec2(-100.0f, 0.0f), depth);
}

static void pause_button(PauseScreen *ps, int id)
{
	switch (id) {
	case PB_RESUME: game_pop_screen(""); break;
	case PB_RESTART:
		if (!ps->m_bReset) {
			th_transition_in(ps->m_trans);
			mmp_fade_out(0.1f);
			ps->m_bReset = true;
		}
		break;
	case PB_OUTFITS: ps->m_bChangeOutfit = true; ps->m_iOutfitIndex = 0; break;
	case PB_TIPS: ps->m_bTips = true; ps->m_iTipsOffset = 0; break;
	case PB_MUSIC:
		if (mmp_volume() == 1.0f) mmp_set_volume(0.0f);
		else mmp_set_volume((float)rint((double)(mmp_volume() * 10.0f)) / 10.0f + 0.1f);
		volume_text(ps->m_buttonText[ps->m_iIndex], sizeof ps->m_buttonText[0], "Music", mmp_volume());
		break;
	case PB_SFX:
		if (snd_master_volume == 1.0f) snd_master_volume = 0.0f;
		else snd_master_volume = (float)rint((double)(snd_master_volume * 10.0f)) / 10.0f + 0.1f;
		volume_text(ps->m_buttonText[ps->m_iIndex], sizeof ps->m_buttonText[0], "SFX", snd_master_volume);
		break;
	case PB_CREDITS: credit_screen_new(); break;
	case PB_EXIT: game_exit(); break;
	case PB_OTHER: ps->m_iOtherGame = 0; ps->m_bOtherGames = true; break;
	}
}

static void pause_draw(Screen *s, const TimeTracker *t)
{
	(void)t;
	PauseScreen *ps = (PauseScreen *)s;
	Vector2 cam = sr_camera_position();
	ps->m_pauseBg->dc.m_vPosition = cam;
	spr_draw(ps->m_pauseBg);
	if (!ps->m_bTips && !ps->m_bChangeOutfit && !ps->m_bOtherGames) {
		sr_draw_string(BUTTON_FONT, ps->m_pauseText, vec2_add(cam, vec2((0.0f - sr_string_width(BUTTON_FONT, ps->m_pauseText)) / 2.0f, -260.0f)),
			C_BLACK, PAUSE_DEPTH);
		for (int i = 0; i < ps->nbuttons; i++) {
			Color c = C_BLACK;
			const char *txt = ps->m_buttonText[i];
			Vector2 pos = vec2_add(cam, vec2((0.0f - sr_string_width(BASE_FONT, txt)) / 2.0f, (float)(-180 + i * 45)));
			if (i == ps->m_iIndex) {
				c = rgba(255, 0, 0, 255);
				c.A = 100;
				float rx = rl_get_rand(-5.0f, 5.0f);   // left to right, as C# evaluates
				float ry = rl_get_rand(-5.0f, 5.0f);
				sr_draw_string(BASE_FONT, txt, vec2_add(pos, vec2(rx, ry)), c, PAUSE_DEPTH);
				c = rgba(255, 0, 0, 255);
			}
			sr_draw_string(BASE_FONT, txt, pos, c, PAUSE_DEPTH);
		}
	} else if (ps->m_bTips) {
		sr_draw_string(BUTTON_FONT, ps->m_tipsText, vec2_add(cam, vec2((0.0f - sr_string_width(BUTTON_FONT, ps->m_tipsText)) / 2.0f, -260.0f)),
			C_BLACK, PAUSE_DEPTH);
		for (int j = 0; j < 9; j++) {
			if (j - ps->m_iTipsOffset > 0 && j - ps->m_iTipsOffset < 4)
				sr_draw_string_size(BASE_FONT, ps->m_tips[j], vec2_add(cam, vec2(-250.0f, (float)(-260 + (j - ps->m_iTipsOffset) * 120))),
					C_BLACK, vec2(0.8f, 0.8f), false, PAUSE_DEPTH);
			sr_draw_string(BASE_FONT, "< >", vec2_add(cam, vec2(170.0f, 200.0f)), C_BLACK, PAUSE_DEPTH);
		}
	} else if (ps->m_bChangeOutfit) {
		sr_draw_string(BUTTON_FONT, ps->m_outfitsText, vec2_add(cam, vec2((0.0f - sr_string_width(BUTTON_FONT, ps->m_outfitsText)) / 2.0f, -260.0f)),
			C_BLACK, PAUSE_DEPTH);
		if (ps->m_player->m_bAvatar) {
			AvatarHandler *a = game_get_avatar();
			a->m_bShouldDraw = true;
			pause_pose_avatar(PAUSE_DEPTH);
		} else {
			for (int k = 0; k < 5; k++) {
				ps->m_outfitSprites[k]->dc.m_vPosition = vec2_add(ps->m_pauseBg->dc.m_vPosition, vec2(100.0f, 0.0f));
				spr_draw(ps->m_outfitSprites[k]);
			}
			for (int l = 0; l < 10; l++)
				if (ps->m_enabledDecor[l]) {
					ps->m_propDecor[l]->dc.m_vPosition = vec2_add(ps->m_pauseBg->dc.m_vPosition, vec2(100.0f, 0.0f));
					spr_draw(ps->m_propDecor[l]);
				}
		}
		for (int m = 0; m < OP_COUNT; m++) {
			Color c2 = C_BLACK;
			if (ps->m_player->m_bAvatar) c2 = rgba(128, 128, 128, 255);   // Color.Gray
			if (m == ps->m_iOutfitIndex) c2 = rgba(255, 0, 0, 255);
			sr_draw_string(BASE_FONT, outfit_piece_names[m], vec2_add(ps->m_pauseBg->dc.m_vPosition, vec2(-200.0f, (float)(-200 + m * 40))), c2, PAUSE_DEPTH);
			sr_draw_string(BASE_FONT, ps->m_outfitPieceButtons[m], vec2_add(ps->m_pauseBg->dc.m_vPosition, vec2(-240.0f, (float)(-200 + m * 40))), c2, PAUSE_DEPTH);
		}
	} else if (ps->m_bOtherGames) {
		ps->m_otherGames[ps->m_iOtherGame]->dc.m_vPosition = cam;
		spr_draw(ps->m_otherGames[ps->m_iOtherGame]);
	}
	th_draw(ps->m_trans);
}

static void pause_update(Screen *s, const TimeTracker *t)
{
	PauseScreen *ps = (PauseScreen *)s;
	th_update(ps->m_trans, t);
	// (m_bIsTrial is always false in the port: no trial particles)
	if (th_is_in(ps->m_trans)) {
		game_pop_screen("Restart");
		game_save_global_options();
	}
	if (!ps->m_bChangeOutfit) pause_pose_avatar(BABY_DEPTH);
}

static bool pressed_back_or_b(int a) { return cm_pressed_back(a) || cm_pressed_start(a) || cm_pressed_button(a, BTN_B); }

static void pause_handle_input(Screen *s, const TimeTracker *t)
{
	(void)t;
	PauseScreen *ps = (PauseScreen *)s;
	int a = cm_active_menu_index;
	if (ps->m_bReset) return;
	if (!ps->m_bTips && !ps->m_bChangeOutfit && !ps->m_bOtherGames) {
		if (cm_pressed_activate(a)) pause_button(ps, ps->m_buttonEvents[ps->m_iIndex]);
		else if (cm_pressed_up(a)) { if (--ps->m_iIndex < 0) ps->m_iIndex = ps->nbuttons - 1; }
		else if (cm_pressed_down(a)) { if (++ps->m_iIndex >= ps->nbuttons) ps->m_iIndex = 0; }
		else if (pressed_back_or_b(a)) game_pop_screen("");   // Unpause
	} else if (ps->m_bTips) {
		if (pressed_back_or_b(a)) ps->m_bTips = false;
		if (cm_pressed_down(a) || cm_pressed_right(a) || cm_pressed_activate(a)) {
			if (++ps->m_iTipsOffset >= 9) ps->m_iTipsOffset = 8;
		} else if (cm_pressed_up(a) || cm_pressed_left(a)) {
			if (--ps->m_iTipsOffset < 0) ps->m_iTipsOffset = 0;
		}
	} else if (ps->m_bChangeOutfit) {
		if (cm_pressed_activate(a)) outfit_activate(ps, ps->m_iOutfitIndex);
		else if (cm_pressed_back(a) || cm_pressed_button(a, BTN_B) || cm_pressed_start(a)) ps->m_bChangeOutfit = !ps->m_bChangeOutfit;
		if (cm_pressed_down(a) && !ps->m_player->m_bAvatar) { if (++ps->m_iOutfitIndex >= OP_COUNT) ps->m_iOutfitIndex = 0; }
		if (cm_pressed_up(a) && !ps->m_player->m_bAvatar) { if (--ps->m_iOutfitIndex < 0) ps->m_iOutfitIndex = OP_COUNT - 1; }
	} else if (ps->m_bOtherGames) {
		if (cm_pressed_left(a) || cm_pressed_up(a)) { if (--ps->m_iOtherGame < 0) ps->m_iOtherGame = 1; }
		if (cm_pressed_right(a) || cm_pressed_activate(a) || cm_pressed_down(a)) { if (++ps->m_iOtherGame >= 2) ps->m_iOtherGame = 0; }
		if (pressed_back_or_b(a)) ps->m_bOtherGames = false;
	}
}

bool pause_screen_on_list(const Screen *s)
{
	const PauseScreen *ps = (const PauseScreen *)s;
	return s->update == pause_update && !ps->m_bTips && !ps->m_bChangeOutfit && !ps->m_bOtherGames && !ps->m_bReset;
}

void pause_screen_new(Player *p)   // new PauseScreen(player)
{
	PauseScreen *ps = scr_alloc(sizeof *ps);
	ps->base.update = pause_update;
	ps->base.draw = pause_draw;
	ps->base.handle_input = pause_handle_input;
	scr_init(&ps->base, "PauseScreen", false, true, false);
	ps->m_bReset = false;
	ps->m_player = p;
	ps->m_iParticleTimer = 0;
	ps->m_pauseBg = sm_get_sprite("images/pausebg", vec2(0.0f, 0.0f), PAUSE_DEPTH - 1.0f);
	ps->m_pauseText = "Paused";
	ps->m_tipsText = "Hints & Tips";
	ps->m_outfitsText = "Outfits";
	ps->m_iIndex = 0;
	static const char *const labels[] = { "Resume Game", "Restart Level", "Outfits", "Hints & Tips", NULL, NULL,
		"Credits", "Exit Game", "Other Games" };
	for (int i = 0; i < PB_COUNT; i++) {
		ps->m_buttonEvents[i] = i;
		if (labels[i]) snprintf(ps->m_buttonText[i], sizeof ps->m_buttonText[i], "%s", labels[i]);
	}
	volume_text(ps->m_buttonText[PB_MUSIC], sizeof ps->m_buttonText[0], "Music", mmp_volume());
	volume_text(ps->m_buttonText[PB_SFX], sizeof ps->m_buttonText[0], "SFX", snd_master_volume);
	ps->nbuttons = PB_COUNT;
	ps->m_bIsTrial = false;
	ps->m_bTips = false;
	ps->m_bChangeOutfit = false;
	for (int i = 0; i < 9; i++) ps->m_tips[i] = generate_tip(NULL, i);
	ps->m_iTipsOffset = 0;
	ps->m_iOutfitIndex = 0;
	create_outfit(ps);
	ps->m_otherGames[0] = sm_get_sprite("images/upsells/MMMUpsell", vec2(0.0f, 0.0f), PAUSE_DEPTH + 10.0f);
	ps->m_otherGames[1] = sm_get_sprite("images/upsells/tankUpsell", vec2(0.0f, 0.0f), PAUSE_DEPTH + 10.0f);
	ps->m_iOtherGame = 0;
	ps->m_bOtherGames = false;
	ps->m_trans = th_new();
}
