// Arbiter (Dynamics/Arbiter.cs), ArbiterList (Dynamics/ArbiterList.cs), GeomPairBitmap
// (Collisions/GeomPairBitmap.cs), CollisionIdGenerator (Collisions/CollisionIdGenerator.cs) and
// Pool<Arbiter> (Pool.cs, a Stack: LIFO).
#include <stdlib.h>
#include <string.h>
#include "fs_internal.h"

// Arbiter() (Arbiter.cs:90): three ContactLists of capacity MaxContactsToDetect.
fs_arbiter *fs_arbiter_new(void)
{
	fs_arbiter *a = fs_xcalloc(1, sizeof *a);
	int cap = fs_max_contacts_to_detect > 0 ? fs_max_contacts_to_detect : 1;
	a->contact_list.items = fs_xmalloc((size_t)cap * sizeof(fs_contact));
	a->contact_list.capacity = cap;
	a->new_contact_list_.items = fs_xmalloc((size_t)cap * sizeof(fs_contact));
	a->new_contact_list_.capacity = cap;
	a->merged_contact_list_.items = fs_xmalloc((size_t)cap * sizeof(fs_contact));
	a->merged_contact_list_.capacity = cap;
	return a;
}

void fs_arbiter_free(fs_arbiter *a)
{
	if (!a) return;
	fs_contact_list_free(&a->contact_list);
	fs_contact_list_free(&a->new_contact_list_);
	fs_contact_list_free(&a->merged_contact_list_);
	free(a);
}

// Arbiter.ConstructArbiter (Arbiter.cs:109). Does not touch ContactList: a recycled arbiter keeps
// its old contacts (Reset() has no caller), so warm starting can pick up matching ContactIds.
void fs_arbiter_construct_arbiter(fs_arbiter *a, fs_geom *geometry1, fs_geom *geometry2, fs_physics_simulator *sim)
{
	a->physics_simulator_ = sim;
	if (geometry1->id < geometry2->id) {   // Geom operator < compares ids
		a->geometry_a = geometry1;
		a->geometry_b = geometry2;
	} else {
		a->geometry_a = geometry2;
		a->geometry_b = geometry1;
	}
	switch (sim->friction_type) {
	case FS_FRICTION_MINIMUM:
		a->friction_coefficient_combined_ = cs_minf(a->geometry_a->friction_coefficient, a->geometry_b->friction_coefficient);
		break;
	case FS_FRICTION_AVERAGE:
	default:
		a->friction_coefficient_combined_ = (a->geometry_a->friction_coefficient + a->geometry_b->friction_coefficient) / 2.0f;
		break;
	}
}

