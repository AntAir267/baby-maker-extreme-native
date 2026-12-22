/*
 * antavatar: the stand-in figure and posing.
 *
 * The stand-in is a plain mannequin built in code from tapered prisms and a sphere, each part
 * rigid to one bone: shirt, trousers, shoes and neutral skin, sized from the description's
 * height and body type. Nothing comes from Microsoft's avatar models.
 */
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "antavatar_internal.h"

enum { kSides = 10, kSphereRings = 7, kSphereSegments = 12 };

static const float kSkin[4] = {0.86f, 0.78f, 0.70f, 1.0f};
static const float kShirt[4] = {0.30f, 0.52f, 0.78f, 1.0f};
static const float kTrousers[4] = {0.22f, 0.27f, 0.36f, 1.0f};
static const float kShoes[4] = {0.16f, 0.14f, 0.13f, 1.0f};
static const float kHair[4] = {0.30f, 0.22f, 0.16f, 1.0f};

static int reserve(ab_avatar* a, int more) {
  if (a->mesh_count + more <= a->mesh_capacity) return 1;
  int cap = a->mesh_capacity ? a->mesh_capacity : 1024;
  while (cap < a->mesh_count + more) cap *= 2;
  float(*p)[3] = realloc(a->mesh_pos, sizeof(float[3]) * (size_t)cap);
  if (!p) return 0;
  a->mesh_pos = p;
  float(*n)[3] = realloc(a->mesh_nrm, sizeof(float[3]) * (size_t)cap);
  if (!n) return 0;
  a->mesh_nrm = n;
  a->mesh_capacity = cap;
  return 1;
}

static void emit(ab_avatar* a, const float p[3], const float n[3]) {
  memcpy(a->mesh_pos[a->mesh_count], p, sizeof(float[3]));
  memcpy(a->mesh_nrm[a->mesh_count], n, sizeof(float[3]));
  ++a->mesh_count;
}

static int begin_part(ab_avatar* a, int bone, const float color[4]) {
  ab_part* parts = realloc(a->parts, sizeof(ab_part) * (size_t)(a->part_count + 1));
  if (!parts) return 0;
  a->parts = parts;
  ab_part* part = &a->parts[a->part_count++];
  part->bone = bone;
  memcpy(part->color, color, sizeof(float[4]));
  part->first_vertex = a->mesh_count;
  part->vertex_count = 0;
  return 1;
}

static void end_part(ab_avatar* a) {
  ab_part* part = &a->parts[a->part_count - 1];
  part->vertex_count = a->mesh_count - part->first_vertex;
}

static void normalize(float v[3]) {
  float l = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
  if (l > 1e-8f) {
    v[0] /= l;
    v[1] /= l;
    v[2] /= l;
  }
}

static void cross(const float a[3], const float b[3], float out[3]) {
  out[0] = a[1] * b[2] - a[2] * b[1];
  out[1] = a[2] * b[0] - a[0] * b[2];
  out[2] = a[0] * b[1] - a[1] * b[0];
}

/* A capped, tapered prism from `from` to `to` (bone space), radius r0 to r1. */
static int add_segment(ab_avatar* a, int bone, const float color[4], const float from[3],
                       const float to[3], float r0, float r1) {
  float axis[3] = {to[0] - from[0], to[1] - from[1], to[2] - from[2]};
  float len = sqrtf(axis[0] * axis[0] + axis[1] * axis[1] + axis[2] * axis[2]);
  if (len < 1e-5f) return 1;
  normalize(axis);
  float helper[3] = {0.0f, 0.0f, 1.0f};
  if (fabsf(axis[2]) > 0.9f) helper[0] = 1.0f, helper[2] = 0.0f;
  float u[3], v[3];
  cross(axis, helper, u);
  normalize(u);
  cross(axis, u, v);
  if (!begin_part(a, bone, color) || !reserve(a, kSides * 12)) return 0;
  /* Caps bulge out by the radius, for a rounded look. */
  const float tip0[3] = {from[0] - axis[0] * r0 * 0.6f, from[1] - axis[1] * r0 * 0.6f,
                         from[2] - axis[2] * r0 * 0.6f};
  const float tip1[3] = {to[0] + axis[0] * r1 * 0.6f, to[1] + axis[1] * r1 * 0.6f,
                         to[2] + axis[2] * r1 * 0.6f};
  const float back[3] = {-axis[0], -axis[1], -axis[2]};
  for (int i = 0; i < kSides; ++i) {
    float ang0 = 6.2831853f * (float)i / kSides, ang1 = 6.2831853f * (float)(i + 1) / kSides;
    float d0[3], d1[3];
    for (int k = 0; k < 3; ++k) {
      d0[k] = cosf(ang0) * u[k] + sinf(ang0) * v[k];
      d1[k] = cosf(ang1) * u[k] + sinf(ang1) * v[k];
    }
    float a0[3], a1[3], b0[3], b1[3];
    for (int k = 0; k < 3; ++k) {
      a0[k] = from[k] + d0[k] * r0;
      a1[k] = from[k] + d1[k] * r0;
      b0[k] = to[k] + d0[k] * r1;
      b1[k] = to[k] + d1[k] * r1;
    }
    emit(a, a0, d0); emit(a, b0, d0); emit(a, b1, d1);
    emit(a, a0, d0); emit(a, b1, d1); emit(a, a1, d1);
    emit(a, tip0, back); emit(a, a1, d1); emit(a, a0, d0);
    emit(a, tip1, axis); emit(a, b0, d0); emit(a, b1, d1);
  }
  end_part(a);
  return 1;
}

