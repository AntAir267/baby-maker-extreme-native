// PlayerData/Player.cs, AwardPopup.cs, HospitalScene.cs, ContractionManager.cs, PushManager.cs and
// RenderLibrary's AnimatedRenderSprite.
#include "player.h"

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

// ---------------------------------------------------------------------- AnimatedRenderSprite
AnimatedRenderSprite *ars_new(RenderSprite **imgs, const float *times, int n, bool repeats)
{
	AnimatedRenderSprite *a = xcalloc(1, sizeof *a);
	a->count = n;
	a->m_lImages = xcalloc((size_t)n, sizeof *a->m_lImages);
	a->m_lTimes = xcalloc((size_t)n, sizeof *a->m_lTimes);
	memcpy(a->m_lImages, imgs, sizeof *imgs * (size_t)n);
	memcpy(a->m_lTimes, times, sizeof *times * (size_t)n);
	a->m_bRepeats = repeats;
	return a;
}

AnimatedRenderSprite *ars_new_grid(const char *img, float time_between, bool repeats, Rectangle s, int horiz, int vert, float depth)
{
	int n = horiz * vert, k = 0;
	RenderSprite **imgs = xcalloc((size_t)n, sizeof *imgs);
	float *times = xcalloc((size_t)n, sizeof *times);
	SpritePage *page = sm_get_page(img, false);
	float num = 0.0f;
	for (int i = 0; i < horiz; i++)
		for (int j = 0; j < vert; j++) {
			SpriteImage *si = xcalloc(1, sizeof *si);
			si->page = page;
			si->rect = rect(s.X + s.Width * i, s.Y + s.Height * j, s.Width, s.Height);
			imgs[k] = spr_new(si, vec2(0.0f, 0.0f), depth);
			num += time_between;
			times[k++] = num;
		}
	AnimatedRenderSprite *a = ars_new(imgs, times, n, repeats);
	free(imgs);
	free(times);
	return a;
}

void ars_set_alpha(AnimatedRenderSprite *a, float v) { for (int i = 0; i < a->count; i++) spr_set_alpha(a->m_lImages[i], v); }
void ars_set_position(AnimatedRenderSprite *a, Vector2 v) { for (int i = 0; i < a->count; i++) a->m_lImages[i]->dc.m_vPosition = v; }
void ars_set_rotation(AnimatedRenderSprite *a, float v) { for (int i = 0; i < a->count; i++) a->m_lImages[i]->dc.m_fRotation = v; }

void ars_update(AnimatedRenderSprite *a, const TimeTracker *t)
{
	a->m_fLastTimer = a->m_fTimer;
	a->m_fTimer += t->m_fFractionOfSec;
	if (a->m_bRepeats && a->m_lTimes[a->count - 1] < a->m_fTimer) {
		a->m_fLastTimer = 0.0f;
		a->m_fTimer -= a->m_lTimes[a->count - 1];
	}
}

void ars_draw(AnimatedRenderSprite *a)
{
	int idx = a->count - 1;
	for (int i = 0; i < a->count; i++)
		if (a->m_lTimes[i] > a->m_fTimer) { idx = i; break; }
	spr_draw(a->m_lImages[idx]);
}

// ------------------------------------------------------------------------------- AwardPopup
static int sm_iNumSpawned;

static AwardPopup *popup_new(PropType type)
{
	const char *name = NULL;
	switch (type) {
	case CRAB_MEAL: name = "images/trophies/gotCrabs"; break;
	case DOCTOR: case SURGEON: name = "images/trophies/docBlock"; break;
	case LUNCHLADY: name = "images/trophies/eatingOut"; break;
	case GURNEY: name = "images/trophies/onBottom"; break;
	case CRUTCHES: name = "images/trophies/tripod"; break;
	case RECEPTION_DESK: name = "images/trophies/blonds"; break;
	case LAB_MICROSCOPE_TABLE: name = "images/trophies/enlargement"; break;
	case BEDSIDE_TABLE_FLOWER: name = "images/trophies/deflower"; break;
	case SURGERY_LIGHT: name = "images/trophies/lightsout"; break;
	case BYPASS_MACHINE: name = "images/trophies/pumpIt"; break;
	case LAB_PILL_TABLE: name = "images/trophies/pill"; break;
	case SKELETON: name = "images/trophies/ridebones"; break;
	case LIMB_TABLE: name = "images/trophies/strapon"; break;
	case DEAD_BODY: name = "images/trophies/stiffy"; break;
	case XRAY: name = "images/trophies/seeinside"; break;
	case WALL: name = "images/trophies/brokenprotect"; break;
	default: break;
	}
	if (!name) { fprintf(stderr, "AwardPopup(%d): no sprite (the original throws here)\n", type); abort(); }
	AwardPopup *a = xcalloc(1, sizeof *a);
	a->m_spr = sm_get_sprite(name, vec2(0.0f, 0.0f), (float)(5000 + sm_iNumSpawned));
	a->m_vStartScale = a->m_spr->dc.m_vSurfaceScale;
	sm_iNumSpawned++;
	return a;
}

static void popup_update(AwardPopup *a, const TimeTracker *t)
{
	a->m_iTimer += t->m_iElapsedMilli;
	if (a->m_iTimer < 200)
		a->m_spr->dc.m_vSurfaceScale = vec2_mul(a->m_vStartScale, (float)sin((double)(2.0f * ((float)a->m_iTimer / 200.0f))));
	else if (a->m_iTimer < 1200)
		a->m_spr->dc.m_vSurfaceScale = a->m_vStartScale;
	else
		a->m_spr->dc.m_vSurfaceScale = vec2_mul(a->m_vStartScale, (float)cos((double)(2.0f * ((float)(a->m_iTimer - 1200) / 200.0f))));
	float rx = rl_get_rand(-5.0f, 5.0f), ry = rl_get_rand(-5.0f, 5.0f);
	a->m_spr->dc.m_vPosition = vec2_add(vec2_add(sr_camera_position(), vec2(0.0f, 200.0f)), vec2(rx, ry));
	a->m_spr->dc.m_fRotation = rl_get_rand(-0.05f, 0.05f);
}

