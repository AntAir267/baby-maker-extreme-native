// XNA 3.1 content files (.xnb, version 4) for Windows ('w') and Xbox 360 ('x'): textures,
// sprite fonts and video descriptors. Xbox data is converted to the PC byte order on load.
#pragma once
#include <stddef.h>
#include <stdint.h>

enum { XNB_COLOR = 1, XNB_DXT1 = 28, XNB_DXT3 = 30, XNB_DXT5 = 32 };   // XNA 3.1 SurfaceFormat

typedef struct {
	int format;            // XNB_*; COLOR texels are B,G,R,A bytes
	int width, height, levels;
	uint8_t *data[16];     // per mip level, in PC order (DXT words little-endian)
	size_t size[16];
} XnbTexture;

typedef struct { int x, y, w, h; } XnbRect;

typedef struct {
	XnbTexture tex;
	int count;
	XnbRect *glyph, *crop;
	uint16_t *chars;       // sorted as stored (XNA writes them in ascending order)
	float (*kern)[3];      // left side bearing, glyph width, right side bearing
	int line_spacing;
	float spacing;
	int has_default;
	uint16_t default_char;
} XnbFont;

typedef struct {
	char file[256];        // relative path as stored (e.g. "Dont Be Nervous_Intro.wmv")
	int duration_ms, width, height, soundtrack;
	float fps;
} XnbVideo;

// Each loader takes the whole .xnb file. Returns 0 on success; err gets a reason otherwise.
int xnb_texture(const uint8_t *file, size_t size, XnbTexture *out, char *err, size_t errlen);
int xnb_font(const uint8_t *file, size_t size, XnbFont *out, char *err, size_t errlen);
int xnb_video(const uint8_t *file, size_t size, XnbVideo *out, char *err, size_t errlen);
void xnb_texture_free(XnbTexture *t);
void xnb_font_free(XnbFont *f);

// Decodes mip level 0 to RGBA8 (for tools and software paths). Returns malloc'd w*h*4 bytes.
uint8_t *xnb_texture_rgba(const XnbTexture *t);

// ---- Baby Maker Extreme additions (not in our other XNA port's copy) ----------------------
// SoundEffect .xnb: the WAVEFORMATEX header (big-endian on the Xbox, converted here) and the
// sample data exactly as stored. Whether Xbox PCM samples are big-endian is still being checked.
typedef struct {
	int tag, channels, rate, avg_bytes, block_align, bits;
	uint8_t extra[64];
	int extra_size;
	uint8_t *data;
	size_t size;
	int loop_start, loop_length, duration_ms;
} XnbSound;

// Song .xnb: the music file it names (relative to the .xnb's folder) and its duration.
typedef struct {
	char file[256];
	int duration_ms;
} XnbSong;

// The game's own content types (RenderLibrary readers, CharImportData classes).
typedef struct { float x, y; } XnbVec2;

typedef struct {           // SkeletonImportData: joints in file (pre-order) order
	int count;
	struct { int id, parent, level; XnbVec2 pos, box_offset, box_size; } *joint;
} XnbSkeleton;

typedef struct {           // CostumeImportData
	int count;
	struct { int joint; char page[96]; int x, y, w, h; XnbVec2 scale; float depth, rotation;
	         XnbVec2 offset; int type; } *part;
} XnbCostume;

typedef struct {           // AnimImportData: per bone, keyframes
	int bones;
	int *keys;             // key count per bone
	struct { int time_ms; float rotation; XnbVec2 offset, scale; } **key;
} XnbAnim;

typedef struct {           // MouthImportData: per animation, (time, cell index) frames
	int anims;
	int *frames;
	struct { int time_ms, index; } **frame;
} XnbMouth;

typedef struct {           // OutfitReader: asset names of a character's parts
	char skeleton[128], costume[128];
	int anims;
	char (*anim)[128];
} XnbOutfit;

int xnb_sound(const uint8_t *file, size_t size, XnbSound *out, char *err, size_t errlen);
int xnb_song(const uint8_t *file, size_t size, XnbSong *out, char *err, size_t errlen);
int xnb_skeleton(const uint8_t *file, size_t size, XnbSkeleton *out, char *err, size_t errlen);
int xnb_costume(const uint8_t *file, size_t size, XnbCostume *out, char *err, size_t errlen);
int xnb_anim(const uint8_t *file, size_t size, XnbAnim *out, char *err, size_t errlen);
int xnb_mouth(const uint8_t *file, size_t size, XnbMouth *out, char *err, size_t errlen);
int xnb_outfit(const uint8_t *file, size_t size, XnbOutfit *out, char *err, size_t errlen);
void xnb_sound_free(XnbSound *s);
void xnb_skeleton_free(XnbSkeleton *s);
void xnb_costume_free(XnbCostume *c);
void xnb_anim_free(XnbAnim *a);
void xnb_mouth_free(XnbMouth *m);
void xnb_outfit_free(XnbOutfit *o);

// Names the primary reader of an .xnb (e.g. "Microsoft.Xna.Framework.Content.Texture2DReader")
// into out, without its assembly part. Returns 0 on success.
int xnb_reader_name(const uint8_t *file, size_t size, char *out, size_t outlen);
