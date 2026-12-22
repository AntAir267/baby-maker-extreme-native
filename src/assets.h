// The player's game files (package or folder) for the engine's loaders.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "engine.h"
#include "xnb.h"

bool assets_open(const char *path, char *err, size_t errlen);
uint8_t *assets_read(const char *name, size_t *size);   // a file by its package path
const XnbFont *assets_font(fonts f);                    // the sprite font, loaded on first use
int assets_glyph(const XnbFont *f, uint32_t c);          // SpriteFont's character index, -1 if none
