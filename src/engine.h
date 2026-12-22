// The developer's engine (RenderLibrary.dll) rewritten in C, one class at a time, plus the XNA 3.1
// pieces the game calls (GameTime, Random, MediaPlayer, SoundEffect, GamePad). Names follow the C#
// (SceneRenderer.GetRand -> rl_get_rand, RenderSprite -> RenderSprite). Float maths is single
// precision as on .NET, with no fused multiply-add (the Makefile builds with -ffp-contract=off).
// Platform hooks (pads, sound output, textures, the frame log) are in the plat_* section; the
// headless test driver and the real game supply them.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "xmath.h"

// ---------------------------------------------------------------------------- XNA value types
typedef struct { uint8_t R, G, B, A; } Color;
typedef struct { int X, Y, Width, Height; } Rectangle;

static inline Color rgba(int r, int g, int b, int a) { return (Color){ (uint8_t)r, (uint8_t)g, (uint8_t)b, (uint8_t)a }; }
#define C_WHITE rgba(255, 255, 255, 255)
#define C_BLACK rgba(0, 0, 0, 255)
static inline Rectangle rect(int x, int y, int w, int h) { return (Rectangle){ x, y, w, h }; }
static inline Vector2 vec2_div(Vector2 a, float s) { return vec2(a.X / s, a.Y / s); }
static inline Vector2 vec2_divv(Vector2 a, Vector2 b) { return vec2(a.X / b.X, a.Y / b.Y); }

// C# (int)/(byte) of a float on .NET 9+ x64: truncation, NaN -> 0, saturating.
int conv_i4(float f);
uint8_t conv_u1(float f);

// Color(Vector3) and Color(Color, float alpha), as XNA computes them (FNA's packing).
Color color_from_vec3(float r, float g, float b);
Color color_with_alpha(Color c, float alpha);

// -------------------------------------------------------------------------------- System.Random
// .NET's seeded Random (the subtractive generator of .NET Framework, kept by modern .NET for
// seeded instances). The game uses one, SceneRenderer.sm_rand.
typedef struct { int seed_array[56]; int inext, inextp; } NetRandom;
void net_random_init(NetRandom *r, int seed);
double net_random_next_double(NetRandom *r);
extern long rl_rand_calls;   // NextDouble calls so far (debug: printed by the test driver)

// ----------------------------------------------------------------------------------- TimeTracker
typedef struct {
	int elapsed_ms;          // the GameTime's ElapsedGameTime.Milliseconds
	int steps, leftovers;
	int m_iElapsedMilli;
	float m_fFractionOfSec;
	bool has_time;           // gameTime != null
} TimeTracker;
void time_tracker_init(TimeTracker *t);
void time_tracker_update(TimeTracker *t, int elapsed_ms);
static inline float tt_fraction(const TimeTracker *t) { return t->m_fFractionOfSec; }
static inline int tt_ms(const TimeTracker *t) { return t->m_iElapsedMilli; }

// -------------------------------------------------------------------------- sprites (Renderer)
typedef struct SpritePage { char name[128]; int width, height; bool is_theme; void *tex; } SpritePage;
typedef struct SpriteImage { SpritePage *page; Rectangle rect; } SpriteImage;

enum { DC_SPRITE, DC_TEXT };
typedef struct DrawableComponent {
	int kind;
	float m_fDepth, m_fRotation;
	Vector2 m_vSurfaceScale, m_vPosition;
	float m_fAlpha;
	Color m_cTint;
} DrawableComponent;

typedef struct RenderSprite {
	DrawableComponent dc;
	SpriteImage *m_pImage;
	Vector2 m_vOrigin;
	bool m_bRescalesDepth, m_bBlendAdditive;
	Vector2 m_vSecondarySurfaceScale;
	float m_fSecondaryRotation, m_fXMirrorPos;
	bool m_bScreenSpace;
} RenderSprite;

