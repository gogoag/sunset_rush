#include "orbit.h"
#include "optics.h"
#include <stddef.h>

#ifdef __XTENSA__
#include "sdkconfig.h"
#endif

namespace rush {
namespace {
using namespace orbitAtlas;
struct SkyRow {
    const char* tile;
    const Color* palette;
    uint32_t u,v,du,dv;
};
static_assert(w==1024 && h==256,"Orbital texture layout");
void sampleRow(Color* dest,int n,const SkyRow& row) {
    uint32_t u=row.u,v=row.v;
    for(int x=0;x<n;++x) {
        unsigned i=u>>16,j=v>>16;
        unsigned offset=((j&240)<<10)|((i&1008)<<4)|((j&15)<<4)|(i&15);
        dest[x]=row.palette[uint8_t(row.tile[offset])];
        u+=row.du;
        v+=row.dv;
    }
}
#if defined(__XTENSA__) && CONFIG_IDF_TARGET_ESP32S3
extern "C" void rush_orbit_row(Color*,int,const SkyRow*);
static_assert(sizeof(SkyRow)==24 && offsetof(SkyRow,u)==8 && offsetof(SkyRow,dv)==20,
              "SkyRow ABI");
bool useAsm;
#endif
void skyRow(Color* dest,int n,const SkyRow& row) {
#if defined(__XTENSA__) && CONFIG_IDF_TARGET_ESP32S3
    if(useAsm) {
        rush_orbit_row(dest,n,&row);
        return;
    }
#endif
    sampleRow(dest,n,row);
}
} // namespace

bool orbitAsmActive() {
#if defined(__XTENSA__) && CONFIG_IDF_TARGET_ESP32S3
    return useAsm;
#else
    return false;
#endif
}

bool orbitSelfTest() {
    using namespace orbitAtlas;
    // Reverse, diagonal, tile boundaries, and the yaw seam. The assembler
    // is disabled for this boot on any discrepancy with the C++ sampler.
    constexpr SkyRow rows[]={
        {atlas,colors,0x03fcb000u,0x00418000u,0x13400,0x7100},
        {atlas,colors,0x00113000u,0x00f40000u,0xfffee000u,0xffff2400u},
        {atlas,colors,0x01570000u,0x007f0000u,0x10000,0}
    };
#if defined(__XTENSA__) && CONFIG_IDF_TARGET_ESP32S3
    useAsm=true;
#endif
    constexpr int n=53;
    Color ref[n],test[n+2];
    bool ok=true;
    for(auto row:rows) {
        test[0]=test[n+1]=0xbada;
        sampleRow(ref,n,row);
        for(int i=0;i<n;++i) test[i+1]=Color(~ref[i]);
        skyRow(test+1,n,row);
        for(int i=0;i<n;++i) ok &= test[i+1]==ref[i];
        ok &= test[0]==0xbada && test[n+1]==0xbada;
    }
#if defined(__XTENSA__) && CONFIG_IDF_TARGET_ESP32S3
    useAsm=ok;
#endif
    return ok;
}

namespace {
constexpr Color discColor=rgb(0xfffcf5),discEdge=rgb(0xfff7dc);
struct Emission {
    Color light[256]{};
    constexpr Emission() {
        for(unsigned i=0;i<256;++i) {
            unsigned g=(i*(150+100*i/255))/255;
            unsigned b=(i*(72+157*i/255))/255;
            light[i]=Color((i>>3)<<11|(g>>2)<<5|(b>>3));
        }
    }
};
constexpr Emission emission;
Color radiance(Color c,unsigned intensity) {return addLight(c,emission.light[intensity]);}

// Resolve the planet limb in the same screen coordinates as the atlas.
// The opaque body blocks the disc. A narrow layer of forward-scattered
// light spills across the atmosphere and tapers out on the night side.
void star(P p,float bx,float by,float daylight,float clearance) {
    using namespace orbitAtlas;
    constexpr int halo=coronaRadius;
    if(p.x< -halo || p.x>=width+halo || p.y< -halo || p.y>=height+halo || clearance<=-12) return;
    const int cx=nearest(bx*16), cy=nearest(by*16);
    const int gain=nearest((100+156*daylight)*limit((clearance+12)/6,0,1));
    const int lo=p.x<halo?-p.x:-halo,hi=p.x+halo>=width?width-p.x-1:halo;
    for(int j=-halo;j<=halo;++j) {
        int y=p.y+j;
        if(unsigned(y)>=height) continue;
        const char* row=corona+(j+halo)*coronaSize+halo;
        const int ey=y*16-cy;
        const int limb=ey*ey-earthRadius*earthRadius*256;
        for(int i=lo;i<=hi;++i) {
            unsigned energy=uint8_t(row[i]);
            if(!energy) continue;
            int x=p.x+i;
            const int ex=x*16-cx;
            const int altitude=ex*ex+limb;
            Color& c=pixels[y*width+x];
            int d=i*i+j*j;
            if(altitude>=0 && d<=radius*radius) {
                c=d<(radius-1)*(radius-1)?discColor:discEdge;
                continue;
            }
            energy=energy*gain>>8;
            if(altitude<0) {
                int depth=-altitude/(2*earthRadius*256);
                if(depth>8) continue;
                energy=(energy*(9-depth)*(9-depth))>>7;
            }
            c=radiance(c,energy);
        }
    }
}
}

Sunrise orbitSky(float dx,float dz,float pitch,float cr,float sr) {
    using namespace orbitAtlas;
    const float bearing=atan2f(dx,dz)*(w/6.283185307f);
    // The far field follows the actual tangent of the orbit. It does not
    // breathe with boost FOV, steer left and right, or follow bumper shake.
    const float horizon=(race.mode==Mode::Garage || race.mode==Mode::Title?61:58)+pitch*78;
    const int centre=race.mode==Mode::Garage?179:120;
    const float nx=earthX-solarX,ny=earthY-solarY;
    const float distance=sqrtf(nx*nx+ny*ny);
    const float clearance=orbitClearance(race.dist);
    // Relative parallax between the near limb and the sun. A distant body
    // on the other side of the ring stays fixed against its star field.
    const float parallax=(earthRadius+clearance-distance)*limit((dz+.26f)*1.6f,0,1)/distance;
    const float offsetX=nx*parallax,offsetY=ny*parallax;
    const int c=nearest(cr*65536),s=nearest(sr*65536);
    int u=nearest(65536*(bearing-offsetX)-horizon*s)-centre*c+32768;
    int v=nearest(65536*(level-offsetY)-horizon*c)+centre*s+32768;
    // 16x16 tiles keep adjacent rows local in flash at high roll angles.
    for(int y=0;y<height;++y,u+=s,v+=c) {
        Color* row=pixels+y*width;
        int first=0,last=width;
        while(first<last && unsigned(v-first*s)>=h*65536u) ++first;
        while(last>first && unsigned(v-(last-1)*s)>=h*65536u) --last;
        if(first) span(y,0,first,0);
        if(last<width) span(y,last,width,0);
        if(first<last) skyRow(row+first,last-first,
            {atlas,colors,unsigned(u+first*c),unsigned(v-first*s),unsigned(c),unsigned(-s)});
    }
    float x=solarX-bearing;
    if(x>w/2) x-=w;
    const float y=solarY-level;
    float sx=centre+(x*cr-y*sr), sy=horizon+(x*sr+y*cr);
    float bx=sx+(nx+offsetX)*cr-(ny+offsetY)*sr;
    float by=sy+(nx+offsetX)*sr+(ny+offsetY)*cr;
    P center{nearest(sx),nearest(sy)};
    const float intensity=orbitDaylight(race.dist);
    star(center,bx,by,intensity,clearance);
    return {center,intensity};
}

void orbitFlare(Sunrise sun) {
    const P p=sun.center;
    constexpr int r=orbitAtlas::radius;
    if(sun.strength<=0 || p.x< -r || p.x>=width+r || p.y< -r || p.y>=height+r) return;
    // Meter only the visible photosphere, after the gate, road and cars.
    // Attach the ray to the centroid of the emerging sliver during eclipse.
    int area=0,offset=0;
    for(int j=-r;j<=r;++j) {
        int y=p.y+j;
        if(unsigned(y)>=height) continue;
        for(int i=-r;i<=r;++i) {
            int x=p.x+i;
            if(unsigned(x)>=width || i*i+j*j>r*r) continue;
            Color c=pixels[y*width+x];
            if(c==discColor || c==discEdge) {++area;offset+=j;}
        }
    }
    if(area<3) return;
    int y=p.y+offset/area;
    if(unsigned(y)>=height) return;
    // A single, long collimated glint. Keep the rest of space dark.
    const int reach=trimEffects?65:105;
    int peak=nearest(21*sqrtf(area/149.f));
    for(int i=-reach;i<=reach;++i) {
        int x=p.x+i;
        if(unsigned(x)>=width) continue;
        int d=reach-abs(i);
        const int k=peak*d*d/(reach*reach);
        if(!k) continue;
        Color& c=pixels[y*width+x];
        c=radiance(c,k*5);
        if(k>=9 && !trimEffects) {
            if(y>0) pixels[(y-1)*width+x]=radiance(pixels[(y-1)*width+x],k);
            if(y+1<height) pixels[(y+1)*width+x]=radiance(pixels[(y+1)*width+x],k);
        }
    }
    lensFlare({p.x,y},sqrtf(area/149.f),LensStyle::Orbit);
}
} // namespace rush
