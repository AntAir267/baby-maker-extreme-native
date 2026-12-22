// Farseer Physics 2.1.2, the subset Baby Maker Extreme reaches, ported from the decompiled and
// patched C# the FNA reference build runs (work/ref-src/FarseerPhysics/). Bit-exact intent: same
// float32 operations in the same order, same list orders, same quirks (src/farseer/NOTES.md).
//
// Naming: C# class Foo -> fs_foo; method Foo.Bar -> fs_foo_bar; public fields are struct fields with
// the C# name in snake_case (b->linear_velocity, g->friction_coefficient, j->softness); fields that
// are internal/private in C# end in '_' or are documented as internal (Farseer's own code reads
// several "internal" fields directly, e.g. body.position, body.rotation, body.isStatic, and the game
// may read them the way the C# getters do). Property setters with side effects are functions
// (fs_body_set_mass, fs_body_set_position, ...); plain property getters are field reads.
//
// Memory: the C# relies on the GC. Here the game owns every body, geom, joint, controller and
// Vertices it creates (they outlive simulators: PhysicsObjectManager.Clear moves them to a new
// one). The simulator owns only its lists, broad phase and arbiters.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include "../xmath.h"

typedef struct fs_body fs_body;
typedef struct fs_geom fs_geom;
typedef struct fs_joint fs_joint;
typedef struct fs_controller fs_controller;
typedef struct fs_arbiter fs_arbiter;
typedef struct fs_physics_simulator fs_physics_simulator;
typedef struct fs_selective_sweep_collider fs_selective_sweep_collider;

// ---- small lists ------------------------------------------------------------------------------

// List<T> of references (GeomList, BodyList, JointList, ControllerList, ArbiterList, add/remove
// queues). Order is the C# order; items convert implicitly: fs_geom *g = sim->geom_list.items[i].
typedef struct {
	void **items;
	int count;
	int capacity;
} fs_ptr_list;

void fs_ptr_list_add(fs_ptr_list *l, void *item);              // List.Add
bool fs_ptr_list_contains(const fs_ptr_list *l, const void *item); // List.Contains (reference)
int fs_ptr_list_index_of(const fs_ptr_list *l, const void *item);
bool fs_ptr_list_remove(fs_ptr_list *l, const void *item);     // List.Remove: first match
void fs_ptr_list_remove_at(fs_ptr_list *l, int index);         // List.RemoveAt
void fs_ptr_list_clear(fs_ptr_list *l);                        // List.Clear (keeps capacity)
void fs_ptr_list_free(fs_ptr_list *l);

// ---- Vertices (Collisions/Vertices.cs) -----------------------------------------------------------

// Vertices : List<Vector2>. The game keeps these and Farseer mutates them in place
// (CreatePolygonGeom re-centres, Geom.SetVertices reverses to CCW).
typedef struct {
	Vector2 *items;
	int count;
	int capacity;
} fs_vertices;

fs_vertices *fs_vertices_new(void);                                 // Vertices.cs:306 Vertices()
fs_vertices *fs_vertices_new_from(const Vector2 *points, int count); // Vertices.cs:354 Vertices(IList<Vector2>)
fs_vertices *fs_vertices_copy(const fs_vertices *v);                // Vertices.cs:354 new Vertices(vertices)
void fs_vertices_free(fs_vertices *v);
void fs_vertices_add(fs_vertices *v, Vector2 p);                   // List.Add
void fs_vertices_clear(fs_vertices *v);                            // List.Clear
void fs_vertices_reverse(fs_vertices *v);                          // List.Reverse
int fs_vertices_next_index(const fs_vertices *v, int index);       // Vertices.cs:378
int fs_vertices_previous_index(const fs_vertices *v, int index);   // Vertices.cs:387
Vector2 fs_vertices_get_edge(const fs_vertices *v, int index);     // Vertices.cs:396/410
Vector2 fs_vertices_get_edge_normal(const fs_vertices *v, int index);   // Vertices.cs:444/454
Vector2 fs_vertices_get_vertex_normal(const fs_vertices *v, int index); // Vertices.cs:462/473
void fs_vertices_sub_divide_edges(fs_vertices *v, float max_edge_length); // Vertices.cs:497
void fs_vertices_force_counter_clock_wise_order(fs_vertices *v);   // Vertices.cs:536
float fs_vertices_get_signed_area(const fs_vertices *v);           // Vertices.cs:545 (private in C#)
float fs_vertices_get_area(const fs_vertices *v);                  // Vertices.cs:561
Vector2 fs_vertices_get_centroid(const fs_vertices *v);            // Vertices.cs:582
Vector2 fs_vertices_get_centroid_area(const fs_vertices *v, float area); // Vertices.cs:589
float fs_vertices_get_moment_of_inertia(const fs_vertices *v);     // Vertices.cs:645
void fs_vertices_translate(fs_vertices *v, Vector2 vector);        // Vertices.cs:712
fs_vertices *fs_vertices_create_rectangle(float width, float height);        // Vertices.cs:781 (16 verts)
fs_vertices *fs_vertices_create_simple_rectangle(float width, float height); // Vertices.cs:819 (SAT only)

