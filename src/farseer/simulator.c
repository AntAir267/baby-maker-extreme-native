// PhysicsSimulator (PhysicsSimulator.cs), GenericList.RemoveDisposed (GenericList.cs), Controller
// and ScalingController (Controllers/Controller.cs, ScalingController.cs). Springs (SpringList is
// always empty in the game) and the Stopwatch diagnostics (EnableDiagnostics is never set) are
// left out.
#include <stdio.h>
#include <stdlib.h>
#include "fs_internal.h"

static void default_throw(const char *what)
{
	fprintf(stderr, "farseer: unhandled C# exception: %s\n", what);
	abort();
}

void (*cs_throw)(const char *what) = default_throw;

// ---- ScalingController ------------------------------------------------------------------------

// ScalingController(float, float) (ScalingController.cs:145) + Controller.Enabled = true
fs_controller *fs_scaling_controller_new(float preferred_update_interval, float maximum_update_interval)
{
	fs_controller *c = fs_xcalloc(1, sizeof *c);
	c->enabled = true;
	c->update_interval_ = preferred_update_interval;
	c->maximum_update_interval_ = maximum_update_interval;
	return c;
}

void fs_controller_free(fs_controller *c) { free(c); }

// ScalingController.UpdateInterval getter (:129)
static float scaling_update_interval(const fs_controller *c) { return c->update_interval_ + c->scaling_penalty_; }

// ScalingController.GetUpdateInterval (:151)
static float scaling_get_update_interval(fs_controller *c, float dt)
{
	if (c->update_interval_ > 0.0f && c->enabled) {
		c->elapsed_time_ += dt;
		if (c->elapsed_time_ < scaling_update_interval(c)) return 0.0f;
		float elapsed = c->elapsed_time_;
		c->elapsed_time_ = 0.0f;
		return elapsed;
	}
	return dt;
}

// ScalingController.Update (:188): only its own fields change; the simulator's dt does not.
void fs_controller_update(fs_controller *c, float dt, float dt_real)
{
	dt = scaling_get_update_interval(c, dt);
	if (dt != 0.0f) {
		if (scaling_update_interval(c) < dt_real) {
			// IncreaseUpdateInterval (:167)
			if (c->scaling_penalty_ + c->update_interval_ / 4.0f <= c->maximum_update_interval_)
				c->scaling_penalty_ += c->update_interval_ / 4.0f;
		} else {
			// DecreaseUpdateInterval (:175)
			c->scaling_penalty_ -= c->update_interval_ / 8.0f;
			if (c->scaling_penalty_ < 0.0f) c->scaling_penalty_ = 0.0f;
		}
	}
}

// ScalingController.Validate (:184)
void fs_controller_validate(fs_controller *c) { (void)c; }

// ---- construction -----------------------------------------------------------------------------

static void free_all_arbiters(fs_physics_simulator *sim)
{
	for (int i = 0; i < sim->all_arbiters_.count; i++) fs_arbiter_free(sim->all_arbiters_.items[i]);
	fs_ptr_list_free(&sim->all_arbiters_);
}

static void free_lists(fs_physics_simulator *sim)
{
	fs_selective_sweep_free(sim->broad_phase_collider_);
	sim->broad_phase_collider_ = NULL;
	free_all_arbiters(sim);
	fs_ptr_list_free(&sim->arbiter_pool_);
	fs_ptr_list_free(&sim->body_add_list_);
	fs_ptr_list_free(&sim->body_remove_list_);
	fs_ptr_list_free(&sim->controller_add_list_);
	fs_ptr_list_free(&sim->controller_remove_list_);
	fs_ptr_list_free(&sim->geom_add_list_);
	fs_ptr_list_free(&sim->geom_remove_list_);
	fs_ptr_list_free(&sim->joint_add_list_);
	fs_ptr_list_free(&sim->joint_remove_list_);
	fs_ptr_list_free(&sim->geom_list);
	fs_ptr_list_free(&sim->body_list);
	fs_ptr_list_free(&sim->controller_list);
	fs_ptr_list_free(&sim->joint_list);
	fs_ptr_list_free(&sim->arbiter_list);
	free(sim->geom_pair_bitmap_);
	sim->geom_pair_bitmap_ = NULL;
	sim->geom_pair_bitmap_size_ = 0;
	sim->geom_pair_geom_count_ = -1;
	sim->has_geom_pair_bitmap_ = false;
}

