// Internal declarations shared by the Farseer port's C files (C# "internal" members).
#pragma once
#include "farseer.h"

void *fs_xmalloc(size_t n);
void *fs_xcalloc(size_t n, size_t size);
void *fs_xrealloc(void *p, size_t n);

// Contact lists (List<Contact>)
void fs_contact_list_add(fs_contact_list *l, const fs_contact *c);
void fs_contact_list_clear(fs_contact_list *l);
void fs_contact_list_remove_range(fs_contact_list *l, int index, int count);
void fs_contact_list_free(fs_contact_list *l);

// Body internals (Body.cs)
void fs_body_apply_impulses(fs_body *b);                                       // :604
void fs_body_integrate_velocity(fs_body *b, float dt);                         // :638
void fs_body_integrate_position(fs_body *b, float dt);                         // :667
void fs_body_apply_impulse_at_world_offset(fs_body *b, Vector2 amount, Vector2 offset);      // :709
void fs_body_apply_bias_impulse_at_world_offset(fs_body *b, Vector2 impulse_bias, Vector2 offset); // :720
void fs_body_fire_updated(fs_body *b);                                         // Updated(ref position, ref rotation)
void fs_body_add_updated(fs_body *b, fs_geom *g);                              // Delegate.Combine
void fs_body_remove_updated(fs_body *b, fs_geom *g);                           // Delegate.Remove

// Arbiter (Arbiter.cs, ArbiterList.cs, GeomPairBitmap.cs)
fs_arbiter *fs_arbiter_new(void);                                              // Arbiter.cs:90
void fs_arbiter_free(fs_arbiter *a);
void fs_arbiter_construct_arbiter(fs_arbiter *a, fs_geom *g1, fs_geom *g2, fs_physics_simulator *sim); // :109
void fs_arbiter_pre_step_impulse(fs_arbiter *a, float inverse_dt);             // :136
void fs_arbiter_apply_impulse(fs_arbiter *a);                                  // :178
void fs_arbiter_collide(fs_arbiter *a);                                        // :249
bool fs_arbiter_contains_invalid_geom(const fs_arbiter *a);                    // :307
bool fs_arbiter_equals(const fs_arbiter *a, const fs_arbiter *other);          // :340
fs_arbiter *fs_sim_arbiter_pool_fetch(fs_physics_simulator *sim);              // Pool.Fetch
void fs_sim_arbiter_pool_insert(fs_physics_simulator *sim, fs_arbiter *a);     // Pool.Insert
void fs_arbiter_list_prepare_for_broadphase_collision(fs_physics_simulator *sim); // ArbiterList.cs:15
void fs_arbiter_list_add_arbiter_for_geom_pair(fs_physics_simulator *sim, fs_geom *g1, fs_geom *g2); // :32
void fs_arbiter_list_remove_contact_count_equals_zero(fs_physics_simulator *sim); // :42
void fs_arbiter_list_clean_arbiter_list(fs_physics_simulator *sim);            // :55
void fs_arbiter_list_remove(fs_physics_simulator *sim, const fs_arbiter *a);   // List.Remove (Arbiter.Equals)

// Broad phase (SelectiveSweepCollider.cs)
fs_selective_sweep_collider *fs_selective_sweep_new(fs_physics_simulator *sim); // :130
void fs_selective_sweep_free(fs_selective_sweep_collider *c);
void fs_selective_sweep_add(fs_selective_sweep_collider *c, fs_geom *geom);    // :138
void fs_selective_sweep_process_removed_geoms(fs_selective_sweep_collider *c); // :145
void fs_selective_sweep_process_disposed_geoms(fs_selective_sweep_collider *c); // :154
void fs_selective_sweep_update(fs_selective_sweep_collider *c);                // :163