// Calculator.Cross(ref Vector2, ref Vector2) (Mathematics/Calculator.cs:108/125)
static inline float fs_calculator_cross(Vector2 a, Vector2 b) { return a.X * b.Y - a.Y * b.X; }
// Calculator.Cross(ref Vector2, ref float, out Vector2) (Calculator.cs:130)
static inline Vector2 fs_calculator_cross_vf(Vector2 v, float s) { return vec2(s * v.Y, (0.0f - s) * v.X); }
// Calculator.Clamp (Calculator.cs:60): Math.Max(low, Math.Min(value, high))
static inline float fs_calculator_clamp(float value, float low, float high) { return cs_maxf(low, cs_minf(value, high)); }

// ---- CollisionCategory (CollisionCategory.cs), FrictionType ---------------------------------------
typedef int fs_collision_category;
enum {
	FS_CAT_NONE = 0, FS_CAT_ALL = 0x7fffffff,
	FS_CAT_1 = 1 << 0, FS_CAT_2 = 1 << 1, FS_CAT_3 = 1 << 2, FS_CAT_4 = 1 << 3,
	FS_CAT_5 = 1 << 4, FS_CAT_6 = 1 << 5, FS_CAT_7 = 1 << 6, FS_CAT_8 = 1 << 7,
	FS_CAT_9 = 1 << 8, FS_CAT_10 = 1 << 9, FS_CAT_11 = 1 << 10, FS_CAT_12 = 1 << 11,
	FS_CAT_13 = 1 << 12, FS_CAT_14 = 1 << 13, FS_CAT_15 = 1 << 14, FS_CAT_16 = 1 << 15,
	FS_CAT_17 = 1 << 16, FS_CAT_18 = 1 << 17, FS_CAT_19 = 1 << 18, FS_CAT_20 = 1 << 19,
	FS_CAT_21 = 1 << 20, FS_CAT_22 = 1 << 21, FS_CAT_23 = 1 << 22, FS_CAT_24 = 1 << 23,
	FS_CAT_25 = 1 << 24, FS_CAT_26 = 1 << 25, FS_CAT_27 = 1 << 26, FS_CAT_28 = 1 << 27,
	FS_CAT_29 = 1 << 28, FS_CAT_30 = 1 << 29, FS_CAT_31 = 1 << 30,
};
typedef enum { FS_FRICTION_AVERAGE = 0, FS_FRICTION_MINIMUM = 1 } fs_friction_type;

// ---- AABB, Contact, Feature, DistanceGridData ----------------------------------------------------

// AABB (Collisions/AABB.cs). C#'s Min/Max getters return min/max.
typedef struct {
	Vector2 max;
	Vector2 min;
} fs_aabb;

float fs_aabb_get_shortest_side(const fs_aabb *a);                 // AABB.cs:116
bool fs_aabb_contains(const fs_aabb *a, Vector2 point);            // AABB.cs:175/184
bool fs_aabb_intersect(const fs_aabb *a, const fs_aabb *b);        // AABB.cs:193
void fs_aabb_update(fs_aabb *a, const fs_vertices *vertices);      // AABB.cs:143

// ContactId (Collisions/ContactId.cs); equality compares all three.
typedef struct {
	int geom1_index;
	int geom1_vertex;
	int geom2_index;
} fs_contact_id;

// Contact (Collisions/Contact.cs), a struct; == compares ContactId only.
typedef struct {
	fs_contact_id contact_id;
	Vector2 position;
	Vector2 normal;
	float separation;
	// internal
	float bounce_velocity;
	float mass_normal;
	float mass_tangent;
	float normal_impulse;
	float normal_impulse_bias;
	float normal_velocity_bias;
	Vector2 r1;
	Vector2 r2;
	float tangent_impulse;
} fs_contact;