// Arbiter.PreStepImpulse (Arbiter.cs:136)
void fs_arbiter_pre_step_impulse(fs_arbiter *a, float inverse_dt)
{
	fs_physics_simulator *sim = a->physics_simulator_;
	for (int i = 0; i < a->contact_list.count; i++) {
		fs_contact value = a->contact_list.items[i];
		fs_body *ba = a->geometry_a->body, *bb = a->geometry_b->body;
		Vector2 r1 = vec2_sub(value.position, ba->position);
		Vector2 r2 = vec2_sub(value.position, bb->position);
		float rn1 = vec2_dot(r1, value.normal);
		float rn2 = vec2_dot(r2, value.normal);
		float num = ba->inverse_mass + bb->inverse_mass;
		float f1 = vec2_dot(r1, r1);
		float f2 = vec2_dot(r2, r2);
		float k_normal = num + ba->inverse_moment_of_inertia * (f1 - rn1 * rn1) + bb->inverse_moment_of_inertia * (f2 - rn2 * rn2);
		value.mass_normal = 1.0f / k_normal;
		Vector2 tangent = fs_calculator_cross_vf(value.normal, 1.0f);
		float rt1 = vec2_dot(r1, tangent);
		float rt2 = vec2_dot(r2, tangent);
		float k_tangent = ba->inverse_mass + bb->inverse_mass;
		f1 = vec2_dot(r1, r1);
		f2 = vec2_dot(r2, r2);
		// compound += : kT = kT + (a + b)
		k_tangent += ba->inverse_moment_of_inertia * (f1 - rt1 * rt1) + bb->inverse_moment_of_inertia * (f2 - rt2 * rt2);
		value.mass_tangent = 1.0f / k_tangent;
		float min = cs_minf(0.0f, sim->allowed_penetration + value.separation);
		value.normal_velocity_bias = (0.0f - sim->bias_factor) * inverse_dt * min;
		float restitution = (a->geometry_a->restitution_coefficient + a->geometry_b->restitution_coefficient) * 0.5f;
		Vector2 vec1 = fs_body_get_velocity_at_world_offset(ba, r1);
		Vector2 vec2v = fs_body_get_velocity_at_world_offset(bb, r2);
		Vector2 dv = vec2_sub(vec2v, vec1);
		float vn = vec2_dot(dv, value.normal);
		value.bounce_velocity = vn * restitution;
		vec1 = vec2_mul(value.normal, value.normal_impulse);
		vec2v = vec2_mul(tangent, value.tangent_impulse);
		Vector2 impulse = vec2_add(vec1, vec2v);
		fs_body_apply_impulse_at_world_offset(bb, impulse, r2);
		impulse = vec2_mul(impulse, -1.0f);
		fs_body_apply_impulse_at_world_offset(ba, impulse, r1);
		value.normal_impulse_bias = 0.0f;
		a->contact_list.items[i] = value;
	}
}

// Arbiter.ApplyImpulse (Arbiter.cs:178): normal, then bias, then friction, per contact.
void fs_arbiter_apply_impulse(fs_arbiter *a)
{
	for (int i = 0; i < a->contact_list.count; i++) {
		fs_contact c = a->contact_list.items[i];
		fs_body *ba = a->geometry_a->body, *bb = a->geometry_b->body;
		Vector2 vec1, vec2v, dv, impulse, impulse_bias, tangent;
		c.r1.X = c.position.X - ba->position.X;
		c.r1.Y = c.position.Y - ba->position.Y;
		c.r2.X = c.position.X - bb->position.X;
		c.r2.Y = c.position.Y - bb->position.Y;
		vec1 = fs_body_get_velocity_at_world_offset(ba, c.r1);
		vec2v = fs_body_get_velocity_at_world_offset(bb, c.r2);
		dv.X = vec2v.X - vec1.X;
		dv.Y = vec2v.Y - vec1.Y;
		float vn = dv.X * c.normal.X + dv.Y * c.normal.Y;
		float normal_impulse = c.mass_normal * (0.0f - (vn + c.bounce_velocity));
		float old_normal_impulse = c.normal_impulse;
		c.normal_impulse = cs_maxf(old_normal_impulse + normal_impulse, 0.0f);
		normal_impulse = c.normal_impulse - old_normal_impulse;
		impulse.X = c.normal.X * normal_impulse;
		impulse.Y = c.normal.Y * normal_impulse;
		fs_body_apply_impulse_at_world_offset(bb, impulse, c.r2);
		impulse.X *= -1.0f;
		impulse.Y *= -1.0f;
		fs_body_apply_impulse_at_world_offset(ba, impulse, c.r1);
		vec1 = fs_body_get_velocity_bias_at_world_offset(ba, c.r1);
		vec2v = fs_body_get_velocity_bias_at_world_offset(bb, c.r2);
		dv.X = vec2v.X - vec1.X;
		dv.Y = vec2v.Y - vec1.Y;
		float normal_velocity_bias = dv.X * c.normal.X + dv.Y * c.normal.Y;
		float normal_impulse_bias = c.mass_normal * (0.0f - normal_velocity_bias + c.normal_velocity_bias);
		float normal_impulse_bias_original = c.normal_impulse_bias;
		c.normal_impulse_bias = cs_maxf(normal_impulse_bias_original + normal_impulse_bias, 0.0f);
		normal_impulse_bias = c.normal_impulse_bias - normal_impulse_bias_original;
		impulse_bias.X = c.normal.X * normal_impulse_bias;
		impulse_bias.Y = c.normal.Y * normal_impulse_bias;
		fs_body_apply_bias_impulse_at_world_offset(bb, impulse_bias, c.r2);
		impulse_bias.X *= -1.0f;
		impulse_bias.Y *= -1.0f;
		fs_body_apply_bias_impulse_at_world_offset(ba, impulse_bias, c.r1);
		vec1 = fs_body_get_velocity_at_world_offset(ba, c.r1);
		vec2v = fs_body_get_velocity_at_world_offset(bb, c.r2);
		dv.X = vec2v.X - vec1.X;
		dv.Y = vec2v.Y - vec1.Y;
		float max_tangent_impulse = a->friction_coefficient_combined_ * c.normal_impulse;
		float f1 = 1.0f;
		tangent.X = f1 * c.normal.Y;
		tangent.Y = (0.0f - f1) * c.normal.X;
		float vt = dv.X * tangent.X + dv.Y * tangent.Y;
		float tangent_impulse = c.mass_tangent * (0.0f - vt);
		float old_tangent_impulse = c.tangent_impulse;
		c.tangent_impulse = fs_calculator_clamp(old_tangent_impulse + tangent_impulse, 0.0f - max_tangent_impulse, max_tangent_impulse);
		tangent_impulse = c.tangent_impulse - old_tangent_impulse;
		impulse.X = tangent.X * tangent_impulse;
		impulse.Y = tangent.Y * tangent_impulse;
		fs_body_apply_impulse_at_world_offset(bb, impulse, c.r2);
		impulse.X *= -1.0f;
		impulse.Y *= -1.0f;
		fs_body_apply_impulse_at_world_offset(ba, impulse, c.r1);
		a->contact_list.items[i] = c;
	}
}