static void popup_force_exit(AwardPopup *a) { if (a->m_iTimer < 1200) a->m_iTimer = 1200; }
static bool popup_is_active(const AwardPopup *a) { return a->m_iTimer < 1400; }

// ----------------------------------------------------------------------------------- Player
int player_distance(const Player *p) { return conv_i4(p->m_sprites[0]->dc.m_vPosition.X / 75.0f); }
Vector2 player_position(const Player *p) { return p->m_sprites[0]->dc.m_vPosition; }
int player_score(const Player *p) { return player_distance(p) + p->m_iCollisionPoints; }

void player_set_avatar(Player *p, bool value)   // Avatar setter: loads/drops the Xbox avatar
{
	extern void game_load_avatar(void);
	extern void game_reset_avatar(void);
	if (value != p->m_bAvatar && value) game_load_avatar();
	else if (value != p->m_bAvatar) game_reset_avatar();
	p->m_bAvatar = value;
}

static void init_props_decor(Player *p)
{
	static const Rectangle r[10] = {
		{ 25, 5, 82, 84 }, { 296, 5, 82, 84 }, { 112, 5, 82, 84 }, { 204, 5, 82, 84 }, { 13, 99, 92, 76 },
		{ 13, 181, 92, 76 }, { 122, 95, 100, 106 }, { 122, 211, 100, 106 }, { 230, 105, 83, 89 }, { 228, 106, 83, 87 },
	};
	static const int part[10] = { 1, 1, 1, 1, 3, 3, 0, 0, 2, 4 };
	static const float dd[10] = { 0.0005f, 0.0005f, 0.0004f, 0.0006f, 0.0001f, 0.0001f, 0.0001f, 0.0001f, 0.0001f, 0.0001f };
	p->m_sprites = p->m_physicsOutfit->m_sprites[0];
	for (int i = 0; i < 10; i++) {
		p->m_propDecor[i] = sm_get_sprite_rect("images/babyProps", r[i], vec2(0.0f, 0.0f), p->m_sprites[part[i]]->dc.m_fDepth + dd[i]);
		p->m_propDecorSprite[i] = part[i];
		p->m_propDecorEnabled[i] = false;
	}
	p->m_sex = "boy";
}

Player *player_new(void)
{
	Player *p = xcalloc(1, sizeof *p);
	p->m_physicsOutfit = outfit_create(1, "CreateBaby");
	p->m_objs = p->m_physicsOutfit->m_phyiscalRep;
	p->nobjs = p->m_physicsOutfit->nparts;
	outfit_reset_to_position(p->m_physicsOutfit, vec2(100.0f, 480.0f));
	outfit_set_depth(p->m_physicsOutfit, 100.0f);
	init_props_decor(p);
	player_initialize(p);
	for (int i = 0; i < p->nobjs; i++) {
		PhysicalRepresentation *o = p->m_objs[i];
		o->m_body->linear_drag_coefficient = 0.0f;
		o->m_geom->restitution_coefficient = 0.2f;
		o->m_geom->friction_coefficient = 0.5f;
		fs_body_set_mass(o->m_body, 1.0f);
		o->m_geom->collision_categories = FS_CAT_1;
		pom_add_player_geom(o->m_geom, p);
	}
	p->m_popSound = snd_get("sounds/pop");
	p->m_bAvatar = false;
	p->m_iLastDistance = 0;
	p->m_iLastScore = 0;
	return p;
}

void player_initialize(Player *p)
{
	extern bool game_avatar_is_male(void);
	if (rl_get_rand(0.0f, 1.0f) < 0.5f || (p->m_bAvatar && game_avatar_is_male())) {
		p->m_sex = "boy";
		if (p->m_propDecorEnabled[0] || p->m_propDecorEnabled[1]) { p->m_propDecorEnabled[0] = true; p->m_propDecorEnabled[1] = false; }
	} else {
		p->m_sex = "girl";
		if (p->m_propDecorEnabled[0] || p->m_propDecorEnabled[1]) { p->m_propDecorEnabled[0] = false; p->m_propDecorEnabled[1] = true; }
	}
	outfit_reset_to_position(p->m_physicsOutfit, vec2(100.0f, 477.0f));
	outfit_remove_static(p->m_physicsOutfit);
	p->m_bRevertData = false;
	for (int i = 0; i < p->nobjs; i++) p->m_vSavedVel[i] = vec2(0.0f, 0.0f);
	p->m_vVelMod = vec2(0.0f, 0.0f);
	p->m_bRevertVel = false;
	p->npopups = 0;
	p->m_diveSpr = sm_get_sprite("images/UI/diveButton", vec2(0.0f, 0.0f), LOGO_DEPTH);
	spr_set_alpha(p->m_diveSpr, 0.0f);
	p->m_boostSpr = sm_get_sprite("images/UI/boostButton", vec2(0.0f, 0.0f), LOGO_DEPTH);
	spr_set_alpha(p->m_boostSpr, 0.0f);
	p->m_flare1 = sm_get_sprite("images/UI/flare", vec2(0.0f, 0.0f), LOGO_DEPTH + 1.0f);
	spr_set_alpha(p->m_flare1, 0.0f);
	p->m_flare1->dc.m_vSurfaceScale = vec2(200.0f, 150.0f);
	p->m_flare2 = sm_get_sprite("images/UI/flare", vec2(0.0f, 0.0f), LOGO_DEPTH + 1.0f);
	spr_set_alpha(p->m_flare2, 0.0f);
	p->m_flare2->dc.m_vSurfaceScale = vec2(200.0f, 150.0f);
	p->m_iParticleTimer = 0;
	p->ndist = 0;
	p->m_bBabyStopped = false;
	p->m_bBabyLaunched = false;
	memset(p->m_typeCounts, 0, sizeof p->m_typeCounts);
	p->m_bBadBreathing = p->m_bBadAiming = p->m_bAimedHigh = p->m_bBadPushing = false;
	p->m_bCanDive = p->m_bCanLeap = false;
	p->m_iLeapTimer = p->m_iDiveTimer = 0;
	p->m_iLastDistance = 0;
	strcpy(p->m_MutatedDistanceString, "0");
	strcpy(p->m_MutatedScoreString, "0");
	p->m_iCollisionPoints = 0;
}

