// RenderLibrary's skeletal characters (Skeleton/*.cs: CharacterManager, CharacterResourceManager,
// SkeletonManager, Joint, JointState, TimedJointState, AnimBone, SkeletalAnimation, SkeletalCostume,
// CharacterSprite) and MathTools/VectorTools' rotation table, as far as the game uses them: the
// splash screen's dino (the Dino API in game1.h). One to one with the C#, including its aliasing:
// JointState is a class, and after AnimBone.UpdateBoneState a joint's state *is* the bone's
// mergedState object, so Joint.m_state is a pointer here.
// Not ported (the game never reaches them from the dino): XML loading, child skeletons, mouths
// (costume part type 1) and eyes (type 2); a costume with those parts stops with a message.
#include "game1.h"
#include "assets.h"
#include "xnb.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void *cm_alloc(size_t n)
{
	void *p = calloc(1, n);
	if (!p) abort();
	return p;
}

#define PUSH(arr, n, cap, v) do { \
	if ((n) == (cap)) { (cap) = (cap) ? (cap) * 2 : 8; (arr) = realloc((arr), sizeof *(arr) * (size_t)(cap)); \
		if (!(arr)) abort(); } \
	(arr)[(n)++] = (v); } while (0)

// ------------------------------------------------------------------------------- VectorTools
// The table Game1 fills at start (VectorTools.Initialize): 1400 rotations about +Z from
// Matrix.CreateFromAxisAngle. Filled on first use here; the values don't depend on when.
static Matrix vt_rot[1400];
static bool vt_ready;

static Matrix create_from_axis_angle(float x, float y, float z, float angle)   // FNA Matrix.CreateFromAxisAngle
{
	Matrix r;
	float num2 = (float)sin((double)angle);
	float num = (float)cos((double)angle);
	float num11 = x * x, num10 = y * y, num9 = z * z;
	float num8 = x * y, num7 = x * z, num6 = y * z;
	r.M11 = num11 + (num * (1.0f - num11));
	r.M12 = (num8 - (num * num8)) + (num2 * z);
	r.M13 = (num7 - (num * num7)) - (num2 * y);
	r.M14 = 0;
	r.M21 = (num8 - (num * num8)) - (num2 * z);
	r.M22 = num10 + (num * (1.0f - num10));
	r.M23 = (num6 - (num * num6)) + (num2 * x);
	r.M24 = 0;
	r.M31 = (num7 - (num * num7)) + (num2 * y);
	r.M32 = (num6 - (num * num6)) - (num2 * x);
	r.M33 = num9 + (num * (1.0f - num9));
	r.M34 = 0;
	r.M41 = 0;
	r.M42 = 0;
	r.M43 = 0;
	r.M44 = 1;
	return r;
}

static void vt_initialize(void)
{
	for (int i = 0; i < 1400; i++)
		vt_rot[i] = create_from_axis_angle(0.0f, 0.0f, 1.0f, (float)M_PI * 2.0f * ((float)i / 1400.0f));
	vt_ready = true;
}

static Vector2 vt_rotate(Vector2 vec, float rot)   // VectorTools.Rotate (RotMat: the nearest-below table entry)
{
	if (!vt_ready) vt_initialize();
	int i;
	for (i = (int)((double)rot / (M_PI * 2.0) * 1400.0); i < 0; i += 1400) {}
	while (i >= 1400) i -= 1400;
	return vec2_transform(vec, &vt_rot[i]);
}

// ------------------------------------------------------------------------- Joint, JointState
typedef struct { float rotation; Vector2 scale, offset; } JointState;

static JointState *js_new(float rot, Vector2 scale, Vector2 off)
{
	JointState *s = cm_alloc(sizeof *s);
	s->rotation = rot;
	s->scale = scale;
	s->offset = off;
	return s;
}

static void js_merge(const JointState *a, const JointState *state2, float p, JointState *r)   // JointState.Merge
{
	float num = 1.0f - p;
	r->rotation = a->rotation * p + state2->rotation * num;
	r->scale.X = a->scale.X * p + state2->scale.X * num;
	r->scale.Y = a->scale.Y * p + state2->scale.Y * num;
	r->offset.X = a->offset.X * p + state2->offset.X * num;
	r->offset.Y = a->offset.Y * p + state2->offset.Y * num;
}

