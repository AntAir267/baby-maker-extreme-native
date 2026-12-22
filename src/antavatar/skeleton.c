/*
 * antavatar: the 71-bone Xbox 360 avatar skeleton and our own bind pose.
 *
 * Bone indices and names: XNA's AvatarBone enumeration [verified: Microsoft Learn,
 * "AvatarBone Enumeration" (XNA Game Studio 4.0 Refresh), dd940212, 2026-11-18], which lists 55 of
 * the 71 indices. The parent of every bone, the 16 unlisted "special" (twist/shape helper) bones
 * included, is the 360 avatar skeleton's wiring [verified: a 360sona .glb export, 2026-11-18:
 * the root is the pelvis, hips hang off the root, collars and neck off BackUpper]. Games depend
 * on that wiring, so it is matched; the stand-in draws nothing for the special bones.
 *
 * The bind pose is ours: our own proportions for a 1.75 m figure, the root at pelvis height,
 * a T pose with the arms along +-X, facing +Z [verified: the same export is a T pose facing +Z
 * with its left on +X]. No lengths, meshes or textures from Microsoft's avatar data are used.
 */
#include "antavatar_internal.h"

#include <string.h>

typedef struct {
  const char* name;
  int parent;
  float x, y, z; /* offset from the parent in the bind pose, metres, for a 1.75 m figure */
} bone_def;

