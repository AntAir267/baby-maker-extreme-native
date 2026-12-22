// SelectiveSweepCollider (Collisions/SelectiveSweepCollider.cs): sort-and-sweep on whichever axis
// has fewer overlapping stubs, with persistent stub lists sorted by the legacy quicksort.
// OnBroadPhaseCollision has no subscribers in the game and is left out.
#include <stdlib.h>
#include "fs_internal.h"

typedef struct fs_wrapper fs_wrapper;

// SelectiveSweepCollider.Stub (:8)
typedef struct {
	bool begin;
	float value;
	fs_wrapper *wrapper;
} fs_stub;

// SelectiveSweepCollider.Wrapper (:47). The LinkedListNode is the prev/next/in-list fields.
struct fs_wrapper {
	fs_stub *x_begin, *x_end, *y_begin, *y_end;
	fs_geom *geom;
	float max;
	float min;
	bool should_add_node;
	fs_wrapper *node_prev, *node_next;
	bool node_in_list;
};

struct fs_selective_sweep_collider {
	fs_physics_simulator *physics_simulator;
	fs_wrapper *current_first, *current_last;   // LinkedList<Wrapper> _currentBodies
	fs_ptr_list wrappers;                        // List<Wrapper>
	fs_ptr_list x_stubs;                         // List<Stub>
	fs_ptr_list y_stubs;
};

// ---- LinkedList<Wrapper> ------------------------------------------------------------------------

static void current_clear(fs_selective_sweep_collider *c)
{
	fs_wrapper *w = c->current_first;
	while (w) {
		fs_wrapper *n = w->node_next;
		w->node_prev = w->node_next = NULL;
		w->node_in_list = false;
		w = n;
	}
	c->current_first = c->current_last = NULL;
}

static void current_add_last(fs_selective_sweep_collider *c, fs_wrapper *w)
{
	if (w->node_in_list) { cs_throw("InvalidOperationException: LinkedList node already in a list"); return; }
	w->node_prev = c->current_last;
	w->node_next = NULL;
	if (c->current_last) c->current_last->node_next = w;
	else c->current_first = w;
	c->current_last = w;
	w->node_in_list = true;
}

static void current_unlink(fs_selective_sweep_collider *c, fs_wrapper *w)
{
	if (w->node_prev) w->node_prev->node_next = w->node_next;
	else c->current_first = w->node_next;
	if (w->node_next) w->node_next->node_prev = w->node_prev;
	else c->current_last = w->node_prev;
	w->node_prev = w->node_next = NULL;
	w->node_in_list = false;
}

static void current_remove(fs_selective_sweep_collider *c, fs_wrapper *w)
{
	if (!w->node_in_list) { cs_throw("InvalidOperationException: LinkedList node not in this list"); return; }
	current_unlink(c, w);
}

// ---- Stub comparer (:23) ----------------------------------------------------------------------

// StubComparer.Compare: inconsistent for two equal-valued begin (or end) stubs; both orders say
// "left first" (begin) or "left last" (end). The legacy quicksort copes; introsort would throw.
static int stub_compare(const void *pa, const void *pb, void *ctx)
{
	(void)ctx;
	const fs_stub *left = *(fs_stub *const *)pa;
	const fs_stub *right = *(fs_stub *const *)pb;
	if (left->value < right->value) return -1;
	if (left->value > right->value) return 1;
	if (left != right) {
		if (!left->begin) return 1;
		return -1;
	}
	return 0;
}

// ---- Wrapper ----------------------------------------------------------------------------------

static fs_stub *stub_new(fs_wrapper *w, bool begin)
{
	fs_stub *s = fs_xcalloc(1, sizeof *s);
	s->wrapper = w;
	s->begin = begin;
	return s;
}

// Wrapper(Geom) (:67)
static fs_wrapper *wrapper_new(fs_geom *geom)
{
	fs_wrapper *w = fs_xcalloc(1, sizeof *w);
	w->geom = geom;
	w->x_begin = stub_new(w, true);
	w->x_end = stub_new(w, false);
	w->y_begin = stub_new(w, true);
	w->y_end = stub_new(w, false);
	return w;
}

static void wrapper_free(fs_selective_sweep_collider *c, fs_wrapper *w)
{
	// The C# node may still sit in last step's _currentBodies; that list is cleared before its
	// next use, so unlinking here changes nothing observable.
	if (w->node_in_list) current_unlink(c, w);
	free(w->x_begin);
	free(w->x_end);
	free(w->y_begin);
	free(w->y_end);
	free(w);
}

// Wrapper.Update (:85)
static void wrapper_update(fs_wrapper *w)
{
	fs_aabb aabb = w->geom->aabb;
	w->should_add_node = aabb.min.X != aabb.max.X || aabb.min.Y != aabb.max.Y;
	w->x_begin->value = aabb.min.X;
	w->x_end->value = aabb.max.X;
	w->y_begin->value = aabb.min.Y;
	w->y_end->value = aabb.max.Y;
}

// Wrapper.SetX / SetY (:103, :109)
static void wrapper_set_x(fs_wrapper *w) { w->min = w->x_begin->value; w->max = w->x_end->value; }
static void wrapper_set_y(fs_wrapper *w) { w->min = w->y_begin->value; w->max = w->y_end->value; }

// ---- collider ---------------------------------------------------------------------------------

// SelectiveSweepCollider(PhysicsSimulator) (:130)
fs_selective_sweep_collider *fs_selective_sweep_new(fs_physics_simulator *sim)
{
	fs_selective_sweep_collider *c = fs_xcalloc(1, sizeof *c);
	c->physics_simulator = sim;
	return c;
}

