// Geom (Collisions/Geom.cs), AABB (AABB.cs), DistanceGrid (DistanceGrid.cs), DistanceGridData
// (DistanceGridData.cs), Feature (Feature.cs) and GeomFactory (Factories/GeomFactory.cs).
// The narrow phase is always DistanceGrid (PhysicsSimulator.NarrowPhaseCollider is never changed),
// so the SAT branches are left out.
#include <stdlib.h>
#include <string.h>
#include "fs_internal.h"

// PhysicsSimulator.MaxContactsToDetect (PhysicsSimulator.cs:50, public static)
int fs_max_contacts_to_detect = 10;

// Geom._newId (Geom.cs:73): one counter for the whole process, like the C# static.
static int geom_new_id = -1;

// Geom.GetNextId (Geom.cs:658)
static int geom_get_next_id(void)
{
	geom_new_id++;
	return geom_new_id;
}

void fs_geom_reset_id_counter(void) { geom_new_id = -1; }

// ---- AABB -------------------------------------------------------------------------------------

// AABB.GetShortestSide (AABB.cs:116)
float fs_aabb_get_shortest_side(const fs_aabb *a)
{
	float val = a->max.X - a->min.X;
	float val2 = a->max.Y - a->min.Y;
	return cs_minf(val, val2);
}

// AABB.Contains (AABB.cs:175/184): strict, shrunk by 1e-5 on every side.
bool fs_aabb_contains(const fs_aabb *a, Vector2 point)
{
	if (point.X > a->min.X + 1E-05f && point.X < a->max.X - 1E-05f &&
	    point.Y > a->min.Y + 1E-05f && point.Y < a->max.Y - 1E-05f)
		return true;
	return false;
}

// AABB.Intersect (AABB.cs:193)
bool fs_aabb_intersect(const fs_aabb *a, const fs_aabb *b)
{
	if (a->min.X > b->max.X || b->min.X > a->max.X) return false;
	if (a->min.Y > b->max.Y || b->min.Y > a->max.Y) return false;
	return true;
}

// AABB.Update(ref Vertices) (AABB.cs:143)
void fs_aabb_update(fs_aabb *a, const fs_vertices *vertices)
{
	if (vertices->count == 0) { cs_throw("ArgumentOutOfRangeException: AABB.Update on empty Vertices"); return; }
	a->min = vertices->items[0];
	a->max = a->min;
	for (int i = 0; i < vertices->count; i++) {
		Vector2 v = vertices->items[i];
		if (v.X < a->min.X) a->min.X = v.X;
		if (v.X > a->max.X) a->max.X = v.X;
		if (v.Y < a->min.Y) a->min.Y = v.Y;
		if (v.Y > a->max.Y) a->max.Y = v.Y;
	}
}

// ---- DistanceGridData -------------------------------------------------------------------------

// DistanceGridData.Intersect (DistanceGridData.cs:16)
bool fs_distance_grid_data_intersect(const fs_distance_grid_data *d, Vector2 vector, fs_feature *feature)
{
	if (fs_aabb_contains(&d->aabb, vector)) {
		int num = cs_d2i(floor((double)((vector.X - d->aabb.min.X) * d->grid_cell_size_inv)));
		int num2 = cs_d2i(floor((double)((vector.Y - d->aabb.min.Y) * d->grid_cell_size_inv)));
		if (num < 0 || num2 < 0 || num + 1 >= d->nodes_w || num2 + 1 >= d->nodes_h) {
			cs_throw("IndexOutOfRangeException: DistanceGridData.Nodes");
			memset(feature, 0, sizeof *feature);
			return false;
		}
		float num3 = d->nodes[num * d->nodes_h + num2];
		float num4 = d->nodes[(num + 1) * d->nodes_h + num2];
		float num5 = d->nodes[num * d->nodes_h + (num2 + 1)];
		float num6 = d->nodes[(num + 1) * d->nodes_h + (num2 + 1)];
		if (num3 <= 0.0f || num4 <= 0.0f || num5 <= 0.0f || num6 <= 0.0f) {
			float num7 = (vector.X - (d->grid_cell_size * (float)num + d->aabb.min.X)) * d->grid_cell_size_inv;
			float num8 = (vector.Y - (d->grid_cell_size * (float)num2 + d->aabb.min.Y)) * d->grid_cell_size_inv;
			float num9 = mathhelper_lerp(num5, num6, num7);
			float num10 = mathhelper_lerp(num3, num4, num7);
			float num11 = mathhelper_lerp(num10, num9, num8);
			if (num11 <= 0.0f) {
				float num12 = mathhelper_lerp(num4, num6, num8);
				float num13 = mathhelper_lerp(num3, num5, num8);
				Vector2 normal = Vector2_Zero;
				normal.X = num12 - num13;
				normal.Y = num9 - num10;
				if (normal.X != 0.0f || normal.Y != 0.0f) {
					normal = vec2_normalize(normal);
					feature->position = vector;   // new Feature(ref vector, ref normal, num11)
					feature->normal = normal;
					feature->distance = num11;
					return true;
				}
			}
		}
	}
	memset(feature, 0, sizeof *feature);
	return false;
}