// PhysicsSimulator.ConstructPhysicsSimulator (PhysicsSimulator.cs:153): fresh lists, a new
// SelectiveSweepCollider, a new ArbiterList (no bitmap yet) and a Pool of 128 new arbiters.
static void construct_physics_simulator(fs_physics_simulator *sim, Vector2 gravity)
{
	sim->broad_phase_collider_ = fs_selective_sweep_new(sim);
	sim->gravity = gravity;
	sim->geom_pair_geom_count_ = -1;
	for (int i = 0; i < 128; i++) {   // new Pool<Arbiter>(128): Push(new T()) x128
		fs_arbiter *a = fs_arbiter_new();
		fs_ptr_list_add(&sim->all_arbiters_, a);
		fs_ptr_list_add(&sim->arbiter_pool_, a);
	}
}

// PhysicsSimulator(Vector2 gravity) (PhysicsSimulator.cs:140) with field initialisers (:44-60)
fs_physics_simulator *fs_sim_new(Vector2 gravity)
{
	fs_physics_simulator *sim = fs_xcalloc(1, sizeof *sim);
	sim->enabled = true;
	sim->bias_factor = 0.8f;
	sim->max_contacts_to_resolve = 4;
	sim->friction_type = FS_FRICTION_AVERAGE;
	sim->allowed_penetration = 0.05f;
	sim->iterations = 5;
	construct_physics_simulator(sim, gravity);
	return sim;
}

void fs_sim_free(fs_physics_simulator *sim)
{
	if (!sim) return;
	free_lists(sim);
	free(sim);
}

// PhysicsSimulator.Clear (PhysicsSimulator.cs:283): ConstructPhysicsSimulator(Gravity). Pending
// adds/removes, arbiters (and their warm-start impulses) and the broad phase are dropped; the
// geoms, bodies and joints themselves are untouched (InSimulation stays as it was).
void fs_sim_clear(fs_physics_simulator *sim)
{
	Vector2 gravity = sim->gravity;
	free_lists(sim);
	construct_physics_simulator(sim, gravity);
}

// ---- Add / Remove (PhysicsSimulator.cs:178-260) -------------------------------------------------

void fs_sim_add_geom(fs_physics_simulator *sim, fs_geom *geometry)
{
	if (!geometry) { cs_throw("ArgumentNullException: Can't add null geometry"); return; }
	if (!fs_ptr_list_contains(&sim->geom_add_list_, geometry)) fs_ptr_list_add(&sim->geom_add_list_, geometry);
}

void fs_sim_remove_geom(fs_physics_simulator *sim, fs_geom *geometry)
{
	if (!geometry) { cs_throw("ArgumentNullException: Can't remove null geometry"); return; }
	fs_ptr_list_add(&sim->geom_remove_list_, geometry);
}

void fs_sim_add_body(fs_physics_simulator *sim, fs_body *body)
{
	if (!body) { cs_throw("ArgumentNullException: Can't add null body"); return; }
	if (!fs_ptr_list_contains(&sim->body_add_list_, body)) fs_ptr_list_add(&sim->body_add_list_, body);
}

void fs_sim_remove_body(fs_physics_simulator *sim, fs_body *body)
{
	if (!body) { cs_throw("ArgumentNullException: Can't remove null body"); return; }
	fs_ptr_list_add(&sim->body_remove_list_, body);
}

void fs_sim_add_controller(fs_physics_simulator *sim, fs_controller *c)
{
	if (!c) { cs_throw("ArgumentNullException: Can't add null controller"); return; }
	if (!fs_ptr_list_contains(&sim->controller_add_list_, c)) fs_ptr_list_add(&sim->controller_add_list_, c);
}

void fs_sim_remove_controller(fs_physics_simulator *sim, fs_controller *c)
{
	if (!c) { cs_throw("ArgumentNullException: Can't remove null controller"); return; }
	fs_ptr_list_add(&sim->controller_remove_list_, c);
}

void fs_sim_add_joint(fs_physics_simulator *sim, fs_joint *joint)
{
	if (!joint) { cs_throw("ArgumentNullException: Can't add null joint"); return; }
	if (!fs_ptr_list_contains(&sim->joint_add_list_, joint)) fs_ptr_list_add(&sim->joint_add_list_, joint);
}

void fs_sim_remove_joint(fs_physics_simulator *sim, fs_joint *joint)
{
	if (!joint) { cs_throw("ArgumentNullException: Can't remove null joint"); return; }
	fs_ptr_list_add(&sim->joint_remove_list_, joint);
}

// ---- step -------------------------------------------------------------------------------------

