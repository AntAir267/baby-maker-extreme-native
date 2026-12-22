// BabyMaker/Game1.cs and the screens: Screen.cs, GameScreen.cs, SplashScreen.cs, LoadingScreen.cs,
// TransitionHelper.cs, LogoScreenHelper.cs. ScoreScreen and PauseScreen are in screens2.c.
#include "game1.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void *xcalloc(size_t n, size_t s)
{
	void *p = calloc(n ? n : 1, s ? s : 1);
	if (!p) { fprintf(stderr, "out of memory\n"); abort(); }
	return p;
}

// ---------------------------------------------------------------------------------- Game1
static TimeTracker m_tUpdateTracker, m_tDrawTracker;
static Screen *m_stkScreens[16];
static int nscreens;
static bool m_bMessageDisplayed;
static int m_iMessageDisplayMinute, m_iTimePlayed;
static bool m_bSaveOptionsRequested, m_bLoadOptionsRequested, m_bCanSave, m_bDisplayedFailure;
static AvatarHandler avatar_storage, *m_avatar;
bool game_avatar_male = true;      // the profile's avatar body type (reference: --avatar)
char game_high_score_names[SAVE_SCORES][SAVE_NAME];
int game_high_scores[SAVE_SCORES];

int game1_time_played(void) { return m_iTimePlayed; }
bool game_is_trial(void) { return false; }       // the port plays as a bought copy
void *game_get_avatar(void) { return m_avatar; }
bool game_avatar_is_male(void) { return m_avatar && m_avatar->male; }

void game_load_avatar(void)   // new AvatarHandler(ActiveMenuIndex)
{
	avatar_init(&avatar_storage, game_avatar_male);
	m_avatar = &avatar_storage;
	sr_avatar = m_avatar;
}

void game_reset_avatar(void) { m_avatar = NULL; sr_avatar = NULL; }
bool game_avatar_male_now(void) { return m_avatar && m_avatar->male; }
const char *game_player_name(void) { return "Player"; }   // the profile's gamertag [the reference's --name default]

void game_add_high_score(const char *name, int value)   // Game1.AddHighScore
{
	for (int i = 0; i < 20; i++)
		if (game_high_scores[i] < value) {
			memmove(&game_high_scores[i + 1], &game_high_scores[i], sizeof(int) * (size_t)(19 - i));
			memmove(&game_high_score_names[i + 1], &game_high_score_names[i], sizeof game_high_score_names[0] * (size_t)(19 - i));
			game_high_scores[i] = value;
			snprintf(game_high_score_names[i], sizeof game_high_score_names[i], "%s", name);
			break;
		}
}

void game_push_screen(Screen *s) { m_stkScreens[nscreens++] = s; }

void game_pop_screen(const char *info)
{
	nscreens--;
	if (nscreens > 0 && m_stkScreens[nscreens - 1]->on_regain_focus) m_stkScreens[nscreens - 1]->on_regain_focus(m_stkScreens[nscreens - 1], info);
}

Screen *game_peek_screen(void) { return m_stkScreens[nscreens - 1]; }
int game_screen_count(void) { return nscreens; }
Screen *game_screen(int i) { return m_stkScreens[i]; }

static void screen_base(Screen *s, const char *name, bool update_parent, bool draw_parent, bool input_parent)
{
	s->name = name;
	s->m_bUpdateParentScreen = update_parent;
	s->m_bDrawParentScreen = draw_parent;
	s->m_bHandleInputParentScreen = input_parent;
	game_push_screen(s);
}

void game_set_options_default(void)
{
	m_bMessageDisplayed = false;
	m_iMessageDisplayMinute = 8;
	m_iTimePlayed = 0;
	snd_master_volume = 0.4f;
	mmp_set_volume(0.4f);
	for (int i = 0; i < 20; i++) {
		snprintf(game_high_score_names[i], sizeof game_high_score_names[i], "Bob McGee");
		game_high_scores[i] = (20 - i) * 100;
	}
}

void game_load_global_options(void) { if (!m_bLoadOptionsRequested) m_bLoadOptionsRequested = true; }
void game_save_global_options(void) { if (!m_bSaveOptionsRequested) m_bSaveOptionsRequested = true; }

static bool save_options(void)
{
	OptionSet o = { .version = 1, .music = (int)rint((double)(mmp_volume() * 10.0f)), .effects = (int)rint((double)(snd_master_volume * 10.0f)),
		.message_displayed = m_bMessageDisplayed, .message_minute = m_iMessageDisplayMinute, .time_played = m_iTimePlayed };
	memcpy(o.names, game_high_score_names, sizeof o.names);
	memcpy(o.scores, game_high_scores, sizeof o.scores);
	return plat_save_options(&o);
}