void player_launch(Player *p, Vector2 angle, float pow)
{
	float vol = cs_maxf(0.5f, cs_minf(pow / 1000.0f, 1.0f));
	snd_add_to_play(p->m_popSound, vol, rl_get_rand(-0.2f, 0.2f), 0);
	for (int i = 0; i < p->nobjs; i++) pr_apply_impulse(p->m_objs[i], vec2_mul(angle, pow));
	p->ndist = 0;
	p->m_bBabyStopped = false;
	p->m_bBabyLaunched = true;
}

static bool len_lt10(Vector2 a, Vector2 b) { return vec2_length(vec2_sub(a, b)) < 10.0f; }

static void number_string(char *out, size_t n, int v, const char *one, const char *many)
{
	snprintf(out, n, "%d%s", v, v != 1 ? many : one);
}

void player_update(Player *p, const TimeTracker *t, bool active)
{
	(void)active;
	outfit_update(p->m_physicsOutfit, t);
	Vector2 val = vec2(0.0f, 0.0f);
	for (int i = 0; i < p->nobjs; i++) val = vec2_add(val, pr_velocity(p->m_objs[i]));
	val = vec2_div(val, (float)p->nobjs);
	int d2000 = player_distance(p) / 2000;
	float num = (float)(1000 + (1 < d2000 ? 1 : d2000) * 1000);
	float num2 = 1.0f + 0.5f * ((1000.0f - num) / 1000.0f);
	if (p->m_bRevertData) {
		p->m_bRevertData = false;
		for (int j = 0; j < p->nobjs; j++) pr_set_velocity(p->m_objs[j], p->m_vSavedVel[j]);
		float num3 = cs_maxf((num - cs_maxf(0.0f, val.X)) / num * 400.0f, 0.0f) * num2;
		if (val.Y > 0.0f) {
			for (int k = 0; k < p->nobjs; k++) {
				float num4 = cs_maxf(-400.0f, cs_minf(-0.4f * pr_velocity(p->m_objs[k]).Y, -150.0f));
				pr_set_velocity(p->m_objs[k], vec2(pr_velocity(p->m_objs[k]).X + num3, num4));
			}
			val.Y = 0.0f - val.Y;
		} else {
			for (int l = 0; l < p->nobjs; l++) {
				float num5 = cs_minf(pr_velocity(p->m_objs[l]).Y, -150.0f);
				pr_set_velocity(p->m_objs[l], vec2(pr_velocity(p->m_objs[l]).X + num3, num5));
			}
		}
	}
	if (val.Y <= 0.0f) p->m_vVelMod = vec2(0.0f, 0.0f);
	// (m_bRevertVel is never set.)
	int keep = 0;
	for (int n = 0; n < p->npopups; n++) {
		popup_update(p->m_popups[n], t);
		if (popup_is_active(p->m_popups[n])) p->m_popups[keep++] = p->m_popups[n];
		else free(p->m_popups[n]);
	}
	p->npopups = keep;
	// The stop check: a ring of the last 180 positions of sprite 0.
	p->m_distTravelledPerSec[p->ndist++] = player_position(p);
	if (p->ndist > 180) {
		memmove(p->m_distTravelledPerSec, p->m_distTravelledPerSec + 1, sizeof(Vector2) * 180);
		p->ndist = 180;
	}
	bool stopped = false;
	if (p->ndist == 180) {
		Vector2 *s = p->m_distTravelledPerSec;
		if (!p->m_bCanDive && !p->m_bCanLeap && p->m_iDiveTimer <= 0 && p->m_iLeapTimer <= 0 && len_lt10(s[120], s[179]))
			stopped = true;
		else if ((p->m_bCanLeap || p->m_bCanDive) && len_lt10(s[0], s[59]) && len_lt10(s[60], s[119]) && len_lt10(s[120], s[179]))
			stopped = true;
	}
	p->m_bBabyStopped = stopped;
	for (int k = 0; k < 10; k++) {
		RenderSprite *s = p->m_sprites[p->m_propDecorSprite[k]];
		p->m_propDecor[k]->m_vOrigin = s->m_vOrigin;
		p->m_propDecor[k]->dc.m_vPosition = s->dc.m_vPosition;
		p->m_propDecor[k]->dc.m_fRotation = s->dc.m_fRotation;
	}
	if (sr_avatar) {   // the avatar takes the baby's place, posed from its sprites
		float r0 = p->m_sprites[0]->dc.m_fRotation;
		avatar_set_rotations(sr_avatar, p->m_sprites[1]->dc.m_fRotation - r0, p->m_sprites[3]->dc.m_fRotation - r0,
			p->m_sprites[2]->dc.m_fRotation - r0, r0, vec2_sub(sr_camera_position(), p->m_sprites[0]->dc.m_vPosition), 1001.0f);
		sr_avatar->m_bShouldDraw = p->m_bBabyLaunched;
	}
	if (p->m_iLeapTimer > 0) {
		p->m_iLeapTimer -= t->m_iElapsedMilli;
		if (p->m_iLeapTimer > 0 && pr_position(p->m_objs[0]).Y > -50.0f) {
			float num8 = 1300.0f;
			p->m_iParticleTimer += t->m_iElapsedMilli;
			if (p->m_iParticleTimer > 60) {
				p->m_iParticleTimer -= 60;
				// new Color((Blue.ToVector3() + White.ToVector3()) / 2f)
				outfit_generate_particles(p->m_physicsOutfit, color_from_vec3((0.0f + 1.0f) / 2.0f, (0.0f + 1.0f) / 2.0f, (1.0f + 1.0f) / 2.0f));
			}
			if (pr_velocity(p->m_objs[0]).Y > -1000.0f)
				for (int i = 0; i < p->nobjs; i++) {
					float num10 = cs_maxf((num - cs_maxf(0.0f, val.X)) / num, 0.0f) * num2;
					Vector2 v7 = vec2_normalize(vec2(1.0f, -0.8f));
					v7.X *= num10;
					if (val.Y > 0.0f) pr_set_velocity(p->m_objs[i], vec2(pr_velocity(p->m_objs[i]).X, 0.0f));
					pr_set_velocity(p->m_objs[i], vec2_add(pr_velocity(p->m_objs[i]), vec2_mul(vec2_mul(v7, t->m_fFractionOfSec), num8)));
				}
		}
	}
	if (p->m_iDiveTimer > 0) {
		p->m_iDiveTimer -= t->m_iElapsedMilli;
		if (p->m_iDiveTimer > 0) {
			float num11 = 1500.0f;
			if (pr_position(p->m_objs[0]).Y < 600.0f) {
				p->m_iParticleTimer += t->m_iElapsedMilli;
				if (p->m_iParticleTimer > 60) {
					p->m_iParticleTimer -= 60;
					outfit_generate_particles(p->m_physicsOutfit, color_from_vec3((0.0f + 1.0f) / 2.0f, (1.0f + 1.0f) / 2.0f, (0.0f + 1.0f) / 2.0f));
				}
				if (pr_velocity(p->m_objs[0]).Y < 1000.0f) {
					Vector2 dv = vec2_mul(vec2_mul(vec2(0.0f, 1.0f), t->m_fFractionOfSec), num11);
					p->m_vVelMod = vec2_add(p->m_vVelMod, dv);
					for (int i = 0; i < p->nobjs; i++)
						pr_set_velocity(p->m_objs[i], vec2_add(pr_velocity(p->m_objs[i]), vec2_mul(vec2_mul(vec2(0.0f, 1.0f), t->m_fFractionOfSec), num11)));
				}
			}
		}
	}
	if (p->m_iLastDistance != player_distance(p)) {
		p->m_iLastDistance = player_distance(p);
		number_string(p->m_MutatedDistanceString, sizeof p->m_MutatedDistanceString, p->m_iLastDistance, " foot", " feet");
	}
	if (p->m_iLastScore == player_score(p)) return;
	p->m_iLastScore = player_score(p);
	number_string(p->m_MutatedScoreString, sizeof p->m_MutatedScoreString, p->m_iLastScore, " point", " points");
}

