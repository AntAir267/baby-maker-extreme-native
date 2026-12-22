// Prop shape tables, read at run time from the player's own BabyMaker.exe.
//
// The game builds every prop (and the baby) in one of the `public static void CreateX(PhysicsOutfit)`
// methods of class Scene.PropGenerator: straight-line code that fills seven lists and ends with
// outfit.Initialize(parts, sprites, connections, jointPos, jointTypes, masses, collisionGroups).
// Nothing derived from the game may be committed, so instead of tables in source, proptables_load
// runs those methods' IL through a small symbolic interpreter and returns the lists they build.
// The interpreter knows only the instructions and calls these methods use; anything else fails the
// whole load with the method name, IL offset and opcode, so nothing is skipped silently.
// Lists are mapped by their position in the Initialize call, not by local-variable number.
// Floats are the ldc.r4 bits, unchanged.
#ifndef PROPTABLES_H
#define PROPTABLES_H

#include <stddef.h>
#include <stdint.h>

typedef struct { float x, y; } PTVec2;

typedef struct {
	int is_null;          // the pass holds null for this part (no sprite); other fields are 0
	char tex[48];         // SpriteManager.GetSprite pageName, e.g. a sprite sheet asset name
	int rx, ry, rw, rh;   // pageCoords rectangle
	PTVec2 pos;           // pos argument (default(Vector2) in all of the game's calls)
	float depth;          // depth argument when depth_is_rand == 0
	int depth_is_rand;    // depth = SceneRenderer.GetRand(rand_a, rand_b), drawn when the prop is built
	float rand_a, rand_b; // GetRand(startRange, endRange) arguments, in call order
	int rand_order;       // index of this GetRand call within the method (see PTMethod.rand_at)
	int origin_set;       // set_Origin was called on this sprite (last write kept)
	PTVec2 origin;
} PTSprite;

typedef struct {
	char name[48];        // method name, e.g. "CreateBaby"
	int nparts;           // = parts.Count = masses.Count = collisionGroups.Count = each pass's Count
	int *nverts;          // [part]
	PTVec2 **verts;       // [part][vertex] polygon, local pixels
	int npasses;          // sprites.Count (2 in the game: pass 0 body sprite, pass 1 glow or null)
	PTSprite **pass;      // [pass][part]
	int *mass;            // [part] MassTypes value
	int *group;           // [part] collisionGroups value
	int nconn;            // connections.Count (= 2 * njoints: part index pairs)
	int *conn;
	int njoints;          // jointPos.Count = jointTypes.Count
	PTVec2 *jointpos;
	int *jointtype;       // PhysicsJointType value
	int nrand;            // GetRand calls made while the method runs, in order
	int (*rand_at)[2];    // [i] = { pass, part } of the sprite whose depth is the i-th GetRand
} PTMethod;

#define PT_MAX_ENUM 16
typedef struct {
	PTMethod *method;     // in metadata (MethodDef) order
	int count;
	// Literal names of the two enums, from the program's metadata, indexed by value ("" if none).
	char mass_name[PT_MAX_ENUM][32];   // Scene.MassTypes
	char joint_name[PT_MAX_ENUM][32];  // Scene.PhysicsJointType
} PropTables;

// exe/size: the whole BabyMaker.exe file. Returns 0, or -1 with a message in err (pt is then empty).
int proptables_load(const uint8_t *exe, size_t size, PropTables *pt, char *err, size_t errlen);
const PTMethod *proptables_find(const PropTables *pt, const char *name);
void proptables_free(PropTables *pt);

#endif
