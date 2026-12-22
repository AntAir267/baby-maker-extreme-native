// The Vulkan sprite renderer (adapted from our other XNA port's src/vk.c, 7c8c0dd): the game
// draws into a 1280x720 image (its own resolution), which is scaled to the window with black bars.
// Without a window (tests) it renders off-screen only.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "engine.h"
#include "xnb.h"

typedef struct SDL_Window SDL_Window;
typedef struct ab_avatar ab_avatar;

enum { VK_GAME_W = 1280, VK_GAME_H = 720 };

int vk_init(SDL_Window *win, bool vsync, char *err, size_t errlen);   // win NULL: headless
void vk_shutdown(void);
void vk_frame_end(void);                 // finish, scale to the window, present
int vk_read_frame(uint8_t *rgba);        // last frame's 1280x720 RGBA (waits)
void vk_snapshot(void);                  // keep a copy of the last frame...
void vk_draw_snapshot(Color tint);       // ...and draw it over the whole screen
void vk_window_resized(void);
void vk_set_vsync(bool on);
const char *vk_device_name(void);

// SpriteBatch as the game uses it: Begin(AlphaBlend, Deferred, transform), Draw, DrawString, End,
// and GraphicsDevice.Clear.
void vk_clear(Color c);
void vk_begin(const float m[16]);        // the batch transform, row major (XNA Matrix)
void vk_end(void);
void vk_sprite(const XnbTexture *t, Vector2 pos, const Rectangle *src, Color c, float rot, Vector2 origin,
	Vector2 scale, int effects);
// The avatar's figure (kept by the caller, NULL for none), and AvatarRenderer.Draw with it: drawn over
// what the frame has so far, depth-tested against itself only.
// Between frames; may be called again with another.
int vk_avatar_load(ab_avatar *a);
void vk_avatar(const AvatarHandler *h);
void vk_text(const XnbFont *f, const char *s, Vector2 pos, Color c, float rot, Vector2 origin, Vector2 scale,
	int effects);
