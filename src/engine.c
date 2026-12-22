// RenderLibrary (the developer's engine) and the XNA pieces the game uses, in C. See engine.h.
// Each function names the C# it rewrites; behaviour follows the decompile line by line.
#include "engine.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "farseer/farseer.h"   // fs_legacy_sort: .NET Framework's List.Sort

static void *xmalloc(size_t n)
{
	void *p = calloc(1, n ? n : 1);
	if (!p) { fprintf(stderr, "out of memory\n"); abort(); }
	return p;
}

// ------------------------------------------------------------------------------ conversions
int conv_i4(float f)
{
	if (f != f) return 0;
	if (f >= 2147483648.0f) return 2147483647;
	if (f <= -2147483648.0f) return (int)-2147483647 - 1;
	return (int)f;
}

uint8_t conv_u1(float f)
{
	if (f != f || f <= 0.0f) return 0;
	if (f >= 255.0f) return 255;
	return (uint8_t)f;
}

static float clampf(float v, float lo, float hi)   // MathHelper.Clamp
{
	if (v > hi) v = hi;
	if (v < lo) v = lo;
	return v;
}

// FNA Color(Vector3): (uint)Math.Round(Clamp(x, 0, 1) * 255), banker's rounding in double.
static uint8_t round_channel(float x) { return (uint8_t)rint((double)(clampf(x, 0.0f, 1.0f) * 255.0f)); }

Color color_from_vec3(float r, float g, float b) { return rgba(round_channel(r), round_channel(g), round_channel(b), 255); }

// XNA 3.1 Color(Color rgb, float alpha) as the reference's RefCore.WithAlpha: MathF.Round (to even).
Color color_with_alpha(Color c, float alpha)
{
	c.A = (uint8_t)rintf(clampf(alpha, 0.0f, 1.0f) * 255.0f);
	return c;
}

// ----------------------------------------------------------------------------- System.Random
long rl_rand_calls;

void net_random_init(NetRandom *r, int seed)
{
	const int MBIG = 2147483647, MSEED = 161803398;
	int subtraction = (seed == (int)0x80000000) ? 2147483647 : abs(seed);
	int mj = MSEED - subtraction;
	r->seed_array[55] = mj;
	int mk = 1;
	for (int i = 1; i < 55; i++) {
		int ii = (21 * i) % 55;
		r->seed_array[ii] = mk;
		mk = mj - mk;
		if (mk < 0) mk += MBIG;
		mj = r->seed_array[ii];
	}
	for (int k = 1; k < 5; k++)
		for (int i = 1; i < 56; i++) {
			r->seed_array[i] -= r->seed_array[1 + (i + 30) % 55];
			if (r->seed_array[i] < 0) r->seed_array[i] += MBIG;
		}
	r->inext = 0;
	r->inextp = 21;
}

double net_random_next_double(NetRandom *r)
{
	const int MBIG = 2147483647;
	int loc_inext = r->inext, loc_inextp = r->inextp;
	if (++loc_inext >= 56) loc_inext = 1;
	if (++loc_inextp >= 56) loc_inextp = 1;
	int ret = r->seed_array[loc_inext] - r->seed_array[loc_inextp];
	if (ret == MBIG) ret--;
	if (ret < 0) ret += MBIG;
	r->seed_array[loc_inext] = ret;
	r->inext = loc_inext;
	r->inextp = loc_inextp;
	rl_rand_calls++;
	return ret * (1.0 / MBIG);
}

// ------------------------------------------------------------------------------- TimeTracker
void time_tracker_init(TimeTracker *t) { memset(t, 0, sizeof *t); }

void time_tracker_update(TimeTracker *t, int elapsed_ms)   // TimeTracker.Update(GameTime)
{
	t->has_time = true;
	t->elapsed_ms = elapsed_ms;
	t->leftovers += elapsed_ms;
	t->steps = t->leftovers / 10;
	t->leftovers %= 10;
	t->m_iElapsedMilli = elapsed_ms;
	t->m_fFractionOfSec = (float)t->m_iElapsedMilli / 1000.0f;
}

