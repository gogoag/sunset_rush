#pragma once
#include "view.h"
namespace rush {
constexpr bool coastTunnel(int i) {return i>=100 && i<125;}
// Local road coordinates. Side is measured in half-road widths, h in metres.
struct RoadEdge {
    V mid,across,up;
    V at(float side,float h=0) const {return mid+across*side+up*h;}
};
struct Roadside {
    const RoadEdge &a,&b;
    void band(float l,float r,Color color,float h=0) const {
        face(a.at(l,h),a.at(r,h),b.at(r,h),b.at(l,h),color);
    }
    void wall(float side,float h0,float h1,Color color) const {
        face(a.at(side,h0),b.at(side,h0),b.at(side,h1),a.at(side,h1),color);
    }
    void crossbar(float l,float r,float y,float h,Color color) const {
        face(a.at(l,y),a.at(r,y),a.at(r,y+h),a.at(l,y+h),color);
    }
};
inline void stroke(V a,V b,Color color) {
    if(a.z<nearPlane && b.z<nearPlane) return;
    if(a.z<nearPlane) a=a+(b-a)*((nearPlane-a.z)/(b.z-a.z));
    if(b.z<nearPlane) b=b+(a-b)*((nearPlane-b.z)/(a.z-b.z));
    P p=view.screen(a),q=view.screen(b);
    if((p.x<0 && q.x<0) || (p.x>=width && q.x>=width) ||
       (p.y<0 && q.y<0) || (p.y>=height && q.y>=height)) return;
    line(p,q,color);
}
void glassTowers(const Roadside& s,int id);
void harborPortal(const RoadEdge& e);
void harborRoadside(const Roadside& s,int id);
void alpineRoadside(const Roadside& s,int id);
void coastalRoadside(const Roadside& s,int id);
}