void game_save_on_quit(void) { if (m_bCanSave) save_options(); }   // not before the save has been loaded

static void handle_save_load_options(void)
{
	// The storage device is always there (no selector); the Guide is never visible.
	if (m_bSaveOptionsRequested) {
		bool saved = save_options();
		m_bSaveOptionsRequested = false;
		if (!saved && !m_bDisplayedFailure) {   // Game1.DisplaySaveFailure, in words that fit a PC
			m_bDisplayedFailure = true;
			generic_err_screen_new(cm_active_menu_index, "Your progress could not be\nsaved.\nCheck that the disk has free\nspace and that the game may\nwrite to its save folder.");
		}
		return;
	}
	if (!m_bLoadOptionsRequested) return;
	m_bCanSave = true;
	OptionSet o;
	if (plat_load_options(&o)) {
		mmp_set_volume((float)o.music / 10.0f);
		snd_master_volume = (float)o.effects / 10.0f;
		m_bMessageDisplayed = o.message_displayed;
		m_iMessageDisplayMinute = o.message_minute;
		m_iTimePlayed = o.time_played;
		memcpy(game_high_score_names, o.names, sizeof o.names);
		memcpy(game_high_scores, o.scores, sizeof o.scores);
	} else game_set_options_default();
	m_bLoadOptionsRequested = false;
	m_bDisplayedFailure = false;
}

// ------------------------------------------------------------------------- TransitionHelper
typedef struct TransitionHelper {
	int m_iTransitionTimer;
	RenderSprite *m_FadeSprite;
	int m_iTotalTransitionTime;
	bool m_bIsTransitioningFull, m_bIsTransitioningOut, m_bIsTransitioningIn;
} TransitionHelper;

static float th_alpha(const TransitionHelper *t)
{
	return (float)sin(3.141592653589793 * (double)(float)t->m_iTransitionTimer / (double)t->m_iTotalTransitionTime);
}

TransitionHelper *th_new(void)
{
	TransitionHelper *t = xcalloc(1, sizeof *t);
	t->m_iTotalTransitionTime = 1000;
	t->m_FadeSprite = sm_get_sprite("images/whitesquare", vec2(0.0f, 0.0f), FADE_DEPTH);
	t->m_FadeSprite->dc.m_cTint = C_BLACK;
	return t;
}

bool th_is_in(const TransitionHelper *t) { return t->m_iTransitionTimer >= t->m_iTotalTransitionTime / 2; }
bool th_is_out(const TransitionHelper *t) { return !t->m_bIsTransitioningFull && !t->m_bIsTransitioningOut && !t->m_bIsTransitioningIn; }

void th_update(TransitionHelper *t, const TimeTracker *g)
{
	if (t->m_bIsTransitioningFull || t->m_bIsTransitioningOut) {
		t->m_iTransitionTimer += g->m_iElapsedMilli;
		if (t->m_iTransitionTimer > t->m_iTotalTransitionTime) {
			t->m_iTransitionTimer = t->m_iTotalTransitionTime;
			t->m_bIsTransitioningFull = false;
			t->m_bIsTransitioningOut = false;
		}
	}
	if (t->m_bIsTransitioningIn) {
		t->m_iTransitionTimer += g->m_iElapsedMilli;
		if (t->m_iTransitionTimer > t->m_iTotalTransitionTime / 2) {
			t->m_iTransitionTimer = t->m_iTotalTransitionTime / 2;
			t->m_bIsTransitioningIn = false;
		}
	}
	spr_set_alpha(t->m_FadeSprite, th_alpha(t));
}

void th_draw(TransitionHelper *t)
{
	t->m_FadeSprite->dc.m_vPosition = sr_camera_position();
	t->m_FadeSprite->dc.m_vSurfaceScale = vec2_mul(sr_viewport_dim(), 2.0f);
	spr_draw(t->m_FadeSprite);
}

void th_transition_in(TransitionHelper *t)
{
	t->m_iTransitionTimer = 0;
	t->m_bIsTransitioningIn = true;
	t->m_bIsTransitioningOut = t->m_bIsTransitioningFull = false;
	spr_set_alpha(t->m_FadeSprite, th_alpha(t));
}

void th_transition_out(TransitionHelper *t)
{
	t->m_iTransitionTimer = t->m_iTotalTransitionTime / 2;
	t->m_bIsTransitioningIn = false;
	t->m_bIsTransitioningOut = true;
	t->m_bIsTransitioningFull = false;
	spr_set_alpha(t->m_FadeSprite, th_alpha(t));
}