static void fade(RenderSprite *s, bool up, float dt)
{
	spr_set_alpha(s, s->dc.m_fAlpha + (up ? dt * 6.0f : -(dt * 6.0f)));
}

void player_draw(Player *p, const TimeTracker *t)
{
	float dt = t->m_fFractionOfSec;
	if (!p->m_bAvatar) {
		outfit_draw(p->m_physicsOutfit);
		for (int i = 0; i < 10; i++)
			if (p->m_propDecorEnabled[i]) spr_draw(p->m_propDecor[i]);
	}
	for (int j = 0; j < p->npopups; j++) spr_draw(p->m_popups[j]->m_spr);
	Vector2 cam = sr_camera_position();
	p->m_boostSpr->dc.m_vPosition = vec2_sub(cam, vec2(-300.0f, 250.0f));
	p->m_flare1->dc.m_vPosition = p->m_boostSpr->dc.m_vPosition;
	p->m_diveSpr->dc.m_vPosition = vec2_sub(cam, vec2(-300.0f, 200.0f));
	p->m_flare2->dc.m_vPosition = p->m_diveSpr->dc.m_vPosition;
	RenderSprite *btn[2] = { p->m_diveSpr, p->m_boostSpr }, *flare[2] = { p->m_flare2, p->m_flare1 };
	bool can[2] = { p->m_bCanDive, p->m_bCanLeap };
	for (int k = 0; k < 2; k++) {
		fade(btn[k], can[k], dt);
		if (btn[k]->dc.m_fAlpha < 0.0f) spr_set_alpha(btn[k], 0.0f);
		else if (btn[k]->dc.m_fAlpha > 1.0f) spr_set_alpha(btn[k], 1.0f);
		if (btn[k]->dc.m_fAlpha == 1.0f || !can[k]) {
			spr_set_alpha(flare[k], flare[k]->dc.m_fAlpha - dt * 6.0f);
			if (flare[k]->dc.m_fAlpha < 0.0f) spr_set_alpha(flare[k], 0.0f);
		} else if (can[k]) {
			spr_set_alpha(flare[k], btn[k]->dc.m_fAlpha);
		}
	}
	spr_draw(p->m_flare1);
	spr_draw(p->m_flare2);
	spr_draw(p->m_boostSpr);
	spr_draw(p->m_diveSpr);
	Vector2 base = vec2_add(cam, vec2_mul(sr_screen_dim(), 0.4f));
	sr_draw_string_size(GRUNGE_FONT, p->m_MutatedDistanceString, vec2_sub(base, vec2(200.0f, 60.0f)), C_BLACK, vec2(1.0f, 1.0f), false, LOGO_DEPTH);
	sr_draw_string_size(GRUNGE_FONT, p->m_MutatedScoreString, vec2_sub(base, vec2(200.0f, 30.0f)), C_BLACK, vec2(1.0f, 1.0f), false, LOGO_DEPTH);
}

void player_handle_input(Player *p)
{
	if (cm_pressed_button(cm_active_menu_index, BTN_X)) {
		if (p->m_bCanLeap) {
			p->m_bCanLeap = false;
			p->m_iLeapTimer = 500;
			p->m_iDiveTimer = 0;
		}
	} else if (cm_pressed_button(cm_active_menu_index, BTN_A) && p->m_bCanDive) {
		p->m_bCanDive = false;
		p->m_iDiveTimer = 1000;
		p->m_iLeapTimer = 0;
	}
}

void player_save_frame_data(Player *p, PropType type)
{
	p->m_iDiveCharge = 5000;
	for (int i = 0; i < p->nobjs; i++) p->m_vSavedVel[i] = pr_velocity(p->m_objs[i]);
	p->m_bRevertData = true;
	for (int j = 0; j < p->npopups; j++) popup_force_exit(p->m_popups[j]);
	if (p->npopups < 64) p->m_popups[p->npopups++] = popup_new(type);
	p->m_typeCounts[type]++;
	cm_set_vibration(cm_active_menu_index, 0.3f);
	p->m_bCanDive = true;
	p->m_bCanLeap = true;
	if (p->m_iLeapTimer > 0) p->m_iLeapTimer = 1;
	if (p->m_iDiveTimer > 0) p->m_iDiveTimer = 1;
	p->m_iCollisionPoints += 30;
}

