/*
 * antavatar: the player's own avatar from a .glb (glTF 2.0 binary), as 360sona exports it with
 * "Numbered" bones: one skin of 71 joints in AvatarBone order, skinned meshes with POSITION,
 * NORMAL, TEXCOORD_0, COLOR_0, JOINTS_0, WEIGHTS_0 and baseColor PNG textures [verified: a
 * 360sona export, 2026-11-18]. The file is the player's own; it is read from their folder and
 * nothing of it is kept in any repository.
 *
 * glTF matrices are column-major for column vectors; read as 16 floats in order they are the
 * same matrix in our row-vector layout (translation in 12..14).
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "antavatar_internal.h"
#include "json.h"

#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#include "stb_image.h"

typedef struct {
  const uint8_t* bin;
  size_t bin_size;
  const js_value* json;
} glb;

/* Reads element `index`, component `c` of an accessor as a float (normalized ints scaled). */
typedef struct {
  const uint8_t* base;
  size_t stride;
  int component_type;
  int components;
  int normalized;
  size_t count;
} accessor;

static int type_components(const char* t) {
  if (!strcmp(t, "SCALAR")) return 1;
  if (!strcmp(t, "VEC2")) return 2;
  if (!strcmp(t, "VEC3")) return 3;
  if (!strcmp(t, "VEC4")) return 4;
  if (!strcmp(t, "MAT4")) return 16;
  return 0;
}

static int component_size(int type) {
  switch (type) {
    case 5120: case 5121: return 1;
    case 5122: case 5123: return 2;
    case 5125: case 5126: return 4;
  }
  return 0;
}

static int get_accessor(const glb* g, int index, accessor* out) {
  const js_value* acc = js_at(js_get(g->json, "accessors"), (size_t)index);
  if (!acc) return 0;
  const js_value* bv = js_at(js_get(g->json, "bufferViews"), (size_t)js_num(js_get(acc, "bufferView"), -1));
  if (!bv) return 0;
  out->component_type = (int)js_num(js_get(acc, "componentType"), 0);
  out->components = type_components(js_str(js_get(acc, "type"), ""));
  out->normalized = (int)js_num(js_get(acc, "normalized"), 0);
  out->count = (size_t)js_num(js_get(acc, "count"), 0);
  const size_t elem = (size_t)component_size(out->component_type) * (size_t)out->components;
  out->stride = (size_t)js_num(js_get(bv, "byteStride"), 0);
  if (!out->stride) out->stride = elem;
  const size_t offset = (size_t)js_num(js_get(bv, "byteOffset"), 0) +
                        (size_t)js_num(js_get(acc, "byteOffset"), 0);
  if (!elem || !out->count || offset + out->stride * (out->count - 1) + elem > g->bin_size) return 0;
  out->base = g->bin + offset;
  return 1;
}

static float acc_float(const accessor* a, size_t i, int c) {
  const uint8_t* p = a->base + a->stride * i + (size_t)component_size(a->component_type) * (size_t)c;
  switch (a->component_type) {
    case 5126: { float f; memcpy(&f, p, 4); return f; }
    case 5121: return a->normalized ? *p / 255.0f : (float)*p;
    case 5120: return a->normalized ? fmaxf(*(const int8_t*)p / 127.0f, -1.0f) : (float)*(const int8_t*)p;
    case 5123: { uint16_t v; memcpy(&v, p, 2); return a->normalized ? v / 65535.0f : (float)v; }
    case 5122: { int16_t v; memcpy(&v, p, 2); return a->normalized ? fmaxf(v / 32767.0f, -1.0f) : (float)v; }
    case 5125: { uint32_t v; memcpy(&v, p, 4); return (float)v; }
  }
  return 0.0f;
}

static uint32_t acc_uint(const accessor* a, size_t i, int c) {
  const uint8_t* p = a->base + a->stride * i + (size_t)component_size(a->component_type) * (size_t)c;
  switch (a->component_type) {
    case 5121: return *p;
    case 5123: { uint16_t v; memcpy(&v, p, 2); return v; }
    case 5125: { uint32_t v; memcpy(&v, p, 4); return v; }
  }
  return 0;
}