/* A sphere centred at c (bone space), squashed by sy in Y. */
static int add_sphere(ab_avatar* a, int bone, const float color[4], const float c[3], float r,
                      float sy) {
  if (!begin_part(a, bone, color) || !reserve(a, kSphereRings * kSphereSegments * 6)) return 0;
  for (int i = 0; i < kSphereRings; ++i) {
    float t0 = 3.14159265f * (float)i / kSphereRings, t1 = 3.14159265f * (float)(i + 1) / kSphereRings;
    for (int j = 0; j < kSphereSegments; ++j) {
      float p0 = 6.2831853f * (float)j / kSphereSegments;
      float p1 = 6.2831853f * (float)(j + 1) / kSphereSegments;
      float n[4][3] = {{sinf(t0) * cosf(p0), cosf(t0), sinf(t0) * sinf(p0)},
                       {sinf(t1) * cosf(p0), cosf(t1), sinf(t1) * sinf(p0)},
                       {sinf(t1) * cosf(p1), cosf(t1), sinf(t1) * sinf(p1)},
                       {sinf(t0) * cosf(p1), cosf(t0), sinf(t0) * sinf(p1)}};
      float p[4][3];
      for (int q = 0; q < 4; ++q) {
        p[q][0] = c[0] + n[q][0] * r;
        p[q][1] = c[1] + n[q][1] * r * sy;
        p[q][2] = c[2] + n[q][2] * r;
      }
      emit(a, p[0], n[0]); emit(a, p[1], n[1]); emit(a, p[2], n[2]);
      emit(a, p[0], n[0]); emit(a, p[2], n[2]); emit(a, p[3], n[3]);
    }
  }
  end_part(a);
  return 1;
}

/* The offset of a child in its parent's bind space. */
static void child_offset(const ab_avatar* a, int child, float out[3]) {
  out[0] = a->bind_local[child][12];
  out[1] = a->bind_local[child][13];
  out[2] = a->bind_local[child][14];
}

static int segment_to(ab_avatar* a, int bone, int child, const float color[4], float r0, float r1) {
  static const float origin[3] = {0.0f, 0.0f, 0.0f};
  float to[3];
  child_offset(a, child, to);
  return add_segment(a, bone, color, origin, to, r0, r1);
}

