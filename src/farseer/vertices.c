// Vertices (Collisions/Vertices.cs lines 306-832, the reachable part) plus the small list helpers
// and allocation wrappers the port shares.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fs_internal.h"

void *fs_xmalloc(size_t n)
{
	void *p = malloc(n ? n : 1);
	if (!p) { fputs("farseer: out of memory\n", stderr); abort(); }
	return p;
}

void *fs_xcalloc(size_t n, size_t size)
{
	void *p = calloc(n ? n : 1, size ? size : 1);
	if (!p) { fputs("farseer: out of memory\n", stderr); abort(); }
	return p;
}

void *fs_xrealloc(void *p, size_t n)
{
	p = realloc(p, n ? n : 1);
	if (!p) { fputs("farseer: out of memory\n", stderr); abort(); }
	return p;
}

// ---- fs_ptr_list (List<T> of references) ----------------------------------------------------

void fs_ptr_list_add(fs_ptr_list *l, void *item)
{
	if (l->count == l->capacity) {
		l->capacity = l->capacity ? l->capacity * 2 : 4;
		l->items = fs_xrealloc(l->items, (size_t)l->capacity * sizeof *l->items);
	}
	l->items[l->count++] = item;
}

int fs_ptr_list_index_of(const fs_ptr_list *l, const void *item)
{
	for (int i = 0; i < l->count; i++)
		if (l->items[i] == item) return i;
	return -1;
}

bool fs_ptr_list_contains(const fs_ptr_list *l, const void *item)
{
	return fs_ptr_list_index_of(l, item) >= 0;
}

void fs_ptr_list_remove_at(fs_ptr_list *l, int index)
{
	memmove(l->items + index, l->items + index + 1, (size_t)(l->count - index - 1) * sizeof *l->items);
	l->count--;
}

bool fs_ptr_list_remove(fs_ptr_list *l, const void *item)
{
	int i = fs_ptr_list_index_of(l, item);
	if (i < 0) return false;
	fs_ptr_list_remove_at(l, i);
	return true;
}

void fs_ptr_list_clear(fs_ptr_list *l) { l->count = 0; }

void fs_ptr_list_free(fs_ptr_list *l)
{
	free(l->items);
	l->items = NULL;
	l->count = l->capacity = 0;
}

// ---- fs_contact_list (List<Contact>) ----------------------------------------------------------

void fs_contact_list_add(fs_contact_list *l, const fs_contact *c)
{
	if (l->count == l->capacity) {
		l->capacity = l->capacity ? l->capacity * 2 : 10;
		l->items = fs_xrealloc(l->items, (size_t)l->capacity * sizeof *l->items);
	}
	l->items[l->count++] = *c;
}

void fs_contact_list_clear(fs_contact_list *l) { l->count = 0; }

void fs_contact_list_remove_range(fs_contact_list *l, int index, int count)
{
	memmove(l->items + index, l->items + index + count, (size_t)(l->count - index - count) * sizeof *l->items);
	l->count -= count;
}

void fs_contact_list_free(fs_contact_list *l)
{
	free(l->items);
	l->items = NULL;
	l->count = l->capacity = 0;
}

static bool contact_id_equals(const fs_contact_id *a, const fs_contact_id *b)
{
	return a->geom1_index == b->geom1_index && a->geom1_vertex == b->geom1_vertex && a->geom2_index == b->geom2_index;
}

// ContactList.IndexOfSafe (ContactList.cs:9): Contact == compares ContactId only.
int fs_contact_list_index_of_safe(const fs_contact_list *l, const fs_contact *c)
{
	for (int i = 0; i < l->count; i++)
		if (contact_id_equals(&l->items[i].contact_id, &c->contact_id)) return i;
	return -1;
}

// ---- Vertices -------------------------------------------------------------------------------

// Vertices() (Vertices.cs:306)
fs_vertices *fs_vertices_new(void)
{
	return fs_xcalloc(1, sizeof(fs_vertices));
}

// Vertices(IList<Vector2>) (Vertices.cs:354)
fs_vertices *fs_vertices_new_from(const Vector2 *points, int count)
{
	fs_vertices *v = fs_vertices_new();
	for (int i = 0; i < count; i++) fs_vertices_add(v, points[i]);
	return v;
}

fs_vertices *fs_vertices_copy(const fs_vertices *src)
{
	return fs_vertices_new_from(src->items, src->count);
}

void fs_vertices_free(fs_vertices *v)
{
	if (!v) return;
	free(v->items);
	free(v);
}

void fs_vertices_add(fs_vertices *v, Vector2 p)
{
	if (v->count == v->capacity) {
		v->capacity = v->capacity ? v->capacity * 2 : 4;
		v->items = fs_xrealloc(v->items, (size_t)v->capacity * sizeof *v->items);
	}
	v->items[v->count++] = p;
}

