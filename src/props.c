// Physics wrapper, props and rooms: Physics/PhysicsObjectManager.cs, Physics/PhysicalRepresentation.cs,
// Scene/PhysicsOutfit.cs, Prop.cs, PropPool.cs, Room.cs, RoomDrawer.cs, RoomManager.cs,
// PropSoundPlayer.cs, GenericParticleImgs.cs. The prop shapes come from the player's own program
// (src/proptables.c), built here exactly as PropGenerator.CreateX would build them.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "player.h"
#include "proptables.h"

static void *xcalloc(size_t n, size_t s)
{
	void *p = calloc(n ? n : 1, s ? s : 1);
	if (!p) { fprintf(stderr, "out of memory\n"); abort(); }
	return p;
}

// ---------------------------------------------------------------------- PhysicsObjectManager
fs_physics_simulator *pom_sim;
static fs_controller *pom_scale_control;
static struct Player *pom_player;   // m_Players: only the baby's geoms are ever added

void pom_initialize(float gravity)
{
	if (pom_sim) fs_sim_clear(pom_sim);
	else {
		pom_sim = fs_sim_new(vec2(0.0f, gravity));
		pom_scale_control = fs_scaling_controller_new(1.0f / 60.0f, 1.0f / 30.0f);
	}
	pom_player = NULL;
	// Scaling = true
	if (!fs_ptr_list_contains(&pom_sim->controller_list, pom_scale_control)) fs_sim_add_controller(pom_sim, pom_scale_control);
}

void pom_clear(void)   // PhysicsObjectManager.Clear: a new simulator with the same contents
{
	fs_physics_simulator *s = fs_sim_new(pom_sim->gravity);
	for (int i = 0; i < pom_sim->geom_list.count; i++) {
		fs_geom *g = pom_sim->geom_list.items[i];
		fs_sim_add_geom(s, g);
		fs_sim_add_body(s, g->body);
	}
	for (int j = 0; j < pom_sim->joint_list.count; j++) fs_sim_add_joint(s, pom_sim->joint_list.items[j]);
	fs_sim_clear(pom_sim);
	// The old simulator is dropped (C# leaves it to the GC); its arbiters still point at it, so
	// it is kept allocated.
	pom_sim = s;
}

void pom_update(const TimeTracker *t) { fs_sim_update(pom_sim, t->m_fFractionOfSec); }
void pom_add_player_geom(fs_geom *g, struct Player *p) { (void)g; pom_player = p; }
struct Player *pom_get_player(fs_geom *g) { (void)g; return pom_player; }

// --------------------------------------------------------------------- PhysicalRepresentation
static void pr_initialize(PhysicalRepresentation *p, fs_collision_category cat)
{
	p->m_bEnabled = true;
	p->m_geom->collision_categories = cat;
	p->m_geom->collides_with = FS_CAT_ALL;
	p->m_geom->friction_coefficient = 0.2f;
	p->m_body->linear_drag_coefficient = 5.0f;
	p->m_body->rotational_drag_coefficient = 5.0f;
	p->m_bProjectileEnabled = true;   // (AddObject: the write-only m_savedGeometry)
}

PhysicalRepresentation *pr_new_rect(Rectangle r, fs_collision_category cat)   // InitRect(sim, Rectangle)
{
	PhysicalRepresentation *p = xcalloc(1, sizeof *p);
	p->m_simulation = pom_sim;
	p->m_body = fs_body_factory_create_rectangle_body(pom_sim, (float)r.Width, (float)r.Height, 1.0f);
	fs_body_set_position(p->m_body, vec2((float)r.X + (float)r.Width / 2.0f, (float)r.Y + (float)r.Height / 2.0f));
	int m = r.Width < r.Height ? r.Width : r.Height;
	p->m_geom = fs_geom_factory_create_rectangle_geom(pom_sim, p->m_body, (float)r.Width, (float)r.Height,
		vec2(0.0f, 0.0f), 0.0f, (float)m * 0.0f);
	pr_initialize(p, cat);
	return p;
}

PhysicalRepresentation *pr_new_poly(fs_vertices *v, Vector2 pos, fs_collision_category cat)   // InitPoly(..., subDiv)
{
	PhysicalRepresentation *p = xcalloc(1, sizeof *p);
	p->m_simulation = pom_sim;
	p->m_body = fs_body_factory_create_polygon_body(pom_sim, v, 1.0f);
	fs_body_set_position(p->m_body, pos);
	fs_vertices_sub_divide_edges(v, 20.0f);
	p->m_geom = fs_geom_factory_create_polygon_geom(pom_sim, p->m_body, v, vec2(0.0f, 0.0f), 0.0f, 8.0f);
	pr_initialize(p, cat);
	return p;
}

PhysicalRepresentation *pr_new_poly_nosubdiv(fs_vertices *vb, fs_vertices *vg, Vector2 pos, fs_collision_category cat)
{
	PhysicalRepresentation *p = xcalloc(1, sizeof *p);
	p->m_simulation = pom_sim;
	p->m_body = fs_body_factory_create_polygon_body(pom_sim, vb, 1.0f);
	fs_body_set_position(p->m_body, pos);
	p->m_geom = fs_geom_factory_create_polygon_geom(pom_sim, p->m_body, vg, vec2(0.0f, 0.0f), 0.0f, 8.0f);
	pr_initialize(p, cat);
	return p;
}

void pr_set_enabled(PhysicalRepresentation *p, bool value)   // Enabled setter: adds/removes on the 2nd call
{
	if (p->m_geom->body->enabled == value) {
		if (value != p->m_bEnabled) {
			if (value) { fs_sim_add_body(p->m_simulation, p->m_body); fs_sim_add_geom(p->m_simulation, p->m_geom); }
			else { fs_sim_remove_body(p->m_simulation, p->m_body); fs_sim_remove_geom(p->m_simulation, p->m_geom); }
		}
		p->m_bEnabled = value;
	}
	p->m_geom->body->enabled = value;
}

void pr_set_static(PhysicalRepresentation *p, bool value) { fs_body_set_is_static(p->m_geom->body, value); }
void pr_apply_impulse(PhysicalRepresentation *p, Vector2 amount) { fs_body_apply_impulse(p->m_body, vec2_mul(amount, 0.85f)); }
void pr_reset_simulation(PhysicalRepresentation *p) { p->m_simulation = pom_sim; }

// ------------------------------------------------------------------------------- prop tables
static PropTables tables;

bool props_load_tables(const uint8_t *exe, size_t size, char *err, size_t errlen)
{
	return proptables_load(exe, size, &tables, err, errlen) == 0;
}

static const PTMethod *table(const char *name)
{
	const PTMethod *m = proptables_find(&tables, name);
	if (!m) { fprintf(stderr, "PropGenerator.%s not found in the program\n", name); exit(1); }
	return m;
}

// ----------------------------------------------------------------------------- PhysicsOutfit
static PhysicsOutfit *outfit_new(int collision_group)
{
	PhysicsOutfit *o = xcalloc(1, sizeof *o);
	o->m_iCollisionGroup = collision_group * 10;
	o->m_iDisablePass = -1;
	return o;
}

static float ptmass(int m)
{
	switch (m) {
	case FLESH_MASS: return 0.5f;
	case HEAVY_MASS: return 2.0f;
	case LIGHT_MASS: return 0.5f;
	case MED_MASS: return 1.0f;
	case ULTRAHEAVY_MASS: return 5.0f;
	case ULTRALIGHT_MASS: return 0.2f;
	}
	return -1.0f;
}

