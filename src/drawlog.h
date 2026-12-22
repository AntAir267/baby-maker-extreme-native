// The draw log: every SpriteBatch/device draw call of a frame as one canonical line, the same forms
// the reference writes (ref/shim/DrawLog.cs), for tests/lockstep.sh. Floats print as their bits.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "engine.h"

void drawlog_on(bool on);
void drawlog_sprite(const char *tex_name, Vector2 pos, const Rectangle *src, Color c, float rot, Vector2 origin,
	Vector2 scale, int effects, float depth);
void drawlog_string(fonts f, const char *s, Vector2 pos, Color c, float rot, Vector2 origin, Vector2 scale,
	int effects, float depth);
void drawlog_begin(const float m[16]);
void drawlog_end(void);
void drawlog_clear(Color c);
void drawlog_avatar(const AvatarHandler *a);

const char *drawlog_frame_lines(void);   // "" when nothing was drawn
uint64_t drawlog_frame_hash(void);      // FNV-1a 64 over the lines, each followed by '\n'
void drawlog_frame_reset(void);
