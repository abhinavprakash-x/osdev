#pragma once
#include <stdint.h>

#define FONT_WIDTH  8u
#define FONT_HEIGHT 16u

// 128-glyph 8x16 bitmap font (16 rows per glyph, MSB = leftmost pixel).
extern const uint8_t font[128][FONT_HEIGHT];