// ContactList : List<Contact> (Collisions/ContactList.cs). contactList[0] = items[0];
// LINQ First() = items[0] when count > 0.
typedef struct {
	fs_contact *items;
	int count;
	int capacity;
} fs_contact_list;

int fs_contact_list_index_of_safe(const fs_contact_list *l, const fs_contact *c); // ContactList.cs:9

// Feature (Collisions/Feature.cs)
typedef struct {
	float distance;
	Vector2 normal;
	Vector2 position;
} fs_feature;

// DistanceGridData (Collisions/DistanceGridData.cs). Nodes[x, y] = nodes[x * nodes_h + y].
typedef struct {
	fs_aabb aabb;
	float grid_cell_size;
	float grid_cell_size_inv;
	float *nodes;
	int nodes_w;
	int nodes_h;
} fs_distance_grid_data;

bool fs_distance_grid_data_intersect(const fs_distance_grid_data *d, Vector2 vector, fs_feature *feature); // DistanceGridData.cs:16

// ---- Body (Dynamics/Body.cs) ---------------------------------------------------------------------

struct fs_body {
	// private
	float moment_of_inertia_;
	float previous_angular_velocity_;
	Vector2 previous_linear_velocity_;
	Vector2 previous_position_;
	float previous_rotation_;
	int revolutions_;
	float torque_;
	bool is_disposed_;
	bool changed_;            // set by IntegratePosition, never cleared (A4)
	Vector2 linear_drag_;
	float rotational_drag_;
	float speed_;
	// internal (read directly by Farseer; game reads via the C# getters = these fields)
	Vector2 impulse;
	float inverse_mass;
	float inverse_moment_of_inertia;
	float total_rotation;     // Body.TotalRotation
	float rotation;           // Body.Rotation getter; set with fs_body_set_rotation
	Vector2 linear_velocity_bias;
	float mass;               // Body.Mass getter; set with fs_body_set_mass
	Vector2 position;         // Body.Position getter; set with fs_body_set_position
	float angular_velocity_bias;
	Vector2 force;
	bool is_static;           // Body.IsStatic getter; set with fs_body_set_is_static
	// public fields
	float angular_velocity;
	bool enabled;
	bool ignore_gravity;
	bool is_quadratic_drag_enabled;
	float linear_drag_coefficient;
	Vector2 linear_velocity;
	float quadratic_drag_coefficient;
	float rotational_drag_coefficient;
	void *tag;
	float idle_time;
	bool is_auto_idle;
	float minimum_velocity;
	// Body.Updated multicast delegate: only Geom.Update(ref position, ref rotation) subscribes, so
	// it is the list of geoms in subscription (Delegate.Combine) order.
	fs_ptr_list updated_;
};

fs_body *fs_body_new(void);                                        // Body.cs:293
void fs_body_free(fs_body *b);
void fs_body_set_mass(fs_body *b, float value);                    // Body.cs:121 (MOI unchanged: A4)
void fs_body_set_moment_of_inertia(fs_body *b, float value);       // Body.cs:147
static inline float fs_body_get_moment_of_inertia(const fs_body *b) { return b->moment_of_inertia_; }
void fs_body_set_is_static(fs_body *b, bool value);                // Body.cs:173
void fs_body_set_position(fs_body *b, Vector2 value);              // Body.cs:195 (fires Updated)
void fs_body_set_rotation(fs_body *b, float value);                // Body.cs:216 (2pi wrap, fires Updated)
static inline int fs_body_get_revolutions(const fs_body *b) { return b->revolutions_; }
void fs_body_reset_dynamics(fs_body *b);                           // Body.cs:383
Matrix fs_body_get_body_matrix(const fs_body *b);                  // Body.cs:412/421
Matrix fs_body_get_body_rotation_matrix(const fs_body *b);         // Body.cs:428/435
Vector2 fs_body_get_world_position(const fs_body *b, Vector2 local_position); // Body.cs:440/448
Vector2 fs_body_get_local_position(const fs_body *b, Vector2 world_position); // Body.cs:454/464
Vector2 fs_body_get_velocity_at_world_offset(const fs_body *b, Vector2 offset);      // Body.cs:492
Vector2 fs_body_get_velocity_bias_at_world_offset(const fs_body *b, Vector2 offset); // Body.cs:503
void fs_body_apply_force(fs_body *b, Vector2 amount);              // Body.cs:514/520
void fs_body_clear_force(fs_body *b);                              // Body.cs:572
void fs_body_apply_torque(fs_body *b, float torque);               // Body.cs:578
void fs_body_clear_torque(fs_body *b);                             // Body.cs:583
void fs_body_apply_impulse(fs_body *b, Vector2 amount);            // Body.cs:588/596 (queued to next step)
void fs_body_clear_impulse(fs_body *b);                            // Body.cs:622
void fs_body_apply_angular_impulse(fs_body *b, float amount);      // Body.cs:628/633
void fs_body_apply_immediate_impulse(fs_body *b, Vector2 amount);  // Body.cs:611 (internal)

