// physcheck: the fixed physics scene of ref/PhysCheck.cs, through the C port of Farseer.
// The output must be identical to the reference's (tests/physcheck.sh).
// Usage: physcheck OUT
#include "../src/farseer/farseer.h"

#include <stdio.h>
#include <string.h>

static FILE *w;
static fs_body *bodies[8];
static fs_geom *geoms[8];
static int calls;

static unsigned H(float f) { unsigned u; memcpy(&u, &f, 4); return u; }

static bool on_collision(fs_geom *g1, fs_geom *g2, fs_contact_list *cl, void *user)
{
	calls++;
	fprintf(w, "cb %d %d n=%d p=%08x,%08x\n", g1->id, g2->id, cl->count, H(cl->items[0].position.X), H(cl->items[0].position.Y));
	if (calls == 1) { fs_body_set_mass(bodies[5], 0.01f); geoms[5]->collision_enabled = false; }
	return true;
}

int main(int argc, char **argv)
{
	if (argc < 2) { fprintf(stderr, "usage: physcheck OUT\n"); return 2; }
	w = fopen(argv[1], "w");
	if (!w) { perror(argv[1]); return 1; }
	fs_physics_simulator *sim = fs_sim_new(vec2(0.0f, 170.0f));

	fs_body *floor = fs_body_factory_create_rectangle_body(sim, 3000.0f, 100.0f, 1.0f);
	fs_body_set_is_static(floor, true);
	fs_body_set_position(floor, vec2(1500.0f, 650.0f));
	fs_geom *floor_g = fs_geom_factory_create_rectangle_geom(sim, floor, 3000.0f, 100.0f, vec2(0, 0), 0.0f, 0.0f);
	floor_g->friction_coefficient = 0.5f; floor_g->restitution_coefficient = 0.5f;
	bodies[0] = floor; geoms[0] = floor_g;

	fs_body *roof = fs_body_factory_create_rectangle_body(sim, 3000.0f, 100.0f, 1.0f);
	fs_body_set_is_static(roof, true);
	fs_body_set_position(roof, vec2(1500.0f, -150.0f));
	fs_geom *roof_g = fs_geom_factory_create_rectangle_geom(sim, roof, 3000.0f, 100.0f, vec2(0, 0), 0.0f, 0.0f);
	roof_g->friction_coefficient = 0.0f; roof_g->restitution_coefficient = 0.5f;
	bodies[1] = roof; geoms[1] = roof_g;

	for (int i = 0; i < 6; i++) {
		fs_vertices *v = fs_vertices_new();
		fs_vertices_add(v, vec2(-30.0f, -20.0f)); fs_vertices_add(v, vec2(30.0f, -20.0f));
		fs_vertices_add(v, vec2(30.0f, 20.0f)); fs_vertices_add(v, vec2(-30.0f, 20.0f));
		fs_body *b = fs_body_factory_create_polygon_body(sim, v, 1.0f);
		fs_body_set_position(b, vec2(300.0f + (float)i * 90.0f, 200.0f - (float)i * 30.0f));
		fs_vertices_sub_divide_edges(v, 20.0f);
		fs_geom *g = fs_geom_factory_create_polygon_geom(sim, b, v, vec2(0, 0), 0.0f, 8.0f);
		g->friction_coefficient = 0.5f; g->restitution_coefficient = 0.2f;
		fs_body_set_mass(b, i % 3 == 0 ? 0.5f : i % 3 == 1 ? 2.0f : 5.0f);
		b->linear_drag_coefficient = 0.0f;
		b->rotational_drag_coefficient = 5.0f;
		bodies[2 + i] = b; geoms[2 + i] = g;
	}
	fs_body *b0 = bodies[2], *b1 = bodies[3];
	fs_joint *rj = fs_joint_factory_create_revolute_joint(sim, b0, b1, vec2_mul(vec2_add(b0->position, b1->position), 0.5f));
	rj->softness = 1.0f;
	fs_joint *aj = fs_joint_factory_create_angle_joint(sim, b0, b1);
	aj->softness = 0.98f;

	geoms[4]->on_collision = on_collision;

	fs_body_apply_impulse(b0, vec2_mul(vec2(400.0f, -300.0f), 0.85f));
	for (int step = 0; step < 480; step++) {
		if (step == 200) { fs_sim_remove_geom(sim, geoms[6]); fs_sim_remove_body(sim, bodies[6]); }
		if (step == 260) { fs_sim_add_geom(sim, geoms[6]); fs_sim_add_body(sim, bodies[6]); }
		if (step == 300) bodies[7]->linear_velocity = vec2(-200.0f, -100.0f);
		fs_sim_update(sim, 0.016f);
		fprintf(w, "%d", step);
		for (int k = 0; k < 8; k++) {
			fs_body *b = bodies[k];
			fprintf(w, " %08x,%08x,%08x,%08x,%08x,%08x", H(b->position.X), H(b->position.Y), H(b->rotation),
				H(b->linear_velocity.X), H(b->linear_velocity.Y), H(b->angular_velocity));
		}
		fprintf(w, " arb=%d\n", sim->arbiter_list.count);
	}
	fprintf(w, "callbacks %d\n", calls);
	fclose(w);
	return 0;
}