// ------------------------------------------------------------------------- LogoScreenHelper
typedef struct LogoScreenHelper {
	RenderSprite *m_logo1, *m_pressA;
	AnimatedRenderSprite *m_logo2;
	int m_iCompleteTimer;
	Vector2 logoPos2;
	SoundEffect *m_eActivateSound;
	Vector2 m_startScale;
	float m_fTimer;
	RenderSprite *m_outfitSprites[5];
	Player *m_player;
	bool m_bIsComplete;
	RenderSprite *m_getReady;
	float m_fReadyTimer;
	RenderSprite *m_chooseOne, *m_babyMode, *m_avatarMode;
} LogoScreenHelper;

static bool logo_is_complete(const LogoScreenHelper *l) { return l->m_bIsComplete && (double)l->m_fReadyTimer > 3.141592653589793; }

static LogoScreenHelper *logo_new(Player *p)
{
	LogoScreenHelper *l = xcalloc(1, sizeof *l);
	l->m_player = p;
	Vector2 half = vec2_div(sr_screen_dim(), 2.0f);
	Vector2 pos = vec2_sub(half, vec2(0.0f, 100.0f));
	l->logoPos2 = vec2_add(half, vec2(0.0f, 100.0f));
	l->m_logo1 = sm_get_sprite("images/babyMaker", pos, LOGO_DEPTH);
	l->m_pressA = sm_get_sprite("images/pressA", l->logoPos2, LOGO_DEPTH + 1.0f);
	l->m_startScale = l->m_logo1->dc.m_vSurfaceScale;
	RenderSprite *ex = sm_get_sprite("images/extremeText", l->logoPos2, LOGO_DEPTH + 1.0f);
	float t02 = 0.2f;
	l->m_logo2 = ars_new(&ex, &t02, 1, true);
	ars_set_alpha(l->m_logo2, 0.0f);
	l->m_eActivateSound = snd_get("sounds/freesound/string_whip_GTRBND_MIX");
	l->m_fTimer = 0.0f;
	// GenerateOutfit: the baby's pieces on the choose screen
	static const Rectangle r[5] = { { 164, 1495, 100, 106 }, { 67, 1405, 82, 84 }, { 163, 1404, 83, 89 }, { 55, 1499, 92, 76 }, { 161, 1405, 83, 87 } };
	static const float dd[5] = { 0.02f, 0.03f, 0.04f, 0.05f, 0.01f };
	static const Vector2 org[5] = { { 9.6f, 0.0f }, { 11.2f, 51.19999f }, { -22.4f, -9.6f }, { 8.0f, 8.0f }, { -16.0f, -3.2f } };
	for (int i = 0; i < 5; i++) {
		l->m_outfitSprites[i] = sm_get_sprite_rect("images/bodypartsUpper", r[i], vec2(0.0f, 0.0f), PAUSE_DEPTH + dd[i]);
		l->m_outfitSprites[i]->m_vOrigin = org[i];
	}
	for (int i = 0; i < 5; i++) spr_set_alpha(l->m_outfitSprites[i], 0.0f);
	l->m_getReady = sm_get_sprite("images/getReady", vec2(0.0f, 0.0f), LOGO_DEPTH);
	spr_set_alpha(l->m_getReady, 0.0f);
	l->m_chooseOne = sm_get_sprite("images/chooseOneScreen/chooseOne", vec2(0.0f, 0.0f), LOGO_DEPTH - 1.0f);
	l->m_babyMode = sm_get_sprite("images/chooseOneScreen/babyMode", vec2(0.0f, 0.0f), LOGO_DEPTH - 1.0f);
	l->m_avatarMode = sm_get_sprite("images/chooseOneScreen/avatarMode", vec2(0.0f, 0.0f), LOGO_DEPTH - 1.0f);
	spr_set_alpha(l->m_chooseOne, 0.0f);
	spr_set_alpha(l->m_babyMode, 0.0f);
	spr_set_alpha(l->m_avatarMode, 0.0f);
	return l;
}

static void logo_draw(LogoScreenHelper *l)
{
	if (l->m_iCompleteTimer <= 2500) {
		spr_draw(l->m_logo1);
		spr_draw(l->m_pressA);
		ars_draw(l->m_logo2);
		return;
	}
	spr_draw(l->m_chooseOne);
	spr_draw(l->m_avatarMode);
	spr_draw(l->m_babyMode);
	for (int i = 0; i < 5; i++) spr_draw(l->m_outfitSprites[i]);
	if (m_avatar) {
		m_avatar->m_bShouldDraw = true;
		avatar_set_rotations(m_avatar, -1.0f, 0.0f, 0.5f, 0.0f, vec2(-200.0f - l->m_fReadyTimer * 1000.0f, -200.0f), PAUSE_DEPTH);
	}
	if (l->m_bIsComplete) spr_draw(l->m_getReady);
}