// ---- Geom -------------------------------------------------------------------------------------

// Geom field initialisers (Geom.cs:13-79)
static void geom_init_fields(fs_geom *g)
{
	g->matrix_ = Matrix_Identity;
	g->matrix_inverse_ = Matrix_Identity;
	g->matrix_inverse_cached_ = true;
	g->in_simulation = true;
	g->collides_with = FS_CAT_ALL;
	g->collision_categories = FS_CAT_ALL;
	g->collision_response_enabled = true;
	g->collision_enabled = true;
}

// Geom(Body, Vertices, Vector2 offset, float rotationOffset, float gridSize) (Geom.cs:212)
// -> Construct (Geom.cs:260)
fs_geom *fs_geom_new(fs_body *body, fs_vertices *vertices, Vector2 position_offset, float rotation_offset, float collision_grid_size)
{
	fs_geom *g = fs_xcalloc(1, sizeof *g);
	geom_init_fields(g);
	g->grid_cell_size = collision_grid_size;
	g->id = geom_get_next_id();
	g->position_offset_ = position_offset;
	g->rotation_offset_ = rotation_offset;
	fs_geom_set_vertices(g, vertices);
	fs_geom_set_body(g, body);
	fs_distance_grid_create_distance_grid(g);
	return g;
}

void fs_geom_free(fs_geom *g)
{
	if (!g) return;
	if (g->body) fs_body_remove_updated(g->body, g);
	free(g->local_vertices.items);
	free(g->world_vertices.items);
	if (g->distance_grid_) {
		free(g->distance_grid_->nodes);
		free(g->distance_grid_);
	}
	free(g);
}

static void vertices_assign(fs_vertices *dst, const fs_vertices *src)
{
	free(dst->items);
	dst->items = NULL;
	dst->count = dst->capacity = 0;
	for (int i = 0; i < src->count; i++) fs_vertices_add(dst, src->items[i]);
}

// Geom.SetVertices (Geom.cs:299): the caller's list is made CCW in place.
void fs_geom_set_vertices(fs_geom *g, fs_vertices *vertices)
{
	fs_vertices_force_counter_clock_wise_order(vertices);
	vertices_assign(&g->local_vertices, vertices);
	vertices_assign(&g->world_vertices, vertices);
	fs_aabb_update(&g->aabb, vertices);
}

// Geom.SetBody (Geom.cs:307)
void fs_geom_set_body(fs_geom *g, fs_body *body)
{
	if (g->body) fs_body_remove_updated(g->body, g);
	g->body = body;
	fs_body_add_updated(body, g);
	fs_geom_update_from_body(g, &body->position, &body->rotation);
}

// Geom.Update() (Geom.cs:570): world vertices and world AABB from _matrix.
static void geom_update(fs_geom *g)
{
	const Matrix *m = &g->matrix_;
	for (int i = 0; i < g->local_vertices.count; i++) {
		Vector2 lv = g->local_vertices.items[i];
		float x = lv.X * m->M11 + lv.Y * m->M21 + m->M41;
		float y = lv.X * m->M12 + lv.Y * m->M22 + m->M42;
		g->world_vertices.items[i].X = x;
		g->world_vertices.items[i].Y = y;
	}
	fs_aabb_update(&g->aabb, &g->world_vertices);
}

