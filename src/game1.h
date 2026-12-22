// Game1 and the screens (Screens/*.cs), Mp3MusicPlayer, the splash dino.
#pragma once
#include "player.h"
#include "save.h"

typedef struct Screen Screen;
struct Screen {
	const char *name;    // the C# class name (printed in the dump's screens=[...])
	bool m_bUpdateParentScreen, m_bDrawParentScreen, m_bHandleInputParentScreen;
	void (*update)(Screen *s, const TimeTracker *t);
	void (*draw)(Screen *s, const TimeTracker *t);
	void (*handle_input)(Screen *s, const TimeTracker *t);
	void (*on_regain_focus)(Screen *s, const char *info);
};

struct TransitionHelper;
struct LogoScreenHelper;

typedef struct GameScreen {
	Screen base;
	int m_state;
	ContractionManager m_Contractions;
	PushManager m_Pushes;
	HospitalScene m_scene;
	struct LogoScreenHelper *m_logo;
	struct TransitionHelper *m_transition;
	int m_iStartTimer;
	RenderSprite *m_getReady;
	const TimeTracker *updateGameTime;
	bool startSim, m_bExit;
	bool thread_started;
} GameScreen;

// Game1
void game_init(int seed, bool widescreen);
void game_update(int elapsed_ms);
void game_draw(int elapsed_ms);
void game_push_screen(Screen *s);
void game_pop_screen(const char *info);
Screen *game_peek_screen(void);
int game_screen_count(void);
Screen *game_screen(int i);
int game1_time_played(void);
void game_set_options_default(void);
void game_save_global_options(void);
void game_exit(void);             // Game1.ExitGame
bool game_exit_called(void);      // Game.Exit has been called (the platform layer ends the run)
extern bool game_avatar_male;
extern char game_high_score_names[SAVE_SCORES][SAVE_NAME];
extern int game_high_scores[SAVE_SCORES];

bool game_avatar_male_now(void);
bool game_options_ready(void);   // the port's: a menu is up where Y does nothing in the game (title, Choose one, pause list)
void game_avatar_changed(void);  // the port's: game_avatar_male or game_avatar_height has changed
const char *game_player_name(void);
void game_add_high_score(const char *name, int value);

// TransitionHelper (game.c)
typedef struct TransitionHelper TransitionHelper;
TransitionHelper *th_new(void);
bool th_is_in(const TransitionHelper *t);
bool th_is_out(const TransitionHelper *t);
void th_update(TransitionHelper *t, const TimeTracker *g);
void th_draw(TransitionHelper *t);
void th_transition_in(TransitionHelper *t);
void th_transition_out(TransitionHelper *t);

// screens2.c
void generic_err_screen_new(int controller_index, const char *str);
void score_screen_new(Player *p);
void pause_screen_new(Player *p);
bool pause_screen_on_list(const Screen *s);   // the pause menu, on its main list

// Platform: the save file (Game1.optionSet in "BabyMakerStorage/SaveData.sav").
bool plat_load_options(OptionSet *o);          // false: no save, or a damaged one (the defaults are used)
bool plat_save_options(const OptionSet *o);
void game_save_on_quit(void);                  // the port's: the original saves only on Restart

// MusicPlayer/Mp3MusicPlayer.cs
void mmp_initialize(const char *file, bool should_replay, bool force_replay);
void mmp_update(const TimeTracker *t, bool guide_visible);
void mmp_set_volume(float v);
float mmp_volume(void);
void mmp_pause(void);
void mmp_unpause(void);
void mmp_fade_out(float t);
void mmp_fade_in(float t);

// The splash screen's dino (RenderLibrary CharacterManager on the stegersaurus outfit; character.c)
typedef struct Dino Dino;
Dino *dino_new(const char *outfit);
void dino_set_animation(Dino *d, int anim, int start);
void dino_set_world_position(Dino *d, Vector2 v);
Vector2 dino_world_position(const Dino *d);
void dino_set_depth(Dino *d, float depth);
float dino_anim_speed(const Dino *d);
void dino_set_anim_speed(Dino *d, float v);
void dino_update(Dino *d, const TimeTracker *t);
void dino_draw_updater(Dino *d, const TimeTracker *t);
void dino_draw(Dino *d, const TimeTracker *t);