static void logo_handle_input(LogoScreenHelper *l)
{
	if (l->m_iCompleteTimer <= 2500) {
		if (cm_active_menu_index >= 0) return;
		for (int i = 0; i < 4; i++)
			if (cm_pressed_activate(i) || cm_pressed_start(i)) {
				cm_set_active_menu_index(i);
				mmp_fade_out(1.0f);
				snd_add_to_play(l->m_eActivateSound, 1.0f, 0.0f, 0);
			}
	} else if (cm_pressed_button(cm_active_menu_index, BTN_X)) {
		player_set_avatar(l->m_player, false);
		l->m_bIsComplete = true;
	} else if (cm_pressed_button(cm_active_menu_index, BTN_B)) {
		player_set_avatar(l->m_player, true);
		l->m_bIsComplete = true;
	}
}

static void logo_update(LogoScreenHelper *l, const TimeTracker *t)
{
	float dt = t->m_fFractionOfSec;
	if (l->m_iCompleteTimer <= 2500) {
		ars_update(l->m_logo2, t);
		if (cm_active_menu_index >= 0) {
			spr_set_alpha(l->m_pressA, l->m_pressA->dc.m_fAlpha - dt * 5.0f);
			if (l->m_pressA->dc.m_fAlpha < 0.0f) spr_set_alpha(l->m_pressA, 0.0f);
			if (l->m_iCompleteTimer < 2200) {
				ars_set_alpha(l->m_logo2, ars_alpha(l->m_logo2) + dt * 3.0f);
			} else {
				ars_set_alpha(l->m_logo2, (float)(2500 - l->m_iCompleteTimer) / 300.0f);
				spr_set_alpha(l->m_logo1, ars_alpha(l->m_logo2));
				if (l->m_logo1->dc.m_fAlpha < 0.0f) spr_set_alpha(l->m_logo1, 0.0f);
			}
			if (ars_alpha(l->m_logo2) > 1.0f) ars_set_alpha(l->m_logo2, 1.0f);
			if (ars_alpha(l->m_logo2) < 0.0f) ars_set_alpha(l->m_logo2, 0.0f);
			l->m_iCompleteTimer += t->m_iElapsedMilli;
			if (l->m_iCompleteTimer > 2500) player_set_avatar(l->m_player, true);
			float k = cs_maxf(0.0f, 1.0f - (float)l->m_iCompleteTimer / 1000.0f);
			float rx = rl_get_rand(-30.0f, 30.0f), ry = rl_get_rand(-30.0f, 30.0f);
			ars_set_position(l->m_logo2, vec2_add(l->logoPos2, vec2_mul(vec2(rx, ry), k)));
			cm_set_flat_vibration(cm_active_menu_index, cs_maxf(0.0f, 1.0f - (float)l->m_iCompleteTimer / 1000.0f));
		}
		l->m_fTimer += dt;
		l->m_logo1->dc.m_vSurfaceScale = vec2((0.9f + 0.1f * (float)sin((double)(l->m_fTimer * 3.0f))) * l->m_startScale.X,
			(0.9f + 0.1f * (float)cos((double)(l->m_fTimer * 3.0f))) * l->m_startScale.Y);
		return;
	}
	Vector2 cam = sr_camera_position();
	l->m_chooseOne->dc.m_vPosition = vec2_sub(cam, vec2(0.0f, 200.0f));
	l->m_babyMode->dc.m_vPosition = vec2_sub(cam, vec2(200.0f, 0.0f));
	l->m_avatarMode->dc.m_vPosition = vec2_sub(cam, vec2(-200.0f, 0.0f));
	if (!l->m_bIsComplete) {
		spr_set_alpha(l->m_chooseOne, l->m_chooseOne->dc.m_fAlpha + dt * 6.0f);
		if (l->m_chooseOne->dc.m_fAlpha > 1.0f) spr_set_alpha(l->m_chooseOne, 1.0f);
		spr_set_alpha(l->m_babyMode, l->m_chooseOne->dc.m_fAlpha);
		spr_set_alpha(l->m_avatarMode, l->m_chooseOne->dc.m_fAlpha);
	}
	for (int i = 0; i < 5; i++) {
		if (!l->m_bIsComplete) spr_set_alpha(l->m_outfitSprites[i], l->m_chooseOne->dc.m_fAlpha);
		l->m_outfitSprites[i]->dc.m_vPosition = vec2_sub(sr_camera_position(), vec2(200.0f + l->m_fReadyTimer * 1000.0f, -200.0f));
	}
	if (l->m_bIsComplete) {
		l->m_fReadyTimer += dt / 2.0f;
		l->m_getReady->dc.m_vPosition = sr_camera_position();
		spr_set_alpha(l->m_getReady, (float)sin((double)l->m_fReadyTimer));
		spr_set_alpha(l->m_chooseOne, l->m_chooseOne->dc.m_fAlpha - dt * 6.0f);
		if (l->m_chooseOne->dc.m_fAlpha < 0.0f) spr_set_alpha(l->m_chooseOne, 0.0f);
		spr_set_alpha(l->m_babyMode, l->m_chooseOne->dc.m_fAlpha);
		spr_set_alpha(l->m_avatarMode, l->m_chooseOne->dc.m_fAlpha);
	}
}