// BodyFactory (Factories/BodyFactory.cs). sim may be NULL for the overload without a simulator.
fs_body *fs_body_factory_create_rectangle_body(fs_physics_simulator *sim, float width, float height, float mass); // :27/:34
fs_body *fs_body_factory_create_polygon_body(fs_physics_simulator *sim, const fs_vertices *vertices, float mass); // :108/:115
fs_body *fs_body_factory_create_body(fs_physics_simulator *sim, float mass, float moment_of_inertia);           // :132/:139

// ---- Geom (Collisions/Geom.cs) -------------------------------------------------------------------

// CollisionEventHandler: bool (Geom geometry1, Geom geometry2, ContactList contactList). The C#
// delegate's target object becomes `user`. Called mid-narrow-phase (Arbiter.Collide); the handler
// may change any body/geom/joint state and queue adds/removes.
typedef bool (*fs_collision_event_handler)(fs_geom *geometry1, fs_geom *geometry2, fs_contact_list *contact_list, void *user);

struct fs_geom {
	// private
	bool is_sensor_;
	Matrix matrix_;
	Matrix matrix_inverse_;
	bool matrix_inverse_cached_;
	Vector2 position_;        // Geom.Position getter
	Vector2 position_offset_;
	float rotation_;          // Geom.Rotation getter
	float rotation_offset_;
	bool is_disposed_;
	// internal
	fs_body *body;            // Geom.Body getter
	fs_vertices local_vertices;
	fs_vertices world_vertices;
	int id;                   // Geom.Id, from the global counter (A5 #3)
	// public fields
	bool in_simulation;
	fs_collision_category collides_with;
	fs_collision_category collision_categories;
	bool collision_response_enabled;
	float friction_coefficient;
	fs_collision_event_handler on_collision; // Geom.OnCollision (NULL = no delegate)
	void *on_collision_user;
	float restitution_coefficient;
	int collision_group;
	fs_aabb aabb;             // Geom.AABB (world)
	bool collision_enabled;
	void *tag;
	int collision_id;         // Geom.CollisionId
	float grid_cell_size;     // Geom.GridCellSize
	// DistanceGrid.Instance._distanceGrids[id]: kept on the geom (ids are unique; lookup only).
	fs_distance_grid_data *distance_grid_;
};

// new Geom(body, vertices, offset, rotationOffset, gridSize) (Geom.cs:212 -> Construct :260).
// `vertices` is made CCW in place (Geom.SetVertices) and copied.
fs_geom *fs_geom_new(fs_body *body, fs_vertices *vertices, Vector2 position_offset, float rotation_offset, float collision_grid_size);
void fs_geom_free(fs_geom *g);
void fs_geom_set_vertices(fs_geom *g, fs_vertices *vertices);      // Geom.cs:299
void fs_geom_set_body(fs_geom *g, fs_body *body);                  // Geom.cs:307
void fs_geom_set_matrix(fs_geom *g, Matrix value);                 // Geom.cs:108 (Matrix setter)
Matrix fs_geom_get_matrix_inverse(fs_geom *g);                     // Geom.cs:125 (caches)
float fs_geom_get_nearest_distance(const fs_geom *g, Vector2 point);   // Geom.cs:331
fs_feature fs_geom_get_nearest_feature(const fs_geom *g, Vector2 point, int index); // Geom.cs:401
Vector2 fs_geom_transform_to_local_coordinates(fs_geom *g, Vector2 world_vertex); // Geom.cs:542
Vector2 fs_geom_transform_normal_to_world(const fs_geom *g, Vector2 local_normal); // Geom.cs:550
void fs_geom_update_from_body(fs_geom *g, const Vector2 *position, const float *rotation); // Geom.cs:555 (Body.Updated)
bool fs_geom_is_geometry_ignored(const fs_geom *g, const fs_geom *other); // Geom.cs:607 (never filled: false)
void fs_geom_set_is_sensor(fs_geom *g, bool value);                // Geom.cs:139 (dead in the game)
void fs_geom_reset_id_counter(void);                               // test helper: Geom._newId = -1