// ---------------------------------------------------------------------------- HospitalScene
void hs_init(HospitalScene *h)
{
	PhysicalRepresentation **objs[4] = { &h->m_obj, &h->m_objRoof, &h->m_obj2, &h->m_objRoof2 };
	static const Rectangle r[4] = { { 0, 668, 3000, 100 }, { 0, -232, 3000, 100 }, { 3000, 668, 3000, 100 }, { 3000, -232, 3000, 100 } };
	for (int i = 0; i < 4; i++) {
		PhysicalRepresentation *o = pr_new_rect(r[i], FS_CAT_3);
		pr_set_static(o, true);
		o->m_geom->friction_coefficient = (i & 1) ? 0.0f : 0.5f;
		o->m_geom->restitution_coefficient = 0.5f;
		fs_body_set_mass(o->m_body, 1.0f);
		*objs[i] = o;
	}
	h->m_baby = player_new();
	rm_init(&h->m_roomManager);
}

void hs_initialize(HospitalScene *h)
{
	player_initialize(h->m_baby);
	rm_initialize(&h->m_roomManager);
	pr_set_position(h->m_obj, vec2(1500.0f, pr_position(h->m_obj).Y));
	pr_set_position(h->m_objRoof, vec2(1500.0f, pr_position(h->m_objRoof).Y));
	pr_set_position(h->m_obj2, vec2(pr_position(h->m_obj).X + 3000.0f, pr_position(h->m_obj).Y));
	pr_set_position(h->m_objRoof2, vec2(pr_position(h->m_objRoof).X + 3000.0f, pr_position(h->m_objRoof).Y));
	pr_reset_simulation(h->m_obj);
	pr_reset_simulation(h->m_objRoof);
	pr_reset_simulation(h->m_obj2);
	pr_reset_simulation(h->m_objRoof2);
}

void hs_update(HospitalScene *h, const TimeTracker *t, bool active)
{
	Vector2 pos = player_position(h->m_baby);
	pos = vec2(cs_maxf(pos.X + 200.0f, sr_screen_dim().X / 2.0f), cs_minf(pos.Y + 200.0f, sr_screen_dim().Y / 2.0f));
	sr_move_camera(pos, 0.0f, 1.0f);
	player_update(h->m_baby, t, active);
	if (sr_camera_position().X > pr_position(h->m_obj2).X) {
		PhysicalRepresentation *obj = h->m_obj, *objRoof = h->m_objRoof;
		Vector2 p2 = pr_position(h->m_obj2), p3 = pr_position(h->m_objRoof2);
		h->m_obj = h->m_obj2;
		h->m_objRoof = h->m_objRoof2;
		fs_body_reset_dynamics(h->m_obj->m_geom->body);
		fs_body_reset_dynamics(h->m_objRoof->m_geom->body);
		pr_set_position(h->m_obj, p2);
		pr_set_position(h->m_objRoof, p3);
		h->m_obj2 = obj;
		fs_body_reset_dynamics(h->m_obj2->m_geom->body);
		pr_set_position(h->m_obj2, vec2_add(pr_position(h->m_obj), vec2(3000.0f, 0.0f)));
		h->m_objRoof2 = objRoof;
		fs_body_reset_dynamics(h->m_objRoof2->m_geom->body);
		pr_set_position(h->m_objRoof2, vec2_add(pr_position(h->m_objRoof), vec2(3000.0f, 0.0f)));
	}
	if (sr_camera_position().X < pr_position(h->m_obj).X) {
		PhysicalRepresentation *obj2 = h->m_obj, *objRoof2 = h->m_objRoof;
		Vector2 p4 = pr_position(h->m_obj), p5 = pr_position(h->m_objRoof);
		h->m_obj = h->m_obj2;
		fs_body_reset_dynamics(h->m_obj->m_geom->body);
		pr_set_position(h->m_obj, vec2_sub(pr_position(obj2), vec2(3000.0f, 0.0f)));
		h->m_objRoof = h->m_objRoof2;
		fs_body_reset_dynamics(h->m_objRoof->m_geom->body);
		pr_set_position(h->m_objRoof, vec2_sub(pr_position(objRoof2), vec2(3000.0f, 0.0f)));
		h->m_obj2 = obj2;
		h->m_objRoof2 = objRoof2;
		fs_body_reset_dynamics(h->m_obj2->m_geom->body);
		fs_body_reset_dynamics(h->m_objRoof2->m_geom->body);
		pr_set_position(h->m_obj2, p4);
		pr_set_position(h->m_objRoof2, p5);
	}
	rm_update(&h->m_roomManager, t, h->m_baby);
}

void hs_draw(HospitalScene *h, const TimeTracker *t, bool active)
{
	if (active) player_draw(h->m_baby, t);
	rm_draw(&h->m_roomManager);
}

// ------------------------------------------------------------------------------ PushManager
static float tex_h(const RenderSprite *s) { return (float)s->m_pImage->page->height; }