// ------------------------------------------------------------------------------- GameScreen
enum { LOGO_DRAW, CHARGE_PHASE, AIR_PHASE };

static void gs_physics_proc(GameScreen *g)   // PhysicsThreadProc, run where the game signals it
{
	if (!g->m_bExit) {
		if (g->startSim) pom_update(g->updateGameTime);
		else if (g->updateGameTime) g->startSim = true;
	}
}

static void gs_signal(GameScreen *g) { if (g->thread_started) gs_physics_proc(g); }   // myLock1.Set()

static void gs_initialize(GameScreen *g, bool first_run)
{
	pom_clear();
	hs_initialize(&g->m_scene);
	fs_sim_update(pom_sim, 1.0f / 120.0f);
	psp_initialize();
	g->m_transition = th_new();
	th_transition_out(g->m_transition);
	g->m_state = LOGO_DRAW;
	if (first_run) {
		g->m_logo = logo_new(g->m_scene.m_baby);
		g->m_iStartTimer = 0;
		g->m_getReady = NULL;
	} else {
		g->m_logo = NULL;
		g->m_iStartTimer = 2000;
		g->m_getReady = sm_get_sprite("images/getReady", vec2(0.0f, 0.0f), LOGO_DEPTH);
	}
	push_init(&g->m_Pushes, g->m_scene.m_baby);
	contr_init(&g->m_Contractions, &g->m_Pushes);
	if (first_run) {
		mmp_initialize("sounds/incompetech/Somewhere Sunny", true, true);
		mmp_fade_in(1.0f);
	}
	gs_signal(g);
}

static void gs_draw(Screen *s, const TimeTracker *t)
{
	GameScreen *g = (GameScreen *)s;
	if (!th_is_out(g->m_transition)) th_draw(g->m_transition);
	hs_draw(&g->m_scene, t, g->m_state == AIR_PHASE);
	if (g->m_state == LOGO_DRAW) {
		if (g->m_logo) { logo_draw(g->m_logo); return; }
		g->m_getReady->dc.m_vPosition = sr_camera_position();
		spr_draw(g->m_getReady);
	} else if (g->m_state == CHARGE_PHASE) {
		contr_draw(&g->m_Contractions);
		push_draw(&g->m_Pushes);
	} else if (g->m_state == AIR_PHASE) {
		push_draw(&g->m_Pushes);
	}
}

static void gs_handle_input(Screen *s, const TimeTracker *t)
{
	(void)t;
	GameScreen *g = (GameScreen *)s;
	if (!th_is_out(g->m_transition)) return;
	if (g->m_state == LOGO_DRAW) {
		if (g->m_logo) logo_handle_input(g->m_logo);
	} else if (g->m_state == CHARGE_PHASE) {
		if (contr_is_complete(&g->m_Contractions)) push_handle_input(&g->m_Pushes);
		else contr_handle_input(&g->m_Contractions);
	} else if (g->m_state == AIR_PHASE) {
		player_handle_input(g->m_scene.m_baby);
		if (g->m_scene.m_baby->m_bBabyStopped && game_peek_screen() == s) score_screen_new(g->m_scene.m_baby);
	}
	if ((g->m_state != LOGO_DRAW || !g->m_logo)
		&& (cm_pressed_start(cm_active_menu_index) || (cm_active_menu_index >= 0 && !cm_control_conn(cm_active_menu_index))))
		pause_screen_new(g->m_scene.m_baby);
}