// PropGenerator.CreateX(outfit) + PhysicsOutfit.Initialize(parts, sprites, ...)
static void outfit_initialize_from_table(PhysicsOutfit *o, const PTMethod *m)
{
	o->nparts = m->nparts;
	o->npasses = m->npasses;
	// The sprites, in the method's own order (pass by pass, part by part); GetRand depths draw here.
	o->m_sprites = xcalloc((size_t)m->npasses, sizeof *o->m_sprites);
	for (int ps = 0; ps < m->npasses; ps++) {
		o->m_sprites[ps] = xcalloc((size_t)m->nparts, sizeof **o->m_sprites);
		for (int i = 0; i < m->nparts; i++) {
			const PTSprite *s = &m->pass[ps][i];
			if (s->is_null) continue;
			float depth = s->depth_is_rand ? rl_get_rand(s->rand_a, s->rand_b) : s->depth;
			RenderSprite *r = sm_get_sprite_rect(s->tex, rect(s->rx, s->ry, s->rw, s->rh), vec2(s->pos.x, s->pos.y), depth);
			if (s->origin_set) r->m_vOrigin = vec2(s->origin.x, s->origin.y);
			o->m_sprites[ps][i] = r;
		}
	}
	o->m_JointConnections = m->conn;
	o->m_bIsStatic = false;
	o->m_collisionGroups = m->group;
	o->m_phyiscalRep = xcalloc((size_t)m->nparts, sizeof *o->m_phyiscalRep);
	o->m_vStartPositions = xcalloc((size_t)m->nparts, sizeof *o->m_vStartPositions);
	o->m_Vertices = xcalloc((size_t)m->nparts, sizeof *o->m_Vertices);
	o->m_VerticesBody = xcalloc((size_t)m->nparts, sizeof *o->m_VerticesBody);
	for (int i = 0; i < m->nparts; i++) {
		for (int j = 0; j < m->nverts[i]; j++) {
			if (m->verts[i][j].x < o->m_fMinPos) o->m_fMinPos = m->verts[i][j].x;
			if (m->verts[i][j].x > o->m_fMaxPos) o->m_fMaxPos = m->verts[i][j].x;
		}
		fs_vertices *v = fs_vertices_new();
		for (int j = 0; j < m->nverts[i]; j++) fs_vertices_add(v, vec2(m->verts[i][j].x, m->verts[i][j].y));
		Vector2 centroid = fs_vertices_get_centroid(v);
		o->m_vStartPositions[i] = centroid;
		PhysicalRepresentation *pr = pr_new_poly(v, vec2(0.0f, 0.0f), FS_CAT_3);
		o->m_phyiscalRep[i] = pr;
		o->m_Vertices[i] = v;
		o->m_VerticesBody[i] = fs_vertices_new();
		for (int k = 0; k < v->count; k++) fs_vertices_add(o->m_VerticesBody[i], v->items[k]);
		pr->m_geom->collision_group = o->m_iCollisionGroup + m->group[i];
		pr->m_body->linear_drag_coefficient = 0.0f;
		float mass = ptmass(m->mass[i]);
		if (mass > 0.0f) fs_body_set_mass(pr->m_body, mass);
		for (int l = 0; l < o->npasses; l++)
			if (o->m_sprites[l][i]) o->m_sprites[l][i]->m_vOrigin = vec2_add(o->m_sprites[l][i]->m_vOrigin, centroid);
	}
	o->nrev = m->njoints;
	o->m_revJoints = xcalloc((size_t)m->njoints, sizeof *o->m_revJoints);
	o->m_angleJoints = xcalloc((size_t)m->njoints, sizeof *o->m_angleJoints);
	for (int k = 0; k < m->njoints; k++) {
		PhysicalRepresentation *a = o->m_phyiscalRep[m->conn[k * 2]], *b = o->m_phyiscalRep[m->conn[k * 2 + 1]];
		o->m_revJoints[k] = fs_joint_factory_create_revolute_joint(pom_sim, a->m_body, b->m_body, vec2(m->jointpos[k].x, m->jointpos[k].y));
		o->m_revJoints[k]->softness = 1.0f;
		float soft = -1.0f;
		switch (m->jointtype[k]) {
		case SOLID_JOINT: soft = 0.0f; break;
		case NORM_JOINT: soft = 0.98f; break;
		case LOOSE_JOINT: soft = 0.99f; break;
		case FIRM_JOINT: soft = 0.97f; break;
		case ULTRAFIRM_JOINT: soft = 0.96f; break;
		}
		if (soft >= 0.0f) {
			o->m_angleJoints[k] = fs_joint_factory_create_angle_joint(pom_sim, a->m_body, b->m_body);
			o->m_angleJoints[k]->softness = soft;
		}
	}
	o->m_jointPoints = xcalloc((size_t)(m->njoints ? m->njoints : 1), sizeof *o->m_jointPoints);
	for (int k = 0; k < m->njoints; k++) o->m_jointPoints[k] = vec2(m->jointpos[k].x, m->jointpos[k].y);
	o->enabled_groups = xcalloc((size_t)m->nparts, sizeof(int));
	o->static_groups = xcalloc((size_t)m->nparts, sizeof(int));
}

static void outfit_initialize_clone(PhysicsOutfit *o, const PhysicsOutfit *c)   // Initialize(PhysicsOutfit)
{
	o->m_bIsStatic = false;
	o->npasses = c->npasses;
	o->nparts = c->nparts;
	o->m_sprites = xcalloc((size_t)c->npasses, sizeof *o->m_sprites);
	for (int i = 0; i < c->npasses; i++) {
		o->m_sprites[i] = xcalloc((size_t)c->nparts, sizeof **o->m_sprites);
		for (int j = 0; j < c->nparts; j++) {
			const RenderSprite *s = c->m_sprites[i][j];
			if (!s) continue;
			o->m_sprites[i][j] = spr_new(s->m_pImage, s->dc.m_vPosition, s->dc.m_fDepth);
			o->m_sprites[i][j]->m_vOrigin = s->m_vOrigin;
		}
	}
	o->m_fMinPos = c->m_fMinPos;
	o->m_fMaxPos = c->m_fMaxPos;
	o->m_vStartPositions = c->m_vStartPositions;
	o->m_jointPoints = c->m_jointPoints;
	o->m_bIsStatic = c->m_bIsStatic;
	o->m_collisionGroups = c->m_collisionGroups;
	o->m_Vertices = c->m_Vertices;
	o->m_VerticesBody = c->m_VerticesBody;
	o->m_phyiscalRep = xcalloc((size_t)c->nparts, sizeof *o->m_phyiscalRep);
	for (int k = 0; k < c->nparts; k++) {
		PhysicalRepresentation *pr = pr_new_poly_nosubdiv(o->m_VerticesBody[k], o->m_Vertices[k], vec2(0.0f, 0.0f), FS_CAT_3);
		o->m_phyiscalRep[k] = pr;
		pr->m_geom->collision_group = o->m_iCollisionGroup + o->m_collisionGroups[k];
		fs_body_set_mass(pr->m_body, c->m_phyiscalRep[k]->m_body->mass);
		pr->m_body->linear_drag_coefficient = c->m_phyiscalRep[k]->m_body->linear_drag_coefficient;
	}
	o->m_JointConnections = c->m_JointConnections;
	o->nrev = c->nrev;
	o->m_revJoints = xcalloc((size_t)c->nrev, sizeof *o->m_revJoints);
	o->m_angleJoints = xcalloc((size_t)c->nrev, sizeof *o->m_angleJoints);
	for (int l = 0; l < c->nrev; l++) {
		PhysicalRepresentation *a = o->m_phyiscalRep[o->m_JointConnections[l * 2]];
		PhysicalRepresentation *b = o->m_phyiscalRep[o->m_JointConnections[l * 2 + 1]];
		if (c->m_revJoints[l]) {
			o->m_revJoints[l] = fs_joint_factory_create_revolute_joint(pom_sim, a->m_body, b->m_body, o->m_jointPoints[l]);
			o->m_revJoints[l]->softness = 1.0f;
		}
		if (c->m_angleJoints[l]) {
			o->m_angleJoints[l] = fs_joint_factory_create_angle_joint(pom_sim, a->m_body, b->m_body);
			o->m_angleJoints[l]->softness = c->m_angleJoints[l]->softness;
		}
	}
	o->m_fGlowTimer = 0.0f;
	o->enabled_groups = xcalloc((size_t)c->nparts, sizeof(int));
	o->static_groups = xcalloc((size_t)c->nparts, sizeof(int));
}