// -------------------------------------------------------------------------------- RenderSprite
void spr_init(RenderSprite *s, SpriteImage *img, Vector2 pos, float depth)   // RenderSprite.Initialize
{
	s->dc.kind = DC_SPRITE;
	s->m_bScreenSpace = false;
	s->m_fXMirrorPos = -999.0f;
	s->m_vSecondarySurfaceScale = vec2(1.0f, 1.0f);
	s->m_fSecondaryRotation = 0.0f;
	s->dc.m_fDepth = depth;
	s->m_pImage = img;
	if (img) s->dc.m_vSurfaceScale = vec2((float)img->rect.Width, (float)img->rect.Height);
	else s->dc.m_vSurfaceScale = vec2(0.0f, 0.0f);
	s->dc.m_fRotation = 0.0f;
	s->dc.m_vPosition = vec2_mul(pos, 1.0f);
	s->m_vOrigin = vec2(0.0f, 0.0f);
	s->dc.m_fAlpha = 1.0f;
	s->dc.m_cTint = C_WHITE;
	s->m_bRescalesDepth = true;
	s->m_bBlendAdditive = false;
}

RenderSprite *spr_new(SpriteImage *img, Vector2 pos, float depth)
{
	RenderSprite *s = xmalloc(sizeof *s);
	spr_init(s, img, pos, depth);
	return s;
}

float spr_width_scale(const RenderSprite *s) { return s->dc.m_vSurfaceScale.X; }

void spr_set_width_scale(RenderSprite *s, float v)
{
	float num = s->dc.m_vSurfaceScale.Y / s->dc.m_vSurfaceScale.X;
	s->dc.m_vSurfaceScale.X = v;
	s->dc.m_vSurfaceScale.Y = v * num;
}

void spr_draw(RenderSprite *s) { sr_draw_render_sprite(s); }

// ------------------------------------------------------------------------------ SpriteManager
#define MAX_PAGES 256
static SpritePage *pages[MAX_PAGES];
static int page_count;

typedef struct { fonts f; char *s; Vector2 pos; Color c; Vector2 size; bool screen_space; } TextData;
typedef struct { DrawableComponent dc; TextData data; } RenderText;

static DrawableComponent **draw_list;
static int draw_count, draw_cap;
static RenderText text_pool[2000];
static int text_index;

void sm_initialize(void)
{
	draw_count = 0;
	text_index = 0;
	if (!draw_list) { draw_cap = 10000; draw_list = xmalloc(sizeof *draw_list * (size_t)draw_cap); }
}

SpritePage *sm_get_page(const char *name, bool is_theme)   // SpriteManager.GetPage
{
	for (int i = 0; i < page_count; i++)
		if (!strcmp(pages[i]->name, name)) return pages[i];
	if (page_count == MAX_PAGES) { fprintf(stderr, "too many sprite pages\n"); abort(); }
	SpritePage *p = xmalloc(sizeof *p);
	snprintf(p->name, sizeof p->name, "%s", name);
	p->is_theme = is_theme;
	p->tex = plat_texture(name, &p->width, &p->height);
	pages[page_count++] = p;
	return p;
}

SpriteImage *sm_get_image(const char *name)
{
	SpritePage *page = sm_get_page(name, false);
	SpriteImage *img = xmalloc(sizeof *img);
	img->page = page;
	img->rect = rect(0, 0, page->width, page->height);
	return img;
}

SpriteImage *sm_get_image_rect(const char *name, Rectangle r)
{
	SpriteImage *img = xmalloc(sizeof *img);
	img->page = sm_get_page(name, false);
	img->rect = r;
	return img;
}

RenderSprite *sm_get_sprite(const char *name, Vector2 pos, float depth) { return spr_new(sm_get_image(name), pos, depth); }

RenderSprite *sm_get_sprite_rect(const char *name, Rectangle r, Vector2 pos, float depth)
{
	return spr_new(sm_get_image_rect(name, r), pos, depth);
}

static void draw_list_add(DrawableComponent *d)
{
	if (draw_count == draw_cap) {
		draw_cap *= 2;
		draw_list = realloc(draw_list, sizeof *draw_list * (size_t)draw_cap);
		if (!draw_list) abort();
	}
	draw_list[draw_count++] = d;
}

// DrawComponentComparer: by depth; equal depths compare 0 (order then comes from the sort).
static int depth_compare(const void *a, const void *b, void *ctx)
{
	(void)ctx;
	const DrawableComponent *x = *(DrawableComponent *const *)a, *y = *(DrawableComponent *const *)b;
	if (x->m_fDepth > y->m_fDepth) return 1;
	if (x->m_fDepth == y->m_fDepth) return 0;
	return -1;
}