/* A node's local transform from TRS or matrix, in row-vector layout (S, then R, then T). */
static void node_local(const js_value* node, float out[16]) {
  const js_value* m = js_get(node, "matrix");
  if (m && m->count == 16) {
    for (int i = 0; i < 16; ++i) out[i] = (float)js_num(js_at(m, (size_t)i), 0);
    return;
  }
  float t[3] = {0, 0, 0}, s[3] = {1, 1, 1}, q[4] = {0, 0, 0, 1};
  const js_value* tv = js_get(node, "translation");
  const js_value* sv = js_get(node, "scale");
  const js_value* rv = js_get(node, "rotation");
  for (int i = 0; i < 3; ++i) {
    t[i] = (float)js_num(js_at(tv, (size_t)i), 0);
    s[i] = (float)js_num(js_at(sv, (size_t)i), 1);
  }
  for (int i = 0; i < 4; ++i) q[i] = (float)js_num(js_at(rv, (size_t)i), i == 3 ? 1 : 0);
  const float x = q[0], y = q[1], z = q[2], w = q[3];
  /* Rotation as row vectors: rows are the images of the basis vectors. */
  float r[9] = {1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w),
                2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 2 * (y * z + x * w),
                2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y)};
  ab_mat_identity(out);
  for (int row = 0; row < 3; ++row)
    for (int col = 0; col < 3; ++col) out[row * 4 + col] = r[row * 3 + col] * s[row];
  out[12] = t[0];
  out[13] = t[1];
  out[14] = t[2];
}

static int load_textures(ab_avatar* a, const glb* g) {
  const js_value* images = js_get(g->json, "images");
  const js_value* textures = js_get(g->json, "textures");
  if (!textures) return 1;
  a->textures = calloc(textures->count ? textures->count : 1, sizeof(ab_texture));
  if (!a->textures) return 0;
  a->texture_count = (int)textures->count;
  for (size_t i = 0; i < textures->count; ++i) {
    const js_value* img = js_at(images, (size_t)js_num(js_get(js_at(textures, i), "source"), -1));
    const js_value* bv = js_at(js_get(g->json, "bufferViews"), (size_t)js_num(js_get(img, "bufferView"), -1));
    if (!bv) continue;  /* external images are not supported: the texture stays empty */
    const size_t off = (size_t)js_num(js_get(bv, "byteOffset"), 0);
    const size_t len = (size_t)js_num(js_get(bv, "byteLength"), 0);
    if (off + len > g->bin_size) continue;
    int w = 0, h = 0, ch = 0;
    stbi_uc* rgba = stbi_load_from_memory(g->bin + off, (int)len, &w, &h, &ch, 4);
    if (!rgba) continue;
    a->textures[i].width = w;
    a->textures[i].height = h;
    a->textures[i].rgba = malloc((size_t)w * h * 4);
    if (a->textures[i].rgba) memcpy(a->textures[i].rgba, rgba, (size_t)w * h * 4);
    stbi_image_free(rgba);
  }
  return 1;
}