static void gs_update(Screen *s, const TimeTracker *t)
{
	GameScreen *g = (GameScreen *)s;
	if (g->m_state == AIR_PHASE) g->updateGameTime = t;
	if (!th_is_out(g->m_transition)) th_update(g->m_transition, t);
	hs_update(&g->m_scene, t, g->m_state == AIR_PHASE);
	if (g->m_state == LOGO_DRAW) {
		if (g->m_logo) {
			logo_update(g->m_logo, t);
			if (logo_is_complete(g->m_logo)) g->m_state = CHARGE_PHASE;
		} else {
			g->m_iStartTimer -= t->m_iElapsedMilli;
			if (g->m_iStartTimer < 0) g->m_state = CHARGE_PHASE;
			if (g->m_iStartTimer < 300) spr_set_alpha(g->m_getReady, cs_maxf(0.0f, (float)(g->m_iStartTimer - 100) / 200.0f));
		}
	} else if (g->m_state == CHARGE_PHASE) {
		contr_update(&g->m_Contractions, t);
		push_update(&g->m_Pushes, t, contr_is_complete(&g->m_Contractions));
		if (push_is_complete(&g->m_Pushes)) {
			g->m_state = AIR_PHASE;
			player_launch(g->m_scene.m_baby, g->m_Pushes.m_vAngle, push_power(&g->m_Pushes));
			mmp_initialize("sounds/incompetech/Big Rock", true, true);
			mmp_fade_in(10.0f);
		}
	} else if (g->m_state == AIR_PHASE) {
		push_clear_update(&g->m_Pushes, t);
	}
	if (g->m_state == AIR_PHASE) gs_signal(g);
}

static void gs_on_regain_focus(Screen *s, const char *info)
{
	GameScreen *g = (GameScreen *)s;
	if (!strcmp(info, "Restart")) {
		snd_add_to_play(snd_get("sounds/freesound/65929__dobroide"), 1.0f, 0.0f, 0);
		gs_initialize(g, false);
	}
}

GameScreen *game_screen_new(void)
{
	GameScreen *g = xcalloc(1, sizeof *g);
	g->base.update = gs_update;
	g->base.draw = gs_draw;
	g->base.handle_input = gs_handle_input;
	g->base.on_regain_focus = gs_on_regain_focus;
	screen_base(&g->base, "GameScreen", false, false, false);
	// FirstLoad: preloads (pages are loaded on first use anyway; same set)
	static const char *const imgs[] = {
		"images/boyScore", "images/boyTips", "images/girlScore", "images/girlTips", "images/pausebg",
		"images/trophies/blonds", "images/trophies/docBlock", "images/trophies/eatingOut", "images/trophies/gotCrabs",
		"images/trophies/onBottom", "images/trophies/tripod", "images/trophies/brokenprotect", "images/trophies/deflower",
		"images/trophies/enlargement", "images/trophies/lightsout", "images/trophies/pill", "images/trophies/pumpIt",
		"images/trophies/ridebones", "images/trophies/seeinside", "images/trophies/stiffy", "images/trophies/strapon",
		"images/trophies/projectileDysfunc", "images/controllerButtons/A", "images/controllerButtons/B",
		"images/controllerButtons/X", "images/controllerButtons/Y",
	};
	for (size_t i = 0; i < sizeof imgs / sizeof *imgs; i++) sm_get_page(imgs[i], false);
	song_load("sounds/incompetech/Big Rock");
	pom_initialize(170.0f);
	hs_init(&g->m_scene);
	fs_sim_update(pom_sim, 1.0f / 60.0f);
	gpi_initialize();
	gs_initialize(g, true);
	g->thread_started = true;   // physicsThread.Start()
	g->startSim = false;
	g->m_bExit = false;
	return g;
}

// ----------------------------------------------------------------------------- SplashScreen
typedef struct {
	Screen base;
	RenderSprite *m_bg;
	Dino *m_dino;
	int timer;
	TransitionHelper *m_transition;
	bool m_bStarted;
} SplashScreen;

static void splash_draw(Screen *s, const TimeTracker *t)
{
	SplashScreen *sp = (SplashScreen *)s;
	sr_move_camera(vec2_div(sr_screen_dim(), 2.0f), 0.0f, 1.0f);
	sr_draw_render_sprite(sp->m_bg);
	dino_draw_updater(sp->m_dino, t);
	dino_draw(sp->m_dino, t);
	if (sp->timer <= 0) th_draw(sp->m_transition);
}

static void splash_update(Screen *s, const TimeTracker *t)
{
	SplashScreen *sp = (SplashScreen *)s;
	sp->m_bStarted = true;
	Vector2 wp = vec2_add(dino_world_position(sp->m_dino), vec2(t->m_fFractionOfSec * 300.0f, 0.0f));
	dino_set_world_position(sp->m_dino, wp);
	if (dino_world_position(sp->m_dino).X >= sr_screen_dim().X / 2.0f) {
		dino_set_world_position(sp->m_dino, vec2(sr_screen_dim().X / 2.0f, 412.0f));
		dino_set_anim_speed(sp->m_dino, dino_anim_speed(sp->m_dino) - t->m_fFractionOfSec * 0.6f);
		if (dino_anim_speed(sp->m_dino) < 0.01f) dino_set_anim_speed(sp->m_dino, 0.0f);
	}
	dino_update(sp->m_dino, t);
	if (sp->timer > 0) {
		sp->timer -= t->elapsed_ms;
		if (sp->timer <= 0) th_transition_in(sp->m_transition);
		return;
	}
	th_update(sp->m_transition, t);
	if (th_is_in(sp->m_transition)) {
		game_pop_screen("");
		game_load_global_options();
	}
}