static void sr_draw_textured_rect(RenderSprite *s);
static void sr_draw_final_string(RenderText *t, Vector2 camera_position);
static float sm_alpha;
static Color sm_color;

AvatarHandler *sr_avatar;

void sm_draw(void)   // SpriteManager.Draw
{
	Vector2 camera_position = vec2_sub(sr_camera_position(), vec2_div(sr_viewport_dim(), sr_camera_zoom() * 2.0f));
	fs_legacy_sort(draw_list, draw_count, sizeof *draw_list, depth_compare, NULL);
	AvatarHandler *avatar = sr_avatar;
	bool flag = false;
	for (int i = 0; i < draw_count; i++) {
		if (draw_list[i]->kind == DC_SPRITE) {
			RenderSprite *s = (RenderSprite *)draw_list[i];
			if (!flag && avatar && avatar->m_bShouldDraw && s->dc.m_fDepth > avatar->m_fDepth) {
				flag = true;
				plat_event("avatar-draw");   // AvatarHandler.Draw (AvatarRenderer.Draw)
				plat_sb_avatar(avatar);
				plat_sb_end();               // SceneRenderer.ResetBatch
				plat_sb_begin();
			}
			sm_alpha = s->dc.m_fAlpha;
			sm_color = s->dc.m_cTint;
			// SetBlendMode: the engine's additive mode sets render states that 3.1's SpriteBatch
			// overrides at End(), so it changes nothing on screen (DESIGN.md "Drawing").
			sr_draw_textured_rect(s);
		} else {
			sr_draw_final_string((RenderText *)draw_list[i], camera_position);
		}
	}
	draw_count = 0;
	text_index = 0;
}

// ------------------------------------------------------------------------------ SceneRenderer
static int screen_w = 1280, screen_h = 720;
static NetRandom sm_rand;

// CameraManager
static struct {
	Vector2 m_vOffset, m_vPosition;
	float m_fZoom;
	bool m_bIsShaking;
	int offsetTimer, camShakeDuration, curCamShakeTime;
	float m_fShakeStrength;
	Vector2 m_vBumpOffset;
	int m_iBumpTimer;
	bool m_bIsBumped;
	float m_fRotation;
} cam;

static void cam_move(Vector2 pos, float rotation, float zoom)   // CameraManager.MoveCamera
{
	cam.m_fZoom = zoom;
	cam.m_fRotation = rotation;
	cam.m_vPosition = pos;
	// The rest sets BasicEffect's projection, used only by the unreachable primitive drawing.
}

void sr_initialize(int w, int h, int seed)
{
	screen_w = w;
	screen_h = h;
	// new CameraManager(b)
	memset(&cam, 0, sizeof cam);
	cam.m_vPosition = vec2_div(sr_screen_dim(), 2.0f);
	cam.m_fZoom = 1.0f;
	cam.m_bIsShaking = true;
	cam.m_vBumpOffset = vec2(300.0f, 0.0f);
	cam.m_iBumpTimer = 10000;
	cam.m_bIsBumped = true;
	cam.camShakeDuration = 3000;
	cam.m_fShakeStrength = 10.0f;
	net_random_init(&sm_rand, seed);
	rl_rand_calls = 0;
}

Vector2 sr_screen_dim(void) { return vec2((float)screen_w, (float)screen_h); }
Vector2 sr_viewport_dim(void) { return vec2((float)screen_w, (float)screen_h); }

float rl_get_rand(float a, float b)
{
	float num = (float)net_random_next_double(&sm_rand);
	return num * (b - a) + a;
}

float rl_get_rand_sqr(float a, float b)
{
	float num = (float)net_random_next_double(&sm_rand);
	num *= num;
	return num * (b - a) + a;
}

// SceneRenderer.sm_batchMatrix: every SpriteBatch.Begin's transform. All zeros until the first
// SceneRenderer.MoveCamera sets Matrix.CreateScale(zoom); the camera's own moves (shake, bump) don't.
static float sm_batch_matrix[16];
const float *sr_batch_matrix(void) { return sm_batch_matrix; }