// DrawableComponent.Alpha setter clamps at 0.
static inline void dc_set_alpha(DrawableComponent *d, float a) { d->m_fAlpha = a < 0.0f ? 0.0f : a; }
#define SPR_ALPHA(s) ((s)->dc.m_fAlpha)
static inline void spr_set_alpha(RenderSprite *s, float a) { dc_set_alpha(&s->dc, a); }
void spr_init(RenderSprite *s, SpriteImage *img, Vector2 pos, float depth);   // RenderSprite.Initialize
RenderSprite *spr_new(SpriteImage *img, Vector2 pos, float depth);
float spr_width_scale(const RenderSprite *s);
void spr_set_width_scale(RenderSprite *s, float v);
void spr_draw(RenderSprite *s);                                                // Draw(gameTime)

// SpriteManager
void sm_initialize(void);
SpritePage *sm_get_page(const char *name, bool is_theme);
SpriteImage *sm_get_image(const char *name);                                   // whole page
SpriteImage *sm_get_image_rect(const char *name, Rectangle r);
RenderSprite *sm_get_sprite(const char *name, Vector2 pos, float depth);
RenderSprite *sm_get_sprite_rect(const char *name, Rectangle r, Vector2 pos, float depth);
void sm_draw(void);                                                            // flush the draw list

// SceneRenderer
typedef enum { BASE_FONT, BUTTON_FONT, ITEM_COUNT_FONT, CASH_COUNT_FONT, OUTLINE_FONT, GRUNGE_FONT } fonts;
void sr_initialize(int screen_w, int screen_h, int seed);   // SetGraphicsDevice (creates sm_rand)
Vector2 sr_screen_dim(void);
Vector2 sr_viewport_dim(void);
float rl_get_rand(float a, float b);                        // SceneRenderer.GetRand
float rl_get_rand_sqr(float a, float b);
void sr_move_camera(Vector2 pos, float rotation, float zoom);
Vector2 sr_camera_position(void);
float sr_camera_zoom(void);
const float *sr_batch_matrix(void);   // row major, 16 floats
void sr_update(const TimeTracker *t);                       // camera shake/bump (never called by the game)
void sr_draw_render_sprite(RenderSprite *s);
void sr_draw_string(fonts f, const char *s, Vector2 pos, Color c, float depth);
void sr_draw_string_size(fonts f, const char *s, Vector2 pos, Color c, Vector2 size, bool screen_space, float depth);
float sr_string_width(fonts f, const char *s);
Vector2 sr_measure_string(fonts f, const char *s);

// AnimateParticle / ParticleManager
typedef struct {
	RenderSprite m_spr;
	int m_timeAlive, m_totalLifeTime;
	Vector2 m_speed;
	bool m_bActive, m_bFadesOut;
	Color m_cFadeColor, m_cStartColor;
	float m_fFinalWidth;
	Vector2 m_vGravity;
	float m_fDepthModSpeed, m_fStartWidth;
} AnimateParticle;
void particle_init(AnimateParticle *p, SpriteImage *img, Vector2 start, float depth, int total, Vector2 speed,
	bool fades_out, Color start_c, Color fade_c, float start_size, float end_size, bool additive, Vector2 gravity,
	float angle, float depth_mod, Vector2 origin);
void pm_initialize(void);
AnimateParticle *pm_get_particle(void);
void pm_update(const TimeTracker *t);
void pm_draw(void);

// AvatarHandler (the Xbox avatar, avatar.c): the reference logs what it passes to AvatarRenderer and
// draws nothing; the port draws src/antavatar's figure with it.
enum { AVATAR_BONES = 71 };
typedef struct {
	float m_fDepth;
	bool m_bShouldDraw, male;
	float height;
	Matrix bones[AVATAR_BONES], world, view, projection;
} AvatarHandler;
extern float game_avatar_height;
void avatar_init(AvatarHandler *a, bool male);
void avatar_set_rotations(AvatarHandler *a, float neck, float arm, float leg, float body, Vector2 position, float depth);
void avatar_update(AvatarHandler *a);
extern AvatarHandler *sr_avatar;