static int build_standin(ab_avatar* a) {
  const float s = (a->desc.height > 0.0f ? a->desc.height : 1.75f) / 1.75f;
  const int female = a->desc.body_type == AB_BODY_FEMALE;
  const float w = female ? 0.9f : 1.0f; /* torso width */
  int ok = 1;
  /* Torso and pelvis: the root is the pelvis; the collars and neck hang off BackUpper. */
  ok &= segment_to(a, AB_ROOT, AB_BACK_LOWER, kTrousers, 0.125f * s * w, 0.125f * s * w);
  ok &= segment_to(a, AB_BACK_LOWER, AB_BACK_UPPER, kShirt, 0.125f * s * w, 0.135f * s * w);
  ok &= segment_to(a, AB_BACK_UPPER, AB_NECK, kShirt, 0.14f * s * w, 0.06f * s);
  ok &= segment_to(a, AB_NECK, AB_HEAD, kSkin, 0.045f * s, 0.045f * s);
  ok &= segment_to(a, AB_ROOT, AB_HIP_LEFT, kTrousers, 0.08f * s, 0.075f * s);
  ok &= segment_to(a, AB_ROOT, AB_HIP_RIGHT, kTrousers, 0.08f * s, 0.075f * s);
  /* Legs and feet. */
  ok &= segment_to(a, AB_HIP_LEFT, AB_KNEE_LEFT, kTrousers, 0.072f * s, 0.055f * s);
  ok &= segment_to(a, AB_HIP_RIGHT, AB_KNEE_RIGHT, kTrousers, 0.072f * s, 0.055f * s);
  ok &= segment_to(a, AB_KNEE_LEFT, AB_ANKLE_LEFT, kTrousers, 0.055f * s, 0.042f * s);
  ok &= segment_to(a, AB_KNEE_RIGHT, AB_ANKLE_RIGHT, kTrousers, 0.055f * s, 0.042f * s);
  ok &= segment_to(a, AB_ANKLE_LEFT, AB_TOE_LEFT, kShoes, 0.045f * s, 0.04f * s);
  ok &= segment_to(a, AB_ANKLE_RIGHT, AB_TOE_RIGHT, kShoes, 0.045f * s, 0.04f * s);
  /* Arms and hands. */
  ok &= segment_to(a, AB_BACK_UPPER, AB_COLLAR_LEFT, kShirt, 0.07f * s, 0.06f * s);
  ok &= segment_to(a, AB_BACK_UPPER, AB_COLLAR_RIGHT, kShirt, 0.07f * s, 0.06f * s);
  ok &= segment_to(a, AB_COLLAR_LEFT, AB_SHOULDER_LEFT, kShirt, 0.06f * s, 0.055f * s);
  ok &= segment_to(a, AB_COLLAR_RIGHT, AB_SHOULDER_RIGHT, kShirt, 0.06f * s, 0.055f * s);
  ok &= segment_to(a, AB_SHOULDER_LEFT, AB_ELBOW_LEFT, kShirt, 0.05f * s, 0.043f * s);
  ok &= segment_to(a, AB_SHOULDER_RIGHT, AB_ELBOW_RIGHT, kShirt, 0.05f * s, 0.043f * s);
  ok &= segment_to(a, AB_ELBOW_LEFT, AB_WRIST_LEFT, kSkin, 0.04f * s, 0.033f * s);
  ok &= segment_to(a, AB_ELBOW_RIGHT, AB_WRIST_RIGHT, kSkin, 0.04f * s, 0.033f * s);
  ok &= segment_to(a, AB_WRIST_LEFT, 38, kSkin, 0.04f * s, 0.035f * s);  /* hand, to the middle finger */
  ok &= segment_to(a, AB_WRIST_RIGHT, 45, kSkin, 0.04f * s, 0.035f * s);
  /* Head (avatars have large heads) and hair cap. */
  const float head_c[3] = {0.0f, 0.11f * s, 0.0f};
  const float hair_c[3] = {0.0f, 0.135f * s, -0.012f * s};
  ok &= add_sphere(a, AB_HEAD, kSkin, head_c, 0.115f * s, 1.08f);
  ok &= add_sphere(a, AB_HEAD, kHair, hair_c, 0.112f * s, 0.95f);
  return ok;
}

ab_avatar* ab_avatar_create_standin(const ab_avatar_desc* desc) {
  ab_avatar* a = calloc(1, sizeof(*a));
  if (!a) return NULL;
  if (desc) a->desc = *desc;
  if (a->desc.height <= 0.0f) a->desc.height = 1.75f;
  ab_skeleton_bind(a->desc.height, a->desc.body_type, a->bind_local);
  /* Default light [guess: XNA's AvatarRenderer defaults aren't documented; a soft key light from
   * the upper front left plus ambient]. Games can set their own. */
  const float amb[3] = {0.45f, 0.45f, 0.45f}, dir[3] = {-0.4f, -0.6f, -0.7f},
              col[3] = {0.65f, 0.65f, 0.62f};
  ab_avatar_set_light(a, amb, dir, col);
  for (int i = 0; i < AB_BONE_COUNT; ++i) ab_mat_identity(a->absolute[i]);
  if (!build_standin(a)) {
    ab_avatar_destroy(a);
    return NULL;
  }
  return a;
}