static int add_primitive(ab_avatar* a, const glb* g, const js_value* prim) {
  const js_value* attrs = js_get(prim, "attributes");
  accessor pos, nrm, uv, col, jnt, wgt, idx;
  const int has_pos = get_accessor(g, (int)js_num(js_get(attrs, "POSITION"), -1), &pos);
  const int has_nrm = get_accessor(g, (int)js_num(js_get(attrs, "NORMAL"), -1), &nrm);
  const int has_uv = get_accessor(g, (int)js_num(js_get(attrs, "TEXCOORD_0"), -1), &uv);
  const int has_col = get_accessor(g, (int)js_num(js_get(attrs, "COLOR_0"), -1), &col);
  const int has_jnt = get_accessor(g, (int)js_num(js_get(attrs, "JOINTS_0"), -1), &jnt);
  const int has_wgt = get_accessor(g, (int)js_num(js_get(attrs, "WEIGHTS_0"), -1), &wgt);
  const int has_idx = get_accessor(g, (int)js_num(js_get(prim, "indices"), -1), &idx);
  if (!has_pos || !has_jnt || !has_wgt || (int)js_num(js_get(prim, "mode"), 4) != 4) return 1;
  /* Material: base colour factor and texture. */
  float factor[4] = {1, 1, 1, 1};
  int32_t texture = -1;
  const js_value* mat = js_at(js_get(g->json, "materials"), (size_t)js_num(js_get(prim, "material"), -1));
  const js_value* pbr = js_get(mat, "pbrMetallicRoughness");
  const js_value* bcf = js_get(pbr, "baseColorFactor");
  for (int i = 0; i < 4; ++i) factor[i] = (float)js_num(js_at(bcf, (size_t)i), 1);
  const js_value* bct = js_get(pbr, "baseColorTexture");
  if (bct) texture = (int32_t)js_num(js_get(bct, "index"), -1);

  const size_t count = has_idx ? idx.count : pos.count;
  ab_skinned* grown = realloc(a->skinned, sizeof(ab_skinned) * (size_t)(a->skinned_count + (int)count));
  if (!grown) return 0;
  a->skinned = grown;
  for (size_t k = 0; k < count; ++k) {
    const size_t v = has_idx ? acc_uint(&idx, k, 0) : k;
    if (v >= pos.count) return 0;
    ab_skinned* s = &a->skinned[a->skinned_count++];
    for (int c = 0; c < 3; ++c) {
      s->pos[c] = acc_float(&pos, v, c);
      s->nrm[c] = has_nrm ? acc_float(&nrm, v, c) : (c == 1 ? 1.0f : 0.0f);
    }
    s->uv[0] = has_uv ? acc_float(&uv, v, 0) : 0.0f;
    s->uv[1] = has_uv ? acc_float(&uv, v, 1) : 0.0f;
    for (int c = 0; c < 4; ++c) {
      float vc = has_col && c < col.components ? acc_float(&col, v, c) : 1.0f;
      s->color[c] = vc * factor[c];
      const uint32_t j = acc_uint(&jnt, v, c);
      s->joints[c] = (uint8_t)(j < AB_BONE_COUNT ? j : 0);
      s->weights[c] = acc_float(&wgt, v, c);
    }
    s->texture = texture;
  }
  return 1;
}