// ------------------------------------------------------------------------------- ControlManager
enum {
	BTN_DPAD_UP = 1, BTN_DPAD_DOWN = 2, BTN_DPAD_LEFT = 4, BTN_DPAD_RIGHT = 8, BTN_START = 16, BTN_BACK = 32,
	BTN_LEFT_STICK = 64, BTN_RIGHT_STICK = 128, BTN_LB = 256, BTN_RB = 512, BTN_BIG = 2048,
	BTN_A = 4096, BTN_B = 8192, BTN_X = 16384, BTN_Y = 32768,
	BTN_RT = 4194304, BTN_LT = 8388608,
};
typedef struct { bool connected; uint32_t buttons; Vector2 left, right; float lt, rt; } PadState;
void cm_initialize(void);
void cm_update_input(int elapsed_ms);
extern int cm_active_menu_index;
void cm_set_active_menu_index(int i);
bool cm_control_conn(int i);
bool cm_holding_button(int i, uint32_t b);
bool cm_pressed_button(int i, uint32_t b);
bool cm_pressed_activate(int i);
bool cm_pressed_start(int i);
bool cm_pressed_back(int i);
bool cm_pressed_up(int i);
bool cm_pressed_down(int i);
bool cm_pressed_left(int i);
bool cm_pressed_right(int i);
void cm_set_vibration(int i, float f);
void cm_set_flat_vibration(int i, float f);

// ------------------------------------------------------------------- sound (SoundManager, XNA)
typedef struct SoundEffect SoundEffect;
SoundEffect *snd_get(const char *name);                     // SoundManager.GetSoundEffect
void snd_add_to_play(SoundEffect *s, float volume, float pitch, int time_offset);
void snd_update(const TimeTracker *t);
void snd_effect_play(SoundEffect *s, float volume, float pitch, float pan);   // SoundEffect.Play
extern float snd_master_volume;                             // SoundEffect.MasterVolume

// Sound output, called beside the event log: the device in the game, nothing in tests.
void plat_sfx_load(const char *name);                       // may decode; called when content loads
void plat_sfx_play(const char *name, float volume, float pitch);
void plat_song_play(const char *name);
void plat_song_pause(bool paused);
void plat_song_stop(void);

// XNA MediaPlayer (as the reference's stand-in behaves: Play is immediate, the clock is 1/60 s
// per update, counted after the game's Update by mp_tick)
enum { MEDIA_STOPPED = 0, MEDIA_PLAYING = 1, MEDIA_PAUSED = 2 };
typedef struct Song Song;
Song *song_load(const char *name);
const char *song_name(const Song *s);
void mp_play(Song *s);
void mp_pause(void);
void mp_resume(void);
void mp_stop(void);
int mp_state(void);
float mp_volume(void);
void mp_set_volume(float v);
extern bool mp_is_repeating;
void mp_tick(void);
void mp_state_text(char *out, size_t n);

// ---------------------------------------------------------------------------- platform hooks
PadState plat_pad(int player);
void plat_set_vibration(int player, float left, float right);
bool plat_pad_has_vibration(int player);
void plat_event(const char *fmt, ...);
// Texture size by asset name (no ".xnb"); returns an opaque handle for the renderer.
void *plat_texture(const char *name, int *w, int *h);
const char *plat_texture_name(const void *tex);   // the asset name it was first loaded by
int plat_song_duration_ms(const char *name);
// One SpriteBatch call of the frame (the draw log / renderer).
void plat_sb_draw(void *tex, const char *tex_name, Vector2 pos, const Rectangle *src, Color c, float rot,
	Vector2 origin, Vector2 scale, int effects, float depth);
void plat_sb_draw_string(fonts f, const char *s, Vector2 pos, Color c, float rot, Vector2 origin, Vector2 scale,
	int effects, float depth);
void plat_sb_begin(void);   // the transform is sr_batch_matrix()
void plat_sb_end(void);
void plat_sb_clear(Color c);   // GraphicsDevice.Clear
void plat_sb_avatar(const AvatarHandler *a);     // AvatarRenderer.Draw, between two batches
Vector2 plat_measure_string(fonts f, const char *s);