// Geom.Update(ref Vector2 position, ref float rotation) (Geom.cs:555), the Body.Updated handler.
void fs_geom_update_from_body(fs_geom *g, const Vector2 *position, const float *rotation)
{
	g->matrix_ = matrix_create_rotation_z(*rotation + g->rotation_offset_);
	float num = g->position_offset_.X * g->matrix_.M11 + g->position_offset_.Y * g->matrix_.M21 + g->matrix_.M41;
	float num2 = g->position_offset_.X * g->matrix_.M12 + g->position_offset_.Y * g->matrix_.M22 + g->matrix_.M42;
	g->matrix_.M41 = position->X + num;
	g->matrix_.M42 = position->Y + num2;
	g->matrix_.M44 = 1.0f;
	g->position_.X = g->matrix_.M41;
	g->position_.Y = g->matrix_.M42;
	g->rotation_ = g->body->rotation + g->rotation_offset_;
	g->matrix_inverse_cached_ = false;
	geom_update(g);
}

// Geom.Matrix setter (Geom.cs:108)
void fs_geom_set_matrix(fs_geom *g, Matrix value)
{
	g->matrix_ = value;
	g->matrix_inverse_cached_ = false;
	geom_update(g);
}

// Geom.MatrixInverse getter (Geom.cs:125)
Matrix fs_geom_get_matrix_inverse(fs_geom *g)
{
	if (!g->matrix_inverse_cached_) {
		g->matrix_inverse_ = matrix_invert(&g->matrix_);
		g->matrix_inverse_cached_ = true;
	}
	return g->matrix_inverse_;
}

// Geom.IsSensor setter (Geom.cs:139); not reachable in the game.
void fs_geom_set_is_sensor(fs_geom *g, bool value)
{
	g->is_sensor_ = value;
	if (g->is_sensor_) {
		fs_body_set_is_static(g->body, true);
		g->collision_response_enabled = false;
	} else {
		fs_body_set_is_static(g->body, false);
		g->collision_response_enabled = true;
	}
}

// Geom.GetDistanceToEdge (Geom.cs:360)
static float geom_get_distance_to_edge(const fs_geom *g, Vector2 point, int index)
{
	const fs_vertices *lv = &g->local_vertices;
	Vector2 edge = fs_vertices_get_edge(lv, index);
	Vector2 val = vec2_sub(point, lv->items[index]);
	float num = vec2_dot(val, edge);
	if (num < 0.0f) return cs_absf(vec2_length(val));
	float num2 = vec2_dot(edge, edge);
	if (num2 <= num) return vec2_distance(point, lv->items[fs_vertices_next_index(lv, index)]);
	float num3 = num / num2;
	edge = vec2_mul(edge, num3);
	Vector2 val2 = vec2_add(lv->items[index], edge);
	return vec2_distance(point, val2);
}

// Geom.GetNearestFeature (Geom.cs:401)
fs_feature fs_geom_get_nearest_feature(const fs_geom *g, Vector2 point, int index)
{
	const fs_vertices *lv = &g->local_vertices;
	fs_feature result = { 0 };
	Vector2 edge = fs_vertices_get_edge(lv, index);
	Vector2 val = vec2_sub(point, lv->items[index]);
	float num = vec2_dot(val, edge);
	if (num < 0.0f) {
		result.position = lv->items[index];
		result.normal = fs_vertices_get_vertex_normal(lv, index);
		result.distance = cs_absf(vec2_length(val));
		return result;
	}
	float num2 = vec2_dot(edge, edge);
	if (num2 <= num) {
		int next = fs_vertices_next_index(lv, index);
		Vector2 val2 = vec2_sub(point, lv->items[next]);
		result.position = lv->items[next];
		result.normal = fs_vertices_get_vertex_normal(lv, next);
		result.distance = cs_absf(vec2_length(val2));
		return result;
	}
	float num3 = num / num2;
	edge = vec2_mul(edge, num3);
	Vector2 val3 = vec2_add(lv->items[index], edge);
	Vector2 val4 = vec2_sub(point, val3);
	result.position = val3;
	result.normal = fs_vertices_get_edge_normal(lv, index);
	result.distance = vec2_length(val4);
	return result;
}