void sr_move_camera(Vector2 pos, float rotation, float zoom)   // SceneRenderer.MoveCamera
{
	cam_move(pos, rotation, zoom);
	memset(sm_batch_matrix, 0, sizeof sm_batch_matrix);
	sm_batch_matrix[0] = sm_batch_matrix[5] = sm_batch_matrix[10] = cam.m_fZoom;
	sm_batch_matrix[15] = 1.0f;
}
Vector2 sr_camera_position(void) { return cam.m_vPosition; }
float sr_camera_zoom(void) { return cam.m_fZoom; }

void sr_update(const TimeTracker *t)   // SceneRenderer.Update -> CameraManager.Update (no callers)
{
	if (cam.m_bIsShaking) {
		cam.offsetTimer += t->m_iElapsedMilli;
		cam.curCamShakeTime += t->m_iElapsedMilli;
		if (cam.camShakeDuration > 0 && cam.curCamShakeTime > cam.camShakeDuration) {
			cam.m_vOffset = vec2(0.0f, 0.0f);
			cam_move(cam.m_vPosition, cam.m_fRotation, cam.m_fZoom);
			cam.offsetTimer = 0;
			cam.curCamShakeTime = 0;
			cam.m_bIsShaking = false;
		} else {
			while (cam.offsetTimer > 50) {
				float num = cam.m_fShakeStrength;
				if (cam.camShakeDuration > 0)
					num *= 1.0f - fabsf(((float)cam.curCamShakeTime - (float)cam.camShakeDuration / 2.0f) / ((float)cam.camShakeDuration / 2.0f));
				float r = rl_get_rand(0.0f, 3.14159265f * 2.0f);
				cam.m_vOffset = vec2_mul(vec2((float)sin((double)r), (float)cos((double)r)), num);
				cam.offsetTimer -= 50;
			}
		}
	}
	if (cam.m_bIsBumped) {
		cam.m_iBumpTimer -= t->m_iElapsedMilli;
		if (cam.m_iBumpTimer < 0) {
			cam.m_vBumpOffset = vec2(0.0f, 0.0f);
			cam_move(cam.m_vPosition, cam.m_fRotation, cam.m_fZoom);
			cam.m_iBumpTimer = 0;
			cam.m_bIsBumped = false;
		} else {
			Vector2 v = vec2_div(cam.m_vBumpOffset, (float)(cam.m_iBumpTimer + t->m_iElapsedMilli));
			cam.m_vBumpOffset = vec2_sub(cam.m_vBumpOffset, vec2_mul(v, (float)t->m_iElapsedMilli));
		}
	}
}

void sr_draw_render_sprite(RenderSprite *s) { draw_list_add(&s->dc); }

void sr_draw_string_size(fonts f, const char *s, Vector2 pos, Color c, Vector2 size, bool screen_space, float depth)
{
	RenderText *t = &text_pool[text_index++];   // SpriteManager.GetTextRef (2000 per frame)
	t->dc.kind = DC_TEXT;
	t->dc.m_fDepth = depth;
	free(t->data.s);
	t->data = (TextData){ f, strdup(s), pos, c, size, screen_space };
	draw_list_add(&t->dc);
}

void sr_draw_string(fonts f, const char *s, Vector2 pos, Color c, float depth)
{
	sr_draw_string_size(f, s, pos, c, vec2(1.0f, 1.0f), false, depth);
}

Vector2 sr_measure_string(fonts f, const char *s) { return plat_measure_string(f, s); }
float sr_string_width(fonts f, const char *s) { return plat_measure_string(f, s).X; }

static void sr_draw_final_string(RenderText *t, Vector2 camera_position)   // SceneRenderer.DrawFinalString
{
	plat_sb_draw_string(t->data.f, t->data.s, vec2_sub(t->data.pos, camera_position), t->data.c, 0.0f,
		vec2(0.0f, 0.0f), t->data.size, 0, 0.0f);
}