void outfit_update(PhysicsOutfit *o, const TimeTracker *t)
{
	o->m_fGlowTimer += t->m_fFractionOfSec;
	for (int i = 0; i < o->npasses; i++)
		for (int j = 0; j < o->nparts; j++) {
			RenderSprite *s = o->m_sprites[i][j];
			if (!s) continue;
			s->dc.m_vPosition = pr_position(o->m_phyiscalRep[j]);
			s->dc.m_fRotation = pr_rotation(o->m_phyiscalRep[j]);
			if (o->m_iDisablePass == i) {
				spr_set_alpha(s, s->dc.m_fAlpha - 3.0f * t->m_fFractionOfSec);
				if (s->dc.m_fAlpha < 0.0f) spr_set_alpha(s, 0.0f);
			}
			if (i > 0) {
				RenderSprite *s0 = o->m_sprites[0][j];
				spr_set_width_scale(s, spr_width_scale(s0) + (1.0f + (float)sin((double)(3.0f * o->m_fGlowTimer))) * 5.0f);
				s->m_vOrigin = vec2_div(vec2_mul(s0->m_vOrigin, spr_width_scale(s)), spr_width_scale(s0));
			}
		}
}

static void outfit_disable_pass(PhysicsOutfit *o, int i)
{
	if (o->m_iDisablePass < o->npasses && o->m_iDisablePass >= 0)
		for (int j = 0; j < o->nparts; j++)
			if (o->m_sprites[o->m_iDisablePass][j]) spr_set_alpha(o->m_sprites[o->m_iDisablePass][j], 1.0f);
	o->m_iDisablePass = i;
}

void outfit_draw(PhysicsOutfit *o)
{
	for (int i = 0; i < o->npasses; i++)
		for (int j = 0; j < o->nparts; j++)
			if (o->m_sprites[i][j]) spr_draw(o->m_sprites[i][j]);
}

void outfit_reset_to_position(PhysicsOutfit *o, Vector2 v)
{
	for (int i = 0; i < o->nparts; i++) {
		PhysicalRepresentation *pr = o->m_phyiscalRep[i];
		pr_reset_simulation(pr);
		fs_body_reset_dynamics(pr->m_geom->body);
		pr_set_position(pr, vec2_add(v, o->m_vStartPositions[i]));
		pr->m_geom->collides_with = FS_CAT_ALL;
	}
	for (int j = 0; j < o->nrev; j++)
		if (o->m_revJoints[j]) fs_revolute_joint_set_anchor(o->m_revJoints[j], vec2_add(v, o->m_jointPoints[j]));
	for (int k = 0; k < o->npasses; k++)
		for (int l = 0; l < o->nparts; l++)
			if (o->m_sprites[k][l]) {
				o->m_sprites[k][l]->dc.m_vPosition = pr_position(o->m_phyiscalRep[l]);
				o->m_sprites[k][l]->dc.m_fRotation = pr_rotation(o->m_phyiscalRep[l]);
			}
	for (int m = 0; m < o->nparts; m++) {
		PhysicalRepresentation *pr = o->m_phyiscalRep[m];
		if (v.X < -1000.0f || v.X > 1600.0f) {
			pr_set_static(pr, true);
			pr_set_enabled(pr, false);
			pr_set_enabled(pr, false);
		} else {
			pr_set_static(pr, true);
			pr_set_enabled(pr, true);
		}
	}
}

static void outfit_set_collision_handler(PhysicsOutfit *o, outfit_collision_fn fn, void *user)
{
	for (int i = 0; i < o->nparts; i++)
		if (o->m_sprites[1][i]) {
			o->m_phyiscalRep[i]->m_geom->on_collision = fn;
			o->m_phyiscalRep[i]->m_geom->on_collision_user = user;
		}
}

static bool int_list_contains(const int *l, int n, int v)
{
	for (int i = 0; i < n; i++) if (l[i] == v) return true;
	return false;
}

void outfit_update_enabled(PhysicsOutfit *o)
{
	float x = sr_camera_position().X;
	int ne = 0, ns = 0;
	for (int i = 0; i < o->nparts; i++) {
		fs_geom *g = o->m_phyiscalRep[i]->m_geom;
		int cg = g->collision_group;
		if (!int_list_contains(o->enabled_groups, ne, cg)) {
			if (g->aabb.max.X > x - 700.0f && g->aabb.min.X < x + 750.0f) o->enabled_groups[ne++] = cg;
			else if (!int_list_contains(o->static_groups, ns, cg) && g->aabb.max.X > x - 1200.0f && g->aabb.min.X < x + 1250.0f)
				o->static_groups[ns++] = cg;
		}
	}
	for (int j = 0; j < o->nparts; j++) {
		PhysicalRepresentation *pr = o->m_phyiscalRep[j];
		int cg = pr->m_geom->collision_group;
		if (int_list_contains(o->enabled_groups, ne, cg)) {
			if (!o->m_bIsStatic) pr_set_static(pr, false);
			pr_set_enabled(pr, true);
		} else if (int_list_contains(o->static_groups, ns, cg)) {
			pr_set_static(pr, true);
			pr_set_enabled(pr, true);
		} else {
			pr_set_enabled(pr, false);
		}
	}
}

static void outfit_set_static(PhysicsOutfit *o)
{
	for (int i = 0; i < o->nparts; i++) pr_set_static(o->m_phyiscalRep[i], true);
	o->m_bIsStatic = true;
}

void outfit_remove_static(PhysicsOutfit *o)
{
	for (int i = 0; i < o->nparts; i++) pr_set_static(o->m_phyiscalRep[i], false);
	o->m_bIsStatic = false;
}

void outfit_set_depth(PhysicsOutfit *o, float f)
{
	for (int i = 0; i < o->npasses; i++)
		for (int j = 0; j < o->nparts; j++)
			if (o->m_sprites[i][j]) o->m_sprites[i][j]->dc.m_fDepth += f;
}

static void outfit_lighten_group(PhysicsOutfit *o, int index)
{
	for (int i = 0; i < o->nparts; i++)
		if (o->m_phyiscalRep[i]->m_geom->collision_group == index) {
			fs_body_set_mass(o->m_phyiscalRep[i]->m_body, 0.01f);
			o->m_phyiscalRep[i]->m_geom->collision_enabled = false;
		}
}

static void outfit_reenable_collisions(PhysicsOutfit *o)
{
	for (int i = 0; i < o->nparts; i++)
		if (!o->m_phyiscalRep[i]->m_geom->collision_enabled) {
			fs_body_set_mass(o->m_phyiscalRep[i]->m_body, 0.5f);
			o->m_phyiscalRep[i]->m_geom->collision_enabled = true;
		}
}

void outfit_generate_particles(PhysicsOutfit *o, Color c)
{
	for (int i = 0; i < o->nparts; i++) {
		RenderSprite *s = o->m_sprites[0][i];
		particle_init(pm_get_particle(), s->m_pImage, s->dc.m_vPosition, s->dc.m_fDepth - 1.0f, 500, vec2(0.0f, 0.0f), true,
			c, c, spr_width_scale(s), spr_width_scale(s), false, vec2(0.0f, 0.0f), s->dc.m_fRotation, -0.01f, s->m_vOrigin);
	}
}

// The baby's outfit (Player.CreateBaby) uses the same table path.
PhysicsOutfit *outfit_create(int collision_group, const char *method)
{
	PhysicsOutfit *o = outfit_new(collision_group);
	outfit_initialize_from_table(o, table(method));
	return o;
}

// ------------------------------------------------------------------------------------- Prop
static int sm_iPhysicsIndex = 2;