// GeomFactory (Factories/GeomFactory.cs). sim may be NULL for the overloads without a simulator.
fs_geom *fs_geom_factory_create_rectangle_geom(fs_physics_simulator *sim, fs_body *body, float width, float height,
	Vector2 position_offset, float rotation_offset, float collision_grid_size);  // :59/:66
fs_geom *fs_geom_factory_create_polygon_geom(fs_physics_simulator *sim, fs_body *body, fs_vertices *vertices,
	Vector2 position_offset, float rotation_offset, float collision_grid_size);  // :188/:195 (re-centres in place)

// DistanceGrid (Collisions/DistanceGrid.cs)
void fs_distance_grid_create_distance_grid(fs_geom *geom);          // DistanceGrid.cs:89
void fs_distance_grid_collide(fs_geom *geom_a, fs_geom *geom_b, fs_contact_list *contact_list); // DistanceGrid.cs:38
extern int fs_max_contacts_to_detect;                               // PhysicsSimulator.MaxContactsToDetect (static, 10)

// ---- Joints (Dynamics.Joints/Joint.cs, RevoluteJoint.cs, AngleJoint.cs) -------------------------

typedef enum { FS_JOINT_REVOLUTE, FS_JOINT_ANGLE } fs_joint_type;

// One struct for both joint classes the game uses; `type` says which. Joint base fields first.
struct fs_joint {
	fs_joint_type type;
	// Joint public fields
	float bias_factor;        // 0.2
	float breakpoint;         // float.MaxValue
	bool enabled;
	float softness;
	bool is_disposed_;
	void *tag;
	float joint_error;        // Joint.JointError
	fs_body *body1;           // Body1 / Body2 properties (plain get/set)
	fs_body *body2;
	// RevoluteJoint private state
	Vector2 accumulated_impulse_;
	Vector2 anchor_;          // RevoluteJoint.Anchor getter
	Vector2 local_anchor1_;
	Vector2 local_anchor2_;
	Matrix matrix_;           // inverse K (only M11..M22 nonzero; M41/M42 are 0 and still added)
	Vector2 r1_;
	Vector2 r2_;
	Vector2 velocity_bias_;
	float body1_inverse_mass_;
	float body1_inverse_moment_of_inertia_;
	float body2_inverse_mass_;
	float body2_inverse_moment_of_inertia_;
	// AngleJoint private state
	float mass_factor_;
	float max_impulse_;       // AngleJoint.MaxImpulse, float.MaxValue
	float target_angle_;      // AngleJoint.TargetAngle
	float angle_velocity_bias_;
};

fs_joint *fs_revolute_joint_new(fs_body *body1, fs_body *body2, Vector2 anchor); // RevoluteJoint.cs:134
fs_joint *fs_angle_joint_new(fs_body *body1, fs_body *body2);                   // AngleJoint.cs:79
void fs_joint_free(fs_joint *j);
void fs_revolute_joint_set_anchor(fs_joint *j, Vector2 value);    // RevoluteJoint.cs:93 (Anchor setter)
Vector2 fs_revolute_joint_get_current_anchor(fs_joint *j);        // RevoluteJoint.cs:107
void fs_joint_validate(fs_joint *j);                              // Validate (both classes)
void fs_joint_pre_step(fs_joint *j, float inverse_dt);            // PreStep (both classes)
void fs_joint_update(fs_joint *j);                                // Update (both classes)

// JointFactory (Factories/JointFactory.cs). sim may be NULL for the overloads without a simulator.
fs_joint *fs_joint_factory_create_revolute_joint(fs_physics_simulator *sim, fs_body *body1, fs_body *body2, Vector2 initial_anchor_position); // :27/:35
fs_joint *fs_joint_factory_create_angle_joint(fs_physics_simulator *sim, fs_body *body1, fs_body *body2); // :92/:99

// ---- Controllers (Controllers/Controller.cs, ScalingController.cs) ------------------------------

// Only ScalingController exists in the game. Its Update changes nothing outside itself (A4/A5).
struct fs_controller {
	bool enabled;
	bool is_disposed_;
	void *tag;
	float elapsed_time_;
	float maximum_update_interval_;
	float scaling_penalty_;
	float update_interval_;
};