void push_init(PushManager *m, Player *p)
{
	memset(m, 0, sizeof *m);
	m->m_player = p;
	m->m_iPushPrequel = 2500;
	Vector2 c = vec2_div(sr_screen_dim(), 2.0f);
	m->pushPos = c;
	m->m_sprStrength = sm_get_sprite("images/UI/pressureData", vec2_add(c, vec2(370.0f, -100.0f)), CONTR_SIDE_DEPTH);
	m->m_sprStrengthBg = sm_get_sprite("images/UI/pressureBack", vec2_add(c, vec2(370.0f, -100.0f)), CONTR_SIDE_DEPTH - 0.1f);
	m->m_sprTime = sm_get_sprite("images/UI/timerGoo", vec2_add(c, vec2(250.0f, -60.0f)), CONTR_SIDE_DEPTH);
	m->m_sprTimeBg = sm_get_sprite("images/UI/timerBack", vec2_add(c, vec2(250.0f, -60.0f)), CONTR_SIDE_DEPTH - 0.1f);
	m->m_sprTimeFg = sm_get_sprite("images/UI/timerFront", vec2_add(c, vec2(250.0f, -60.0f)), CONTR_SIDE_DEPTH + 0.1f);
	m->m_pushParticle = sm_get_image("images/whitesquare");
	m->m_fPow = 10.0f;
	m->m_fTime = 0.0f;
	spr_set_alpha(m->m_sprTime, 0.0f);
	spr_set_alpha(m->m_sprTimeBg, 0.0f);
	spr_set_alpha(m->m_sprTimeFg, 0.0f);
	spr_set_alpha(m->m_sprStrength, 0.0f);
	spr_set_alpha(m->m_sprStrengthBg, 0.0f);
	m->m_pushImg = ars_new_grid("images/buttons2", 0.1f, true, rect(0, 0, 200, 100), 1, 2, LOGO_DEPTH);
	ars_set_position(m->m_pushImg, m->pushPos);
	m->m_sprPushPrepare = sm_get_sprite("images/UI/preparemash", vec2_add(m->pushPos, vec2(0.0f, 150.0f)), LOGO_DEPTH);
	spr_set_alpha(m->m_sprPushPrepare, 0.0f);
	m->m_sprPush = sm_get_sprite("images/UI/mash", vec2_add(m->pushPos, vec2(0.0f, 200.0f)), LOGO_DEPTH);
	spr_set_alpha(m->m_sprPush, 0.0f);
	ars_set_alpha(m->m_pushImg, 0.0f);
	m->m_eActivateSound = snd_get("sounds/freesound/grunt_15921__pitx__Grito_07");
	p->m_bBadBreathing = true;
	p->m_bBadPushing = true;
}

float push_power(const PushManager *m)
{
	float num = 1.0f - m->m_fPow / (tex_h(m->m_sprStrength) * 5.0f);
	return m->m_fPow * (1.0f - num * num);
}

void push_draw(PushManager *m)
{
	spr_draw(m->m_sprStrength);
	spr_draw(m->m_sprTime);
	spr_draw(m->m_sprTimeBg);
	spr_draw(m->m_sprTimeFg);
	spr_draw(m->m_sprStrengthBg);
	spr_draw(m->m_sprPushPrepare);
	ars_draw(m->m_pushImg);
	spr_draw(m->m_sprPush);
}

static void push_iterate_pow(PushManager *m)
{
	float num = 0.5f;
	m->m_fPow += 3.0f * num * 80.0f;
	AnimateParticle *pa = pm_get_particle();
	float rx = rl_get_rand(-20.0f, 20.0f);
	Vector2 start = vec2_sub(m->m_sprStrength->dc.m_vPosition, vec2(rx, m->m_sprStrength->dc.m_vSurfaceScale.Y / 2.0f));
	int life = conv_i4(rl_get_rand(400.0f, 1300.0f));
	float vx = rl_get_rand(-100.0f, 100.0f), vy = rl_get_rand(-200.0f, 0.0f);
	float rot = rl_get_rand(0.0f, 3.14f);
	Color lime = rgba(0, 255, 0, 255);
	particle_init(pa, m->m_pushParticle, start, m->m_sprStrength->dc.m_fDepth + 0.1f, life, vec2(vx, vy), true, lime, lime,
		10.0f, 10.0f, false, vec2(0.0f, 200.0f), rot, 0.0f, vec2(0.0f, 0.0f));
	if (m->m_fPow > 400.0f) m->m_player->m_bBadPushing = false;
}

void push_handle_input(PushManager *m)
{
	if (m->m_iPushPrequel <= 0 && cm_pressed_button(cm_active_menu_index, BTN_B)) push_iterate_pow(m);
	m->m_vAngle = vec2((float)cos(-0.30000001192092896), (float)sin(-0.30000001192092896));
}

static void push_lower_pow(PushManager *m, const TimeTracker *t)
{
	float num = cs_minf(1.0f, m->m_fPow / (tex_h(m->m_sprStrength) * 5.0f));
	m->m_fPow -= 800.0f * num * t->m_fFractionOfSec;
	if (m->m_fPow < 10.0f) m->m_fPow = 10.0f;
}

void push_iterate_timer(PushManager *m, float time)
{
	m->m_fTime += time;
	if (m->m_fTime > 1.0f) m->m_player->m_bBadBreathing = false;
}

static void push_update_meter_scales(PushManager *m, const TimeTracker *t)
{
	RenderSprite *st = m->m_sprTime;
	float num = tex_h(st);
	// SpriteImage.Height setter: (int)value
	if (st->dc.m_vSurfaceScale.Y < m->m_fTime * 50.0f) {
		st->m_pImage->rect.Height = conv_i4((float)st->m_pImage->rect.Height + t->m_fFractionOfSec * 250.0f);
		st->dc.m_vSurfaceScale = vec2_add(st->dc.m_vSurfaceScale, vec2(0.0f, t->m_fFractionOfSec * 250.0f));
	}
	if (st->dc.m_vSurfaceScale.Y >= m->m_fTime * 50.0f) {
		st->m_pImage->rect.Height = conv_i4(m->m_fTime * 50.0f);
		st->dc.m_vSurfaceScale = vec2(st->dc.m_vSurfaceScale.X, m->m_fTime * 50.0f);
	}
	if (st->dc.m_vSurfaceScale.Y >= num) {
		st->m_pImage->rect.Height = conv_i4(num);
		st->dc.m_vSurfaceScale = vec2(st->dc.m_vSurfaceScale.X, num);
	}
	RenderSprite *ss = m->m_sprStrength;
	m->m_fPow = cs_minf(tex_h(ss) * 5.0f, m->m_fPow);
	ss->m_pImage->rect.Height = conv_i4(m->m_fPow / 5.0f);
	ss->m_pImage->rect.Y = conv_i4(tex_h(ss) - (float)ss->m_pImage->rect.Height);
	ss->dc.m_vSurfaceScale = vec2(ss->dc.m_vSurfaceScale.X, m->m_fPow / 5.0f);
}