typedef struct Joint Joint;
struct Joint {
	Vector2 position, cumulativePosition;
	float cumulativeRotation;
	Joint **children;
	int nchildren, capchildren;
	Joint *parent;
	int jointId;
	float worldScale, worldRotate;
	Vector2 worldOffset;
	JointState *m_state;
};

static Vector2 joint_bone_scale(const Joint *j) { return vec2_mul(j->m_state->scale, j->worldScale); }

static void joint_recalculate_position(Joint *j)   // Joint.RecalculatePosition
{
	if (j->parent) {
		Vector2 vec = vec2_mul(vec2_add(j->position, j->m_state->offset), joint_bone_scale(j).X);
		j->cumulativePosition = vt_rotate(vec, j->parent->cumulativeRotation);
		j->cumulativePosition = vec2_add(j->parent->cumulativePosition, j->cumulativePosition);
		j->cumulativeRotation = j->parent->cumulativeRotation + j->m_state->rotation;
	} else {
		j->cumulativePosition = vec2_add(vec2_add(j->position, j->m_state->offset), j->worldOffset);
		j->cumulativeRotation = j->m_state->rotation + j->worldRotate;
	}
	for (int i = 0; i < j->nchildren; i++) joint_recalculate_position(j->children[i]);
}

static Joint *joint_new(int id, Vector2 pos, Joint *par)
{
	Joint *j = cm_alloc(sizeof *j);
	j->jointId = id;
	j->position = pos;
	j->parent = par;
	j->cumulativePosition = pos;
	j->cumulativeRotation = 0.0f;
	j->m_state = js_new(0.0f, vec2(1.0f, 1.0f), vec2(0.0f, 0.0f));
	joint_recalculate_position(j);   // before worldScale is set: still 0 here, as in the C#
	j->worldScale = 1.0f;
	j->worldRotate = 0.0f;
	j->worldOffset = vec2(0.0f, 0.0f);
	return j;
}

static void joint_add_joint(Joint *j, Joint *child)   // Joint.AddJoint (child.parent is already j)
{
	child->parent = j;
	PUSH(j->children, j->nchildren, j->capchildren, child);
	joint_recalculate_position(j);
}

static Joint *joint_find(Joint *j, int id)   // Joint.GetJoint(int)
{
	if (j->jointId == id) return j;
	for (int i = 0; i < j->nchildren; i++) {
		Joint *r = joint_find(j->children[i], id);
		if (r) return r;
	}
	return NULL;
}

static int joint_clone(Joint *j, const Joint *src)   // Joint.Clone
{
	int num = 1;
	j->nchildren = 0;
	for (int i = 0; i < src->nchildren; i++) {
		Joint *c = joint_new(src->children[i]->jointId, src->children[i]->position, j);
		joint_add_joint(j, c);
		num += joint_clone(c, src->children[i]);
	}
	return num;
}

static Joint *skeleton_clone(const Joint *root)   // SkeletonManager.Clone
{
	Joint *r = joint_new(root->jointId, root->position, NULL);
	joint_clone(r, root);
	return r;
}

// ---------------------------------------------------------------- AnimBone, SkeletalAnimation
typedef struct { JointState *state; int time; } TimedJointState;

typedef struct {
	Joint *bone;
	TimedJointState **states;     // m_lJointStates
	int nstates, capstates;
	TimedJointState **reserved;   // m_lReservedJointStates
	int nreserved, capreserved;
	int m_iReservedIndex, m_iActiveIndex, m_iCurrentTimerState;
	JointState *mergedState;
} AnimBone;

static TimedJointState *tjs_new(JointState *s, int t)
{
	TimedJointState *x = cm_alloc(sizeof *x);
	x->state = s;
	x->time = t;
	return x;
}

