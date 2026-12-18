#pragma once
#include "race.h"
#include <math.h>

namespace rush {
// 16-bit pixels, 240 x 135, stride 240 pixels. Use a 16-byte-aligned framebuffer.
// Integer vertex coordinates in [-12000, 12000], sampled at pixel centers.
// Shared edges follow the top-left rule. Span coverage is [x0, x1).
void rasterTri(uint16_t* fb, int x0, int y0, int x1, int y1, int x2, int y2, uint16_t color);
void rasterSpan(uint16_t* fb, int y, int x0, int x1, uint16_t color);

// Destructive startup check. A failed comparison selects the C++ fallback.
bool rasterSelfTest(uint16_t* fb);

using Color = uint16_t;
#if !defined(ARDUINO) && !defined(RUSH_DESKTOP)
void previewCaption(const char* label,Color color);
#endif
constexpr Color rgb(unsigned c) {
    const Color value=((c>>8)&0xf800)|((c>>5)&0x07e0)|((c>>3)&31);
#if defined(ARDUINO_ARCH_ESP32)
    // Give DMA panel byte order directly, avoiding a 32,400-pixel conversion pass.
    return __builtin_bswap16(value);
#else
    return value;
#endif
}
constexpr Color ink=rgb(0x170e34), snow=rgb(0xfff5da), aqua=rgb(0x53fff1);
constexpr Color gold=rgb(0xffd453), pink=rgb(0xff365d);
struct P { int x,y; };
inline void span(int y,int x0,int x1,Color c) {rasterSpan(pixels,y,x0,x1,c);}
inline void box(int x,int y,int w,int h,Color c) {
    int end=y+h; if (end>height) end=height;
    for (int i=y<0?0:y;i<end;++i) span(i,x,x+w,c);
}
inline void tri(P a,P b,P d,Color c) {
    rasterTri(pixels,a.x,a.y,b.x,b.y,d.x,d.y,c);
}
inline void quad(P a,P b,P c,P d,Color col) {
    tri(a,b,c,col); tri(a,c,d,col);
}
inline void dot(int x,int y,Color c) {
    if (unsigned(x)<width && unsigned(y)<height) pixels[y*width+x]=c;
}
inline void line(P a,P b,Color c) {
    int dx=b.x-a.x, dy=b.y-a.y;
    int sx=dx<0?-1:1, sy=dy<0?-1:1;
    dx*=sx; dy*=-sy;
    int err=dx+dy;
    for (;;) {
        dot(a.x,a.y,c);
        if (a.x==b.x && a.y==b.y) break;
        int t=2*err;
        if (t>=dy) {err+=dy; a.x+=sx;}
        if (t<=dx) {err+=dx; a.y+=sy;}
    }
}

// Camera-space metres: right, down, forward. All 3D objects share this projection.
struct V {
    float x,y,z;
    V operator+(V b) const { return {x+b.x,y+b.y,z+b.z}; }
    V operator-(V b) const { return {x-b.x,y-b.y,z-b.z}; }
    V operator*(float s) const { return {x*s,y*s,z*s}; }
};
inline float dot3(V a,V b) {return a.x*b.x+a.y*b.y+a.z*b.z;}
inline V unit(V a) {return a*(1.0f/sqrtf(dot3(a,a)));}
inline V cross(V a,V b) {
    return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
}
inline int nearest(float a) {return int(a+(a<0?-0.5f:0.5f));}

constexpr float nearPlane=0.85f;
struct Projection {
    float lens;
    int cx,cy;
    P screen(V p) const {
        const float k=lens/p.z;
        return {cx+nearest(k*p.x),cy+nearest(k*p.y)};
    }
};
extern Projection view;
void clipFace(V a,V b,V c,V d,Color color);
inline void face(V a,V b,V c,V d,Color color) {
    if (a.z>=nearPlane && b.z>=nearPlane && c.z>=nearPlane && d.z>=nearPlane) {
        quad(view.screen(a),view.screen(b),view.screen(c),view.screen(d),color);
    } else if (a.z>=nearPlane || b.z>=nearPlane || c.z>=nearPlane || d.z>=nearPlane) {
        clipFace(a,b,c,d,color);
    }
}
inline void facet(V a,V b,V c,Color color) {
    if (a.z>=nearPlane && b.z>=nearPlane && c.z>=nearPlane)
        tri(view.screen(a),view.screen(b),view.screen(c),color);
    else clipFace(a,b,c,c,color);
}

struct Frame {
    V pos,right,up,forward;
    V at(float x,float y,float z) const {return pos+right*x+up*y+forward*z;}
};
void car(const Frame& chassis,int paint,bool inTunnel);

struct ViewRow {
    float x, y, z, rightX, rightZ;
};
struct ViewPose {
    float x, y, z, dx, dz;
};

// One contiguous batch. Split a track wrap into two calls.
void transformRows(ViewRow* out, const TrackPoint* points, int n, const ViewPose& pose);
bool transformSelfTest();
} // namespace rush