static void sr_draw_textured_rect(RenderSprite *s)   // SceneRenderer.DrawTexturedRect
{
	sm_color.A = conv_u1((float)(int)sm_color.A * sm_alpha);
	SpriteImage *img = s->m_pImage;
	Vector2 val2 = vec2((float)img->rect.Width, (float)img->rect.Height);
	Vector2 val = vec2_divv(s->dc.m_vSurfaceScale, val2);
	int fx = 0;
	if (val.X < 0.0f) { val.X = 0.0f - val.X; fx = 1; }
	Vector2 val4 = vec2_sub(cam.m_vPosition, vec2_div(sr_viewport_dim(), cam.m_fZoom * 2.0f));
	Vector2 half = vec2_div(vec2((float)img->rect.Width, (float)img->rect.Height), 2.0f);
	if (s->m_fXMirrorPos > -800.0f) {
		fx = fx != 0 ? 0 : 1;
		Vector2 val5 = vec2(2.0f * s->m_fXMirrorPos - s->dc.m_vPosition.X, s->dc.m_vPosition.Y);
		Vector2 origin = vec2_add(half, vec2_divv(vec2(0.0f - s->m_vOrigin.X, s->m_vOrigin.Y), val));
		plat_sb_draw(img->page->tex, img->page->name, vec2_sub(val5, val4), &img->rect, sm_color,
			0.0f - s->dc.m_fRotation, origin, val, fx, 0.5f);
	} else {
		Vector2 origin = vec2_add(vec2_divv(s->m_vOrigin, val), half);
		plat_sb_draw(img->page->tex, img->page->name, vec2_sub(s->dc.m_vPosition, val4), &img->rect, sm_color,
			s->dc.m_fRotation, origin, val, fx, 0.5f);
	}
}

// ------------------------------------------------------------------- AnimateParticle / Manager
void particle_init(AnimateParticle *p, SpriteImage *img, Vector2 start, float depth, int total, Vector2 speed,
	bool fades_out, Color start_c, Color fade_c, float start_size, float end_size, bool additive, Vector2 gravity,
	float angle, float depth_mod, Vector2 origin)
{
	spr_init(&p->m_spr, img, start, depth);
	p->m_spr.m_bBlendAdditive = additive;
	p->m_spr.dc.m_cTint = start_c;
	p->m_spr.dc.m_fRotation = angle;
	p->m_spr.m_vOrigin = origin;
	p->m_timeAlive = 0;
	p->m_speed = speed;
	p->m_totalLifeTime = total;
	p->m_bActive = true;
	p->m_cStartColor = start_c;
	p->m_bFadesOut = fades_out;
	p->m_cFadeColor = fade_c;
	p->m_vGravity = gravity;
	p->m_fDepthModSpeed = depth_mod;
	if (start_size >= 0.0f) spr_set_width_scale(&p->m_spr, start_size);
	if (end_size >= 0.0f) p->m_fFinalWidth = end_size;
	p->m_fStartWidth = start_size;
}

static void particle_update(AnimateParticle *p, const TimeTracker *t)
{
	p->m_timeAlive += t->m_iElapsedMilli;
	Vector2 v = vec2_div(vec2_mul(p->m_vGravity, (float)p->m_timeAlive), 1000.0f);
	p->m_spr.dc.m_vPosition = vec2_add(p->m_spr.dc.m_vPosition, vec2_mul(vec2_add(v, p->m_speed), t->m_fFractionOfSec));
	float num = (float)p->m_timeAlive / (float)p->m_totalLifeTime;
	// (1-num)*start.ToVector3() + num*fade.ToVector3(): float * Vector3, then Vector3 + Vector3.
	float a = 1.0f - num;
	Color s = p->m_cStartColor, f = p->m_cFadeColor;
	float r = a * (s.R / 255.0f) + num * (f.R / 255.0f);
	float g = a * (s.G / 255.0f) + num * (f.G / 255.0f);
	float b = a * (s.B / 255.0f) + num * (f.B / 255.0f);
	p->m_spr.dc.m_cTint = color_with_alpha(color_from_vec3(r, g, b), p->m_spr.dc.m_fAlpha);
	if (p->m_fFinalWidth >= 0.0f) spr_set_width_scale(&p->m_spr, (1.0f - num) * p->m_fStartWidth + num * p->m_fFinalWidth);
	if (p->m_bFadesOut) spr_set_alpha(&p->m_spr, 1.0f - num);
	p->m_spr.dc.m_fDepth += p->m_fDepthModSpeed * t->m_fFractionOfSec;
	if (p->m_timeAlive > p->m_totalLifeTime) p->m_bActive = false;
}

#define NUM_PARTICLES 1000
static AnimateParticle m_particles[NUM_PARTICLES];
static AnimateParticle *free_q[NUM_PARTICLES + 1];   // Queue<AnimateParticle> (ring)
static int free_head, free_count;

static void free_enqueue(AnimateParticle *p)
{
	free_q[(free_head + free_count) % (NUM_PARTICLES + 1)] = p;
	free_count++;
}