static void bone_init(AnimBone *b, Joint *j)
{
	memset(b, 0, sizeof *b);
	b->bone = j;
	b->mergedState = js_new(0.0f, vec2(0.0f, 0.0f), vec2(0.0f, 0.0f));
	for (int i = 0; i < 30; i++)   // the reserved list's capacity, filled
		PUSH(b->reserved, b->nreserved, b->capreserved, tjs_new(js_new(0.0f, vec2(0.0f, 0.0f), vec2(0.0f, 0.0f)), 0));
}

static TimedJointState **bone_timed_states(AnimBone *b) { b->m_iActiveIndex = 0; return b->states; }   // GetTimedJointStates

static TimedJointState *bone_next_reserved(AnimBone *b)
{
	b->m_iReservedIndex++;
	while (b->m_iReservedIndex >= b->nreserved)
		PUSH(b->reserved, b->nreserved, b->capreserved, tjs_new(js_new(0.0f, vec2(0.0f, 0.0f), vec2(0.0f, 0.0f)), 0));
	return b->reserved[b->m_iReservedIndex - 1];
}

static void bone_update_state(AnimBone *b, int jointcount)   // AnimBone.UpdateBoneState
{
	if (jointcount <= 1) return;
	while (b->m_iActiveIndex < jointcount - 1 && b->m_iCurrentTimerState > b->states[b->m_iActiveIndex + 1]->time)
		b->m_iActiveIndex++;
	if (b->m_iActiveIndex + 1 >= b->nstates) {   // List indexer: ArgumentOutOfRangeException in the C#
		fprintf(stderr, "AnimBone: timer %d past the last key\n", b->m_iCurrentTimerState);
		abort();
	}
	const TimedJointState *a = b->states[b->m_iActiveIndex], *n = b->states[b->m_iActiveIndex + 1];
	js_merge(n->state, a->state, ((float)b->m_iCurrentTimerState - (float)a->time) / ((float)n->time - (float)a->time),
		b->mergedState);
	b->bone->m_state = b->mergedState;   // Joint.SetState
}

static int tjs_compare(const void *x, const void *y, void *ctx)   // TimedJointStateComparer
{
	(void)ctx;
	const TimedJointState *a = *(TimedJointState *const *)x, *b = *(TimedJointState *const *)y;
	if (a->time > b->time) return 1;
	if (a->time == b->time) return 0;
	return -1;
}

static void bone_add_timed_state(AnimBone *b, const JointState *s, int time)   // AnimBone.AddTimedState
{
	int k = 0;
	for (int i = 0; i < b->nstates; i++)
		if (b->states[i]->time != time) b->states[k++] = b->states[i];
	b->nstates = k;
	PUSH(b->states, b->nstates, b->capstates, tjs_new(js_new(s->rotation, s->scale, s->offset), time));
	fs_legacy_sort(b->states, b->nstates, sizeof *b->states, tjs_compare, NULL);
	bone_update_state(b, b->nstates);
}

static void bone_update(AnimBone *b, const TimeTracker *t, float speed)   // AnimBone.Update
{
	int count = b->nstates;
	if (count > 2) {
		b->m_iCurrentTimerState += (int)((float)tt_ms(t) * speed);
		int activationTime = b->states[count - 2]->time;
		if (b->m_iCurrentTimerState > activationTime) {
			b->m_iCurrentTimerState -= activationTime;
			while (b->m_iActiveIndex > 0 && b->m_iCurrentTimerState < b->states[b->m_iActiveIndex]->time) b->m_iActiveIndex--;
		}
	}
	bone_update_state(b, count);
}

static void bone_set_time_frame(AnimBone *b, int t)
{
	b->m_iCurrentTimerState = t;
	bone_update_state(b, b->nstates);
}

typedef struct {
	AnimBone *bones;
	int nbones, capbones;
	float m_animSpeed;
} SkeletalAnimation;

static void anim_build(SkeletalAnimation *a, Joint *j)   // SkeletalAnimation.BuildJointAnims
{
	AnimBone b;
	bone_init(&b, j);
	PUSH(a->bones, a->nbones, a->capbones, b);
	AnimBone *me = &a->bones[a->nbones - 1];
	bone_add_timed_state(me, j->m_state, -1);   // StoreJointState(j, -1): copies the joint's state
	me = &a->bones[a->nbones - 1];
	bone_add_timed_state(me, j->m_state, 100000);
	for (int i = 0; i < j->nchildren; i++) anim_build(a, j->children[i]);
}

