#pragma once
#include "draw.h"
#include <math.h>

namespace rush {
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
} // namespace rush