// Arbiter.Collide (Arbiter.cs:249). Geometry fields and OnCollision are re-read at each use,
// because the game's handler changes state mid-step.
void fs_arbiter_collide(fs_arbiter *a)
{
	fs_contact_list *nl = &a->new_contact_list_;
	fs_contact_list_clear(nl);
	fs_distance_grid_collide(a->geometry_a, a->geometry_b, nl);
	int contact_count = nl->count;
	// insertion sort by Separation (stable)
	for (int i = 1; i < contact_count; i++) {
		fs_contact index_contact = nl->items[i];
		int j = i;
		while (j > 0 && nl->items[j - 1].separation > index_contact.separation) {
			nl->items[j] = nl->items[j - 1];
			j--;
		}
		nl->items[j] = index_contact;
	}
	int max_resolve = a->physics_simulator_->max_contacts_to_resolve;
	if (contact_count > max_resolve)
		fs_contact_list_remove_range(nl, max_resolve, contact_count - max_resolve);
	if (a->geometry_a->on_collision != NULL && nl->count > 0 &&
	    !a->geometry_a->on_collision(a->geometry_a, a->geometry_b, nl, a->geometry_a->on_collision_user))
		fs_contact_list_clear(nl);
	if (a->geometry_b->on_collision != NULL && nl->count > 0 &&
	    !a->geometry_b->on_collision(a->geometry_b, a->geometry_a, nl, a->geometry_b->on_collision_user))
		fs_contact_list_clear(nl);
	fs_contact_list *ml = &a->merged_contact_list_;
	fs_contact_list_clear(ml);
	for (int i = 0; i < nl->count; i++) {
		int num = fs_contact_list_index_of_safe(&a->contact_list, &nl->items[i]);
		if (num > -1) {
			fs_contact item = nl->items[i];
			item.normal_impulse = a->contact_list.items[num].normal_impulse;
			item.tangent_impulse = a->contact_list.items[num].tangent_impulse;
			fs_contact_list_add(ml, &item);
		} else {
			fs_contact_list_add(ml, &nl->items[i]);
		}
	}
	fs_contact_list_clear(&a->contact_list);
	for (int i = 0; i < ml->count; i++) fs_contact_list_add(&a->contact_list, &ml->items[i]);
}

