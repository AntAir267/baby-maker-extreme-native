// The game (BabyMaker.exe) in C: one struct per C# class, same field names, functions named
// Class_Method. Engine pieces come from engine.h, physics from farseer/farseer.h.
#pragma once
#include "engine.h"
#include "farseer/farseer.h"

// ------------------------------------------------------------------------------ enums
typedef enum {
	MOTHER, DOCTOR, DOC_STAND, OLD_COMP, WAIT_CHAIR, WAIT_CHAIR_PERSON, TABLE_SM_PAMPHLET, RECEPTION_DESK,
	ELDERLY, CRUTCHES, METAL_CABINET, GURNEY, CABINET, LUNCHLADY, CRAB_MEAL, BUFFET, GARBAGE, BED_PATIENT,
	BEDSIDE_TABLE, WALL, BEDSIDE_TABLE_FLOWER, LARGE_FOOD_TABLE, SMALL_FOOD_TABLE, BED_EMPTY, FOOD_TRAY,
	BYPASS_MACHINE, XRAY, SURGERY_LIGHT, SURGEON, SURGERY_PATIENT, ARMLESS_GIRL, LIMB_TABLE, PHYSIO_BARS,
	WHEELCHAIR, LAB_MICROSCOPE_TABLE, LAB_PILL_TABLE, LAB_GEN_TABLE1, LAB_CHAIR, LAB_CABINET, SURGEON_MONITOR,
	SINK, COAT_STAND, SURGERY_CABINET, DEAD_BODY, DEAD_SHELF1, DEAD_SHELF2, EXAM_BED_EMPTY, EXAM_BED_FULL,
	DOC_EXAMINER, EXAM_DESK, SKELETON, PROP_MAX_TYPE
} PropType;

typedef enum { BIRTHROOM, CAFETERIA, HALLWAY, WAITINGROOM, BEDSROOM, PHYSIO, LAB, SURGERYTHEATRE, DIAGNOSIS,
	MORTUARY, ROOM_MAX_TYPE } RoomType;

typedef enum { FLESH_MASS, HEAVY_MASS, LIGHT_MASS, MED_MASS, ULTRALIGHT_MASS, ULTRAHEAVY_MASS } MassTypes;
typedef enum { FLOPPY_JOINT, LOOSE_JOINT, NORM_JOINT, FIRM_JOINT, ULTRAFIRM_JOINT, SOLID_JOINT } PhysicsJointType;

// DepthConsts
#define FADE_DEPTH 10000.0f
#define SCORE_DEPTH 9000.0f
#define TEXT_DEPTH 900.0f
#define LOGO_DEPTH 2000.0f
#define CONTR_SIDE_DEPTH 700.0f
#define CONTR_MARKER_DEPTH 750.0f
#define BABY_DEPTH 600.0f
#define GENERIC_PROP_DEPTH 300.0f
#define BACKGROUND_DEPTH -100.0f
#define FLOOR_DEPTH -90.0f
#define PAUSE_DEPTH 9500.0f

// ------------------------------------------------------------- PhysicsObjectManager (Physics)
extern fs_physics_simulator *pom_sim;
void pom_initialize(float gravity);
void pom_clear(void);
void pom_update(const TimeTracker *t);
struct Player;
void pom_add_player_geom(fs_geom *g, struct Player *p);
struct Player *pom_get_player(fs_geom *g);

typedef struct PhysicalRepresentation {
	fs_physics_simulator *m_simulation;
	fs_body *m_body;
	fs_geom *m_geom;
	bool m_bEnabled, m_bProjectileEnabled;
} PhysicalRepresentation;

PhysicalRepresentation *pr_new_rect(Rectangle r, fs_collision_category cat);
PhysicalRepresentation *pr_new_poly(fs_vertices *v, Vector2 pos, fs_collision_category cat);   // subDiv: true
PhysicalRepresentation *pr_new_poly_nosubdiv(fs_vertices *body, fs_vertices *geom, Vector2 pos, fs_collision_category cat);
void pr_set_enabled(PhysicalRepresentation *p, bool value);
void pr_set_static(PhysicalRepresentation *p, bool value);
void pr_apply_impulse(PhysicalRepresentation *p, Vector2 amount);
void pr_reset_simulation(PhysicalRepresentation *p);
static inline Vector2 pr_position(const PhysicalRepresentation *p) { return p->m_body->position; }
static inline void pr_set_position(PhysicalRepresentation *p, Vector2 v) { fs_body_set_position(p->m_body, v); }
static inline float pr_rotation(const PhysicalRepresentation *p) { return p->m_body->rotation; }
static inline Vector2 pr_velocity(const PhysicalRepresentation *p) { return p->m_body->linear_velocity; }
static inline void pr_set_velocity(PhysicalRepresentation *p, Vector2 v) { p->m_body->linear_velocity = v; }