/* Every parent comes before its child, so one pass in index order poses the skeleton. */
static const bone_def kBones[AB_BONE_COUNT] = {
    /*  0 */ {"Root", -1, 0.0f, 0.93f, 0.0f},
    /*  1 */ {"BackLower", 0, 0.0f, 0.03f, 0.0f},
    /*  2 */ {"HipLeft", 0, 0.09f, -0.1f, 0.0f},
    /*  3 */ {"HipRight", 0, -0.09f, -0.1f, 0.0f},
    /*  4 */ {"Special4", 0, 0.0f, 0.03f, 0.0f},
    /*  5 */ {"BackUpper", 1, 0.0f, 0.13f, 0.0f},
    /*  6 */ {"KneeLeft", 2, 0.0f, -0.38f, 0.0f},
    /*  7 */ {"Special7", 2, 0.0f, -0.19f, 0.0f},
    /*  8 */ {"KneeRight", 3, 0.0f, -0.38f, 0.0f},
    /*  9 */ {"Special9", 3, 0.0f, -0.19f, 0.0f},
    /* 10 */ {"Special10", 1, 0.0f, 0.06f, 0.0f},
    /* 11 */ {"AnkleLeft", 6, 0.0f, -0.38f, 0.0f},
    /* 12 */ {"CollarLeft", 5, 0.01f, 0.2f, 0.01f},
    /* 13 */ {"Special13", 6, 0.0f, -0.19f, 0.0f},
    /* 14 */ {"Neck", 5, 0.0f, 0.26f, 0.0f},
    /* 15 */ {"AnkleRight", 8, 0.0f, -0.38f, 0.0f},
    /* 16 */ {"CollarRight", 5, -0.01f, 0.2f, 0.01f},
    /* 17 */ {"Special17", 8, 0.0f, -0.19f, 0.0f},
    /* 18 */ {"Special18", 5, 0.0f, 0.05f, 0.0f},
    /* 19 */ {"Head", 14, 0.0f, 0.1f, 0.02f},
    /* 20 */ {"ShoulderLeft", 12, 0.13f, 0.0f, -0.02f},
    /* 21 */ {"ToeLeft", 11, 0.0f, -0.05f, 0.12f},
    /* 22 */ {"ShoulderRight", 16, -0.13f, 0.0f, -0.02f},
    /* 23 */ {"ToeRight", 15, 0.0f, -0.05f, 0.12f},
    /* 24 */ {"Special24", 14, 0.0f, 0.04f, 0.0f},
    /* 25 */ {"ElbowLeft", 20, 0.25f, 0.0f, 0.0f},
    /* 26 */ {"Special26", 20, 0.125f, 0.0f, 0.0f},
    /* 27 */ {"Special27", 20, 0.005f, 0.0f, 0.0f},
    /* 28 */ {"ElbowRight", 22, -0.25f, 0.0f, 0.0f},
    /* 29 */ {"Special29", 22, -0.125f, 0.0f, 0.0f},
    /* 30 */ {"Special30", 22, -0.005f, 0.0f, 0.0f},
    /* 31 */ {"Special31", 25, 0.12f, 0.0f, 0.0f},
    /* 32 */ {"Special32", 25, 0.09f, 0.0f, 0.0f},
    /* 33 */ {"WristLeft", 25, 0.23f, 0.0f, 0.0f},
    /* 34 */ {"Special34", 28, -0.12f, 0.0f, 0.0f},
    /* 35 */ {"Special35", 28, -0.09f, 0.0f, 0.0f},
    /* 36 */ {"WristRight", 28, -0.23f, 0.0f, 0.0f},
    /* 37 */ {"FingerIndexLeft", 33, 0.09f, 0.0f, 0.025f},
    /* 38 */ {"FingerMiddleLeft", 33, 0.09f, 0.0f, 0.008f},
    /* 39 */ {"FingerRingLeft", 33, 0.085f, 0.0f, -0.008f},
    /* 40 */ {"FingerSmallLeft", 33, 0.08f, 0.0f, -0.024f},
    /* 41 */ {"PropLeft", 33, 0.06f, -0.02f, 0.0f},
    /* 42 */ {"SpecialLeft", 33, 0.04f, 0.0f, 0.0f},
    /* 43 */ {"FingerThumbLeft", 33, 0.03f, -0.01f, 0.035f},
    /* 44 */ {"FingerIndexRight", 36, -0.09f, 0.0f, 0.025f},
    /* 45 */ {"FingerMiddleRight", 36, -0.09f, 0.0f, 0.008f},
    /* 46 */ {"FingerRingRight", 36, -0.085f, 0.0f, -0.008f},
    /* 47 */ {"FingerSmallRight", 36, -0.08f, 0.0f, -0.024f},
    /* 48 */ {"PropRight", 36, -0.06f, -0.02f, 0.0f},
    /* 49 */ {"SpecialRight", 36, -0.04f, 0.0f, 0.0f},
    /* 50 */ {"FingerThumbRight", 36, -0.03f, -0.01f, 0.035f},
    /* 51 */ {"FingerIndex2Left", 37, 0.03f, 0.0f, 0.0f},
    /* 52 */ {"FingerMiddle2Left", 38, 0.032f, 0.0f, 0.0f},
    /* 53 */ {"FingerRing2Left", 39, 0.03f, 0.0f, 0.0f},
    /* 54 */ {"FingerSmall2Left", 40, 0.024f, 0.0f, 0.0f},
    /* 55 */ {"FingerThumb2Left", 43, 0.025f, 0.0f, 0.01f},
    /* 56 */ {"FingerIndex2Right", 44, -0.03f, 0.0f, 0.0f},
    /* 57 */ {"FingerMiddle2Right", 45, -0.032f, 0.0f, 0.0f},
    /* 58 */ {"FingerRing2Right", 46, -0.03f, 0.0f, 0.0f},
    /* 59 */ {"FingerSmall2Right", 47, -0.024f, 0.0f, 0.0f},
    /* 60 */ {"FingerThumb2Right", 50, -0.025f, 0.0f, 0.01f},
    /* 61 */ {"FingerIndex3Left", 51, 0.025f, 0.0f, 0.0f},
    /* 62 */ {"FingerMiddle3Left", 52, 0.027f, 0.0f, 0.0f},
    /* 63 */ {"FingerRing3Left", 53, 0.025f, 0.0f, 0.0f},
    /* 64 */ {"FingerSmall3Left", 54, 0.02f, 0.0f, 0.0f},
    /* 65 */ {"FingerThumb3Left", 55, 0.022f, 0.0f, 0.008f},
    /* 66 */ {"FingerIndex3Right", 56, -0.025f, 0.0f, 0.0f},
    /* 67 */ {"FingerMiddle3Right", 57, -0.027f, 0.0f, 0.0f},
    /* 68 */ {"FingerRing3Right", 58, -0.025f, 0.0f, 0.0f},
    /* 69 */ {"FingerSmall3Right", 59, -0.02f, 0.0f, 0.0f},
    /* 70 */ {"FingerThumb3Right", 60, -0.022f, 0.0f, 0.008f},
};

const char* ab_bone_name(int bone) {
  return bone >= 0 && bone < AB_BONE_COUNT ? kBones[bone].name : "";
}

int ab_bone_parent(int bone) {
  return bone >= 0 && bone < AB_BONE_COUNT ? kBones[bone].parent : -1;
}

void ab_skeleton_bind(float height, ab_body_type body, float bind_local[AB_BONE_COUNT][16]) {
  const float s = (height > 0.0f ? height : 1.75f) / 1.75f;
  for (int i = 0; i < AB_BONE_COUNT; ++i) {
    float x = kBones[i].x, y = kBones[i].y, z = kBones[i].z;
    if (body == AB_BODY_FEMALE) {
      /* Narrower shoulders, slightly wider hips. */
      if (i == AB_SHOULDER_LEFT || i == AB_SHOULDER_RIGHT) x *= 0.88f;
      if (i == AB_HIP_LEFT || i == AB_HIP_RIGHT) x *= 1.08f;
    }
    ab_mat_translation(bind_local[i], x * s, y * s, z * s);
  }
}