fs_controller *fs_scaling_controller_new(float preferred_update_interval, float maximum_update_interval); // ScalingController.cs:145
void fs_controller_free(fs_controller *c);
void fs_controller_update(fs_controller *c, float dt, float dt_real); // ScalingController.cs:188
void fs_controller_validate(fs_controller *c);                    // ScalingController.cs:184 (empty)

// ---- Arbiter (Dynamics/Arbiter.cs) ---------------------------------------------------------------

struct fs_arbiter {
	float friction_coefficient_combined_;
	fs_contact_list new_contact_list_;
	fs_contact_list merged_contact_list_;
	fs_physics_simulator *physics_simulator_;
	fs_geom *geometry_a;
	fs_geom *geometry_b;
	fs_contact_list contact_list;   // Arbiter.ContactList (kept across pool reuse: A4)
};

// ---- PhysicsSimulator (PhysicsSimulator.cs) -------------------------------------------------------

struct fs_physics_simulator {
	fs_selective_sweep_collider *broad_phase_collider_;
	fs_ptr_list arbiter_pool_;     // Pool<Arbiter> : Stack<Arbiter> (top = last)
	fs_ptr_list body_add_list_, body_remove_list_;
	fs_ptr_list controller_add_list_, controller_remove_list_;
	fs_ptr_list geom_add_list_, geom_remove_list_;
	fs_ptr_list joint_add_list_, joint_remove_list_;
	// public fields
	bool enabled;                  // true
	float bias_factor;             // 0.8
	int max_contacts_to_resolve;   // 4
	fs_friction_type friction_type; // Average
	float allowed_penetration;     // 0.05
	Vector2 gravity;
	int iterations;                // 5
	// lists (C# properties)
	fs_ptr_list geom_list;         // GenericList<Geom>
	fs_ptr_list body_list;         // GenericList<Body>
	fs_ptr_list controller_list;   // GenericList<Controller>
	fs_ptr_list joint_list;        // GenericList<Joint>
	fs_ptr_list arbiter_list;      // ArbiterList : List<Arbiter>
	// ArbiterList._geomPairBitmap (null until the first PrepareForBroadphaseCollision)
	bool *geom_pair_bitmap_;
	int geom_pair_bitmap_size_;
	int geom_pair_geom_count_;     // GeomPairBitmap._geomCount (-1)
	bool has_geom_pair_bitmap_;
	// every arbiter this simulator allocated (C# leaves them to the GC; the pool can hold one
	// twice, see NOTES.md), freed on Clear/free
	fs_ptr_list all_arbiters_;
};

fs_physics_simulator *fs_sim_new(Vector2 gravity);               // PhysicsSimulator.cs:140
void fs_sim_free(fs_physics_simulator *sim);
void fs_sim_add_geom(fs_physics_simulator *sim, fs_geom *geometry);       // :178
void fs_sim_remove_geom(fs_physics_simulator *sim, fs_geom *geometry);    // :190
void fs_sim_add_body(fs_physics_simulator *sim, fs_body *body);           // :199
void fs_sim_remove_body(fs_physics_simulator *sim, fs_body *body);        // :211
void fs_sim_add_controller(fs_physics_simulator *sim, fs_controller *c);  // :220
void fs_sim_remove_controller(fs_physics_simulator *sim, fs_controller *c); // :232
void fs_sim_add_joint(fs_physics_simulator *sim, fs_joint *joint);        // :241
void fs_sim_remove_joint(fs_physics_simulator *sim, fs_joint *joint);     // :253
void fs_sim_clear(fs_physics_simulator *sim);                             // :283
void fs_sim_update(fs_physics_simulator *sim, float dt);                  // :289 Update(dt) = Update(dt, 0f)
void fs_sim_update_real(fs_physics_simulator *sim, float dt, float dt_real); // :301
void fs_sim_process_added_and_removed(fs_physics_simulator *sim);         // :294

// ---- List<T>.Sort as .NET Framework 2.0-4.0 did it (ref/shim/LegacySort.cs) ------------------------

// Median-of-three quicksort over `count` elements of `size` bytes. compare(a, b, ctx) is the
// IComparer; it may be inconsistent (Farseer's stub comparer is). Also for the game's own sorts.
typedef int (*fs_compare_fn)(const void *a, const void *b, void *ctx);
void fs_legacy_sort(void *base, int count, size_t size, fs_compare_fn compare, void *ctx);