static const char *const create_method[PROP_MAX_TYPE] = {
	"CreateBirthMother", "CreateDoctor", "CreateDocStand", "CreateOldComputer", "CreateWaitChair",
	"CreateFilledWaitChair", "CreateSmallTable", "CreateReceptionDesk", "CreateElderly", "CreateCrutches",
	"CreateMetalCabinet", "CreateGurney", "CreateCabinet", "CreateLunchLady", "CreateCrabMeal", "CreateBuffet",
	"CreateGarbageCan", "CreateFilledBed", "CreateBedsideTable", "CreateWall", "CreateBedsideTableWithFlower",
	"CreateLargeFoodTable", "CreateSmallFoodTable", "CreateEmptyBed", "CreateFoodTray", "CreateBypass",
	"CreateXRay", "CreateSurgeryLight", "CreateSurgeryDoctor", "CreateSurgeryPatient", "CreateArmless",
	"CreateLimbTable", "CreatePhysiotherapyBars", "CreateWheelchair", "CreateMicroscopeTable",
	"CreatePillsTable", "CreateLabTable1", "CreateLabChair", "CreateLabCabinet", "CreateSurgeryScreens",
	"CreateSink", "CreateCoatStand", "CreateSurgeryCabinet", "CreateDeadBody", "CreateDeadShelves1",
	"CreateDeadShelves2", "CreateExamBedEmpty", "CreateExamBedFull", "CreateDocExaminer", "CreateExamDesk",
	"CreateSkeleton",
};

static bool prop_collision_handler(fs_geom *g1, fs_geom *g2, fs_contact_list *cl, void *user);

static Prop *prop_alloc(void)
{
	Prop *p = xcalloc(1, sizeof *p);
	p->m_physicsOutfit = outfit_new(sm_iPhysicsIndex);
	sm_iPhysicsIndex++;
	return p;
}

Prop *prop_new(PropType type)
{
	Prop *p = prop_alloc();
	PhysicsOutfit *o = p->m_physicsOutfit;
	outfit_initialize_from_table(o, table(type >= 0 && type < PROP_MAX_TYPE ? create_method[type] : "CreateDoctor"));
	if (type == MOTHER) { outfit_set_depth(o, 1000.0f); outfit_set_static(o); }
	else if (type == WALL) outfit_set_static(o);
	outfit_set_collision_handler(o, prop_collision_handler, p);
	p->m_type = type;
	return p;
}

Prop *prop_clone(const Prop *clone)
{
	Prop *p = prop_alloc();
	outfit_initialize_clone(p->m_physicsOutfit, clone->m_physicsOutfit);
	outfit_set_collision_handler(p->m_physicsOutfit, prop_collision_handler, p);
	p->m_type = clone->m_type;
	return p;
}

static void prop_update(Prop *p, const TimeTracker *t)
{
	outfit_update(p->m_physicsOutfit, t);
	if (p->m_babyAttach) {
		p->m_iAttachTime += t->m_iElapsedMilli;
		if (p->m_iAttachTime > 3000) {
			p->m_babyAttach->enabled = false;
			fs_sim_remove_joint(pom_sim, p->m_babyAttach);
			outfit_reenable_collisions(p->m_physicsOutfit);
		}
	}
	// (The trial WALL prompt: trial mode is off in the port.)
}

void prop_reset_to_location(Prop *p, Vector2 v)
{
	outfit_reset_to_position(p->m_physicsOutfit, v);
	p->m_location = v;
	p->m_bDisabled = false;
	p->m_bWallActivated = false;
	outfit_disable_pass(p->m_physicsOutfit, -1);
}

static bool prop_collision_handler(fs_geom *g1, fs_geom *g2, fs_contact_list *cl, void *user)
{
	Prop *p = user;
	if ((p->m_type != WALL || !game_is_trial()) && g2->collision_categories == FS_CAT_1) {
		if (!p->m_bDisabled) {
			struct Player *player = pom_get_player(g2);
			player_save_frame_data(player, p->m_type);
			p->m_bDisabled = true;
			outfit_disable_pass(p->m_physicsOutfit, 1);
			for (int i = 0; i < 30; i++) {
				float r = rl_get_rand(0.0f, 1.0f), g = rl_get_rand(0.0f, 1.0f), b = rl_get_rand(0.0f, 1.0f);
				Color c = color_from_vec3(r, g, b);   // new Color(float, float, float)
				SpriteImage *img = gpi_get_particle();
				float depth = rl_get_rand(-2.0f, -1.0f);
				int life = conv_i4(rl_get_rand(1300.0f, 3000.0f));
				float vx = rl_get_rand(-500.0f, 500.0f);
				float vy = rl_get_rand(-500.0f, 0.0f);
				float rot = rl_get_rand(0.0f, 3.14f);
				particle_init(pm_get_particle(), img, cl->items[0].position, depth, life, vec2(vx, vy), true, c, c,
					20.0f, 200.0f, false, vec2(0.0f, 500.0f), rot, 0.0f, vec2(0.0f, 0.0f));
			}
			if (p->m_type == CRAB_MEAL) {
				p->m_babyAttach = fs_joint_factory_create_revolute_joint(pom_sim, g1->body, g2->body, cl->items[0].position);
				p->m_iAttachTime = 0;
				outfit_lighten_group(p->m_physicsOutfit, g1->collision_group);
			}
			psp_activate_sound();
			return true;
		}
		return false;
	}
	return true;
}

static void prop_update_enabled(Prop *p)
{
	outfit_update_enabled(p->m_physicsOutfit);
	if (p->m_type == WALL && !game_is_trial()) outfit_remove_static(p->m_physicsOutfit);
}

void prop_list_add(PropList *l, Prop *p)
{
	if (l->count == l->cap) {
		l->cap = l->cap ? l->cap * 2 : 8;
		l->items = realloc(l->items, sizeof *l->items * (size_t)l->cap);
		if (!l->items) abort();
	}
	l->items[l->count++] = p;
}

static void prop_list_remove_at(PropList *l, int i)
{
	memmove(&l->items[i], &l->items[i + 1], sizeof *l->items * (size_t)(l->count - i - 1));
	l->count--;
}

// ---------------------------------------------------------------------------------- PropPool
void pool_init(PropPool *p)
{
	memset(p, 0, sizeof *p);
	p->nlists = 1;
}

void pool_update_init(PropPool *p)
{
	if (p->m_iLoadIndexJ >= 7) {
		PropList *last = &p->m_props[p->nlists - 1];
		Prop *lp = last->items[last->count - 1];
		p->m_fPropMinPos[p->nminmax] = lp->m_physicsOutfit->m_fMinPos;
		p->m_fPropMaxPos[p->nminmax] = lp->m_physicsOutfit->m_fMaxPos;
		p->nminmax++;
		p->m_iLoadIndexJ = 0;
		p->m_iLoadIndexI++;
		p->nlists++;
	}
	if (p->m_iLoadIndexI < 51) {
		PropList *l = &p->m_props[p->m_iLoadIndexI];
		if (p->m_iLoadIndexJ == 0) prop_list_add(l, prop_new((PropType)p->m_iLoadIndexI));
		else prop_list_add(l, prop_clone(l->items[0]));
		p->m_iLoadIndexJ++;
		p->m_iQ++;
		PropList *last = &p->m_props[p->nlists - 1];
		prop_reset_to_location(last->items[last->count - 1], vec2((float)(-2000 * p->m_iQ), 0.0f));
	}
}

bool pool_is_complete_init(const PropPool *p) { return p->m_iLoadIndexI == 51; }
float pool_percent_loaded(const PropPool *p) { return (float)p->m_iQ / 357.0f; }

static float pool_min(const PropPool *p, PropType t)
{
	if ((int)t < 0 || (int)t >= p->nminmax) { fprintf(stderr, "PropPool.GetMinPos(%d): out of range\n", t); abort(); }
	return p->m_fPropMinPos[t];
}

static float pool_max(const PropPool *p, PropType t)
{
	if ((int)t < 0 || (int)t >= p->nminmax) { fprintf(stderr, "PropPool.GetMaxPos(%d): out of range\n", t); abort(); }
	return p->m_fPropMaxPos[t];
}

void pool_reset_props(PropPool *p)
{
	int num = 0;
	for (int i = 0; i < p->nlists; i++)
		for (int j = 0; j < p->m_props[i].count; j++) {
			num++;
			prop_reset_to_location(p->m_props[i].items[j], vec2((float)(-2000 * num), 0.0f));
		}
}