void fs_selective_sweep_free(fs_selective_sweep_collider *c)
{
	if (!c) return;
	current_clear(c);
	for (int i = 0; i < c->wrappers.count; i++) wrapper_free(c, c->wrappers.items[i]);
	fs_ptr_list_free(&c->wrappers);
	fs_ptr_list_free(&c->x_stubs);
	fs_ptr_list_free(&c->y_stubs);
	free(c);
}

// SelectiveSweepCollider.Add (:138): Wrapper.AddStubs appends xBegin, xEnd / yBegin, yEnd.
void fs_selective_sweep_add(fs_selective_sweep_collider *c, fs_geom *geom)
{
	fs_wrapper *w = wrapper_new(geom);
	fs_ptr_list_add(&c->wrappers, w);
	fs_ptr_list_add(&c->x_stubs, w->x_begin);
	fs_ptr_list_add(&c->x_stubs, w->x_end);
	fs_ptr_list_add(&c->y_stubs, w->y_begin);
	fs_ptr_list_add(&c->y_stubs, w->y_end);
}

// List<Stub>.RemoveAll(predicate on the stub's geom) keeping order.
static void stubs_remove_all(fs_ptr_list *stubs, bool disposed)
{
	int k = 0;
	for (int i = 0; i < stubs->count; i++) {
		fs_stub *s = stubs->items[i];
		bool remove = disposed ? s->wrapper->geom->is_disposed_ : !s->wrapper->geom->in_simulation;
		if (!remove) stubs->items[k++] = s;
	}
	stubs->count = k;
}

// _wrappers.RemoveAll(...) then, if any went, both stub lists (:145 / :154). Wrappers are freed
// after the stubs that point at them are gone.
static void remove_geoms(fs_selective_sweep_collider *c, bool disposed)
{
	fs_ptr_list gone = { 0 };
	int k = 0;
	for (int i = 0; i < c->wrappers.count; i++) {
		fs_wrapper *w = c->wrappers.items[i];
		bool remove = disposed ? w->geom->is_disposed_ : !w->geom->in_simulation;
		if (remove) fs_ptr_list_add(&gone, w);
		else c->wrappers.items[k++] = w;
	}
	c->wrappers.count = k;
	if (gone.count > 0) {
		stubs_remove_all(&c->x_stubs, disposed);
		stubs_remove_all(&c->y_stubs, disposed);
	}
	for (int i = 0; i < gone.count; i++) wrapper_free(c, gone.items[i]);
	fs_ptr_list_free(&gone);
}

// SelectiveSweepCollider.ProcessRemovedGeoms (:145): wrappers whose geom is !InSimulation.
void fs_selective_sweep_process_removed_geoms(fs_selective_sweep_collider *c) { remove_geoms(c, false); }

// SelectiveSweepCollider.ProcessDisposedGeoms (:154)
void fs_selective_sweep_process_disposed_geoms(fs_selective_sweep_collider *c) { remove_geoms(c, true); }

// SelectiveSweepCollider.InternalUpdate (:196)
static void internal_update(fs_selective_sweep_collider *c)
{
	for (int i = 0; i < c->wrappers.count; i++) wrapper_update(c->wrappers.items[i]);
	fs_legacy_sort(c->x_stubs.items, c->x_stubs.count, sizeof(void *), stub_compare, NULL);
	fs_legacy_sort(c->y_stubs.items, c->y_stubs.count, sizeof(void *), stub_compare, NULL);
}

// SelectiveSweepCollider.ShouldDoX (:206)
static bool should_do_x(fs_selective_sweep_collider *c)
{
	int num = 0, num2 = 0, num3 = 0, num4 = 0;
	for (int i = 0; i < c->x_stubs.count; i++) {
		if (((fs_stub *)c->x_stubs.items[i])->begin) num += num2++;
		else num2--;
		if (((fs_stub *)c->y_stubs.items[i])->begin) num3 += num4++;
		else num4--;
	}
	return num < num3;
}

// SelectiveSweepCollider.DetectInternal (:234)
static void detect_internal(fs_selective_sweep_collider *c, bool do_x)
{
	fs_physics_simulator *sim = c->physics_simulator;
	fs_ptr_list *list = do_x ? &c->x_stubs : &c->y_stubs;
	current_clear(c);
	for (int i = 0; i < list->count; i++) {
		fs_stub *stub = list->items[i];
		fs_wrapper *wrapper = stub->wrapper;
		if (stub->begin) {
			if (do_x) wrapper_set_y(wrapper);
			else wrapper_set_x(wrapper);
			fs_geom *geom = wrapper->geom;
			for (fs_wrapper *value = c->current_first; value != NULL; value = value->node_next) {
				fs_geom *geom2 = value->geom;
				if (wrapper->min <= value->max && value->min <= wrapper->max &&
				    geom->body->enabled && geom2->body->enabled &&
				    (geom->collision_group != geom2->collision_group || geom->collision_group == 0 || geom2->collision_group == 0) &&
				    geom->collision_enabled && geom2->collision_enabled &&
				    (!geom->body->is_static || !geom2->body->is_static) &&
				    geom->body != geom2->body &&
				    !(((geom->collision_categories & geom2->collides_with) == 0) & ((geom2->collision_categories & geom->collides_with) == 0)) &&
				    !fs_geom_is_geometry_ignored(geom, geom2) && !fs_geom_is_geometry_ignored(geom2, geom)) {
					fs_arbiter_list_add_arbiter_for_geom_pair(sim, geom, geom2);
				}
			}
			if (wrapper->should_add_node) current_add_last(c, wrapper);
		} else if (wrapper->should_add_node) {
			current_remove(c, wrapper);
		}
	}
}

// SelectiveSweepCollider.Update (:163)
void fs_selective_sweep_update(fs_selective_sweep_collider *c)
{
	internal_update(c);
	detect_internal(c, should_do_x(c));
}