// Geom.GetNearestDistance (Geom.cs:331): signed distance to the local outline.
float fs_geom_get_nearest_distance(const fs_geom *g, Vector2 point)
{
	float num = CS_FLOAT_MAX;
	int index = 0;
	for (int i = 0; i < g->local_vertices.count; i++) {
		float distance_to_edge = geom_get_distance_to_edge(g, point, i);
		if (distance_to_edge < num) {
			num = distance_to_edge;
			index = i;
		}
	}
	fs_feature nearest = fs_geom_get_nearest_feature(g, point, index);
	Vector2 val = vec2_sub(point, nearest.position);
	float num2 = vec2_dot(val, nearest.normal);
	if (num2 < 0.0f) return 0.0f - nearest.distance;
	return nearest.distance;
}

// Geom.TransformToLocalCoordinates (Geom.cs:542)
Vector2 fs_geom_transform_to_local_coordinates(fs_geom *g, Vector2 world_vertex)
{
	Matrix inv = fs_geom_get_matrix_inverse(g);
	return vec2_transform(world_vertex, &inv);
}

// Geom.TransformNormalToWorld (Geom.cs:550)
Vector2 fs_geom_transform_normal_to_world(const fs_geom *g, Vector2 local_normal)
{
	return vec2_transform_normal(local_normal, &g->matrix_);
}

// Geom.IsGeometryIgnored (Geom.cs:607). _collisionIgnores is only filled by IgnoreCollisionWith,
// which nothing calls, so this is always false.
bool fs_geom_is_geometry_ignored(const fs_geom *g, const fs_geom *other)
{
	(void)g; (void)other;
	return false;
}

// ---- DistanceGrid -----------------------------------------------------------------------------

// DistanceGrid.CreateDistanceGrid (DistanceGrid.cs:89)
void fs_distance_grid_create_distance_grid(fs_geom *geom)
{
	if (!geom) { cs_throw("ArgumentNullException: Geometry can't be null"); return; }
	if (geom->distance_grid_) return;   // _distanceGrids.ContainsKey(geom.id)
	if (geom->grid_cell_size <= 0.0f)
		geom->grid_cell_size = fs_aabb_get_shortest_side(&geom->aabb) * 0.1f; // CalculateGridCellSizeFromAABB (:157)
	Matrix matrix = geom->matrix_;
	fs_geom_set_matrix(geom, Matrix_Identity);
	fs_aabb aabb = geom->aabb;
	float num = 1.0f / geom->grid_cell_size;
	int num2 = cs_d2i(ceil((double)(aabb.max.X - aabb.min.X) * (double)num)) + 1;
	int num3 = cs_d2i(ceil((double)(aabb.max.Y - aabb.min.Y) * (double)num)) + 1;
	if (num2 < 0 || num3 < 0) { cs_throw("OverflowException: DistanceGrid size"); return; }
	float *array = fs_xcalloc((size_t)num2 * (size_t)num3, sizeof(float));
	Vector2 point = aabb.min;
	for (int num4 = 0; num4 < num2; num4++) {
		point.Y = aabb.min.Y;
		for (int num5 = 0; num5 < num3; num5++) {
			array[num4 * num3 + num5] = fs_geom_get_nearest_distance(geom, point);
			point.Y += geom->grid_cell_size;
		}
		point.X += geom->grid_cell_size;
	}
	fs_geom_set_matrix(geom, matrix);
	fs_distance_grid_data *d = fs_xcalloc(1, sizeof *d);
	d->aabb = aabb;
	d->grid_cell_size = geom->grid_cell_size;
	d->grid_cell_size_inv = num;
	d->nodes = array;
	d->nodes_w = num2;
	d->nodes_h = num3;
	geom->distance_grid_ = d;
}