static Prop *pool_init_prop(PropPool *p, PropType type, Vector2 location)
{
	Prop *prop;
	PropList *l = &p->m_props[type];
	if ((int)type >= p->nlists) { fprintf(stderr, "PropPool.InitProp(%d): no list\n", type); abort(); }
	if (l->count == 0) prop = prop_new(type);
	else { prop = l->items[0]; prop_list_remove_at(l, 0); }
	prop_reset_to_location(prop, location);
	return prop;
}

static void pool_add_prop(PropPool *p, Prop *prop) { prop_list_add(&p->m_props[prop->m_type], prop); }

static void pool_update_enabled(PropPool *p)
{
	for (int i = 0; i < p->nlists; i++)
		for (int j = 0; j < p->m_props[i].count; j++) prop_update_enabled(p->m_props[i].items[j]);
}

// -------------------------------------------------------------------------------- RoomDrawer
static void rd_init(RoomDrawer *d)
{
	d->m_bg[0] = sm_get_sprite("images/roomDraw/backDrop", vec2(-2000.0f, -2000.0f), BACKGROUND_DEPTH);
	d->m_bg[1] = sm_get_sprite("images/roomDraw/backDrop", vec2(-2000.0f, -2000.0f), BACKGROUND_DEPTH - 0.1f);
	d->m_floor[0] = sm_get_sprite("images/roomDraw/floor", vec2(-2000.0f, -2000.0f), FLOOR_DEPTH);
	d->m_floor[1] = sm_get_sprite("images/roomDraw/floor", vec2(-2000.0f, -2000.0f), FLOOR_DEPTH - 0.1f);
	d->m_roof[0] = sm_get_sprite("images/roomDraw/roof", vec2(-2000.0f, -2000.0f), FLOOR_DEPTH);
	d->m_roof[1] = sm_get_sprite("images/roomDraw/roof", vec2(-2000.0f, -2000.0f), FLOOR_DEPTH - 0.1f);
	d->m_area = rect(0, 0, 0, 0);
}

static void rd_draw(RoomDrawer *d)
{
	for (int i = 0; i < 2; i++)
		if (i == 0 || d->m_area.Width > 1280) {
			spr_draw(d->m_bg[i]);
			spr_draw(d->m_floor[i]);
			spr_draw(d->m_roof[i]);
		}
}

static void rd_update(RoomDrawer *d)
{
	Vector2 cam = sr_camera_position();
	RenderSprite **bg = d->m_bg, **fl = d->m_floor, **rf = d->m_roof;
	if (cam.X > bg[1]->dc.m_vPosition.X && (float)(d->m_area.X + d->m_area.Width) > bg[1]->dc.m_vPosition.X + 640.0f) {
		bg[0]->dc.m_vPosition = bg[1]->dc.m_vPosition;
		bg[1]->dc.m_vPosition = vec2(bg[1]->dc.m_vPosition.X + 1280.0f, bg[1]->dc.m_vPosition.Y);
	} else if (cam.X < bg[0]->dc.m_vPosition.X && (float)d->m_area.X + 640.0f + 1.0f < bg[0]->dc.m_vPosition.X) {
		bg[1]->dc.m_vPosition = bg[0]->dc.m_vPosition;
		bg[0]->dc.m_vPosition = vec2(bg[1]->dc.m_vPosition.X - 1280.0f, bg[1]->dc.m_vPosition.Y);
	} else {
		return;
	}
	for (int i = 0; i < 2; i++) {
		fl[i]->dc.m_vPosition = vec2(bg[i]->dc.m_vPosition.X, fl[i]->dc.m_vPosition.Y);
		rf[i]->dc.m_vPosition = vec2(bg[i]->dc.m_vPosition.X, rf[i]->dc.m_vPosition.Y);
	}
}

static void rd_set_type(RoomDrawer *d, RoomType type)
{
	Color c, c2;
	switch (type) {
	case BIRTHROOM: c = rgba(205, 150, 96, 255); c2 = rgba(176, 214, 210, 255); break;
	case CAFETERIA: c = rgba(180, 162, 126, 255); c2 = rgba(214, 155, 155, 255); break;
	case HALLWAY: c = rgba(216, 220, 167, 255); c2 = rgba(135, 220, 151, 255); break;
	case WAITINGROOM: c = rgba(93, 174, 145, 255); c2 = rgba(200, 159, 159, 255); break;
	case BEDSROOM: c = rgba(162, 196, 195, 255); c2 = rgba(98, 118, 118, 255); break;
	case PHYSIO: c = rgba(145, 114, 100, 255); c2 = rgba(233, 76, 0, 255); break;
	case LAB: c = rgba(198, 207, 227, 255); c2 = rgba(92, 92, 70, 255); break;
	case SURGERYTHEATRE: c = rgba(180, 207, 250, 255); c2 = rgba(250, 237, 130, 255); break;
	case DIAGNOSIS: c = rgba(245, 245, 142, 255); c2 = rgba(128, 128, 70, 255); break;
	case MORTUARY: c = rgba(198, 156, 199, 255); c2 = rgba(84, 57, 162, 255); break;
	default: c = rgba(255, 255, 255, 255); c2 = rgba(100, 100, 100, 255); break;
	}
	for (int i = 0; i < 2; i++) {
		d->m_bg[i]->dc.m_cTint = c;
		d->m_floor[i]->dc.m_cTint = c2;
	}
}

static void rd_set_area(RoomDrawer *d, Rectangle r)
{
	RenderSprite **bg = d->m_bg, **fl = d->m_floor, **rf = d->m_roof;
	d->m_area = r;
	if (d->m_area.Width < 1280) {
		RenderSprite *s[3] = { bg[0], fl[0], rf[0] };
		for (int i = 0; i < 3; i++) {
			s[i]->m_pImage->rect.Width = conv_i4((float)(d->m_area.Width + 1));   // SpriteImage.Width setter
			s[i]->dc.m_vSurfaceScale = vec2((float)(d->m_area.Width + 1), s[i]->dc.m_vSurfaceScale.Y);
		}
	} else {
		RenderSprite *s[3] = { bg[0], fl[0], rf[0] };
		for (int i = 0; i < 3; i++) {
			s[i]->m_pImage->rect.Width = conv_i4((float)s[i]->m_pImage->page->width);
			s[i]->dc.m_vSurfaceScale = vec2((float)s[i]->m_pImage->page->width, s[i]->dc.m_vSurfaceScale.Y);
		}
	}
	float bottom = (float)(r.Y + r.Height);
	float x0 = (float)r.X + (bg[0]->dc.m_vSurfaceScale.X - 1.0f) / 2.0f;
	float x1 = (float)r.X + (bg[1]->dc.m_vSurfaceScale.X - 1.0f) * 1.5f;
	float bgy = bottom - fl[0]->dc.m_vSurfaceScale.Y - bg[0]->dc.m_vSurfaceScale.Y / 2.0f;
	bg[0]->dc.m_vPosition = vec2(x0, bgy);
	bg[1]->dc.m_vPosition = vec2(x1, bgy);
	fl[0]->dc.m_vPosition = vec2(x0, bottom - fl[0]->dc.m_vSurfaceScale.Y / 2.0f);
	fl[1]->dc.m_vPosition = vec2(x1, bottom - fl[0]->dc.m_vSurfaceScale.Y / 2.0f);
	float rfy = bg[0]->dc.m_vPosition.Y - bg[0]->dc.m_vSurfaceScale.Y / 2.0f - rf[0]->dc.m_vSurfaceScale.Y / 2.0f;
	rf[0]->dc.m_vPosition = vec2(x0, rfy);
	rf[1]->dc.m_vPosition = vec2(x1, rfy);
}

// -------------------------------------------------------------------------------------- Room
#define SPAWN_HEIGHT 660.0f

static int rect_right(Rectangle r) { return r.X + r.Width; }

static void room_init(Room *r)
{
	memset(r, 0, sizeof *r);
	rd_init(&r->m_roomDraw);
}