static void no_input(Screen *s, const TimeTracker *t) { (void)s; (void)t; }

static void splash_new(int time_shown)
{
	SplashScreen *sp = xcalloc(1, sizeof *sp);
	sp->base.update = splash_update;
	sp->base.draw = splash_draw;
	sp->base.handle_input = no_input;
	screen_base(&sp->base, "SplashScreen", false, true, false);
	sp->m_transition = th_new();
	sp->m_bg = sm_get_sprite("images/backdrops/stegersaurusLogo", vec2_div(sr_screen_dim(), 2.0f), 1.0f);
	sp->m_bg->dc.m_vPosition = vec2_div(sr_screen_dim(), 2.0f);
	sp->m_dino = dino_new("outfits/others/stegersaurus/outfit");
	dino_set_animation(sp->m_dino, 1, 0);
	dino_set_world_position(sp->m_dino, vec2(-400.0f, 412.0f));
	dino_set_depth(sp->m_dino, 1.2f);
	sp->timer = time_shown;
	sp->m_bStarted = false;
}

// ---------------------------------------------------------------------------- LoadingScreen
typedef struct {
	Screen base;
	const char *m_sLoadString;
	RenderSprite *m_bg;
	PropPool *m_pool;
	char m_sLoadString2[64];
	char m_dots[8];
	float m_fTimer;
} LoadingScreen;

static void loading_draw(Screen *s, const TimeTracker *t)
{
	(void)t;
	LoadingScreen *l = (LoadingScreen *)s;
	Vector2 cam = sr_camera_position();
	l->m_bg->dc.m_vPosition = cam;
	spr_draw(l->m_bg);
	sr_draw_string(CASH_COUNT_FONT, l->m_sLoadString, vec2_sub(cam, vec2(sr_string_width(CASH_COUNT_FONT, l->m_sLoadString) / 2.0f, 70.0f)),
		C_WHITE, l->m_bg->dc.m_fDepth + 1.0f);
	sr_draw_string(CASH_COUNT_FONT, l->m_sLoadString2, vec2_sub(cam, vec2(sr_string_width(CASH_COUNT_FONT, l->m_sLoadString2) / 2.0f, 0.0f)),
		C_WHITE, l->m_bg->dc.m_fDepth + 1.0f);
}

static void loading_update(Screen *s, const TimeTracker *t)
{
	LoadingScreen *l = (LoadingScreen *)s;
	if (pool_is_complete_init(l->m_pool)) {
		spr_set_alpha(l->m_bg, l->m_bg->dc.m_fAlpha - t->m_fFractionOfSec);
		if (l->m_bg->dc.m_fAlpha <= 0.0f) {
			spr_set_alpha(l->m_bg, 0.0f);
			pool_reset_props(l->m_pool);
			game_pop_screen("");
			fs_sim_update(pom_sim, 1.0f / 60.0f);
		}
	}
	pool_update_init(l->m_pool);
	float num = pool_percent_loaded(l->m_pool);
	l->m_fTimer += t->m_fFractionOfSec;
	if (l->m_fTimer > 0.5f) {
		strcat(l->m_dots, ".");
		if (strlen(l->m_dots) > 3) l->m_dots[0] = 0;
		l->m_fTimer = 0.0f;
	}
	static const struct { float upto; const char *s; } steps[] = {
		{ 0.2f, "Fertilizing" }, { 0.3f, "Gestating" }, { 0.4f, "Breaking water" }, { 0.5f, "Finding overnight bag" },
		{ 0.6f, "Driving to hospital" }, { 0.7f, "Getting stuck in traffic" }, { 0.8f, "Entering admissions" },
		{ 1.0f, "Entering maternity ward" },
	};
	for (size_t i = 0; i < sizeof steps / sizeof *steps; i++)
		if (num <= steps[i].upto) {
			snprintf(l->m_sLoadString2, sizeof l->m_sLoadString2, "%s%s", steps[i].s, l->m_dots);
			break;
		}
}

static void loading_new(PropPool *pool)
{
	LoadingScreen *l = xcalloc(1, sizeof *l);
	l->base.update = loading_update;
	l->base.draw = loading_draw;
	l->base.handle_input = no_input;
	screen_base(&l->base, "LoadingScreen", false, true, false);
	l->m_bg = sm_get_sprite("images/whitesquare", sr_camera_position(), 1000.0f);
	l->m_bg->dc.m_cTint = C_BLACK;
	l->m_bg->dc.m_vSurfaceScale = vec2(1280.0f, 1280.0f);
	l->m_sLoadString = "LOADING, please wait...";
	snprintf(l->m_sLoadString2, sizeof l->m_sLoadString2, "Conceiving");
	l->m_pool = pool;
	l->m_fTimer = 0.0f;
}