// ---------------------------------------------------------------------- PhysicsOutfit (Scene)
typedef struct PhysicsOutfit {
	int npasses, nparts;
	RenderSprite ***m_sprites;            // [pass][part], NULL = no sprite
	PhysicalRepresentation **m_phyiscalRep;
	Vector2 *m_vStartPositions;           // shared with clones
	int m_iCollisionGroup;
	int nrev;                             // = joint count
	fs_joint **m_revJoints;
	fs_joint **m_angleJoints;             // NULL entries for FLOPPY joints
	Vector2 *m_jointPoints;               // shared
	int m_iDisablePass;
	bool m_bIsStatic;
	float m_fMinPos, m_fMaxPos;
	int *m_JointConnections;              // shared
	fs_vertices **m_Vertices, **m_VerticesBody;   // shared
	int *m_collisionGroups;               // shared
	float m_fGlowTimer;
	int *enabled_groups, *static_groups;  // scratch for UpdateEnabled
} PhysicsOutfit;

typedef bool (*outfit_collision_fn)(fs_geom *g1, fs_geom *g2, fs_contact_list *contacts, void *user);
void outfit_update(PhysicsOutfit *o, const TimeTracker *t);
void outfit_draw(PhysicsOutfit *o);
void outfit_update_enabled(PhysicsOutfit *o);

// -------------------------------------------------------------------------------- Prop (Scene)
typedef struct Prop {
	Vector2 m_location;
	PhysicsOutfit *m_physicsOutfit;
	PropType m_type;
	bool m_bDisabled;
	fs_joint *m_babyAttach;
	int m_iAttachTime;
	bool m_bWallActivated;
} Prop;

Prop *prop_new(PropType type);
Prop *prop_clone(const Prop *clone);
void prop_reset_to_location(Prop *p, Vector2 v);

typedef struct { Prop **items; int count, cap; } PropList;
void prop_list_add(PropList *l, Prop *p);

typedef struct PropPool {
	int nlists;
	PropList m_props[PROP_MAX_TYPE + 1];
	float m_fPropMinPos[PROP_MAX_TYPE], m_fPropMaxPos[PROP_MAX_TYPE];
	int nminmax;
	int m_iLoadIndexI, m_iLoadIndexJ, m_iQ;
} PropPool;

void pool_init(PropPool *p);
void pool_update_init(PropPool *p);
bool pool_is_complete_init(const PropPool *p);
float pool_percent_loaded(const PropPool *p);
void pool_reset_props(PropPool *p);

typedef struct RoomDrawer {
	RenderSprite *m_bg[2], *m_floor[2], *m_roof[2];
	Rectangle m_area;
} RoomDrawer;

typedef struct Room {
	Rectangle m_roomArea;
	RoomType m_type;
	PropList m_props;
	RoomDrawer m_roomDraw;
} Room;

typedef struct RoomManager {
	Room m_rooms[5];
	bool has_rooms;
	int m_iNextRoomIndex, m_iLastRoomIndex;
	PropPool *m_propPool;
	RoomType m_lastRoomType;
	int m_iRoomsCreated;
} RoomManager;

void rm_init(RoomManager *rm);          // constructor
void rm_initialize(RoomManager *rm);
void rm_update(RoomManager *rm, const TimeTracker *t, struct Player *p);
void rm_draw(RoomManager *rm);

void psp_initialize(void);              // PropSoundPlayer
void psp_activate_sound(void);
void gpi_initialize(void);              // GenericParticleImgs
SpriteImage *gpi_get_particle(void);

// Game1 statics the game reads
bool game_is_trial(void);
void *game_get_avatar(void);

// Prop tables read from the player's program (src/proptables.c)
bool props_load_tables(const uint8_t *exe, size_t size, char *err, size_t errlen);