static Vector2 quick_prop_spawn(Room *r, PropType type, Vector2 start, float pre, PropPool *pool)
{
	float num = 0.0f - pool_min(pool, type);
	float max_pos = pool_max(pool, type);
	start = vec2_add(start, vec2(pre + num, 0.0f));
	prop_list_add(&r->m_props, pool_init_prop(pool, type, start));
	start = vec2_add(start, vec2(max_pos, 0.0f));
	return start;
}

static float width_of(PropPool *pool, PropType t) { return 0.0f - pool_min(pool, t) + pool_max(pool, t); }

static void spawn_cafeteria(Room *r, PropPool *pool)
{
	Vector2 val = vec2((float)r->m_roomArea.X, SPAWN_HEIGHT);
	float rnd = rl_get_rand(0.0f, 1.0f);
	PropType type = LUNCHLADY;
	if (rnd < 0.5f) {
		val = quick_prop_spawn(r, type, val, rl_get_rand(0.0f, 150.0f), pool);
		type = GARBAGE;
	} else {
		type = LUNCHLADY;
		val = vec2_add(val, vec2(rl_get_rand(0.0f, 100.0f), 0.0f));
	}
	int num = conv_i4(rl_get_rand(0.0f, 3.0f));
	do {
		val = (type != CRAB_MEAL && type != LARGE_FOOD_TABLE && type != SMALL_FOOD_TABLE && type != BUFFET)
			? quick_prop_spawn(r, type, val, 40.0f, pool) : quick_prop_spawn(r, type, val, 100.0f, pool);
		type = CRAB_MEAL;
		if (num == 0) {
			type = CRAB_MEAL;
			num = conv_i4(rl_get_rand(0.0f, 3.0f));
		} else {
			rnd = rl_get_rand(0.0f, 1.0f);
			if (rnd < 0.5f) type = LARGE_FOOD_TABLE;
			else type = !(rnd < 0.8f) ? BUFFET : SMALL_FOOD_TABLE;
			num--;
		}
	} while (val.X < (float)(rect_right(r->m_roomArea) - 50) - width_of(pool, type));
}

static void spawn_hall(Room *r, PropPool *pool)
{
	Vector2 val = vec2((float)r->m_roomArea.X, SPAWN_HEIGHT);
	bool flag = false, flag2 = false, flag3 = false, flag4 = false;
	PropType pt = GURNEY;
	int num = 0;
	float rnd = rl_get_rand(0.0f, 1.0f);
	if (rnd < 0.5f) {
		pt = !(rnd < 0.25f) ? METAL_CABINET : CABINET;
	} else {
		flag = false;
		rnd = rl_get_rand(0.0f, 1.0f);
		if (((num == 0 && rnd < 0.333f) || (num == 1 && rnd < 0.5f) || num == 2) && !flag2) {
			flag2 = true; pt = CRUTCHES; num++;
		} else if (((num == 0 && rnd < 0.666f) || (num == 1 && flag4) || (num == 1 && flag2 && rnd < 0.5f) || num == 2) && !flag3) {
			flag3 = true; pt = ELDERLY; num++;
		} else if (!flag4) {
			pt = GURNEY; flag4 = true; num++;
		} else {
			val = vec2_add(val, vec2(500.0f, 0.0f));
			pt = PROP_MAX_TYPE;
		}
	}
	do {
		if (pt != PROP_MAX_TYPE) val = quick_prop_spawn(r, pt, val, 80.0f, pool);
		rnd = rl_get_rand(0.0f, 1.0f);
		if ((rnd < 0.5f || (flag4 && flag3 && flag4)) && !flag) {
			pt = !(rnd < 0.25f) ? METAL_CABINET : CABINET;
			flag = true;
			continue;
		}
		flag = false;
		rnd = rl_get_rand(0.0f, 1.0f);
		if (rnd < 0.333f && !flag2) { flag2 = true; pt = CRUTCHES; }
		else if (rnd < 0.666f && !flag3) { flag3 = true; pt = ELDERLY; }
		else if (!flag4) { pt = GURNEY; flag4 = true; }
		else { val = vec2_add(val, vec2(500.0f, 0.0f)); pt = PROP_MAX_TYPE; }
	} while ((pt != PROP_MAX_TYPE && val.X < (float)(rect_right(r->m_roomArea) - 90) - width_of(pool, pt))
		|| (pt == PROP_MAX_TYPE && val.X < (float)rect_right(r->m_roomArea)));
}

static void spawn_waiting(Room *r, PropPool *pool)
{
	Vector2 loc = vec2((float)(r->m_roomArea.X + 100), SPAWN_HEIGHT);
	float rnd = rl_get_rand(0.0f, 1.0f);
	PropType type = !(rnd < 0.7f) ? WAIT_CHAIR_PERSON : WAIT_CHAIR;
	int num = conv_i4(rl_get_rand(1.0f, 5.0f));
	do {
		loc = quick_prop_spawn(r, type, loc, 30.0f, pool);
		if (num > 0) {
			num--;
			rnd = rl_get_rand(0.0f, 1.0f);
			type = !(rnd < 0.7f) ? WAIT_CHAIR_PERSON : WAIT_CHAIR;
		} else {
			num = conv_i4(rl_get_rand(1.0f, 5.0f));
			rnd = rl_get_rand(0.0f, 1.0f);
			if (rnd < 0.4f) type = TABLE_SM_PAMPHLET;
			else type = !(rnd < 0.8f) ? GARBAGE : CABINET;
		}
	} while (loc.X < (float)(rect_right(r->m_roomArea) - 120) - width_of(pool, RECEPTION_DESK) - width_of(pool, type));
	quick_prop_spawn(r, RECEPTION_DESK, loc, 60.0f, pool);
}

static void spawn_beds(Room *r, PropPool *pool)
{
	float num = width_of(pool, FOOD_TRAY), num2 = width_of(pool, BED_PATIENT), num3 = width_of(pool, BEDSIDE_TABLE);
	Vector2 val = vec2((float)(r->m_roomArea.X + 100), SPAWN_HEIGHT);
	while (val.X + num + num2 + num3 + 100.0f < (float)rect_right(r->m_roomArea)) {
		float rnd = rl_get_rand(0.0f, 1.0f);
		if (rnd < 0.3f) quick_prop_spawn(r, FOOD_TRAY, val, 0.0f, pool);
		val = vec2_add(val, vec2(num + 10.0f, 0.0f));
		rnd = rl_get_rand(0.0f, 1.0f);
		if (rnd < 0.5f) quick_prop_spawn(r, BED_EMPTY, val, 0.0f, pool);
		else quick_prop_spawn(r, BED_PATIENT, val, 0.0f, pool);
		val = vec2_add(val, vec2(num2 + 10.0f, 0.0f));
		rnd = rl_get_rand(0.0f, 1.0f);
		if (rnd < 0.5f) quick_prop_spawn(r, BEDSIDE_TABLE, val, 0.0f, pool);
		else quick_prop_spawn(r, BEDSIDE_TABLE_FLOWER, val, 0.0f, pool);
		val = vec2_add(val, vec2(num3 + 10.0f, 0.0f));
		if (rl_get_rand(0.0f, 1.0f) < 0.2f && val.X < (float)(rect_right(r->m_roomArea) - 10) - width_of(pool, BYPASS_MACHINE))
			val = quick_prop_spawn(r, BYPASS_MACHINE, val, 10.0f, pool);
		val = vec2_add(val, vec2(70.0f, 0.0f));
	}
}