// ------------------------------------------------------------------- for the port's options screen
bool game_options_ready(void)
{
	const Screen *top = game_peek_screen();
	if (pause_screen_on_list(top)) return true;
	const GameScreen *g = (const GameScreen *)top;
	if (top != m_stkScreens[0] || g->m_state != LOGO_DRAW || !g->m_logo || !th_is_out(g->m_transition)) return false;
	const LogoScreenHelper *l = g->m_logo;
	return l->m_iCompleteTimer <= 2500 ? cm_active_menu_index < 0 : !l->m_bIsComplete;
}

void game_avatar_changed(void)
{
	if (!m_avatar) return;
	m_avatar->male = game_avatar_male;
	m_avatar->height = game_avatar_height;
}

// ------------------------------------------------------------------- Game1 lifecycle
static int scr_w = 1280, scr_h = 720;

void game_init(int seed, bool widescreen)   // Game1() + Initialize + LoadContent
{
	if (!widescreen) { scr_w = 1024; scr_h = 768; }
	game_reset_avatar();
	game_set_options_default();          // Game1 constructor
	time_tracker_init(&m_tUpdateTracker);
	time_tracker_init(&m_tDrawTracker);
	cm_initialize();
	nscreens = 0;
	snd_master_volume = 0.7f;
	mp_is_repeating = false;             // LoadContent
	sr_initialize(scr_w, scr_h, seed);
	sm_initialize();
	GameScreen *g = game_screen_new();
	splash_new(5000);
	loading_new(g->m_scene.m_roomManager.m_propPool);
	sm_get_sprite("images/whitesquare", vec2(100.0f, 100.0f), 1.0f);   // m_fps
	sm_get_sprite("images/whitesquare", vec2(0.0f, 0.0f), 0.9f);       // screenSprite
	pm_initialize();
}

// Game1.ExitGame sets m_bExit; the next Game1.Update calls Game.Exit (and still runs to the end).
static bool m_bExitGame, exit_called;
void game_exit(void) { m_bExitGame = true; }
bool game_exit_called(void) { return exit_called; }

void game_update(int elapsed_ms)   // Game1.Update
{
	if (!m_bMessageDisplayed) m_iTimePlayed += elapsed_ms;
	if (m_bExitGame) exit_called = true;
	handle_save_load_options();
	time_tracker_update(&m_tUpdateTracker, elapsed_ms);
	cm_update_input(elapsed_ms);
	mmp_update(&m_tUpdateTracker, false);
	snd_update(&m_tUpdateTracker);
	Screen *top = m_stkScreens[nscreens - 1];
	top->handle_input(top, &m_tUpdateTracker);
	int num = nscreens - 1;
	while (m_stkScreens[num]->m_bHandleInputParentScreen) {
		num--;
		m_stkScreens[num]->handle_input(m_stkScreens[num], &m_tUpdateTracker);
	}
	top = m_stkScreens[nscreens - 1];
	top->update(top, &m_tUpdateTracker);
	num = nscreens - 1;
	while (m_stkScreens[num]->m_bUpdateParentScreen) {
		num--;
		m_stkScreens[num]->update(m_stkScreens[num], &m_tUpdateTracker);
	}
	pm_update(&m_tUpdateTracker);
	if (m_avatar) avatar_update(m_avatar);
}

void game_draw(int elapsed_ms)   // Game1.Draw
{
	time_tracker_update(&m_tDrawTracker, elapsed_ms);
	plat_sb_clear(rgba(33, 28, 43, 255));
	plat_sb_begin();
	int num = nscreens - 1;
	while (num >= 0 && m_stkScreens[num]->m_bDrawParentScreen) {
		num--;
		if (num >= 0) {
			sm_draw();
			plat_sb_end();
			plat_sb_begin();
			m_stkScreens[num]->draw(m_stkScreens[num], &m_tDrawTracker);
		}
	}
	sm_draw();
	plat_sb_end();
	plat_sb_begin();
	Screen *top = m_stkScreens[nscreens - 1];
	top->draw(top, &m_tDrawTracker);
	pm_draw();
	// Profiler.GetOutput() is "" in a release build: an empty string drawn at camera - (40, 220).
	sr_draw_string(OUTLINE_FONT, "", vec2_sub(sr_camera_position(), vec2(40.0f, 220.0f)), C_WHITE, 9000.0f);
	sm_draw();
	plat_sb_end();
}