// PhysicsSimulator.ProcessAddedItems (PhysicsSimulator.cs:492)
static void process_added_items(fs_physics_simulator *sim)
{
	int n = sim->geom_add_list_.count;
	for (int i = 0; i < n; i++) {
		fs_geom *g = sim->geom_add_list_.items[i];
		if (!fs_ptr_list_contains(&sim->geom_list, g)) {
			g->in_simulation = true;
			fs_ptr_list_add(&sim->geom_list, g);
			fs_selective_sweep_add(sim->broad_phase_collider_, g);
		}
	}
	fs_ptr_list_clear(&sim->geom_add_list_);
	n = sim->body_add_list_.count;
	for (int j = 0; j < n; j++) {
		fs_body *b = sim->body_add_list_.items[j];
		if (!fs_ptr_list_contains(&sim->body_list, b)) fs_ptr_list_add(&sim->body_list, b);
	}
	fs_ptr_list_clear(&sim->body_add_list_);
	n = sim->controller_add_list_.count;
	for (int k = 0; k < n; k++) {
		fs_controller *c = sim->controller_add_list_.items[k];
		if (!fs_ptr_list_contains(&sim->controller_list, c)) fs_ptr_list_add(&sim->controller_list, c);
	}
	fs_ptr_list_clear(&sim->controller_add_list_);
	n = sim->joint_add_list_.count;
	for (int l = 0; l < n; l++) {
		fs_joint *jt = sim->joint_add_list_.items[l];
		if (!fs_ptr_list_contains(&sim->joint_list, jt)) fs_ptr_list_add(&sim->joint_list, jt);
	}
	fs_ptr_list_clear(&sim->joint_add_list_);
}

// PhysicsSimulator.ProcessRemovedItems (PhysicsSimulator.cs:543)
static void process_removed_items(fs_physics_simulator *sim)
{
	int n = sim->geom_remove_list_.count;
	for (int i = 0; i < n; i++) {
		fs_geom *g = sim->geom_remove_list_.items[i];
		g->in_simulation = false;
		fs_ptr_list_remove(&sim->geom_list, g);
		for (int num = sim->arbiter_list.count; num > 0; num--) {
			fs_arbiter *a = sim->arbiter_list.items[num - 1];
			if (a->geometry_a == g || a->geometry_b == g) {
				fs_sim_arbiter_pool_insert(sim, a);
				fs_arbiter_list_remove(sim, a);   // removes the first Equal arbiter (A5/NOTES)
			}
		}
	}
	if (sim->geom_remove_list_.count > 0) fs_selective_sweep_process_removed_geoms(sim->broad_phase_collider_);
	fs_ptr_list_clear(&sim->geom_remove_list_);
	n = sim->body_remove_list_.count;
	for (int j = 0; j < n; j++) fs_ptr_list_remove(&sim->body_list, sim->body_remove_list_.items[j]);
	fs_ptr_list_clear(&sim->body_remove_list_);
	n = sim->controller_remove_list_.count;
	for (int k = 0; k < n; k++) fs_ptr_list_remove(&sim->controller_list, sim->controller_remove_list_.items[k]);
	fs_ptr_list_clear(&sim->controller_remove_list_);
	n = sim->joint_remove_list_.count;
	for (int l = 0; l < n; l++) fs_ptr_list_remove(&sim->joint_list, sim->joint_remove_list_.items[l]);
	fs_ptr_list_clear(&sim->joint_remove_list_);
}

// GenericList<T>.RemoveDisposed (GenericList.cs:49): collect, then Remove each (first match).
typedef bool (*is_disposed_fn)(const void *item);
static bool geom_is_disposed(const void *p) { return ((const fs_geom *)p)->is_disposed_; }
static bool body_is_disposed(const void *p) { return ((const fs_body *)p)->is_disposed_; }
static bool controller_is_disposed(const void *p) { return ((const fs_controller *)p)->is_disposed_; }
static bool joint_is_disposed(const void *p) { return ((const fs_joint *)p)->is_disposed_; }

static int remove_disposed(fs_ptr_list *l, is_disposed_fn disposed)
{
	fs_ptr_list marked = { 0 };
	for (int i = 0; i < l->count; i++)
		if (disposed(l->items[i])) fs_ptr_list_add(&marked, l->items[i]);
	for (int j = 0; j < marked.count; j++) fs_ptr_list_remove(l, marked.items[j]);
	int n = marked.count;
	fs_ptr_list_free(&marked);
	return n;
}

// PhysicsSimulator.ProcessDisposedItems (PhysicsSimulator.cs:590)
static void process_disposed_items(fs_physics_simulator *sim)
{
	for (int i = 0; i < sim->controller_list.count; i++) fs_controller_validate(sim->controller_list.items[i]);
	for (int j = 0; j < sim->joint_list.count; j++) fs_joint_validate(sim->joint_list.items[j]);
	int n = remove_disposed(&sim->geom_list, geom_is_disposed);
	if (n > 0) fs_selective_sweep_process_disposed_geoms(sim->broad_phase_collider_);
	remove_disposed(&sim->body_list, body_is_disposed);
	remove_disposed(&sim->controller_list, controller_is_disposed);
	remove_disposed(&sim->joint_list, joint_is_disposed);
	fs_arbiter_list_clean_arbiter_list(sim);
}