static void spawn_physio(Room *r, PropPool *pool)
{
	bool flag = false, flag2 = false, flag3 = false;
	Vector2 loc = vec2((float)r->m_roomArea.X, SPAWN_HEIGHT);
	for (int i = 0; i < 3; i++) {
		float rnd = rl_get_rand(0.0f, 1.0f);
		if ((i == 0 && rnd < 0.3f) || (i == 2 && !flag) || (i == 1 && rnd < 0.5f && !flag)) {
			loc = quick_prop_spawn(r, WHEELCHAIR, loc, 100.0f, pool);
			flag = true;
		} else if ((i == 0 && rnd < 0.6f) || (i == 2 && !flag2) || (i == 1 && !flag2 && flag3) || (i == 1 && !flag2 && !flag3 && rnd < 0.5f)) {
			loc = quick_prop_spawn(r, PHYSIO_BARS, loc, 100.0f, pool);
			flag2 = true;
		} else {
			loc = quick_prop_spawn(r, ARMLESS_GIRL, loc, 100.0f, pool);
			loc = quick_prop_spawn(r, LIMB_TABLE, loc, 10.0f, pool);
			flag3 = true;
		}
	}
}

static void spawn_lab(Room *r, PropPool *pool)
{
	Vector2 val = vec2((float)r->m_roomArea.X, SPAWN_HEIGHT);
	PropType pt = LAB_GEN_TABLE1;
	float num = 0.0f;
	float rnd = rl_get_rand(0.0f, 1.0f);
	if (rnd < 0.3f) { pt = LAB_GEN_TABLE1; num = 50.0f; }
	else if (rnd < 0.6f) { pt = LAB_MICROSCOPE_TABLE; num = 50.0f; }
	else { pt = LAB_PILL_TABLE; num = 50.0f; }
	int num2 = conv_i4(rl_get_rand(1.0f, 4.0f));
	do {
		val = quick_prop_spawn(r, pt, val, 10.0f + num, pool);
		if (num2 > 0) {
			num2--;
			num = 0.0f;
			rnd = rl_get_rand(0.0f, 1.0f);
			if (rnd < 0.4f) { pt = LAB_GEN_TABLE1; num = 50.0f; }
			else if (rnd < 0.7f) { pt = LAB_MICROSCOPE_TABLE; num = 50.0f; }
			else { pt = LAB_PILL_TABLE; num = 50.0f; }
			if (rl_get_rand(0.0f, 1.0f) < 0.5f) {
				if (val.X < (float)rect_right(r->m_roomArea) - (width_of(pool, pt) + 80.0f + num)) {
					val = quick_prop_spawn(r, pt, val, 80.0f + num, pool);
					pt = LAB_CHAIR;
					num = 0.0f;
				}
			} else {
				val = vec2_add(val, vec2(70.0f, 0.0f));
			}
		} else {
			num2 = conv_i4(rl_get_rand(1.0f, 4.0f));
			if (rl_get_rand(0.0f, 1.0f) < 0.5f) { pt = LAB_CABINET; val = vec2_add(val, vec2(70.0f, 0.0f)); num = 0.0f; }
			else { pt = COAT_STAND; val = vec2_add(val, vec2(50.0f, 0.0f)); num = 0.0f; }
		}
	} while (val.X < (float)rect_right(r->m_roomArea) - (width_of(pool, pt) + 50.0f + num));
}

static void spawn_surgery(Room *r, PropPool *pool)
{
	Vector2 loc = vec2((float)r->m_roomArea.X, SPAWN_HEIGHT);
	static const PropType list[] = { SURGERY_LIGHT, SURGERY_PATIENT, SURGEON, SURGEON_MONITOR, SURGERY_CABINET,
		SINK, SINK, SINK, SINK, COAT_STAND, COAT_STAND };
	for (size_t i = 0; i < sizeof list / sizeof *list; i++)
		loc = quick_prop_spawn(r, list[i], loc, list[i] == SURGEON_MONITOR ? 80.0f : 50.0f, pool);
}

static void spawn_exam(Room *r, PropPool *pool)
{
	Vector2 loc = vec2((float)r->m_roomArea.X, SPAWN_HEIGHT);
	float rnd = rl_get_rand(0.0f, 1.0f);
	if (rnd < 0.5f) {
		PropType bed = rl_get_rand(0.0f, 1.0f) < 0.5f ? EXAM_BED_EMPTY : EXAM_BED_FULL;
		loc = quick_prop_spawn(r, SKELETON, loc, 50.0f, pool);
		loc = quick_prop_spawn(r, bed, loc, 50.0f, pool);
		loc = quick_prop_spawn(r, DOC_EXAMINER, loc, 50.0f, pool);
		loc = quick_prop_spawn(r, EXAM_DESK, loc, 50.0f, pool);
	} else {
		loc = quick_prop_spawn(r, XRAY, loc, 100.0f, pool);
		loc = quick_prop_spawn(r, DOC_EXAMINER, loc, 70.0f, pool);
		loc = quick_prop_spawn(r, EXAM_DESK, loc, 60.0f, pool);
	}
}

static void spawn_mortuary(Room *r, PropPool *pool)
{
	Vector2 loc = vec2((float)r->m_roomArea.X, SPAWN_HEIGHT);
	PropType pt = DOCTOR;   // (four dead assignments before it)
	do {
		loc = quick_prop_spawn(r, pt, loc, 80.0f, pool);
		PropType prev = pt;
		float rnd = rl_get_rand(0.0f, 1.0f);
		if (rnd < 0.2f) pt = DEAD_BODY;
		else if (rnd < 0.4f) pt = DEAD_SHELF1;
		else if (rnd < 0.6f) pt = DEAD_SHELF2;
		else if (rnd < 0.8f) pt = METAL_CABINET;
		else if (rnd <= 1.0f) {
			pt = DOCTOR;
			if (pt == prev) pt = DEAD_BODY;
		}
	} while (loc.X < (float)rect_right(r->m_roomArea) - (width_of(pool, pt) + 100.0f));
}

static void spawn_generic(Room *r, PropPool *pool)   // unreachable for types 1-9 (kept literal)
{
	Vector2 val = vec2((float)r->m_roomArea.X, SPAWN_HEIGHT);
	PropType type = (PropType)conv_i4(rl_get_rand(20.0f, 51.0f));
	float num = 0.0f - pool_min(pool, type) + 50.0f;
	float num2 = pool_max(pool, type) + 50.0f;
	val = vec2_add(val, vec2(num, 0.0f));
	while (val.X + num2 < (float)(r->m_roomArea.X + r->m_roomArea.Width)) {
		prop_list_add(&r->m_props, pool_init_prop(pool, type, val));
		val = vec2_add(val, vec2(num2, 0.0f));
		type = (PropType)conv_i4(rl_get_rand(20.0f, 51.0f));
		num = 0.0f - pool_min(pool, type) + 50.0f;
		num2 = pool_max(pool, type) + 50.0f;
		val = vec2_add(val, vec2(num, 0.0f));
	}
}

static void room_initialize(Room *r, RoomType type, Rectangle area, PropPool *pool)
{
	r->m_roomArea = area;
	r->m_type = type;
	rd_set_type(&r->m_roomDraw, type);
	rd_set_area(&r->m_roomDraw, r->m_roomArea);
	switch (type) {
	case BIRTHROOM: {
		static const PropType t[4] = { MOTHER, DOCTOR, DOC_STAND, OLD_COMP };
		static const int dx[4] = { 150, 700, 1000, 1300 };
		for (int i = 0; i < 4; i++)
			prop_list_add(&r->m_props, pool_init_prop(pool, t[i], vec2((float)(r->m_roomArea.X + dx[i]), 669.0f)));
		break;
	}
	case CAFETERIA: spawn_cafeteria(r, pool); break;
	case HALLWAY: spawn_hall(r, pool); break;
	case WAITINGROOM: spawn_waiting(r, pool); break;
	case BEDSROOM: spawn_beds(r, pool); break;
	case PHYSIO: spawn_physio(r, pool); break;
	case LAB: spawn_lab(r, pool); break;
	case SURGERYTHEATRE: spawn_surgery(r, pool); break;
	case DIAGNOSIS: spawn_exam(r, pool); break;
	case MORTUARY: spawn_mortuary(r, pool); break;
	default: spawn_generic(r, pool); break;
	}
}

static void room_draw(Room *r)
{
	for (int i = 0; i < r->m_props.count; i++) outfit_draw(r->m_props.items[i]->m_physicsOutfit);
	rd_draw(&r->m_roomDraw);
}