// Arbiter.ContainsInvalidGeom (Arbiter.cs:307)
bool fs_arbiter_contains_invalid_geom(const fs_arbiter *a)
{
	const fs_geom *ga = a->geometry_a, *gb = a->geometry_b;
	if (!ga->is_disposed_ && !gb->is_disposed_ && (!ga->body->is_static || !gb->body->is_static) &&
	    ga->body->enabled && gb->body->enabled &&
	    (ga->collision_group != gb->collision_group || ga->collision_group == 0 || gb->collision_group == 0))
		return ((ga->collision_categories & gb->collides_with) == 0) & ((gb->collision_categories & ga->collides_with) == 0);
	return true;
}

// Arbiter.Equals(Arbiter) (Arbiter.cs:340): same GeometryA and GeometryB (Geom == is by id).
bool fs_arbiter_equals(const fs_arbiter *a, const fs_arbiter *other)
{
	if (a->geometry_a == other->geometry_a) return a->geometry_b == other->geometry_b;
	return false;
}

// List<Arbiter>.Remove(item): removes the FIRST arbiter that Equals item (not necessarily item).
void fs_arbiter_list_remove(fs_physics_simulator *sim, const fs_arbiter *item)
{
	fs_ptr_list *l = &sim->arbiter_list;
	for (int i = 0; i < l->count; i++)
		if (fs_arbiter_equals(l->items[i], item)) { fs_ptr_list_remove_at(l, i); return; }
}

// Pool<Arbiter>.Fetch (Pool.cs): Pop, or a new Arbiter when empty.
fs_arbiter *fs_sim_arbiter_pool_fetch(fs_physics_simulator *sim)
{
	fs_ptr_list *p = &sim->arbiter_pool_;
	if (p->count > 0) return p->items[--p->count];
	fs_arbiter *a = fs_arbiter_new();
	fs_ptr_list_add(&sim->all_arbiters_, a);
	return a;
}

// Pool<Arbiter>.Insert (Pool.cs): Push.
void fs_sim_arbiter_pool_insert(fs_physics_simulator *sim, fs_arbiter *a)
{
	fs_ptr_list_add(&sim->arbiter_pool_, a);
}

// ---- GeomPairBitmap ---------------------------------------------------------------------------

// GeomPairBitmap.CalculateSize (GeomPairBitmap.cs:46)
static int bitmap_calculate_size(int geom_count)
{
	if (geom_count % 2 == 0)
		return geom_count * (geom_count - 1) - (geom_count * ((geom_count - 1) / 2) + geom_count / 2);
	return geom_count * (geom_count - 1) - geom_count * (geom_count / 2);
}

// GeomPairBitmap.CalculateIndex (GeomPairBitmap.cs:55)
static int bitmap_calculate_index(const fs_physics_simulator *sim, const fs_geom *geom1, const fs_geom *geom2)
{
	int c1, c2;
	if (geom1->collision_id < geom2->collision_id) {
		c1 = geom1->collision_id;
		c2 = geom2->collision_id;
	} else {
		c1 = geom2->collision_id;
		c2 = geom1->collision_id;
	}
	int num = c1 * sim->geom_pair_geom_count_;
	num = (c1 % 2 != 0) ? (num - ((c1 + 1) * (c1 / 2) + (c1 + 1) / 2)) : (num - (c1 + 1) * (c1 / 2));
	return num + (c2 - c1 - 1);
}