static SkeletalAnimation *anim_new(Joint *root)
{
	SkeletalAnimation *a = cm_alloc(sizeof *a);
	a->m_animSpeed = 1.0f;
	anim_build(a, root);
	return a;
}

static void anim_read(SkeletalAnimation *a, const XnbAnim *d)   // SkeletalAnimation.Read
{
	if (d->bones > a->nbones) { fprintf(stderr, "animation has more bones than its skeleton\n"); abort(); }
	for (int n = 0; n < d->bones; n++) {
		AnimBone *b = &a->bones[n];
		bone_timed_states(b);
		b->nstates = 0;
		for (int i = 0; i < d->keys[n]; i++) {
			JointState s = { d->key[n][i].rotation, vec2(d->key[n][i].scale.x, d->key[n][i].scale.y),
				vec2(d->key[n][i].offset.x, d->key[n][i].offset.y) };
			bone_add_timed_state(b, &s, d->key[n][i].time_ms);
		}
	}
}

static void anim_clone(SkeletalAnimation *a, const SkeletalAnimation *src, int loadOffset)   // SkeletalAnimation.Clone
{
	for (int num = 0; num < a->nbones; num++) {
		AnimBone *b = &a->bones[num];
		bone_timed_states(b);
		b->nstates = 0;
		b->m_iReservedIndex = 0;   // ClearTimedStates
		b->nstates = 0;
		if (loadOffset < 0) {
			TimedJointState *r = bone_next_reserved(b);
			r->time = loadOffset;
			r->state->rotation = b->bone->m_state->rotation;
			r->state->scale = b->bone->m_state->scale;
			r->state->offset = b->bone->m_state->offset;
			PUSH(b->states, b->nstates, b->capstates, r);
			bone_set_time_frame(b, loadOffset);
		}
		AnimBone *sb = &((SkeletalAnimation *)src)->bones[num];
		bone_timed_states(sb);   // the getter resets the source bone's active index too
		for (int i = 0; i < sb->nstates; i++) {
			const TimedJointState *item = sb->states[i];
			if (item->time >= 0 || loadOffset >= 0) {
				TimedJointState *r = bone_next_reserved(b);
				r->time = item->time;
				r->state->rotation = item->state->rotation;
				r->state->scale = item->state->scale;
				r->state->offset = item->state->offset;
				PUSH(b->states, b->nstates, b->capstates, r);
			}
		}
		bone_set_time_frame(b, loadOffset);
	}
}

static void anim_update(SkeletalAnimation *a, const TimeTracker *t)
{
	for (int i = 0; i < a->nbones; i++) bone_update(&a->bones[i], t, a->m_animSpeed);
}

// ------------------------------------------------------------- CharacterSprite, SkeletalCostume
typedef struct {
	RenderSprite *m_sprite;
	Joint *m_child, *m_parent;
	Vector2 m_offset;
	float m_fRotation;
	Vector2 m_vScale;
	float m_depth;
	int m_type;
} CharacterSprite;

static void csprite_init(CharacterSprite *c, RenderSprite *spr, Joint *child, int type)
{
	if (type == 1 || type == 2) {
		fprintf(stderr, "CharacterSprite: mouth/eye parts (type %d) aren't ported\n", type);
		abort();
	}
	c->m_type = type;
	c->m_sprite = spr;
	c->m_child = child;
	c->m_parent = child->parent;
	c->m_offset = vec2_div(vec2_neg(child->position), 2.0f);
	c->m_fRotation = 0.0f;
	c->m_vScale = spr->dc.m_vSurfaceScale;
	c->m_depth = 1.0f;
}

static void csprite_set_depth(CharacterSprite *c, float value)   // CharacterSprite.Depth setter (not a mouth or eye)
{
	c->m_sprite->dc.m_fDepth = value + (c->m_sprite->dc.m_fDepth - c->m_depth);
	c->m_depth = value;
}