// DistanceGrid.Collide (DistanceGrid.cs:38): B's vertices in A's grid, then A's in B's.
void fs_distance_grid_collide(fs_geom *geom_a, fs_geom *geom_b, fs_contact_list *contact_list)
{
	int num = -1;
	const fs_distance_grid_data *data = geom_a->distance_grid_;
	if (!data) { cs_throw("KeyNotFoundException: DistanceGrid"); return; }
	for (int i = 0; i < geom_b->world_vertices.count; i++) {
		if (contact_list->count == fs_max_contacts_to_detect) break;
		num++;
		Vector2 vert = geom_b->world_vertices.items[i];
		Vector2 local = fs_geom_transform_to_local_coordinates(geom_a, vert);
		fs_feature feature;
		if (fs_distance_grid_data_intersect(data, local, &feature) && feature.distance < 0.0f) {
			feature.normal = fs_geom_transform_normal_to_world(geom_a, feature.normal);
			fs_contact c = { 0 };
			c.position = geom_b->world_vertices.items[i];
			c.normal = feature.normal;
			c.separation = feature.distance;
			c.contact_id.geom1_index = geom_b->id;
			c.contact_id.geom1_vertex = num;
			c.contact_id.geom2_index = geom_a->id;
			fs_contact_list_add(contact_list, &c);
		}
	}
	const fs_distance_grid_data *data2 = geom_b->distance_grid_;
	if (!data2) { cs_throw("KeyNotFoundException: DistanceGrid"); return; }
	for (int j = 0; j < geom_a->world_vertices.count; j++) {
		if (contact_list->count == fs_max_contacts_to_detect) break;
		num++;
		Vector2 vert = geom_a->world_vertices.items[j];
		Vector2 local = fs_geom_transform_to_local_coordinates(geom_b, vert);
		fs_feature feature;
		if (fs_distance_grid_data_intersect(data2, local, &feature) && feature.distance < 0.0f) {
			feature.normal = fs_geom_transform_normal_to_world(geom_b, feature.normal);
			feature.normal = vec2_neg(feature.normal);
			fs_contact c = { 0 };
			c.position = geom_a->world_vertices.items[j];
			c.normal = feature.normal;
			c.separation = feature.distance;
			c.contact_id.geom1_index = geom_a->id;
			c.contact_id.geom1_vertex = num;
			c.contact_id.geom2_index = geom_b->id;
			fs_contact_list_add(contact_list, &c);
		}
	}
}

// ---- GeomFactory ------------------------------------------------------------------------------

// GeomFactory.CreateRectangleGeom (GeomFactory.cs:59/66)
fs_geom *fs_geom_factory_create_rectangle_geom(fs_physics_simulator *sim, fs_body *body, float width, float height,
	Vector2 position_offset, float rotation_offset, float collision_grid_size)
{
	if (width <= 0.0f) cs_throw("ArgumentOutOfRangeException: Width must be more than 0");
	if (height <= 0.0f) cs_throw("ArgumentOutOfRangeException: Height must be more than 0");
	fs_vertices *vertices = fs_vertices_create_rectangle(width, height);
	fs_geom *geom = fs_geom_new(body, vertices, position_offset, rotation_offset, collision_grid_size);
	fs_vertices_free(vertices);   // the C# list is unreferenced after the Geom copies it
	if (sim) fs_sim_add_geom(sim, geom);
	return geom;
}

// GeomFactory.CreatePolygonGeom (GeomFactory.cs:188/195): re-centres the caller's list in place.
fs_geom *fs_geom_factory_create_polygon_geom(fs_physics_simulator *sim, fs_body *body, fs_vertices *vertices,
	Vector2 position_offset, float rotation_offset, float collision_grid_size)
{
	if (!body) cs_throw("ArgumentNullException: Body must not be null");
	if (!vertices) cs_throw("ArgumentNullException: Vertices must not be null");
	Vector2 vector = fs_vertices_get_centroid(vertices);
	vector = vec2_mul(vector, -1.0f);
	fs_vertices_translate(vertices, vector);
	fs_geom *geom = fs_geom_new(body, vertices, position_offset, rotation_offset, collision_grid_size);
	if (sim) fs_sim_add_geom(sim, geom);
	return geom;
}
