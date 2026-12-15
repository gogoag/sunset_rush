#pragma once
#include "race.h"
#include "raster.h"
namespace rush {
using Color = uint16_t;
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
}