static void csprite_update(CharacterSprite *c, float xMirrorPos)   // CharacterSprite.Update (type 0)
{
	Vector2 boneScale = joint_bone_scale(c->m_child);
	c->m_sprite->m_fXMirrorPos = xMirrorPos;
	c->m_sprite->dc.m_vPosition = c->m_parent->cumulativePosition;
	c->m_sprite->dc.m_fRotation = c->m_parent->cumulativeRotation + c->m_fRotation;
	// (GetAngleFromVector(child - parent) is only used by eyes)
	c->m_sprite->m_vOrigin = vec2_mulv(c->m_offset, boneScale);
	c->m_sprite->dc.m_vSurfaceScale = vec2_mulv(c->m_vScale, boneScale);
	// RenderSprite.Update: DrawableComponent's, empty
}

typedef struct {
	CharacterSprite *sprites;
	int n, cap;
} SkeletalCostume;

// --------------------------------------------------------------------- CharacterResourceManager
// One loaded character (LoadCharacter): the skeleton, costume and animations as the content
// pipeline built them (LoadSkeleton/LoadCostume/LoadAnim, each against the shared skeleton). The C#
// also builds a CharacterManager from these (the cached one) and clones that; its skeleton and
// costume are plain clones of these, so the dino clones these directly.
typedef struct CharDef {
	char name[160];
	Joint *skeleton;
	SkeletalCostume costume;
	SkeletalAnimation **anims;
	int nanims;
	struct CharDef *next;
} CharDef;
static CharDef *chars;

static uint8_t *content(const char *asset, size_t *n)
{
	char path[320];
	snprintf(path, sizeof path, "584E07D1/Content/%s.xnb", asset);
	uint8_t *d = assets_read(path, n);
	if (!d) { fprintf(stderr, "can't read %s\n", path); exit(1); }
	return d;
}

#define LOAD(fn, asset, out) do { size_t n_; char e_[160] = ""; uint8_t *d_ = content(asset, &n_); \
	if (fn(d_, n_, out, e_, sizeof e_)) { fprintf(stderr, "can't load %s: %s\n", asset, e_); exit(1); } free(d_); } while (0)

static Joint *load_skeleton(const char *name)   // SkeletonManager.Read
{
	XnbSkeleton s;
	LOAD(xnb_skeleton, name, &s);
	Joint **j = cm_alloc(sizeof *j * (size_t)s.count);
	j[0] = joint_new(s.joint[0].id, vec2(s.joint[0].pos.x, s.joint[0].pos.y), NULL);
	for (int i = 1; i < s.count; i++) {   // pre-order, children in file order: ReadChildJoints' order
		Joint *p = j[s.joint[i].parent];
		j[i] = joint_new(s.joint[i].id, vec2(s.joint[i].pos.x, s.joint[i].pos.y), p);
		joint_add_joint(p, j[i]);
	}
	Joint *root = j[0];
	free(j);
	xnb_skeleton_free(&s);
	return root;
}

static CharDef *load_character(const char *name)   // CharacterResourceManager.LoadCharacter (content)
{
	for (CharDef *c = chars; c; c = c->next)
		if (!strcmp(c->name, name)) return c;
	CharDef *c = cm_alloc(sizeof *c);
	snprintf(c->name, sizeof c->name, "%s", name);
	XnbOutfit o;
	LOAD(xnb_outfit, name, &o);
	c->skeleton = load_skeleton(o.skeleton);
	XnbCostume k;
	LOAD(xnb_costume, o.costume, &k);
	for (int i = 0; i < k.count; i++) {   // SkeletalCostume.Read
		RenderSprite *spr = sm_get_sprite_rect(k.part[i].page, rect(k.part[i].x, k.part[i].y, k.part[i].w, k.part[i].h),
			vec2(0.0f, 0.0f), k.part[i].depth);
		spr->dc.m_vSurfaceScale = vec2(k.part[i].scale.x, k.part[i].scale.y);
		CharacterSprite cs;
		csprite_init(&cs, spr, joint_find(c->skeleton, k.part[i].joint), k.part[i].type);
		cs.m_offset = vec2(k.part[i].offset.x, k.part[i].offset.y);
		cs.m_fRotation = k.part[i].rotation;
		PUSH(c->costume.sprites, c->costume.n, c->costume.cap, cs);
	}
	xnb_costume_free(&k);
	c->anims = cm_alloc(sizeof *c->anims * (size_t)(o.anims + 1));
	for (int i = 0; i < o.anims; i++) {   // LoadAnim (cached by name in the C#; an outfit names each once)
		XnbAnim a;
		LOAD(xnb_anim, o.anim[i], &a);
		c->anims[i] = anim_new(c->skeleton);
		anim_read(c->anims[i], &a);
		xnb_anim_free(&a);
	}
	c->nanims = o.anims;
	xnb_outfit_free(&o);
	c->next = chars;
	chars = c;
	return c;
}