// PhysicsSimulator.ProcessAddedAndRemoved (PhysicsSimulator.cs:294)
void fs_sim_process_added_and_removed(fs_physics_simulator *sim)
{
	process_added_items(sim);
	process_removed_items(sim);
	process_disposed_items(sim);
}

// PhysicsSimulator.DoNarrowPhaseCollision (PhysicsSimulator.cs:402). OnCollision handlers run
// in here; ArbiterList.Count is re-read every iteration as in the C#.
static void do_narrow_phase_collision(fs_physics_simulator *sim)
{
	for (int i = 0; i < sim->arbiter_list.count; i++) fs_arbiter_collide(sim->arbiter_list.items[i]);
	fs_arbiter_list_remove_contact_count_equals_zero(sim);
}

// PhysicsSimulator.ApplyForces (PhysicsSimulator.cs:411)
static void apply_forces(fs_physics_simulator *sim, float dt, float dt_real)
{
	for (int i = 0; i < sim->controller_list.count; i++) {
		fs_controller *c = sim->controller_list.items[i];
		if (c->enabled && !c->is_disposed_) fs_controller_update(c, dt, dt_real);
	}
	for (int k = 0; k < sim->body_list.count; k++) {
		fs_body *body = sim->body_list.items[k];
		if (body->enabled && !body->is_static && !body->is_disposed_) {
			fs_body_apply_impulses(body);
			if (!body->ignore_gravity) {
				body->force.X = body->force.X + sim->gravity.X * body->mass;
				body->force.Y = body->force.Y + sim->gravity.Y * body->mass;
			}
			fs_body_integrate_velocity(body, dt);
			fs_body_clear_force(body);
			fs_body_clear_torque(body);
		}
	}
}

// PhysicsSimulator.ApplyImpulses (PhysicsSimulator.cs:445)
static void apply_impulses(fs_physics_simulator *sim, float dt)
{
	float inverse_dt = 1.0f / dt;
	for (int i = 0; i < sim->joint_list.count; i++) {
		fs_joint *j = sim->joint_list.items[i];
		if (j->enabled && !j->is_disposed_) fs_joint_pre_step(j, inverse_dt);
	}
	for (int j = 0; j < sim->arbiter_list.count; j++) {
		fs_arbiter *a = sim->arbiter_list.items[j];
		if (a->geometry_a->collision_response_enabled && a->geometry_b->collision_response_enabled)
			fs_arbiter_pre_step_impulse(a, inverse_dt);
	}
	for (int k = 0; k < sim->iterations; k++) {
		for (int l = 0; l < sim->joint_list.count; l++) {
			fs_joint *jt = sim->joint_list.items[l];
			if (jt->enabled && !jt->is_disposed_) fs_joint_update(jt);
		}
		for (int m = 0; m < sim->arbiter_list.count; m++) {
			fs_arbiter *a = sim->arbiter_list.items[m];
			if (a->geometry_a->collision_response_enabled && a->geometry_b->collision_response_enabled)
				fs_arbiter_apply_impulse(a);
		}
	}
}

// PhysicsSimulator.UpdatePositions (PhysicsSimulator.cs:481)
static void update_positions(fs_physics_simulator *sim, float dt)
{
	for (int i = 0; i < sim->body_list.count; i++) {
		fs_body *b = sim->body_list.items[i];
		if (b->enabled && !b->is_static && !b->is_disposed_) fs_body_integrate_position(b, dt);
	}
}

// PhysicsSimulator.Update(float dt, float dtReal) (PhysicsSimulator.cs:301)
void fs_sim_update_real(fs_physics_simulator *sim, float dt, float dt_real)
{
	process_added_items(sim);
	process_removed_items(sim);
	process_disposed_items(sim);
	fs_arbiter_list_prepare_for_broadphase_collision(sim);
	if (dt != 0.0f && sim->enabled) {
		fs_selective_sweep_update(sim->broad_phase_collider_);   // DoBroadPhaseCollision (:397)
		do_narrow_phase_collision(sim);
		apply_forces(sim, dt, dt_real);
		apply_impulses(sim, dt);
		update_positions(sim, dt);
	}
}

// PhysicsSimulator.Update(float dt) (PhysicsSimulator.cs:289)
void fs_sim_update(fs_physics_simulator *sim, float dt)
{
	fs_sim_update_real(sim, dt, 0.0f);
}