void pm_initialize(void)
{
	free_head = free_count = 0;
	for (int i = 0; i < NUM_PARTICLES; i++) {
		AnimateParticle *p = &m_particles[i];
		memset(p, 0, sizeof *p);
		spr_init(&p->m_spr, NULL, vec2(0.0f, 0.0f), 0.0f);
		p->m_fFinalWidth = 1.0f;
		p->m_fStartWidth = 1.0f;
		free_enqueue(p);
	}
}

AnimateParticle *pm_get_particle(void)
{
	if (free_count > 0) {
		AnimateParticle *p = free_q[free_head];
		free_head = (free_head + 1) % (NUM_PARTICLES + 1);
		free_count--;
		return p;
	}
	return &m_particles[0];
}

void pm_update(const TimeTracker *t)
{
	for (int i = 0; i < NUM_PARTICLES; i++) {
		AnimateParticle *p = &m_particles[i];
		if (p->m_bActive) {
			particle_update(p, t);
			// An active particle handed out again by GetParticle can be queued twice; the
			// queue then holds more than 1000 entries [guess: C# Queue grows; never seen].
			if (!p->m_bActive && free_count < NUM_PARTICLES + 1) free_enqueue(p);
		}
	}
}

void pm_draw(void)
{
	for (int i = 0; i < NUM_PARTICLES; i++)
		if (m_particles[i].m_bActive) spr_draw(&m_particles[i].m_spr);
}


// ----------------------------------------------------------------------------- ControlManager
int cm_active_menu_index = -1;
static PadState cur_pad[4], prev_pad[4];
static float m_Vibrations[4];
static bool rumble_enabled;
static int start_repeat_time, repeat_rate, bounce_countdown;
static int dir_last[4], dir_force[4], held_timer[4];

// The keyboard: absent in test runs and on the Xbox without a chatpad (plat_key may report keys
// later for the PC port). Keys used: Space 32, Pause 19, Back 8, Escape 27, arrows 37-40.
static bool key_pressed(int k) { (void)k; return false; }
static bool key_held(int k) { (void)k; return false; }

static PadState pad_read(int i)
{
	PadState s = plat_pad(i);
	if (!s.connected) memset(&s, 0, sizeof s);
	return s;
}

void cm_set_active_menu_index(int i)
{
	cm_active_menu_index = i;
	// (KeyPressed(Space) marks HasKeyboard: not used by the game.)
}

bool cm_control_conn(int i) { return i >= 0 && cur_pad[i].connected; }

static float holding_up(int i)
{
	if (key_held(38) || cm_holding_button(i, BTN_DPAD_UP)) return 1.0f;
	if (cm_control_conn(i) && cur_pad[i].left.Y > 0.25f) return prev_pad[i].left.Y;   // (sic: prev)
	return 0.0f;
}

static float holding_down(int i)
{
	if (key_held(40) || cm_holding_button(i, BTN_DPAD_DOWN)) return 1.0f;
	if (cm_control_conn(i) && prev_pad[i].left.Y < -0.25f) return 0.0f - cur_pad[i].left.Y;   // (sic)
	return 0.0f;
}

static float holding_left(int i)
{
	if (key_held(37) || cm_holding_button(i, BTN_DPAD_LEFT)) return 1.0f;
	if (cm_control_conn(i) && cur_pad[i].left.X < -0.25f) return 0.0f - cur_pad[i].left.X;
	return 0.0f;
}

static float holding_right(int i)
{
	if (key_held(39) || cm_holding_button(i, BTN_DPAD_RIGHT)) return 1.0f;
	if (cm_control_conn(i) && cur_pad[i].left.X > 0.25f) return cur_pad[i].left.X;
	return 0.0f;
}

void cm_initialize(void)
{
	bounce_countdown = 0;
	start_repeat_time = 500;
	repeat_rate = 200;
	rumble_enabled = true;
	cm_active_menu_index = -1;
	for (int i = 0; i < 4; i++) {
		cur_pad[i] = pad_read(i);
		prev_pad[i] = pad_read(i);
		dir_last[i] = -1;
		dir_force[i] = -1;
		held_timer[i] = 0;
		m_Vibrations[i] = 0.0f;
	}
}