static void push_update_meter_positions(PushManager *m)
{
	m->m_sprTime->dc.m_vPosition = vec2_add(m->m_sprTimeBg->dc.m_vPosition,
		vec2(0.0f, m->m_sprTimeBg->dc.m_vSurfaceScale.Y / 2.0f - 143.0f - m->m_sprTime->dc.m_vSurfaceScale.Y / 2.0f));
	m->m_sprStrength->dc.m_vPosition = vec2_add(m->m_sprStrengthBg->dc.m_vPosition,
		vec2(0.0f, (float)(m->m_sprStrength->m_pImage->page->height / 2) - m->m_sprStrength->dc.m_vSurfaceScale.Y / 2.0f));
}

void push_update(PushManager *m, const TimeTracker *t, bool done)
{
	float dt = t->m_fFractionOfSec;
	if (done) {
		if (m->m_iPushPrequel > 0) {
			m->m_iPushPrequel -= t->m_iElapsedMilli;
			ars_set_position(m->m_pushImg, m->pushPos);
			ars_set_rotation(m->m_pushImg, 0.0f);
			spr_set_alpha(m->m_sprPushPrepare, m->m_sprPushPrepare->dc.m_fAlpha + dt * 5.0f);
			if (m->m_sprPushPrepare->dc.m_fAlpha > 1.0f) spr_set_alpha(m->m_sprPushPrepare, 1.0f);
			if (m->m_iPushPrequel < 300) spr_set_alpha(m->m_sprPushPrepare, (float)m->m_iPushPrequel / 300.0f);
			ars_set_alpha(m->m_pushImg, m->m_sprPushPrepare->dc.m_fAlpha);
		} else {
			spr_set_alpha(m->m_sprPushPrepare, m->m_sprPushPrepare->dc.m_fAlpha - dt * 5.0f);
			if (m->m_sprPushPrepare->dc.m_fAlpha < 0.0f) spr_set_alpha(m->m_sprPushPrepare, 0.0f);
			ars_set_alpha(m->m_pushImg, 1.0f);
			spr_set_alpha(m->m_sprPush, 1.0f);
			float prev = m->m_fTime;
			m->m_fTime -= dt;
			float a = rl_get_rand(-5.0f, 5.0f), b = rl_get_rand(-5.0f, 5.0f);
			ars_set_position(m->m_pushImg, vec2_add(m->pushPos, vec2(a, b)));
			ars_set_rotation(m->m_pushImg, rl_get_rand(-0.1f, 0.1f));
			a = rl_get_rand(-5.0f, 5.0f);
			b = rl_get_rand(-5.0f, 5.0f) + 150.0f;
			m->m_sprPush->dc.m_vPosition = vec2_add(m->pushPos, vec2(a, b));
			m->m_sprPush->dc.m_fRotation = rl_get_rand(-0.1f, 0.1f);
			if (m->m_fTime < 0.9f && prev >= 0.9f) snd_add_to_play(m->m_eActivateSound, 1.0f, 0.0f, 0);
			push_lower_pow(m, t);
			cm_set_flat_vibration(cm_active_menu_index, m->m_fPow / 100.0f);
		}
	}
	spr_set_alpha(m->m_sprTime, m->m_sprTime->dc.m_fAlpha + dt * 3.0f);
	if (m->m_sprTime->dc.m_fAlpha > 1.0f) spr_set_alpha(m->m_sprTime, 1.0f);
	float al = m->m_sprTime->dc.m_fAlpha;
	spr_set_alpha(m->m_sprTimeBg, al);
	spr_set_alpha(m->m_sprTimeFg, al);
	spr_set_alpha(m->m_sprStrengthBg, al);
	spr_set_alpha(m->m_sprStrength, al);
	ars_update(m->m_pushImg, t);
	push_update_meter_scales(m, t);
	push_update_meter_positions(m);
}

void push_clear_update(PushManager *m, const TimeTracker *t)
{
	spr_set_alpha(m->m_sprTime, m->m_sprTime->dc.m_fAlpha - t->m_fFractionOfSec * 5.0f);
	if (m->m_sprTime->dc.m_fAlpha < 0.0f) spr_set_alpha(m->m_sprTime, 0.0f);
	float al = m->m_sprTime->dc.m_fAlpha;
	spr_set_alpha(m->m_sprTimeBg, al);
	spr_set_alpha(m->m_sprTimeFg, al);
	spr_set_alpha(m->m_sprStrengthBg, al);
	spr_set_alpha(m->m_sprStrength, al);
	spr_set_alpha(m->m_sprPush, al);
	ars_set_alpha(m->m_pushImg, al);
}

// ----------------------------------------------------------------------- ContractionManager
void contr_init(ContractionManager *c, PushManager *m)
{
	memset(c, 0, sizeof *c);
	c->m_pushManager = m;
	Vector2 h = vec2_div(sr_screen_dim(), 2.0f);
	c->m_fTimePassed = 0.0f;
	c->m_breathing = sm_get_sprite("images/UI/keeprhythm", vec2_add(h, vec2(0.0f, 100.0f)), LOGO_DEPTH);
	c->m_sprLeft = sm_get_sprite("images/UI/LeftTrigger", vec2_add(h, vec2(-130.0f, -100.0f)), CONTR_SIDE_DEPTH);
	c->m_sprRight = sm_get_sprite("images/UI/RightTrigger", vec2_add(h, vec2(130.0f, -100.0f)), CONTR_SIDE_DEPTH);
	c->m_sprMarker = sm_get_sprite("images/UI/contractionMarker", vec2_add(h, vec2(0.0f, -100.0f)), CONTR_MARKER_DEPTH);
	c->m_sprBar = sm_get_sprite("images/UI/contractionBar", vec2_add(h, vec2(0.0f, -100.0f)), CONTR_SIDE_DEPTH - 0.1f);
	c->m_sprBar->dc.m_vSurfaceScale = vec2(c->m_sprRight->dc.m_vPosition.X - c->m_sprLeft->dc.m_vPosition.X, c->m_sprBar->dc.m_vSurfaceScale.Y);
	c->m_particle = sm_get_image("images/UI/contractionParticle");
	spr_set_alpha(c->m_sprLeft, 0.0f);
	spr_set_alpha(c->m_sprRight, 0.0f);
	spr_set_alpha(c->m_sprMarker, 0.0f);
	spr_set_alpha(c->m_sprBar, 0.0f);
	spr_set_alpha(c->m_breathing, 0.0f);
	c->m_iDir = 1;
	c->m_fSpeedMove = (c->m_sprRight->dc.m_vPosition.X - c->m_sprLeft->dc.m_vPosition.X) / 0.6f;
	c->m_breathSound[0] = snd_get("sounds/freesound/breathin_7805__hanstimm__z1");
	c->m_breathSound[1] = snd_get("sounds/freesound/breathout_7805__hanstimm__z1");
}