static const char* load(ab_avatar* a, const uint8_t* data, size_t size) {
  if (size < 28 || memcmp(data, "glTF", 4)) return "not a .glb file";
  uint32_t json_len, json_type;
  memcpy(&json_len, data + 12, 4);
  memcpy(&json_type, data + 16, 4);
  if (json_type != 0x4E4F534Au || 20 + (size_t)json_len > size) return "no JSON chunk";
  glb g = {0};
  size_t bin_at = 20 + json_len;
  if (bin_at + 8 <= size) {
    uint32_t bin_len;
    memcpy(&bin_len, data + bin_at, 4);
    if (bin_at + 8 + bin_len <= size) {
      g.bin = data + bin_at + 8;
      g.bin_size = bin_len;
    }
  }
  js_value* json = js_parse((const char*)data + 20, json_len);
  if (!json) return "unreadable JSON";
  g.json = json;
  const char* err = NULL;
  const js_value* skin = js_at(js_get(json, "skins"), 0);
  const js_value* joints = js_get(skin, "joints");
  const js_value* nodes = js_get(json, "nodes");
  accessor ibm;
  if (!joints || joints->count != AB_BONE_COUNT) {
    err = "not a 360 avatar: the skin needs 71 joints";
  } else if (!get_accessor(&g, (int)js_num(js_get(skin, "inverseBindMatrices"), -1), &ibm) ||
             ibm.components != 16 || ibm.count != AB_BONE_COUNT) {
    err = "no inverse bind matrices";
  } else {
    /* Joint order: by joint_NN names when present, else the skin's order is AvatarBone order. */
    int node_of_bone[AB_BONE_COUNT];
    for (int b = 0; b < AB_BONE_COUNT; ++b) node_of_bone[b] = -1;
    int slot_of_bone[AB_BONE_COUNT];
    for (size_t i = 0; i < joints->count; ++i) {
      const int node = (int)js_num(js_at(joints, i), -1);
      const char* name = js_str(js_get(js_at(nodes, (size_t)node), "name"), "");
      int bone = (int)i;
      if (!strncmp(name, "joint_", 6)) bone = atoi(name + 6);
      if (bone < 0 || bone >= AB_BONE_COUNT || node_of_bone[bone] >= 0) {
        err = "joint names don't match the 71 avatar bones";
        break;
      }
      node_of_bone[bone] = node;
      slot_of_bone[bone] = (int)i;
    }
    if (!err) {
      /* Each node's parent, to check the wiring matches the 360 skeleton. */
      int parent_of_node[1024];
      const size_t node_count = nodes ? nodes->count : 0;
      for (size_t n = 0; n < node_count && n < 1024; ++n) parent_of_node[n] = -1;
      for (size_t n = 0; n < node_count && n < 1024; ++n) {
        const js_value* children = js_get(js_at(nodes, n), "children");
        for (size_t c = 0; children && c < children->count; ++c) {
          const int child = (int)js_num(js_at(children, c), -1);
          if (child >= 0 && child < 1024) parent_of_node[child] = (int)n;
        }
      }
      for (int b = 0; b < AB_BONE_COUNT && !err; ++b) {
        const int node = node_of_bone[b];
        node_local(js_at(nodes, (size_t)node), a->bind_local[b]);
        const int want = ab_bone_parent(b);
        const int have_node = node < 1024 ? parent_of_node[node] : -1;
        if (want >= 0 && have_node != node_of_bone[want]) err = "the skeleton's wiring isn't the 360 avatar's";
        for (int k = 0; k < 16; ++k) a->inverse_bind[b][k] = acc_float(&ibm, (size_t)slot_of_bone[b], k);
      }
      /* The root's own parents (the scene node above joint_00) carry no transform in 360sona's
       * export; any they have is folded into the root here. */
      if (!err && node_of_bone[0] < 1024) {
        for (int p = parent_of_node[node_of_bone[0]]; p >= 0; p = p < 1024 ? parent_of_node[p] : -1) {
          float up[16], t[16];
          node_local(js_at(nodes, (size_t)p), up);
          ab_mat_mul(t, a->bind_local[0], up);
          memcpy(a->bind_local[0], t, sizeof(t));
        }
      }
    }
  }
  if (!err) {
    const js_value* meshes = js_get(json, "meshes");
    for (size_t n = 0; nodes && n < nodes->count && !err; ++n) {
      const js_value* node = js_at(nodes, n);
      if (!js_get(node, "mesh") || !js_get(node, "skin")) continue;
      const js_value* prims = js_get(js_at(meshes, (size_t)js_num(js_get(node, "mesh"), -1)), "primitives");
      for (size_t p = 0; prims && p < prims->count; ++p)
        if (!add_primitive(a, &g, js_at(prims, p))) err = "bad mesh data";
    }
    if (!err && a->skinned_count == 0) err = "no skinned meshes";
    if (!err && !load_textures(a, &g)) err = "out of memory";
  }
  if (!err) {
    float lo = 1e9f, hi = -1e9f;
    for (int i = 0; i < a->skinned_count; ++i) {
      lo = fminf(lo, a->skinned[i].pos[1]);
      hi = fmaxf(hi, a->skinned[i].pos[1]);
    }
    a->height = hi - lo;
  }
  js_free(json);
  return err;
}