void ab_avatar_destroy(ab_avatar* a) {
  if (!a) return;
  ab_avatar_free_import(a);
  free(a->parts);
  free(a->mesh_pos);
  free(a->mesh_nrm);
  free(a);
}

float ab_avatar_height(const ab_avatar* a) {
  if (!a) return 0.0f;
  return a->imported ? a->height : a->desc.height;
}

void ab_avatar_bind_local(const ab_avatar* a, int bone, float out[16]) {
  if (bone < 0 || bone >= AB_BONE_COUNT) {
    ab_mat_identity(out);
    return;
  }
  memcpy(out, a->bind_local[bone], sizeof(float) * 16);
}

void ab_avatar_set_light(ab_avatar* a, const float ambient[3], const float direction[3],
                         const float color[3]) {
  memcpy(a->ambient, ambient, sizeof(float[3]));
  memcpy(a->light_dir, direction, sizeof(float[3]));
  normalize(a->light_dir);
  memcpy(a->light_color, color, sizeof(float[3]));
}

void ab_avatar_bone_absolute(const ab_avatar* a, int bone, float out[16]) {
  if (bone < 0 || bone >= AB_BONE_COUNT) {
    ab_mat_identity(out);
    return;
  }
  memcpy(out, a->absolute[bone], sizeof(float) * 16);
}

size_t ab_avatar_draw(ab_avatar* a, const float* bones, const float world[16],
                      const float view[16], const float projection[16], ab_vertex* out,
                      size_t max_vertices) {
  /* absolute[i] = local[i] * bind[i] * absolute[parent]: the game's transform turns the bone
   * about its own joint, then the bind offset places the joint in the parent (row vectors).
   * Parents always come before children (the indices are sorted by depth). */
  for (int i = 0; i < AB_BONE_COUNT; ++i) {
    float local_bind[16];
    if (bones) {
      ab_mat_mul(local_bind, bones + (size_t)i * 16, a->bind_local[i]);
    } else {
      memcpy(local_bind, a->bind_local[i], sizeof(local_bind));
    }
    const int parent = ab_bone_parent(i);
    if (parent < 0) {
      memcpy(a->absolute[i], local_bind, sizeof(local_bind));
    } else {
      ab_mat_mul(a->absolute[i], local_bind, a->absolute[parent]);
    }
  }
  float view_proj[16];
  if (view && projection) ab_mat_mul(view_proj, view, projection);
  if (a->imported) return ab_avatar_draw_imported(a, world, view_proj, out, max_vertices);
  size_t needed = (size_t)a->mesh_count;
  if (!out || max_vertices < needed) return needed;
  for (int p = 0; p < a->part_count; ++p) {
    const ab_part* part = &a->parts[p];
    float to_world[16], to_clip[16];
    ab_mat_mul(to_world, a->absolute[part->bone], world);
    ab_mat_mul(to_clip, to_world, view_proj);
    for (int v = 0; v < part->vertex_count; ++v) {
      const int index = part->first_vertex + v;
      ab_vertex* o = &out[index];
      float clip[4];
      ab_mat_point(to_clip, a->mesh_pos[index], clip);
      o->x = clip[0];
      o->y = clip[1];
      o->z = clip[2];
      o->w = clip[3];
      float n[3];
      ab_mat_vector(to_world, a->mesh_nrm[index], n);
      normalize(n);
      float diffuse = -(n[0] * a->light_dir[0] + n[1] * a->light_dir[1] + n[2] * a->light_dir[2]);
      if (diffuse < 0.0f) diffuse = 0.0f;
      o->r = part->color[0] * (a->ambient[0] + diffuse * a->light_color[0]);
      o->g = part->color[1] * (a->ambient[1] + diffuse * a->light_color[1]);
      o->b = part->color[2] * (a->ambient[2] + diffuse * a->light_color[2]);
      o->a = part->color[3];
      if (o->r > 1.0f) o->r = 1.0f;
      if (o->g > 1.0f) o->g = 1.0f;
      if (o->b > 1.0f) o->b = 1.0f;
      o->u = o->v = 0.0f;
      o->texture = -1;
    }
  }
  return needed;
}