// GeomPairBitmap.TestAndSet (GeomPairBitmap.cs:38)
static bool bitmap_test_and_set(fs_physics_simulator *sim, const fs_geom *geom1, const fs_geom *geom2)
{
	int num = bitmap_calculate_index(sim, geom1, geom2);
	if (num < 0 || num >= sim->geom_pair_bitmap_size_) {
		cs_throw("IndexOutOfRangeException: GeomPairBitmap");
		return true;
	}
	bool result = sim->geom_pair_bitmap_[num];
	sim->geom_pair_bitmap_[num] = true;
	return result;
}

// GeomPairBitmap.Clear (GeomPairBitmap.cs:17). Marks the existing arbiters with their geoms'
// CollisionIds from the PREVIOUS step (they are reassigned only afterwards; see NOTES.md).
static void bitmap_clear(fs_physics_simulator *sim, int new_geom_count)
{
	if (sim->geom_pair_geom_count_ >= new_geom_count) {
		memset(sim->geom_pair_bitmap_, 0, (size_t)sim->geom_pair_bitmap_size_ * sizeof(bool));
	} else {
		sim->geom_pair_geom_count_ = new_geom_count;
		free(sim->geom_pair_bitmap_);
		sim->geom_pair_bitmap_size_ = bitmap_calculate_size(new_geom_count);
		sim->geom_pair_bitmap_ = fs_xcalloc((size_t)sim->geom_pair_bitmap_size_, sizeof(bool));
	}
	for (int i = 0; i < sim->arbiter_list.count; i++) {
		fs_arbiter *a = sim->arbiter_list.items[i];
		bitmap_test_and_set(sim, a->geometry_a, a->geometry_b);
	}
}

// ---- ArbiterList ------------------------------------------------------------------------------

// ArbiterList.PrepareForBroadphaseCollision (ArbiterList.cs:15)
void fs_arbiter_list_prepare_for_broadphase_collision(fs_physics_simulator *sim)
{
	int count = sim->geom_list.count;
	if (!sim->has_geom_pair_bitmap_) {
		sim->has_geom_pair_bitmap_ = true;
		sim->geom_pair_geom_count_ = -1;   // new GeomPairBitmap(count, this) -> Clear
	}
	bitmap_clear(sim, count);
	int current_id = 0;                    // new CollisionIdGenerator()
	for (int i = 0; i < count; i++) {
		fs_geom *g = sim->geom_list.items[i];
		g->collision_id = current_id++;
	}
}

// ArbiterList.AddArbiterForGeomPair (ArbiterList.cs:32)
void fs_arbiter_list_add_arbiter_for_geom_pair(fs_physics_simulator *sim, fs_geom *geom1, fs_geom *geom2)
{
	if (!bitmap_test_and_set(sim, geom1, geom2)) {
		fs_arbiter *a = fs_sim_arbiter_pool_fetch(sim);
		fs_arbiter_construct_arbiter(a, geom1, geom2, sim);
		fs_ptr_list_add(&sim->arbiter_list, a);
	}
}

// ArbiterList.RemoveContactCountEqualsZero (ArbiterList.cs:42)
void fs_arbiter_list_remove_contact_count_equals_zero(fs_physics_simulator *sim)
{
	fs_ptr_list *l = &sim->arbiter_list;
	for (int num = l->count - 1; num >= 0; num--) {
		fs_arbiter *a = l->items[num];
		if (a->contact_list.count == 0) {
			fs_ptr_list_remove_at(l, num);
			fs_sim_arbiter_pool_insert(sim, a);
		}
	}
}

// ArbiterList.CleanArbiterList (ArbiterList.cs:55)
void fs_arbiter_list_clean_arbiter_list(fs_physics_simulator *sim)
{
	fs_ptr_list *l = &sim->arbiter_list;
	for (int num = l->count - 1; num >= 0; num--) {
		fs_arbiter *a = l->items[num];
		if (fs_arbiter_contains_invalid_geom(a)) {
			fs_ptr_list_remove_at(l, num);
			fs_sim_arbiter_pool_insert(sim, a);
		}
	}
}
