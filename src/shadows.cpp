#include "shadows.h"
#include "reflections.h"
#include <string.h>

namespace rush {
namespace {
// Each bit stores coverage, so overlapping leaves never stack darker and
// darker. Capture road eligibility before the reflection and surface passes.
constexpr int words=(width+31)/32;
constexpr float apron=1.44f;
uint32_t bits[height][words];
const RoadEdge* road;
bool active;
float sunX,sunY;
struct Q {float x,y;};
struct Bounds {float left,right,top,bottom;};
struct Strip {Bounds area; int index;};
Strip strips[20];
int total;
Q project(V a) {return {a.x-sunX*a.z,a.y-sunY*a.z};}
Bounds bounds(const Q* p,int n) {
    Bounds b{p->x,p->x,p->y,p->y};
    for(int i=1;i<n;++i) {
        if(p[i].x<b.left) b.left=p[i].x;
        if(p[i].x>b.right) b.right=p[i].x;
        if(p[i].y<b.top) b.top=p[i].y;
        if(p[i].y>b.bottom) b.bottom=p[i].y;
    }
    return b;
}
void mark(int y,int l,int r) {
    if(l<0) l=0;
    if(r>width) r=width;
    if(l>=r) return;
    uint32_t* row=bits[y];
    int i=l>>5, j=(r-1)>>5;
    const uint32_t first=~0u<<(l&31),last=~0u>>(31-((r-1)&31));
    if(i==j) {row[i]|=first&last;return;}
    row[i]|=first;
    for(++i;i<j;++i) row[i]=~0u;
    row[j]|=last;
}

// Clip a convex silhouette in barycentric coordinates. z is signed distance
// along the light ray from the receiver back to the casting surface.
template<class Distance>
int clip(const V* src,V* dest,int n,Distance distance) {
    if(n<3) return 0;
    V a=src[n-1];
    float da=distance(a);
    int k=0;
    for(int i=0;i<n;++i) {
        V b=src[i];
        float db=distance(b);
        if((da<0)!=(db<0)) dest[k++]=a+(b-a)*(da/(da-db));
        if(db>=0) dest[k++]=b;
        a=b; da=db;
    }
    return k;
}

// Project along the sun vector onto each of the actual road triangles.
// The view-space light has z=1. Points on the same ray have identical Q.
// This avoids a ray/triangle search per pixel and follows the road banking.
void receiver(V a,V b,V c,const V* shape,const Q* light,int n) {
    const V u=b-a,v=c-a;
    Q p=project(a),i=project(u),j=project(v);
    float det=i.x*j.y-j.x*i.y;
    if(det<.003f) return;
    float inv=1.f/det;
    // Four corners plus at most one new vertex per clipping plane.
    V f[10],g[10];
    for(int k=0;k<n;++k) {
        float x=light[k].x-p.x,y=light[k].y-p.y;
        float s=(x*j.y-y*j.x)*inv,t=(y*i.x-x*i.y)*inv;
        f[k]={s,t,shape[k].z-a.z-s*u.z-t*v.z};
    }
    n=clip(f,g,n,[](V v){return v.x;});
    n=clip(g,f,n,[](V v){return v.y;});
    n=clip(f,g,n,[](V v){return 1-v.x-v.y;});
    n=clip(g,f,n,[](V v){return v.z;});
    n=clip(f,g,n,[&](V h){return a.z+u.z*h.x+v.z*h.y-nearPlane;});
    if(n<3) return;
    Q screen[10];
    int first=height,last=0;
    for(int k=0;k<n;++k) {
        V world=a+u*g[k].x+v*g[k].y;
        float z=view.lens/world.z;
        screen[k]={view.cx+world.x*z,view.cy+world.y*z};
        int y=nearest(screen[k].y);
        if(y<first) first=y;
        if(y>last) last=y;
    }
    first=first<0?0:first;
    last=last>height?height:last;
    for(int y=first;y<last;++y) {
        float lo=width,hi=0;
        float sy=y+.5f;
        Q prev=screen[n-1];
        for(int k=0;k<n;++k) {
            const Q end=screen[k];
            if((prev.y>sy)!=(end.y>sy)) {
                float x=prev.x+(end.x-prev.x)*((sy-prev.y)/(end.y-prev.y));
                if(x<lo) lo=x;
                if(x>hi) hi=x;
            }
            prev=end;
        }
        mark(y,nearest(lo),nearest(hi));
    }
}

void shadow(V a,V b,V c,V d) {
    V shape[]={a,b,c,d};
    const int n=(c.x==d.x && c.y==d.y && c.z==d.z)?3:4;
    Q light[]={project(a),project(b),project(c),project(d)};
    Bounds hull=bounds(light,n);
    for(int m=0;m<total;++m) {
        const auto& strip=strips[m];
        const Bounds& q=strip.area;
        if(q.right<hull.left || q.left>hull.right || q.top>hull.bottom || q.bottom<hull.top) continue;
        const RoadEdge& l=road[strip.index];
        const RoadEdge& r=road[strip.index+1];
        if(l.mid.z>a.z+7 || l.mid.z<a.z-60) continue;
        V nearL=l.at(-apron),nearR=l.at(apron),farL=r.at(-apron),farR=r.at(apron);
        receiver(nearL,nearR,farR,shape,light,n);
        receiver(nearL,farR,farL,shape,light,n);
    }
}
} // namespace

void beginShadows(V sun,const RoadEdge* edges,int count,int base,bool enabled) {
    active=enabled;
    if(!enabled) return;
    memset(bits,0,sizeof bits);
    road=edges;
    // Use the unrounded direction. A single pixel of jitter on the solar
    // disc would otherwise move the tip of a long shadow by several metres.
    sunX=sun.x/sun.z;
    sunY=sun.y/sun.z;
    total=0;
    for(int i=0;i+1<count && total<20;++i) {
        const RoadEdge& a=edges[i];
        const RoadEdge& b=edges[i+1];
        if(a.mid.z>(trimEffects?34:55)) break;
        const int id=wrap(base+i);
        if(b.mid.z<-1 || (settings.course==0 && coastTunnel(id))) continue;
        Q ground[]={project(a.at(-apron)),project(a.at(apron)),
                    project(b.at(apron)),project(b.at(-apron))};
        strips[total++]={bounds(ground,4),i};
    }
}

void palmShadow(V foot,V top,V up,V across,float size) {
    if(!active || foot.z<2 || foot.z>(trimEffects?68:94)) return;
    const V wide=across*.032f;
    shadow(foot-wide,foot+wide,top+wide*.60f,top-wide*.60f);
    // Tapered silhouettes follow the same eight radial leaf directions as
    // the 3D crown. Keep blades broad enough to survive a 240px display.
    V along=unit(cross(up,across));
    constexpr float dx[]={1,.71f,0,-.71f,-1,-.71f,0,.71f};
    for(int k=0;k<8;k+=trimEffects || foot.z>68?2:1) {
        V axis=across*(dx[k]/halfRoad)+along*dx[(k+2)&7];
        V mid=top+axis*(size*.26f)+up*(k&1?.05f:.85f);
        V tip=top+axis*(size*.50f)-up*(k&1?1.80f:.35f);
        V side=cross(axis,up)*.42f;
        const V edge=mid-side-up*.55f;
        shadow(top,mid+side,edge,edge);
        shadow(mid+side,tip,edge,edge);
    }
}
void villaShadow(V p,V right,V up,V front,float h) {
    if(!active || p.z<3 || p.z>90) return;
    V w=right*3.28f,d=front*2.48f;
    V ridge=p+up*(h+1.35f);
    for(int s=-1;s<=1;s+=2) {
        V base=p+d*float(s), eave=base+up*h;
        shadow(base-w-up,base+w-up,eave+w,eave-w);
        shadow(eave-w,eave+w,ridge+w,ridge-w);
        V wall=p+w*float(s);
        shadow(wall-d-up,wall+d-up,wall+d+up*h,wall-d+up*h);
    }
}
void lighthouseShadow(V p,V up) {
    if(!active || p.z<4 || p.z>96) return;
    V x{1,0,0}, crown=p+up*11.5f;
    shadow(p-x*1.8f,p+x*1.8f,crown+x*1.24f,crown-x*1.24f);
    shadow(crown-x*1.7f,crown+x*1.7f,p+up*14.7f,p+up*14.7f);
}

void vehicleShadow(const Frame& f) {
    if(!active || f.pos.z<1.45f || f.pos.z>(trimEffects?15:36)) return;
    // Project the rear, cabin and both flanks as a single silhouette.
    // The overlap mask also clips the shadow against the luminous pads.
    auto p=[&](float x,float y,float z){return f.at(x,y,z);};
    shadow(p(-1,0,-1.94f),p(1,0,-1.94f),p(1,.83f,-1.94f),p(-1,.83f,-1.94f));
    shadow(p(-.99f,.81f,-1.94f),p(.99f,.81f,-1.94f),p(.71f,1.32f,-.69f),p(-.71f,1.32f,-.69f));
    for(int j=-1;j<=1;j+=2) {
        float x=j*1.05f;
        shadow(p(x,0,-1.94f),p(x,0,1.82f),p(x,.69f,1.82f),p(x,.82f,-1.94f));
    }
}

void maskShadows() {
    const uint8_t* mask=pavingMask();
    const bool space=settings.course==orbitCourse;
    for(int y=0;y<height;++y) for(int i=0;i<words;++i) {
        uint32_t word=bits[y][i];
        while(word) {
            int x=__builtin_ctz(word);
            Color c=pixels[y*width+i*32+x];
            if(!((mask[c>>3]>>(c&7))&1) && (space || (c!=coastWhite && c!=coastYellow && c!=coastRed &&
               c!=coastInland && c!=coastShore && c!=coastShoulderA && c!=coastShoulderB)))
                bits[y][i]&=~(1u<<x);
            word&=word-1;
        }
    }
}

void applyShadows(int strength) {
    // One softer boundary pixel and a cooler core, keeping the asphalt
    // grain, lane paint and wet highlights readable through the shade.
    const Color tint=settings.course==orbitCourse?rgb(0x05091d):rgb(0x101038);
    const int umbra=(14*strength)>>5, edge=(9*strength)>>5;
    for(int y=0;y<height;++y) for(int i=0;i<words;++i) {
        uint32_t word=bits[y][i];
        if(!word) continue;
        uint32_t core=word & ((word<<1)|(i?bits[y][i-1]>>31:0))
                           & ((word>>1)|(i+1<words?bits[y][i+1]<<31:0));
        if(y>0) core&=bits[y-1][i];
        if(y+1<height) core&=bits[y+1][i];
        while(word) {
            int x=__builtin_ctz(word);
            Color& dst=pixels[y*width+i*32+x];
            dst=blend565(dst,tint,core&(1u<<x)?umbra:edge);
            word&=word-1;
        }
    }
}
} // namespace rush