void cm_update_input(int ms)   // ControlManager.UpdateInput
{
	if (bounce_countdown > 0) bounce_countdown -= ms;
	for (int n = 0; n < 4; n++) {
		prev_pad[n] = cur_pad[n];
		cur_pad[n] = pad_read(n);   // GamePad.GetState(index, GamePadDeadZone.None)
		bool held;
		switch (dir_last[n]) {
		case 0: held = holding_up(n) > 0.0f; break;
		case 1: held = holding_right(n) > 0.0f; break;
		case 2: held = holding_down(n) > 0.0f; break;
		case 3: held = holding_left(n) > 0.0f; break;
		default: held = false;
		}
		if (held) {
			held_timer[n] += ms;
			if (held_timer[n] > start_repeat_time + repeat_rate) {
				dir_force[n] = dir_last[n];
				held_timer[n] -= repeat_rate;
			} else {
				dir_force[n] = -1;
			}
		} else {
			dir_last[n] = -1;
			dir_force[n] = -1;
		}
		if (cm_control_conn(n)) {
			float v = m_Vibrations[n];
			if (v > 1.0f) v = 1.0f;
			if (rumble_enabled && plat_pad_has_vibration(n)) plat_set_vibration(n, v, v);
		}
		m_Vibrations[n] -= (float)ms / 500.0f;
		if (m_Vibrations[n] < 0.0f) m_Vibrations[n] = 0.0f;
	}
}

bool cm_holding_button(int i, uint32_t b) { return cm_control_conn(i) && (cur_pad[i].buttons & b) == b; }

bool cm_pressed_button(int i, uint32_t b)
{
	if (b == BTN_B && key_pressed(8)) return true;
	if (cm_control_conn(i) && (cur_pad[i].buttons & b) == b) return (prev_pad[i].buttons & b) != b;
	return false;
}

bool cm_pressed_activate(int i) { return key_pressed(32) || cm_pressed_button(i, BTN_A); }
bool cm_pressed_start(int i) { return key_pressed(19) || cm_pressed_button(i, BTN_START); }
bool cm_pressed_back(int i) { return key_pressed(27) || cm_pressed_button(i, BTN_BACK); }

static bool pressed_dir(int i, int key, uint32_t btn, int dir, bool stick_now, bool stick_was)
{
	if (key_pressed(key) || cm_pressed_button(i, btn) || (cm_control_conn(i) && stick_now && stick_was)) {
		dir_last[i] = dir;
		held_timer[i] = 0;
		return true;
	}
	return dir_force[i] == dir;
}

bool cm_pressed_up(int i)
{
	bool c = i >= 0 && cur_pad[i].connected;
	return pressed_dir(i, 38, BTN_DPAD_UP, 0, c && cur_pad[i].left.Y > 0.5f, c && prev_pad[i].left.Y < 0.5f);
}

bool cm_pressed_down(int i)
{
	bool c = i >= 0 && cur_pad[i].connected;
	return pressed_dir(i, 40, BTN_DPAD_DOWN, 2, c && cur_pad[i].left.Y < -0.5f, c && prev_pad[i].left.Y > -0.5f);
}

bool cm_pressed_left(int i)
{
	bool c = i >= 0 && cur_pad[i].connected;
	return pressed_dir(i, 37, BTN_DPAD_LEFT, 3, c && cur_pad[i].left.X < -0.5f, c && prev_pad[i].left.X > -0.5f);
}

bool cm_pressed_right(int i)
{
	bool c = i >= 0 && cur_pad[i].connected;
	return pressed_dir(i, 39, BTN_DPAD_RIGHT, 1, c && cur_pad[i].left.X > 0.5f, c && prev_pad[i].left.X < 0.5f);
}

void cm_set_vibration(int i, float f)
{
	f = fabsf(f);
	if (i >= 0 && i < 4) {
		m_Vibrations[i] += f * 3.0f;
		if (m_Vibrations[i] > 2.0f) m_Vibrations[i] = 2.0f;
	}
}

void cm_set_flat_vibration(int i, float f)
{
	f = fabsf(f);
	if (i >= 0 && i < 4) {
		m_Vibrations[i] = f;
		if (m_Vibrations[i] > 2.0f) m_Vibrations[i] = 2.0f;
	}
}

// ---------------------------------------------------------------------- sound: SoundManager
struct SoundEffect { char name[160]; };
float snd_master_volume = 1.0f;

#define MAX_SOUNDS 256
static SoundEffect *sounds[MAX_SOUNDS];
static int sound_count;

