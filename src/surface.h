#pragma once
#include "view.h"

namespace rush {
struct ShadeRow {
    const uint8_t* mask;    // 8192 bytes, one bit per stored RGB565 value
    const uint16_t* ramp;   // 128 texels, four shades each, in framebuffer order
    const uint8_t* grain;   // 64 entries in [0,3], sampled every quarter texel
    uint32_t u,du;          // 16.16 texture coordinate and step (wrapping)
};

// Only marked pixels are replaced. Every pixel advances the texture phase.
void shadeRow(uint16_t* dest, int count, const ShadeRow& row);
bool shadeSelfTest();
bool shadeAsmActive();

void beginSurface(float azimuth);
void roadSection(V nearMid,V farMid,V nearRight,V farRight,int id,bool tunnel);
void shadeRoad();
struct RoadEdge;
void shadeOrbit(const RoadEdge* edges,int used,int base);
void lightHalo(P center,int radius,Color tint,int strength,bool streak=false);
void tailGlow(const Frame& frame,bool player);
} // namespace rush