void fs_vertices_clear(fs_vertices *v) { v->count = 0; }

// List<T>.Reverse()
void fs_vertices_reverse(fs_vertices *v)
{
	for (int i = 0, j = v->count - 1; i < j; i++, j--) {
		Vector2 t = v->items[i];
		v->items[i] = v->items[j];
		v->items[j] = t;
	}
}

// Vertices.NextIndex (Vertices.cs:378)
int fs_vertices_next_index(const fs_vertices *v, int index)
{
	if (index == v->count - 1) return 0;
	return index + 1;
}

// Vertices.PreviousIndex (Vertices.cs:387)
int fs_vertices_previous_index(const fs_vertices *v, int index)
{
	if (index == 0) return v->count - 1;
	return index - 1;
}

// Vertices.GetEdge (Vertices.cs:396/410): this[next] - this[index]
Vector2 fs_vertices_get_edge(const fs_vertices *v, int index)
{
	int index2 = fs_vertices_next_index(v, index);
	return vec2_sub(v->items[index2], v->items[index]);
}

// Vertices.GetEdgeNormal (Vertices.cs:444/454): Normalize((-edge.Y, edge.X))
Vector2 fs_vertices_get_edge_normal(const fs_vertices *v, int index)
{
	Vector2 e = fs_vertices_get_edge(v, index);
	Vector2 n;
	n.X = 0.0f - e.Y;
	n.Y = e.X;
	return vec2_normalize(n);
}

// Vertices.GetVertexNormal (Vertices.cs:462/473)
Vector2 fs_vertices_get_vertex_normal(const fs_vertices *v, int index)
{
	Vector2 n1 = fs_vertices_get_edge_normal(v, index);
	int index2 = fs_vertices_previous_index(v, index);
	Vector2 n2 = fs_vertices_get_edge_normal(v, index2);
	return vec2_normalize(vec2_add(n1, n2));
}

// Vertices.SubDivideEdges (Vertices.cs:497)
void fs_vertices_sub_divide_edges(fs_vertices *v, float max_edge_length)
{
	fs_vertices out = { 0 };
	for (int i = 0; i < v->count; i++) {
		Vector2 val = v->items[i];
		Vector2 val2 = v->items[fs_vertices_next_index(v, i)];
		Vector2 val3 = vec2_sub(val, val2);
		float num = vec2_length(val3);
		fs_vertices_add(&out, val);
		if (num > max_edge_length) {
			double num2 = ceil((double)num / (double)max_edge_length);
			for (int j = 0; (double)j < num2 - 1.0; j++) {
				Vector2 item = vec2_lerp(val, val2, (float)(j + 1) / (float)num2);
				fs_vertices_add(&out, item);
			}
		}
	}
	fs_vertices_clear(v);
	for (int k = 0; k < out.count; k++) fs_vertices_add(v, out.items[k]);
	free(out.items);
}

// Vertices.ForceCounterClockWiseOrder (Vertices.cs:536)
void fs_vertices_force_counter_clock_wise_order(fs_vertices *v)
{
	float signed_area = fs_vertices_get_signed_area(v);
	if (signed_area > 0.0f) fs_vertices_reverse(v);
}

// Vertices.GetSignedArea (Vertices.cs:545)
float fs_vertices_get_signed_area(const fs_vertices *v)
{
	float num = 0.0f;
	for (int i = 0; i < v->count; i++) {
		int index = (i + 1) % v->count;
		num += v->items[i].X * v->items[index].Y;
		num -= v->items[i].Y * v->items[index].X;
	}
	return num / 2.0f;
}

// Vertices.GetArea (Vertices.cs:561)
float fs_vertices_get_area(const fs_vertices *v)
{
	float num = 0.0f;
	for (int i = 0; i < v->count; i++) {
		int index = (i + 1) % v->count;
		num += v->items[i].X * v->items[index].Y;
		num -= v->items[i].Y * v->items[index].X;
	}
	num /= 2.0f;
	if (!(num < 0.0f)) return num;
	return 0.0f - num;
}

// Vertices.GetCentroid() (Vertices.cs:582)
Vector2 fs_vertices_get_centroid(const fs_vertices *v)
{
	float area = fs_vertices_get_area(v);
	return fs_vertices_get_centroid_area(v, area);
}

