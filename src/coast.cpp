#include "roadside.h"
#include "shadows.h"

namespace rush {
namespace {
constexpr Color sand=rgb(0xffc385), dune=rgb(0xed9462), limestone=rgb(0xc76761);
constexpr Color pine=rgb(0x114861), shrub=rgb(0x177768),leaf=rgb(0x33ac7b);
constexpr Color claret=rgb(0x603659),slate=rgb(0x53355c);

int hash(int id) {
    unsigned n=unsigned(wrap(id))*0x9e3779b9u;
    return int((n^(n>>16))&255);
}
// The apron follows the bank. Set back from the roadway, horizontal ground
// and water should not tilt several metres with a steeply banked corner.
V land(const RoadEdge& edge,float side,float h) {
    float over=side-(side<0?-1.2f:1.2f);
    return edge.at(side,h-dot3(edge.across,edge.up)*over);
}
float bluff(int id) {
    int k=wrap(id);
    if(k>=74 && k<=101) return 4.3f+(k-74)*.15f+(hash(k)&7)*.43f;
    if(k>=209 && k<=230) return 2.8f+(hash(k)&7)*.37f;
    return .60f+(hash(k)&3)*.19f;
}
void villa(const RoadEdge& a,float side,bool large) {
    V p=land(a,side,1.06f);
    V right=unit(a.across-a.up*dot3(a.across,a.up));
    V front=cross(a.up,right);
    // Cross the local right and up vectors in the camera's y-down frame.
    const float h=large?5.15f:3.1f;
    villaShadow(p,right,a.up,front,h);
    if(p.z<3 || fabsf(p.x)>p.z+6) return;
    auto v=[&](float x,float y,float z){return p+right*x+a.up*y+front*z;};
    constexpr Color light=rgb(0xffebbb), plaster=rgb(0xd78985), window=rgb(0x473460);
    face(v(3,-.62f,-2),v(3,-.62f,2),v(3,h,2),v(3,h,-2),light);
    face(v(-3,-.62f,-2),v(3,-.62f,-2),v(3,h,-2),v(-3,h,-2),plaster);
    if(p.z<61) {
        for(int i=0;i<(large?2:1);++i) {
            float y=1+i*2.2f;
            for(int j=-1;j<=1;++j) {
                float x=j*1.8f;
                face(v(x-.52f,y,-2),v(x+.52f,y,-2),v(x+.52f,y+1,-2),v(x-.52f,y+1,-2),
                     (i+j==1)?rgb(0xffda76):window);
            }
            face(v(3,y,-1.3f),v(3,y,1.35f),v(3,y+1,1.35f),v(3,y+1,-1.3f),slate);
            stroke(v(3,y,0),v(3,y+1,0),light);
            stroke(v(3,y+1,-1.54f),v(3,y+1,1.54f),rgb(0xe64c54));
        }
        stroke(v(-3,h-.3f,-2),v(3,h-.3f,-2),claret);
    }
    facet(v(3,h,-2),v(3,h,2),v(3,h+1.35f,0),sand);
    face(v(-3.28f,h,-2.48f),v(3.28f,h,-2.48f),v(3.28f,h+1.35f,0),v(-3.28f,h+1.35f,0),rgb(0xbb3954));
    stroke(v(-3.28f,h+1.35f,0),v(3.28f,h+1.35f,0),rgb(0xff9858));
}

void parasol(const RoadEdge& e,int id) {
    V base=land(e,2.36f,-.8f);
    if(base.z<3 || base.z>71 || fabsf(base.x)>base.z+2) return;
    V pole=base+e.up*2, top=pole+e.up*.68f;
    V x=unit(e.across)*1.65f;
    V z=cross(e.up,x);
    facet(base-x*.84f,base-z*.65f,base+x,rgb(0xca7c70));
    stroke(base,pole,snow);
    V corners[7]={pole+x,pole+x*.5f+z*.87f,pole-x*.5f+z*.87f,pole-x,
                  pole-x*.5f-z*.87f,pole+x*.5f-z*.87f,pole+x};
    for(int i=0;i<6;++i)
        facet(corners[i],corners[i+1],top,i&1?snow:(id&2?rgb(0x138daf):pink));
}

void lightTower(const RoadEdge& e) {
    V p=land(e,3.32f,-1.56f);
    lighthouseShadow(p,e.up);
    if(p.z<=4 || fabsf(p.x)>p.z+5) return;
    V u=e.up;
    auto v=[&](float x,float y){return p+u*y+V{x,0,0};};
    facet(v(-6,0),v(6,0),v(-.6f,3),claret);
    facet(v(-5,0),v(0,2.1f),v(3,0),limestone);
    for(int i=0;i<4;++i) {
        float w=1.82f-i*.18f;
        float h=1.4f+i*2.44f;
        face(v(-w,h),v(w,h),v(w-.18f,h+2.44f),v(.18f-w,h+2.44f),i&1?pink:snow);
        face(v(-w,h),v(-.38f*w,h),v(-.38f*w,h+2.44f),v(.18f-w,h+2.44f),i&1?claret:rgb(0xd28e9e));
    }
    face(v(-1.74f,10.9f),v(1.74f,10.9f),v(1.74f,11.5f),v(-1.74f,11.5f),ink);
    face(v(-1,11.5f),v(1,11.5f),v(1,13.1f),v(-1,13.1f),gold);
    facet(v(-1.6f,13.1f),v(1.6f,13.1f),v(0,14.7f),claret);
    stroke(v(0,12),v(0,13),snow);
    stroke(v(-2,12.2f),v(2,12.2f),snow);
}

void shore(const Roadside& s,int id) {
    const bool close=s.a.mid.z<55;
    const int k=id&127;
    const bool headland=(k>=77 && k<=102) || (k>=27 && k<40);
    const int n=hash(id);
    auto strand=[](const RoadEdge& e,int j) {
        return land(e,3.07f+float(hash(j)&15)*.024f,-1.58f);
    };
    const V a=s.a.at(1.21f),b=s.b.at(1.21f);
    const V c=land(s.a,1.91f,-.45f),d=land(s.b,1.91f,-.45f);
    const V e=strand(s.a,id),f=strand(s.b,id+1);
    // Stepped sand and a lace of breaking waves follow the coastline in 3D.
    face(e,f,land(s.b,5.6f,-1.7f),land(s.a,5.6f,-1.7f),rgb(0x21afaf));
    face(c,d,f,e,headland?limestone:sand);
    face(a,b,d,c,headland?claret:dune);
    if(close || !(n&1)) {
        V u=(e-c)*.085f,w=(f-d)*.085f;
        face(e-u,f-w,f+w,e+u,rgb(0xafffea));
        if(close) {
            stroke(e,f,snow);
            V edge=(f-e);
            stroke(e+u*4+edge*.17f,e+u*4+edge*(.40f+.01f*(n&31)),rgb(0x6ae7d7));
            facet(a,c,a+(b-a)*.64f,headland?rgb(0xa45567):rgb(0xffae68));
        }
    }
    if(headland) {
        V tip=c+(f-c)*.27f+s.a.up*(.84f+(n&7)*.28f);
        facet(c,tip,e,claret);facet(e,tip,f,limestone);facet(tip,d,f,rgb(0x8e4964));
        if(id==30 || id==209) lightTower(s.a);
    } else if(k%6==2 && !trimEffects) parasol(s.a,id);
    s.band(1.17f,1.38f,coastShore);
    if(headland || (k>=12 && k<23)) {
        s.wall(1.29f,.24f,.45f,slate);
        stroke(s.a.at(1.29f,.45f),s.b.at(1.29f,.45f),rgb(0xffcd86));
        s.crossbar(1.27f,1.32f,0,.54f,claret);
    }
}
} // namespace

void coastalRoadside(const Roadside& s,int id) {
    const int n=hash(id);
    float h=bluff(id), next=bluff(id+1);
    V a=s.a.at(-1.40f),b=s.b.at(-1.40f);
    V top=land(s.a,-2.05f,h),to=land(s.b,-2.05f,next);
    V back=land(s.a,-4.5f,h+.48f),far=land(s.b,-4.5f,next+.48f);
    face(back,far,to,top,shrub);
    if(h>2 || next>2) {
        V shelf=land(s.a,-1.63f,h*.54f);
        facet(a,b,shelf,claret);facet(shelf,b,to,n&1?limestone:rgb(0x934569));
        facet(shelf,top,to,n&2?rgb(0xf58764):limestone);
        facet(a,shelf,top,slate);
        facet(top,to,shelf+(top-shelf)*.77f,shrub);
    } else {
        if(id==8 || id==17 || id==27 || id==134 || id==146 || id==156 || id==203 || id==234 || id==244)
            villa(s.a,-2.78f,id&2);
        facet(a,top,b,n&1?shrub:rgb(0x1d836d));
        facet(b,top,to,n&2?leaf:rgb(0x289e79));
        if(s.a.mid.z<63 && !trimEffects) {
            V mid=a+(b-a)*.6f;
            V crown=mid+s.a.up*(.52f+(n&7)*.085f);
            facet(a,crown,mid,pine);facet(mid,crown,b,shrub);
        }
    }
    s.band(-1.42f,-1.17f,coastInland);
    s.wall(-1.38f,0,.31f,limestone);
    stroke(s.a.at(-1.38f,.32f),s.b.at(-1.38f,.32f),rgb(0xffcb88));
    shore(s,id);
}
} // namespace rush
