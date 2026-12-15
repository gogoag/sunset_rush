#pragma once
#include <stdint.h>

// 16-bit pixels, 240 x 135, stride 240 pixels. Use a 16-byte-aligned framebuffer.
// Integer vertex coordinates in [-12000, 12000], sampled at pixel centers.
// Shared edges follow the top-left rule. Span coverage is [x0, x1).
void rasterTri(uint16_t* fb, int x0, int y0, int x1, int y1, int x2, int y2, uint16_t color);
void rasterSpan(uint16_t* fb, int y, int x0, int x1, uint16_t color);

// Destructive startup check. A failed comparison selects the C++ fallback.
bool rasterSelfTest(uint16_t* fb);