// Vertices.GetCentroid(float area) (Vertices.cs:589)
Vector2 fs_vertices_get_centroid_area(const fs_vertices *v, float area)
{
	float num = 0.0f;
	float num2 = 0.0f;
	float signed_area = fs_vertices_get_signed_area(v);
	float num5;
	const Vector2 *p = v->items;
	int count = v->count;
	if (signed_area > 0.0f) {
		for (int num3 = count - 1; num3 >= 0; num3--) {
			int num4 = (num3 - 1) % count;
			if (num4 < 0) num4 += count;
			num5 = 0.0f - (p[num3].X * p[num4].Y - p[num4].X * p[num3].Y);
			num += (p[num3].X + p[num4].X) * num5;
			num2 += (p[num3].Y + p[num4].Y) * num5;
		}
	} else {
		for (int num3 = 0; num3 < count; num3++) {
			int index = (num3 + 1) % count;
			num5 = 0.0f - (p[num3].X * p[index].Y - p[index].X * p[num3].Y);
			num += (p[num3].X + p[index].X) * num5;
			num2 += (p[num3].Y + p[index].Y) * num5;
		}
	}
	area *= 6.0f;
	num5 = 1.0f / area;
	num *= num5;
	num2 *= num5;
	return vec2(num, num2);
}

// Vertices.GetMomentOfInertia (Vertices.cs:645)
float fs_vertices_get_moment_of_inertia(const fs_vertices *src)
{
	fs_vertices *v = fs_vertices_copy(src);
	fs_vertices_force_counter_clock_wise_order(v);
	Vector2 vector = fs_vertices_get_centroid(v);
	vector = vec2_mul(vector, -1.0f);
	fs_vertices_translate(v, vector);
	if (v->count == 0) {
		fs_vertices_free(v);
		cs_throw("ArgumentException: Can't calculate MOI on zero vertices");
		return 0.0f;
	}
	if (v->count == 1) {
		fs_vertices_free(v);
		return 0.0f;
	}
	float num = 0.0f;
	float num2 = 0.0f;
	Vector2 value = v->items[v->count - 1];
	for (int num3 = 0; num3 < v->count; num3++) {
		Vector2 value2 = v->items[num3];
		float num4 = vec2_dot(value2, value2);
		float num5 = vec2_dot(value2, value);
		float num6 = vec2_dot(value, value);
		float ret = fs_calculator_cross(value, value2);
		ret = cs_absf(ret);
		num2 += ret;
		num += (num4 + num5 + num6) * ret;
		value = value2;
	}
	fs_vertices_free(v);
	return num / (num2 * 6.0f);
}

// Vertices.Translate (Vertices.cs:712)
void fs_vertices_translate(fs_vertices *v, Vector2 vector)
{
	for (int i = 0; i < v->count; i++) v->items[i] = vec2_add(v->items[i], vector);
}

// Vertices.CreateRectangle (Vertices.cs:781): 16 vertices, 4 per side.
fs_vertices *fs_vertices_create_rectangle(float width, float height)
{
	fs_vertices *v = fs_vertices_new();
	fs_vertices_add(v, vec2((0.0f - width) * 0.5f, (0.0f - height) * 0.5f));
	fs_vertices_add(v, vec2((0.0f - width) * 0.5f, (0.0f - height) * 0.25f));
	fs_vertices_add(v, vec2((0.0f - width) * 0.5f, 0.0f));
	fs_vertices_add(v, vec2((0.0f - width) * 0.5f, height * 0.25f));
	fs_vertices_add(v, vec2((0.0f - width) * 0.5f, height * 0.5f));
	fs_vertices_add(v, vec2((0.0f - width) * 0.25f, height * 0.5f));
	fs_vertices_add(v, vec2(0.0f, height * 0.5f));
	fs_vertices_add(v, vec2(width * 0.25f, height * 0.5f));
	fs_vertices_add(v, vec2(width * 0.5f, height * 0.5f));
	fs_vertices_add(v, vec2(width * 0.5f, height * 0.25f));
	fs_vertices_add(v, vec2(width * 0.5f, 0.0f));
	fs_vertices_add(v, vec2(width * 0.5f, (0.0f - height) * 0.25f));
	fs_vertices_add(v, vec2(width * 0.5f, (0.0f - height) * 0.5f));
	fs_vertices_add(v, vec2(width * 0.25f, (0.0f - height) * 0.5f));
	fs_vertices_add(v, vec2(0.0f, (0.0f - height) * 0.5f));
	fs_vertices_add(v, vec2((0.0f - width) * 0.25f, (0.0f - height) * 0.5f));
	return v;
}

// Vertices.CreateSimpleRectangle (Vertices.cs:819); only the SAT branch uses it (dead).
fs_vertices *fs_vertices_create_simple_rectangle(float width, float height)
{
	fs_vertices *v = fs_vertices_new();
	fs_vertices_add(v, vec2((0.0f - width) * 0.5f, (0.0f - height) * 0.5f));
	fs_vertices_add(v, vec2((0.0f - width) * 0.5f, height * 0.5f));
	fs_vertices_add(v, vec2(width * 0.5f, height * 0.5f));
	fs_vertices_add(v, vec2(width * 0.5f, (0.0f - height) * 0.5f));
	return v;
}