// ----------------------------------------------------------------------------- CharacterManager
struct Dino {
	Joint *skeleton;
	SkeletalCostume costume;
	SkeletalAnimation *animation;
	CharDef *def;
	Vector2 worldPos;
	float m_animSpeed;
	bool m_bMirror;
};

Dino *dino_new(const char *outfit)   // CharacterManager(string definitionFile)
{
	Dino *d = cm_alloc(sizeof *d);
	d->m_animSpeed = 1.0f;
	d->def = load_character(outfit);
	d->skeleton = skeleton_clone(d->def->skeleton);
	for (int i = 0; i < d->def->costume.n; i++) {   // SkeletalCostume.Clone
		const CharacterSprite *src = &d->def->costume.sprites[i];
		const SpriteImage *img = src->m_sprite->m_pImage;
		RenderSprite *spr = sm_get_sprite_rect(img->page->name, img->rect, vec2(0.0f, 0.0f), src->m_sprite->dc.m_fDepth);
		spr->dc.m_vSurfaceScale = src->m_sprite->dc.m_vSurfaceScale;
		CharacterSprite cs;
		csprite_init(&cs, spr, joint_find(d->skeleton, src->m_child->jointId), src->m_type);
		cs.m_offset = src->m_offset;
		cs.m_fRotation = src->m_fRotation;
		PUSH(d->costume.sprites, d->costume.n, d->costume.cap, cs);
	}
	d->worldPos = vec2(0.0f, 0.0f);
	d->animation = anim_new(d->skeleton);
	return d;
}

void dino_set_animation(Dino *d, int i, int timer)   // CharacterManager.SetAnimation(int, int)
{
	anim_clone(d->animation, d->def->anims[i], -timer);
	d->animation->m_animSpeed = d->m_animSpeed;
	joint_recalculate_position(d->skeleton);
}

void dino_set_world_position(Dino *d, Vector2 v) { d->worldPos = v; d->skeleton->worldOffset = v; }
Vector2 dino_world_position(const Dino *d) { return d->worldPos; }

void dino_set_depth(Dino *d, float depth)   // SkeletalCostume.Depth setter
{
	for (int i = 0; i < d->costume.n; i++) csprite_set_depth(&d->costume.sprites[i], depth);
}

float dino_anim_speed(const Dino *d) { return d->m_animSpeed; }
void dino_set_anim_speed(Dino *d, float v) { d->m_animSpeed = v; d->animation->m_animSpeed = v; }
void dino_update(Dino *d, const TimeTracker *t) { (void)d; (void)t; }   // CharacterManager.Update: empty

void dino_draw_updater(Dino *d, const TimeTracker *t)   // CharacterManager.DrawUpdater (no child skeletons)
{
	anim_update(d->animation, t);
	joint_recalculate_position(d->skeleton);
	float mirror = d->m_bMirror ? d->worldPos.X : -999.0f;
	for (int i = 0; i < d->costume.n; i++) csprite_update(&d->costume.sprites[i], mirror);
}

void dino_draw(Dino *d, const TimeTracker *t)   // CharacterManager.Draw
{
	(void)t;
	for (int i = 0; i < d->costume.n; i++) spr_draw(d->costume.sprites[i].m_sprite);
}
