/* antavatar internals: small matrix helpers (XNA layout: row vectors, translation in 12..14). */
#ifndef ANTAVATAR_INTERNAL_H
#define ANTAVATAR_INTERNAL_H

#include <string.h>

#include "antavatar.h"

static inline void ab_mat_identity(float m[16]) {
  memset(m, 0, sizeof(float) * 16);
  m[0] = m[5] = m[10] = m[15] = 1.0f;
}

static inline void ab_mat_translation(float m[16], float x, float y, float z) {
  ab_mat_identity(m);
  m[12] = x;
  m[13] = y;
  m[14] = z;
}

/* out = a * b (row vectors: v * a * b applies a first). out may not alias a or b. */
static inline void ab_mat_mul(float out[16], const float a[16], const float b[16]) {
  for (int r = 0; r < 4; ++r) {
    for (int c = 0; c < 4; ++c) {
      out[r * 4 + c] = a[r * 4 + 0] * b[0 * 4 + c] + a[r * 4 + 1] * b[1 * 4 + c] +
                       a[r * 4 + 2] * b[2 * 4 + c] + a[r * 4 + 3] * b[3 * 4 + c];
    }
  }
}

/* (x, y, z, 1) * m */
static inline void ab_mat_point(const float m[16], const float p[3], float out[4]) {
  for (int c = 0; c < 4; ++c) {
    out[c] = p[0] * m[0 * 4 + c] + p[1] * m[1 * 4 + c] + p[2] * m[2 * 4 + c] + m[3 * 4 + c];
  }
}

/* (x, y, z, 0) * m */
static inline void ab_mat_vector(const float m[16], const float v[3], float out[3]) {
  for (int c = 0; c < 3; ++c) {
    out[c] = v[0] * m[0 * 4 + c] + v[1] * m[1 * 4 + c] + v[2] * m[2 * 4 + c];
  }
}

void ab_skeleton_bind(float height, ab_body_type body, float bind_local[AB_BONE_COUNT][16]);

/* A stand-in part: a triangle mesh in one bone's space. */
typedef struct {
  int bone;
  float color[4];
  int first_vertex; /* into ab_avatar.mesh_pos / mesh_nrm */
  int vertex_count; /* multiple of 3 */
} ab_part;

struct ab_avatar {
  ab_avatar_desc desc;
  float bind_local[AB_BONE_COUNT][16];
  float absolute[AB_BONE_COUNT][16];
  float ambient[3], light_dir[3], light_color[3];
  ab_part* parts;
  int part_count;
  float (*mesh_pos)[3];
  float (*mesh_nrm)[3];
  int mesh_count;
  int mesh_capacity;
  /* An imported (.glb) avatar: skinned triangles, already expanded from the index lists. */
  int imported;
  float height;
  float inverse_bind[AB_BONE_COUNT][16];
  struct ab_skinned* skinned;
  int skinned_count;
  struct ab_texture* textures;
  int texture_count;
};

typedef struct ab_skinned {
  float pos[3], nrm[3], uv[2], color[4];
  uint8_t joints[4];
  float weights[4];
  int32_t texture;
} ab_skinned;

typedef struct ab_texture {
  int width, height;
  uint8_t* rgba;
} ab_texture;

/* glb.c */
void ab_avatar_free_import(ab_avatar* a);
size_t ab_avatar_draw_imported(ab_avatar* a, const float world[16], const float view_proj[16],
                               ab_vertex* out, size_t max_vertices);

#endif
