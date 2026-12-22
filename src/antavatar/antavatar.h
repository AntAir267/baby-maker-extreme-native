/**
 * antavatar: Xbox 360 avatars for AntBox 360 games, without any Microsoft avatar assets.
 *
 * A game (XNA AvatarRenderer or, later, the XDK avatar APIs) poses the 71-bone 360 avatar
 * skeleton; this library turns the pose into lit triangles the game's own renderer draws.
 * The figure is our own stand-in, built in code, or the player's own 360sona .glb (later).
 *
 * Conventions follow XNA: row vectors (v * M), matrices as 16 floats row by row with the
 * translation in elements 12..14, metres, Y up, the avatar facing +Z [guess: from XNA samples'
 * camera placement], its left on +X.
 *
 * Plain C11, no dependencies. AntBox 360 addition (2026-11-18).
 */
#ifndef ANTAVATAR_H
#define ANTAVATAR_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** XNA's AvatarBone indices; the skeleton always has 71 bones. */
enum {
  AB_BONE_COUNT = 71,
  AB_ROOT = 0, AB_BACK_LOWER = 1, AB_HIP_LEFT = 2, AB_HIP_RIGHT = 3, AB_BACK_UPPER = 5,
  AB_KNEE_LEFT = 6, AB_KNEE_RIGHT = 8, AB_ANKLE_LEFT = 11, AB_COLLAR_LEFT = 12, AB_NECK = 14,
  AB_ANKLE_RIGHT = 15, AB_COLLAR_RIGHT = 16, AB_HEAD = 19, AB_SHOULDER_LEFT = 20,
  AB_TOE_LEFT = 21, AB_SHOULDER_RIGHT = 22, AB_TOE_RIGHT = 23, AB_ELBOW_LEFT = 25,
  AB_ELBOW_RIGHT = 28, AB_WRIST_LEFT = 33, AB_WRIST_RIGHT = 36
};

typedef enum { AB_BODY_FEMALE = 0, AB_BODY_MALE = 1 } ab_body_type; /* XNA AvatarBodyType */

typedef struct {
  ab_body_type body_type;
  float height; /* metres, as AvatarDescription.Height; 0 means 1.75 */
} ab_avatar_desc;

/**
 * One output vertex: clip-space position (after world, view, projection), a lit colour, and a
 * texture to multiply it by (texture -1: none; the stand-in has no textures).
 */
typedef struct {
  float x, y, z, w;
  float r, g, b, a;
  float u, v;
  int32_t texture;
} ab_vertex;

typedef struct ab_avatar ab_avatar;

/** Bone names (XNA's, or "Special<N>" for the unlisted ones) and parents (-1 for the root). */
const char* ab_bone_name(int bone);
int ab_bone_parent(int bone);

/** Makes the stand-in figure for a description. NULL when out of memory. */
ab_avatar* ab_avatar_create_standin(const ab_avatar_desc* desc);
/**
 * Loads the player's own avatar from a .glb with the 360 skeleton: 71 skin joints, numbered
 * joint_00..joint_70 or in AvatarBone order (360sona's "Numbered" export). Its own rest pose,
 * meshes and textures are used; desc may be NULL (the height then comes from the model).
 * NULL when the file can't be read or isn't a 360 avatar; *error (optional) says why.
 */
ab_avatar* ab_avatar_create_from_glb(const char* path, const ab_avatar_desc* desc,
                                     const char** error);
void ab_avatar_destroy(ab_avatar* avatar);

/** The figure's height in metres (the stand-in's from its description, an import's measured). */
float ab_avatar_height(const ab_avatar* avatar);

/** Textures (RGBA8, rows top to bottom) that ab_vertex.texture indexes. */
int ab_avatar_texture_count(const ab_avatar* avatar);
const uint8_t* ab_avatar_texture(const ab_avatar* avatar, int index, int* width, int* height);

/** The bind pose: each bone's transform relative to its parent (metres, scaled to the height). */
void ab_avatar_bind_local(const ab_avatar* avatar, int bone, float out[16]);

/** Lighting, as AvatarRenderer's AmbientLightColor, LightDirection and LightColor. */
void ab_avatar_set_light(ab_avatar* avatar, const float ambient[3], const float direction[3],
                         const float color[3]);

/**
 * Poses and lights the avatar. bones: AB_BONE_COUNT local transforms applied on top of the bind
 * pose (identity = bind pose), as AvatarRenderer.Draw takes them; NULL for the bind pose.
 * Writes up to max_vertices vertices (every 3 make a triangle) and returns how many the pose
 * needs; call with max_vertices 0 to size the buffer.
 */
size_t ab_avatar_draw(ab_avatar* avatar, const float* bones /* [AB_BONE_COUNT][16] */,
                      const float world[16], const float view[16], const float projection[16],
                      ab_vertex* out, size_t max_vertices);

/** Each bone's absolute transform after the last ab_avatar_draw (avatar space, before world). */
void ab_avatar_bone_absolute(const ab_avatar* avatar, int bone, float out[16]);

#ifdef __cplusplus
}
#endif

#endif