ab_avatar* ab_avatar_create_from_glb(const char* path, const ab_avatar_desc* desc,
                                     const char** error) {
  const char* err = NULL;
  ab_avatar* a = NULL;
  uint8_t* data = NULL;
  FILE* f = fopen(path, "rb");
  if (!f) {
    err = "can't open the file";
  } else {
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    data = size > 0 ? malloc((size_t)size) : NULL;
    if (!data || fread(data, 1, (size_t)size, f) != (size_t)size) err = "can't read the file";
    fclose(f);
    if (!err) {
      a = calloc(1, sizeof(*a));
      if (!a) {
        err = "out of memory";
      } else {
        a->imported = 1;
        if (desc) a->desc = *desc;
        err = load(a, data, (size_t)size);
      }
    }
  }
  free(data);
  if (err) {
    ab_avatar_destroy(a);
    if (error) *error = err;
    return NULL;
  }
  if (a->desc.height <= 0.0f) a->desc.height = a->height;
  const float amb[3] = {0.45f, 0.45f, 0.45f}, dir[3] = {-0.4f, -0.6f, -0.7f},
              col[3] = {0.65f, 0.65f, 0.62f};
  ab_avatar_set_light(a, amb, dir, col);
  for (int i = 0; i < AB_BONE_COUNT; ++i) ab_mat_identity(a->absolute[i]);
  return a;
}

void ab_avatar_free_import(ab_avatar* a) {
  for (int i = 0; i < a->texture_count; ++i) free(a->textures[i].rgba);
  free(a->textures);
  free(a->skinned);
}

int ab_avatar_texture_count(const ab_avatar* a) { return a ? a->texture_count : 0; }

const uint8_t* ab_avatar_texture(const ab_avatar* a, int index, int* width, int* height) {
  if (!a || index < 0 || index >= a->texture_count || !a->textures[index].rgba) return NULL;
  if (width) *width = a->textures[index].width;
  if (height) *height = a->textures[index].height;
  return a->textures[index].rgba;
}

size_t ab_avatar_draw_imported(ab_avatar* a, const float world[16], const float view_proj[16],
                               ab_vertex* out, size_t max_vertices) {
  const size_t needed = (size_t)a->skinned_count;
  if (!out || max_vertices < needed) return needed;
  /* Skin matrices: inverse bind, then the posed bone, then the world. */
  float skin[AB_BONE_COUNT][16];
  for (int b = 0; b < AB_BONE_COUNT; ++b) {
    float t[16];
    ab_mat_mul(t, a->inverse_bind[b], a->absolute[b]);
    ab_mat_mul(skin[b], t, world);
  }
  for (int i = 0; i < a->skinned_count; ++i) {
    const ab_skinned* s = &a->skinned[i];
    float p[3] = {0, 0, 0}, n[3] = {0, 0, 0};
    for (int k = 0; k < 4; ++k) {
      const float w = s->weights[k];
      if (w <= 0.0f) continue;
      float pk[4], nk[3];
      ab_mat_point(skin[s->joints[k]], s->pos, pk);
      ab_mat_vector(skin[s->joints[k]], s->nrm, nk);
      for (int c = 0; c < 3; ++c) {
        p[c] += pk[c] * w;
        n[c] += nk[c] * w;
      }
    }
    float clip[4];
    ab_mat_point(view_proj, p, clip);
    ab_vertex* o = &out[i];
    o->x = clip[0];
    o->y = clip[1];
    o->z = clip[2];
    o->w = clip[3];
    float l = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    if (l > 1e-8f) n[0] /= l, n[1] /= l, n[2] /= l;
    float diffuse = -(n[0] * a->light_dir[0] + n[1] * a->light_dir[1] + n[2] * a->light_dir[2]);
    if (diffuse < 0.0f) diffuse = 0.0f;
    o->r = fminf(1.0f, s->color[0] * (a->ambient[0] + diffuse * a->light_color[0]));
    o->g = fminf(1.0f, s->color[1] * (a->ambient[1] + diffuse * a->light_color[1]));
    o->b = fminf(1.0f, s->color[2] * (a->ambient[2] + diffuse * a->light_color[2]));
    o->a = s->color[3];
    o->u = s->uv[0];
    o->v = s->uv[1];
    o->texture = s->texture;
  }
  return needed;
}