void contr_draw(ContractionManager *c)
{
	spr_draw(c->m_sprLeft);
	spr_draw(c->m_sprRight);
	spr_draw(c->m_sprMarker);
	spr_draw(c->m_sprBar);
	spr_draw(c->m_breathing);
}

static void contr_press(ContractionManager *c, RenderSprite *side, bool *activated)
{
	float num = fabsf(side->dc.m_vPosition.X - c->m_sprMarker->dc.m_vPosition.X);
	float q = cs_maxf(0.0f, 130.0f - num) / 130.0f;
	q = 1.0f - (1.0f - q) * (1.0f - q);
	push_iterate_timer(c->m_pushManager, q * 0.4f);
	if (num < 130.0f && !*activated) {
		*activated = true;
		for (int i = 0; (float)i < q * 30.0f; i++) {
			AnimateParticle *pa = pm_get_particle();
			int life = conv_i4(rl_get_rand(400.0f, 1300.0f));
			float vx = rl_get_rand(-100.0f, 100.0f), vy = rl_get_rand(-200.0f, 0.0f);
			float rot = rl_get_rand(0.0f, 3.14f);
			particle_init(pa, c->m_particle, side->dc.m_vPosition, side->dc.m_fDepth + 0.1f, life, vec2(vx, vy), true,
				C_WHITE, C_WHITE, 10.0f, 100.0f, false, vec2(0.0f, 200.0f), rot, 0.0f, vec2(0.0f, 0.0f));
		}
	}
}

void contr_handle_input(ContractionManager *c)
{
	int a = cm_active_menu_index;
	if (cm_pressed_button(a, BTN_LT) || cm_pressed_button(a, BTN_LB)) contr_press(c, c->m_sprLeft, &c->m_bActivatedLeft);
	if (cm_pressed_button(a, BTN_RT) || cm_pressed_button(a, BTN_RB)) contr_press(c, c->m_sprRight, &c->m_bActivatedRight);
}

void contr_update(ContractionManager *c, const TimeTracker *t)
{
	float dt = t->m_fFractionOfSec;
	if (!contr_is_complete(c)) {
		c->m_fTimePassed += dt;
		spr_set_alpha(c->m_sprLeft, cs_minf(1.0f, c->m_fTimePassed / 0.2f));
		c->m_fSpeedMove = (c->m_sprRight->dc.m_vPosition.X - c->m_sprLeft->dc.m_vPosition.X)
			/ ((1.0f - c->m_fTimePassed / 6.5f) * 0.6f + c->m_fTimePassed / 6.5f * 0.3f);
		c->m_sprMarker->dc.m_vPosition = vec2_add(c->m_sprMarker->dc.m_vPosition, vec2(dt * c->m_fSpeedMove * (float)c->m_iDir, 0.0f));
		if (c->m_iDir > 0 && c->m_sprMarker->dc.m_vPosition.X > c->m_sprRight->dc.m_vPosition.X) {
			c->m_iDir = -1;
			c->m_bActivatedLeft = false;
			snd_add_to_play(c->m_breathSound[0], 1.0f, 0.0f, 0);
		} else if (c->m_iDir < 0 && c->m_sprMarker->dc.m_vPosition.X < c->m_sprLeft->dc.m_vPosition.X) {
			c->m_iDir = 1;
			c->m_bActivatedRight = false;
			snd_add_to_play(c->m_breathSound[1], 1.0f, 0.0f, 0);
		}
		float num = fabsf(c->m_sprRight->dc.m_vPosition.X - c->m_sprMarker->dc.m_vPosition.X);
		float g = 20.0f * cs_maxf(0.0f, 1.0f - num / 50.0f);
		c->m_sprRight->dc.m_vSurfaceScale = vec2_add(vec2((float)c->m_sprRight->m_pImage->rect.Width, (float)c->m_sprRight->m_pImage->rect.Height), vec2(g, g));
		num = fabsf(c->m_sprLeft->dc.m_vPosition.X - c->m_sprMarker->dc.m_vPosition.X);
		g = 20.0f * cs_maxf(0.0f, 1.0f - num / 50.0f);
		c->m_sprLeft->dc.m_vSurfaceScale = vec2_add(vec2((float)c->m_sprLeft->m_pImage->rect.Width, (float)c->m_sprLeft->m_pImage->rect.Height), vec2(g, g));
		float rx = rl_get_rand(-3.0f, 3.0f), ry = rl_get_rand(-3.0f, 3.0f);
		c->m_breathing->dc.m_vPosition = vec2_add(vec2_add(vec2_div(sr_screen_dim(), 2.0f), vec2(0.0f, 100.0f)), vec2(rx, ry));
		c->m_breathing->dc.m_fRotation = rl_get_rand(-0.05f, 0.05f);
	} else {
		spr_set_alpha(c->m_sprLeft, c->m_sprLeft->dc.m_fAlpha - dt * 4.0f);
		if (c->m_sprLeft->dc.m_fAlpha < 0.0f) spr_set_alpha(c->m_sprLeft, 0.0f);
	}
	float al = c->m_sprLeft->dc.m_fAlpha;
	spr_set_alpha(c->m_sprRight, al);
	spr_set_alpha(c->m_sprMarker, al);
	spr_set_alpha(c->m_sprBar, al);
	spr_set_alpha(c->m_breathing, al);
}