static void room_update(Room *r, const TimeTracker *t)
{
	for (int i = 0; i < r->m_props.count; i++) {
		prop_update(r->m_props.items[i], t);
		prop_update_enabled(r->m_props.items[i]);
	}
	rd_update(&r->m_roomDraw);
}

static void room_clean(Room *r, PropPool *pool)
{
	for (int i = 0; i < r->m_props.count; i++) {
		prop_reset_to_location(r->m_props.items[i], vec2(-5000.0f, 667.0f));
		pool_add_prop(pool, r->m_props.items[i]);
	}
	r->m_props.count = 0;
	rd_set_area(&r->m_roomDraw, rect(-10000, 0, 1300, 768));
}

// ------------------------------------------------------------------------------ RoomManager
void rm_init(RoomManager *rm)
{
	memset(rm, 0, sizeof *rm);
	rm_initialize(rm);
}

void rm_initialize(RoomManager *rm)
{
	if (rm->m_propPool) {
		for (int i = 0; i < 5; i++) room_clean(&rm->m_rooms[i], rm->m_propPool);
	} else {
		for (int j = 0; j < 5; j++) room_init(&rm->m_rooms[j]);
		rm->has_rooms = true;
	}
	if (!rm->m_propPool) {
		rm->m_propPool = xcalloc(1, sizeof *rm->m_propPool);
		pool_init(rm->m_propPool);
	} else {
		pool_reset_props(rm->m_propPool);
	}
	rm->m_iNextRoomIndex = 0;
	rm->m_iLastRoomIndex = -1;
	rm->m_lastRoomType = BIRTHROOM;
	rm->m_iRoomsCreated = 0;
}

void rm_draw(RoomManager *rm)
{
	for (int i = 0; i < 5; i++) room_draw(&rm->m_rooms[i]);
}

static void rm_get_random_room(RoomManager *rm)
{
	rm->m_iRoomsCreated++;
	Rectangle r = rect(0, 0, 1300, 768);
	RoomType type;
	for (type = (RoomType)conv_i4(rl_get_rand(1.0f, 10.0f)); type == rm->m_lastRoomType; type = (RoomType)conv_i4(rl_get_rand(1.0f, 10.0f))) {}
	if (rm->m_iLastRoomIndex == -1) type = BIRTHROOM;
	switch (type) {
	case BIRTHROOM: r.Width = 1400; break;
	case CAFETERIA: r.Width = conv_i4(rl_get_rand(2000.0f, 4000.0f)); break;
	case HALLWAY: r.Width = conv_i4(rl_get_rand(1500.0f, 2500.0f)); break;
	case WAITINGROOM: r.Width = conv_i4(rl_get_rand(1300.0f, 3000.0f)); break;
	case BEDSROOM: r.Width = conv_i4(rl_get_rand(1300.0f, 3000.0f)); break;
	case PHYSIO: r.Width = 2000; break;
	case LAB: r.Width = conv_i4(rl_get_rand(2000.0f, 4000.0f)); break;
	case SURGERYTHEATRE: r.Width = 2750; break;
	case DIAGNOSIS: r.Width = 1200; break;
	case MORTUARY: r.Width = conv_i4(rl_get_rand(2000.0f, 4000.0f)); break;
	default: break;
	}
	if (rm->m_iLastRoomIndex >= 0) r.X = rect_right(rm->m_rooms[rm->m_iLastRoomIndex].m_roomArea);
	Room *room = &rm->m_rooms[rm->m_iNextRoomIndex];
	room_clean(room, rm->m_propPool);
	room_initialize(room, type, r, rm->m_propPool);
	// (Trial mode's wall in room 15: off in the port.)
	rm->m_iLastRoomIndex = rm->m_iNextRoomIndex;
	rm->m_iNextRoomIndex++;
	if (rm->m_iNextRoomIndex >= 5) rm->m_iNextRoomIndex = 0;
	rm->m_lastRoomType = type;
}

void rm_update(RoomManager *rm, const TimeTracker *t, struct Player *p)
{
	if (rm->m_iLastRoomIndex < 0 || (float)rect_right(rm->m_rooms[rm->m_iLastRoomIndex].m_roomArea) < player_position(p).X + 1300.0f)
		rm_get_random_room(rm);
	for (int i = 0; i < 5; i++) room_update(&rm->m_rooms[i], t);
	pool_update_enabled(rm->m_propPool);
}

// -------------------------------------------------------------------------- PropSoundPlayer
static SoundEffect *m_cheers[5], *m_exclaims[44], *m_riffs[8];
static int wait_counter;

void psp_initialize(void)
{
	static const char *const cheers[5] = {
		"sounds/freesound/cheer/18666__Halleck__curtain_call_16_1", "sounds/freesound/cheer/18666__Halleck__curtain_call_16_2",
		"sounds/freesound/cheer/18666__Halleck__curtain_call_16_3", "sounds/freesound/cheer/18666__Halleck__curtain_call_16_4",
		"sounds/freesound/cheer/18666__Halleck__curtain_call_16_5",
	};
	static const char *const exclaims[44] = {
		"extreme1", "extreme2", "extreme3", "radical1", "rockout1", "yeah1", "yeah2", "rockroll1", "bodacious1",
		"sick1", "sick2", "radical2", "radical3", "rockout2", "rockout3", "extreme4", "gnarly1", "gnarly2", "gnarly3",
		"rockroll2", "bodacious2", "bodacious3", "leet", "leet2", "uberleet1", "pwned1", "awesome1", "awesome2",
		"thebomb1", "thebomb2", "thebomb3", "coolbeans1", "copasetic1", "fresh1", "funkyfresh1", "funkalicious1",
		"fresh2", "tothemax1", "totheextreme1", "tubular1", "tubular2", "wicked1", "wicked2", "awesome3",
	};
	static const char *const riffs[8] = { "11767", "11770", "11780", "11782", "11790", "11806", "11923", "11925" };
	char name[160];
	for (int i = 0; i < 5; i++) m_cheers[i] = snd_get(cheers[i]);
	for (int i = 0; i < 44; i++) { snprintf(name, sizeof name, "sounds/exclaims/%s", exclaims[i]); m_exclaims[i] = snd_get(name); }
	for (int i = 0; i < 8; i++) { snprintf(name, sizeof name, "sounds/freesound/slides/%s__SpeedY", riffs[i]); m_riffs[i] = snd_get(name); }
	wait_counter = conv_i4(rl_get_rand(3.0f, 8.0f));
}

void psp_activate_sound(void)
{
	snd_add_to_play(m_riffs[conv_i4(rl_get_rand(0.0f, 8.0f))], 0.7f, 0.0f, 0);
	wait_counter--;
	if (wait_counter <= 0) {
		snd_add_to_play(m_cheers[conv_i4(rl_get_rand(0.0f, 5.0f))], 1.0f, 0.0f, 0);
		if (rl_get_rand(0.0f, 1.0f) < 0.2f && game_get_avatar() == NULL)
			snd_add_to_play(m_exclaims[conv_i4(rl_get_rand(0.0f, 44.0f))], 0.7f, 0.0f, 200);
		wait_counter = conv_i4(rl_get_rand(3.0f, 8.0f));
	}
}

// ---------------------------------------------------------------------- GenericParticleImgs
static SpriteImage *m_particle[12];

void gpi_initialize(void)
{
	static const Rectangle r[12] = {
		{ 5, 3, 96, 68 }, { 104, 9, 104, 92 }, { 221, 12, 80, 81 }, { 304, 3, 121, 113 }, { 0, 118, 101, 86 },
		{ 115, 103, 142, 136 }, { 258, 119, 120, 116 }, { 386, 134, 114, 116 }, { 13, 259, 148, 142 },
		{ 188, 263, 146, 148 }, { 350, 250, 162, 169 }, { 23, 410, 100, 100 },
	};
	for (int i = 0; i < 12; i++) m_particle[i] = sm_get_image_rect("images/particles", r[i]);
}

SpriteImage *gpi_get_particle(void) { return m_particle[conv_i4(rl_get_rand(0.0f, 12.0f))]; }