SoundEffect *snd_get(const char *name)
{
	for (int i = 0; i < sound_count; i++)
		if (!strcmp(sounds[i]->name, name)) return sounds[i];
	if (sound_count == MAX_SOUNDS) abort();
	SoundEffect *s = xmalloc(sizeof *s);
	snprintf(s->name, sizeof s->name, "%s", name);
	sounds[sound_count++] = s;
	plat_sfx_load(name);
	return s;
}

static uint32_t fbits(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }

void snd_effect_play(SoundEffect *s, float volume, float pitch, float pan)
{
	(void)pan;   // the game always passes 0
	plat_event("sfx %s v=%08x p=%08x m=%08x", s->name, fbits(volume), fbits(pitch), fbits(snd_master_volume));
	plat_sfx_play(s->name, volume, pitch);
}

typedef struct { SoundEffect *effect; float volume, pitch; int timer; } AttackSound;
static AttackSound *queue;
static int queue_count, queue_cap;

static void attack_play(const AttackSound *a) { snd_effect_play(a->effect, a->volume * 0.5f, a->pitch, 0.0f); }

void snd_add_to_play(SoundEffect *s, float volume, float pitch, int time_offset)
{
	AttackSound a = { s, volume, pitch, time_offset };
	if (a.timer > 0) {
		if (queue_count == queue_cap) {
			queue_cap = queue_cap ? queue_cap * 2 : 64;
			queue = realloc(queue, sizeof *queue * (size_t)queue_cap);
			if (!queue) abort();
		}
		queue[queue_count++] = a;
	} else {
		attack_play(&a);
	}
}

void snd_update(const TimeTracker *t)
{
	int keep = 0;
	for (int i = 0; i < queue_count; i++) {
		queue[i].timer -= t->m_iElapsedMilli;
		if (queue[i].timer <= 0) attack_play(&queue[i]);
		else queue[keep++] = queue[i];
	}
	queue_count = keep;
}

// --------------------------------------------------------------------------- XNA MediaPlayer
struct Song { char name[160]; long duration_ticks; };
static Song *songs[8];
static int song_count;
static Song *mp_song;
static long mp_position_ticks;
static int mp_state_;
static float mp_volume_ = 1.0f;
bool mp_is_repeating;

Song *song_load(const char *name)
{
	for (int i = 0; i < song_count; i++)
		if (!strcmp(songs[i]->name, name)) return songs[i];
	if (song_count == 8) abort();
	Song *s = xmalloc(sizeof *s);
	snprintf(s->name, sizeof s->name, "%s", name);
	s->duration_ticks = (long)plat_song_duration_ms(name) * 10000;
	songs[song_count++] = s;
	return s;
}

const char *song_name(const Song *s) { return s->name; }

void mp_play(Song *s)
{
	mp_song = s;
	mp_position_ticks = 0;
	mp_state_ = MEDIA_PLAYING;
	plat_event("song-play %s", s->name);
	plat_song_play(s->name);
}

void mp_pause(void)
{
	if (mp_state_ != MEDIA_PLAYING) return;
	mp_state_ = MEDIA_PAUSED;
	plat_event("song-pause");
	plat_song_pause(true);
}

void mp_resume(void)
{
	if (mp_state_ != MEDIA_PAUSED) return;
	mp_state_ = MEDIA_PLAYING;
	plat_event("song-resume");
	plat_song_pause(false);
}

void mp_stop(void)
{
	mp_state_ = MEDIA_STOPPED;
	mp_position_ticks = 0;
	plat_event("song-stop");
	plat_song_stop();
}

int mp_state(void) { return mp_state_; }
float mp_volume(void) { return mp_volume_; }
void mp_set_volume(float v) { mp_volume_ = clampf(v, 0.0f, 1.0f); }   // Math.Clamp

void mp_tick(void)   // once per update, after the game's Update: 1/60 s of music
{
	if (mp_state_ != MEDIA_PLAYING) return;
	mp_position_ticks += 166667;
	if (mp_position_ticks >= mp_song->duration_ticks) {
		mp_position_ticks = 0;
		if (!mp_is_repeating) { mp_state_ = MEDIA_STOPPED; plat_event("song-end"); }
	}
}

void mp_state_text(char *out, size_t n)
{
	snprintf(out, n, "%s,%d,%ld,%08x", mp_song ? mp_song->name : "-", mp_state_, mp_position_ticks / 10000, fbits(mp_volume_));
}
