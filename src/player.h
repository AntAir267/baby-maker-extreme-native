// PlayerData: Player, AwardPopup, HospitalScene, ContractionManager, PushManager.
#pragma once
#include "game.h"

// AnimatedRenderSprite (RenderLibrary)
typedef struct {
	int count;
	RenderSprite **m_lImages;
	float *m_lTimes;
	float m_fTimer, m_fLastTimer;
	bool m_bRepeats;
} AnimatedRenderSprite;
AnimatedRenderSprite *ars_new(RenderSprite **imgs, const float *times, int n, bool repeats);
AnimatedRenderSprite *ars_new_grid(const char *img, float time_between, bool repeats, Rectangle start, int horiz, int vert, float depth);
void ars_set_alpha(AnimatedRenderSprite *a, float v);
void ars_set_position(AnimatedRenderSprite *a, Vector2 v);
void ars_set_rotation(AnimatedRenderSprite *a, float v);
void ars_update(AnimatedRenderSprite *a, const TimeTracker *t);
void ars_draw(AnimatedRenderSprite *a);
static inline float ars_alpha(const AnimatedRenderSprite *a) { return a->m_lImages[0]->dc.m_fAlpha; }

typedef struct AwardPopup {
	RenderSprite *m_spr;
	int m_iTimer;
	Vector2 m_vStartScale;
} AwardPopup;

typedef struct Player {
	PhysicalRepresentation **m_objs;
	int nobjs;
	Vector2 m_vSavedVel[8];
	bool m_bRevertData;
	Vector2 m_vVelMod;
	PhysicsOutfit *m_physicsOutfit;
	bool m_bRevertVel;
	AwardPopup *m_popups[64];
	int npopups;
	int m_iDiveCharge, m_iParticleTimer;
	Vector2 m_distTravelledPerSec[181];
	int ndist;
	bool m_bBabyStopped, m_bBabyLaunched;
	int m_typeCounts[PROP_MAX_TYPE];
	RenderSprite **m_sprites;            // the outfit's pass 0
	RenderSprite *m_propDecor[10];
	int m_propDecorSprite[10];
	bool m_propDecorEnabled[10];
	const char *m_sex;
	bool m_bBadBreathing, m_bBadAiming, m_bAimedHigh, m_bBadPushing;
	SoundEffect *m_popSound;
	bool m_bAvatar, m_bCanDive, m_bCanLeap;
	int m_iLeapTimer, m_iDiveTimer;
	RenderSprite *m_diveSpr, *m_boostSpr, *m_flare1, *m_flare2;
	int m_iLastDistance, m_iLastScore;
	char m_MutatedDistanceString[48], m_MutatedScoreString[48];
	int m_iCollisionPoints;
} Player;

Player *player_new(void);
void player_initialize(Player *p);
void player_set_avatar(Player *p, bool value);
int player_distance(const Player *p);
Vector2 player_position(const Player *p);
int player_score(const Player *p);
void player_launch(Player *p, Vector2 angle, float pow);
void player_update(Player *p, const TimeTracker *t, bool active);
void player_draw(Player *p, const TimeTracker *t);
void player_handle_input(Player *p);
void player_save_frame_data(Player *p, PropType type);

typedef struct HospitalScene {
	Player *m_baby;
	PhysicalRepresentation *m_obj, *m_objRoof, *m_obj2, *m_objRoof2;
	RoomManager m_roomManager;
} HospitalScene;

void hs_init(HospitalScene *h);
void hs_initialize(HospitalScene *h);
void hs_update(HospitalScene *h, const TimeTracker *t, bool active);
void hs_draw(HospitalScene *h, const TimeTracker *t, bool active);

typedef struct PushManager {
	RenderSprite *m_sprStrength, *m_sprStrengthBg, *m_sprTime, *m_sprTimeBg, *m_sprTimeFg, *m_sprPushPrepare;
	SpriteImage *m_pushParticle;
	SoundEffect *m_eActivateSound;
	AnimatedRenderSprite *m_pushImg;
	float m_fPow;
	Vector2 m_vAngle;
	float m_fTime;
	RenderSprite *m_sprPush;
	Vector2 pushPos;
	Player *m_player;
	int m_iPushPrequel;
} PushManager;

void push_init(PushManager *m, Player *p);
static inline bool push_is_complete(const PushManager *m) { return m->m_fTime < 0.0f; }
float push_power(const PushManager *m);
void push_draw(PushManager *m);
void push_handle_input(PushManager *m);
void push_iterate_timer(PushManager *m, float time);
void push_update(PushManager *m, const TimeTracker *t, bool contractions_complete);
void push_clear_update(PushManager *m, const TimeTracker *t);

typedef struct ContractionManager {
	PushManager *m_pushManager;
	RenderSprite *m_sprLeft, *m_sprRight, *m_sprMarker, *m_sprBar;
	float m_fSpeedMove, m_fTimePassed;
	int m_iDir;
	SoundEffect *m_breathSound[2];
	SpriteImage *m_particle;
	RenderSprite *m_breathing;
	bool m_bActivatedRight, m_bActivatedLeft;
} ContractionManager;

void contr_init(ContractionManager *c, PushManager *m);
static inline bool contr_is_complete(const ContractionManager *c) { return c->m_fTimePassed > 6.5f; }
void contr_draw(ContractionManager *c);
void contr_handle_input(ContractionManager *c);
void contr_update(ContractionManager *c, const TimeTracker *t);

PhysicsOutfit *outfit_create(int collision_group, const char *method);
void outfit_generate_particles(PhysicsOutfit *o, Color c);
void outfit_reset_to_position(PhysicsOutfit *o, Vector2 v);
void outfit_set_depth(PhysicsOutfit *o, float f);
void outfit_remove_static(PhysicsOutfit *o);
