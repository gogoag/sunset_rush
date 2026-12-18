#include "surface.h"
#include "reflections.h"
#include "roadside.h"
#include "orbit.h"
#include <stddef.h>
#include <string.h>

#ifdef __XTENSA__
#include "sdkconfig.h"
#endif

namespace rush {
namespace {
#if defined(__XTENSA__) && CONFIG_IDF_TARGET_ESP32S3
static_assert(sizeof(ShadeRow)==20 && offsetof(ShadeRow,mask)==0 &&
              offsetof(ShadeRow,ramp)==4 && offsetof(ShadeRow,grain)==8 &&
              offsetof(ShadeRow,u)==12 && offsetof(ShadeRow,du)==16, "ShadeRow ABI");
extern "C" void rush_shade_row(uint16_t*, int, const ShadeRow*);
bool useAsm;
#endif

void reference(uint16_t* dest, int count, const ShadeRow& row) {
    uint32_t u=row.u;
    for (int x=0; x<count; ++x,u+=row.du) {
        const uint16_t c=dest[x];
        if (!(row.mask[c>>3] & (1u<<(c&7)))) continue;
        const unsigned base=((u>>16)&127u)*4;
        dest[x]=row.ramp[base+row.grain[(u>>14)&63]];
    }
}
} // namespace

bool shadeAsmActive() {
#if defined(__XTENSA__) && CONFIG_IDF_TARGET_ESP32S3
    return useAsm;
#else
    return false;
#endif
}

void shadeRow(uint16_t* dest, int count, const ShadeRow& row) {
    if (count<=0) return;
#if defined(__XTENSA__) && CONFIG_IDF_TARGET_ESP32S3
    if (useAsm) {
        rush_shade_row(dest,count,&row);
        return;
    }
#endif
    reference(dest,count,row);
}

bool shadeSelfTest() {
    // A compact read-only test pattern. Input colours are limited to 0..255
    // so only the first 32 mask bytes are needed on the device.
    struct Pattern {
        uint8_t mask[32]{};
        uint8_t grain[64]{};
        uint16_t ramp[512]{};
        constexpr Pattern() {
            for (int i=0;i<32;++i) mask[i]=uint8_t(0x81u+53*i);
            for (int i=0;i<64;++i) grain[i]=uint8_t((i*3+i/7)&3);
            for (int i=0;i<512;++i) ramp[i]=uint16_t(0xd000+i);
        }
    };
    static constexpr Pattern p;
    ShadeRow row{p.mask,p.ramp,p.grain,0xffffc000u,0x00034567u};
    constexpr int n=41;
    uint16_t expected[n], actual[n+2];
#if defined(__XTENSA__) && CONFIG_IDF_TARGET_ESP32S3
    useAsm=true;
#endif
    bool ok=true;
    for (int pass=0;pass<2;++pass) {
        actual[0]=actual[n+1]=0xa55a;
        for (int i=0;i<n;++i) actual[i+1]=expected[i]=uint8_t(i*47+pass);
        reference(expected,n,row);
        shadeRow(actual+1,n,row);
        ok &= actual[0]==0xa55a && actual[n+1]==0xa55a;
        ok &= pass ? actual[1]==1 : actual[1]==p.ramp[508+p.grain[63]];
        for (int i=0;i<n;++i) ok &= actual[i+1]==expected[i];
        row.u=0x107;
        row.du=0u-0x6412au;
    }
#if defined(__XTENSA__) && CONFIG_IDF_TARGET_ESP32S3
    useAsm=ok;
#endif
    return ok;
}

namespace {
// The projected road is coherent along a scanline. Interpolate one texture
// coordinate and one local footprint per line, keeping the inner loop integer.
struct Row {
    float left,right,z,along;
    bool tunnel;
};
Row spans[height];
float sun;

struct Texture {
    uint8_t data[128][64]{};
    constexpr Texture() {
        unsigned seed=73;
        for (auto& line:data) for(auto& v:line) {
            seed=seed*1664525u+1013904223u;
            unsigned a=seed>>27;
            v=a<2 ? 0 : a<16 ? 1 : a<30 ? 2 : 3;
        }
    }
};
constexpr Texture noise;

constexpr int bands=6;
Color ramps[bands*2][128*4];
bool ready[bands*2];

int distanceBand(float z) {
    return z<7.8f?0:z<11?1:z<16?2:z<23?3:z<37?4:5;
}

inline int weight(int x,int center,int radius) {
    int d=x-center;
    int base=radius-(d<0?-d:d);
    if (base<=0) return 0;
    return base*base*32/(radius*radius);
}

// Shade across the width in road coordinates. The look-up texture contains
// separate roughness samples, so the Xtensa loop never needs RGB divisions.
void prepare(int band,bool tunnel) {
    int key=band+(tunnel?bands:0);
    if(ready[key]) return;
    ready[key]=true;
    Color* row=ramps[key];
    const bool neon=tunnel || settings.course==1;
    const bool ice=settings.course==2 && !tunnel;
    const bool orbit=settings.course==orbitCourse;
    constexpr float metres[]={0,2,6,12,23,38};
    const float daylight=orbit?orbitDaylight(race.dist+metres[band]):1;
    const int lit=nearest(32*daylight);
    const Color base=neon?rgb(0x161635):ice?rgb(0x34475e):orbit?
        blend565(rgb(0x090d1c),rgb(0x1a2238),lit):rgb(0x342e48);
    const Color edge=neon?rgb(0x090b26):ice?rgb(0x1c304d):orbit?rgb(0x070e23):rgb(0x28213f);
    const Color sky=neon?rgb(0x523b8f):ice?rgb(0x94c9fa):orbit?
        blend565(rgb(0x25385e),rgb(0x556d96),lit):rgb(0x9e6e95);
    const Color haze=neon?rgb(0x7766b5):ice?rgb(0xe2efff):orbit?
        blend565(rgb(0x4a5b8a),rgb(0x89ade1),lit):rgb(0xed9496);
    const Color sunTint=ice?rgb(0xe9f7ff):orbit?rgb(0xffd19b):rgb(0xffb46d);
    const int center=64+nearest(sun*(.68f+.067f*band));
    // The two headlight pools spread apart at the nose, then merge into a
    // single soft cone ahead. The pool tracks steering and lateral position.
    const int driver=64+nearest(64*race.side+race.steering*(2+band*2));
    constexpr int head[]={0,6,13,9,4,0};
    constexpr int mist[]={0,0,1,2,4,7};
    constexpr int glint[]={6,9,11,14,15,12};
    for(int x=0;x<128;++x) {
        int side=x<64?63-x:x-64;
        int groove=(side+21)%42-21;
        int track=weight(groove<0?-groove:groove,10,6);
        Color c=blend565(base,sky,5+band*2);
        if(neon) {
            int neonL=weight(x,7,36)*13/32;
            int neonR=weight(x,120,36)*14/32;
            c=blend565(c,rgb(0x129fc0),neonL);
            c=blend565(c,rgb(0xe5319f),neonR);
            int light=weight(x,driver-8,14+5*band)+weight(x,driver+8,14+5*band);
            c=blend565(c,rgb(0xb4d9ff),head[band]*light/62);
        } else {
            int gloss=weight(x,center,ice?34:27);
            int spec=gloss*glint[band]/32;
            if(ice) spec=spec*2/3;
            if(orbit) {
                c=blend565(c,rgb(0x36b0f8),weight(side,55,20)*10/32);
                if(fabsf(sun)>=80) spec=0;
                else {
                    spec=(spec+weight(x,center,5+band)*band/14)*lit*int(80-fabsf(sun))/2600;
                }
            }
            c=blend565(c,sunTint,spec);
        }
        if(track>0 && !orbit) c=blend565(c,edge,track*7/32);
        if(side>52) c=blend565(c,edge,(side-52)*2);
        c=blend565(c,haze,mist[band]);
        row[x*4]=blend565(c,edge,orbit?2:6);
        row[x*4+1]=c;
        row[x*4+2]=blend565(c,sky,orbit?1:2);
        row[x*4+3]=blend565(c,orbit?rgb(0x98ceff):neon?rgb(0x9caeff):sunTint,orbit?1:neon?3:4);
    }
}
} // namespace

void beginSurface(float azimuth) {
    sun=azimuth;
    memset(spans,0,sizeof spans);
    memset(ready,0,sizeof ready);
}

void roadSection(V a,V b,V ar,V br,int id,bool dark) {
    if (b.z<=nearPlane || a.z>70) return;
    const float z0=a.z<nearPlane?nearPlane:a.z;
    const float dy=b.y-a.y,dz=b.z-a.z;
    if (dz<.02f) return;
    float ya=view.cy+view.lens*(a.y+dy*(z0-a.z)/dz)/z0;
    float yb=view.cy+view.lens*b.y/b.z;
    int top=nearest(limit(yb,0,height)),bottom=nearest(limit(ya,0,height));
    for(int y=top;y<bottom;++y) {
        float slope=(float(y-view.cy)+.5f)/view.lens;
        float denom=slope*dz-dy;
        if(fabsf(denom)<.0001f) continue;
        float t=limit((a.y-slope*a.z)/denom,0,1);
        V mid=a+(b-a)*t, across=ar+(br-ar)*t;
        if(mid.z<nearPlane) continue;
        float center=view.cx+mid.x*view.lens/mid.z;
        // First-order derivative of screen x across the tilted road section.
        float w=view.lens*(across.x-mid.x*across.z/mid.z)/mid.z;
        if(w<5 || center+w<0 || center-w>=width) continue;
        spans[y]={center-w,center+w,mid.z,(id+t)*segment,dark};
    }
}

void shadeRoad() {
    for(int y=0;y<height;++y) {
        const Row& r=spans[y];
        if(r.z<=0) continue;
        int left=nearest(limit(r.left,0,width)),right=nearest(limit(r.right,0,width));
        if(right<=left) continue;
        int band=distanceBand(r.z);
        prepare(band,r.tunnel);
        const float step=(128*65536.f)/(r.right-r.left);
        const unsigned u=unsigned((left+.5f-r.left)*step);
        int ty=int(r.along*6.0f)&127;
        ShadeRow row{pavingMask(),ramps[band+(r.tunnel?bands:0)],noise.data[ty],u,unsigned(step)};
        shadeRow(pixels+y*width+left,right-left,row);
    }
}

// A banked road can cross several depth bands in the same scanline. Clip
// each quad first, then interpolate (u/z,1/z) on its edges and recover u
// at the two ends of each visible run. The inner loop is still shadeRow.
void shadeOrbit(const RoadEdge* edges,int used,int base) {
    struct Vertex {V p; float u;};
    struct Hit {float x,w,uw;};
    const uint8_t* mask=pavingMask();
    for (int i=0;i+1<used;++i) {
        const RoadEdge& a=edges[i]; const RoadEdge& b=edges[i+1];
        if (a.mid.z>53) break;
        const Vertex q[]={{a.at(-1),0},{a.at(1),1},{b.at(1),1},{b.at(-1),0}};
        Hit e[6]; float h[6];
        int n=0;
        float top=height,bottom=0;
        auto append=[&](Vertex v) {
            float w=1/v.p.z;
            e[n]={view.cx+view.lens*v.p.x*w,w,v.u*w};
            h[n]=view.cy+view.lens*v.p.y*w;
            if(h[n]<top) top=h[n];
            if(h[n]>bottom) bottom=h[n];
            ++n;
        };
        Vertex prev=q[3];
        for (auto v:q) {
            if ((v.p.z<nearPlane)!=(prev.p.z<nearPlane)) {
                float k=(nearPlane-prev.p.z)/(v.p.z-prev.p.z);
                append({prev.p+(v.p-prev.p)*k,mix(prev.u,v.u,k)});
            }
            if(v.p.z>=nearPlane) append(v);
            prev=v;
        }
        const int last=nearest(limit(bottom,0,height));
        for (int y=nearest(limit(top,0,height));y<last;++y) {
            const float row=y+.5f;
            Hit l{10000,1,0},r{-10000,1,0};
            for(int k=0,j=n-1;k<n;j=k++) {
                if((h[j]>row)==(h[k]>row)) continue;
                const float t=(row-h[j])/(h[k]-h[j]);
                Hit x{mix(e[j].x,e[k].x,t),mix(e[j].w,e[k].w,t),mix(e[j].uw,e[k].uw,t)};
                if(x.x<l.x) l=x;
                if(x.x>r.x) r=x;
            }
            if(r.x<=l.x || r.x<0 || l.x>=width) continue;
            int lo=nearest(limit(l.x,0,width)), hi=nearest(limit(r.x,0,width));
            if(hi<=lo) continue;
            const float step=1/(r.x-l.x);
            auto coord=[&](int x) {
                float t=limit((x+.5f-l.x)*step,0,1);
                return nearest(127*65536*limit(mix(l.uw,r.uw,t)/mix(l.w,r.w,t),0,1));
            };
            const int u=coord(lo),du=hi-lo>1?(coord(hi-1)-u)/(hi-lo-1):0;
            int band=distanceBand(2/(l.w+r.w));
            prepare(band,false);
            int tex=(wrap(base+i)*30+y)&127;
            ShadeRow line{mask,ramps[band],noise.data[tex],unsigned(u),unsigned(du)};
            shadeRow(pixels+y*width+lo,hi-lo,line);
        }
    }
}

void lightHalo(P p,int radius,Color tint,int strength,bool streak) {
    if (radius<1 || strength<1 || p.x+radius<0 || p.x-radius>=width ||
        p.y+radius<0 || p.y-radius>=height) return;
    const int rr=radius*radius, gain=65536/rr;
    for(int j=-radius;j<=radius;++j) {
        const int y=p.y+j;
        if (unsigned(y)>=height) continue;
        const int reach=rr-j*j;
        int lo=p.x-radius<0?-p.x:-radius;
        int hi=p.x+radius>=width?width-1-p.x:radius;
        for(int i=lo;i<=hi;++i) {
            int t=reach-i*i;
            if(t<=0) continue;
            int w=t*gain>>8;
            int k=w*w*strength>>16;
            if (!k) continue;
            Color& c=pixels[y*width+p.x+i];
            c=blend565(c,tint,k);
        }
    }
    if(streak && unsigned(p.y)<height) {
        for(int i=-radius*2;i<=radius*2;++i) {
            if(unsigned(p.x+i)>=width) continue;
            int gainLine=weight(i,0,radius*2)*strength/40;
            Color& c=pixels[p.y*width+p.x+i];
            c=blend565(c,tint,gainLine);
        }
    }
}

void tailGlow(const Frame& f,bool player) {
    if(settings.quality!=Shader || f.pos.z<4 || f.pos.z>28 || (trimEffects && !player)) return;
    bool hot=player && race.brake;
    const bool jet=player && race.boost;
    for(int i=-1;i<=1;i+=2) {
        V led=f.at(.63f*i,.56f,-1.97f);
        if(led.z<=nearPlane) continue;
        P p=view.screen(led);
        int r=nearest(limit(view.lens*.32f/led.z,2,12));
        lightHalo(p,hot?r+2:r,hot?rgb(0xff7956):rgb(0xff1946),
                  hot?15:settings.course==1?10:7,true);
        if (jet) {
            V thrust=f.at(.57f*i,.18f,-2.36f);
            if (thrust.z>nearPlane) lightHalo(view.screen(thrust),9,rgb(0x24dfff),11,false);
        }
    }
}
} // namespace rush
