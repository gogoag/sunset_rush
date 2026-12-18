#include "optics.h"
#include "reflections.h"

namespace rush {
namespace {
// Probe the actual striped sun after the terrain, bridge, palms and cars
// have been drawn. Each band has its own visibility, including at the edge
// of the LCD. Avoid a history buffer so pausing and rewinding are exact.
struct Exposure {
    int left, middle, right;
};

Exposure meter(const SunDisc& sun) {
    int seen[3]{}, total[3]{};
    const int r=sun.radius;
    for(int dy=-r+2;dy<=r-2;dy+=2) {
        if(SunDisc::slit(dy)) continue;
        const int y=sun.center.y+dy;
        const Color light=sun.palette[(r+dy)*6/r];
        for(int dx=-r+2;dx<=r-2;dx+=2) {
            if(dx*dx+dy*dy>(r-1)*(r-1)) continue;
            const int x=sun.center.x+dx;
            const int band=dx < -r/3 ? 0 : dx>r/3 ? 2 : 1;
            // Weight the lower rim so narrow silhouettes can interrupt a ray.
            const int weight=dy>=0?3:2;
            total[band]+=weight;
            if(unsigned(x)<width && unsigned(y)<height && pixels[y*width+x]==light)
                seen[band]+=weight;
        }
    }
    auto fraction=[&](int i){return total[i]?seen[i]*256/total[i]:0;};
    return {fraction(0),fraction(1),fraction(2)};
}

// Screen blend with an amber light. Preserve white lines and sky highlights.
inline Color illuminate(Color c,int amount) {
#if defined(ARDUINO_ARCH_ESP32)
    c=__builtin_bswap16(c);
#endif
    const int r=c>>11,g=(c>>5)&63,b=c&31;
    const int red=r+(((31-r)*amount+128)>>8);
    const int green=g+(((63-g)*amount*3+512)>>10);
    const int blue=b+(((31-b)*amount*3+1024)>>11);
    c=Color((red<<11)|(green<<5)|blue);
#if defined(ARDUINO_ARCH_ESP32)
    c=__builtin_bswap16(c);
#endif
    return c;
}

// 8.8 fixed-point screen coordinates. A bundle has a straight centre line,
// widening edges and a smooth falloff along and across the beam.
void shaft(P start,int slope,int spread,int reach,int strength) {
    if(strength<4) return;
    int center=start.x*256;
    const int inv=4096/reach;
    for(int d=0;d<reach;++d,center+=slope) {
        const int y=start.y+d;
        if(y>=height) break;
        if(y<0) continue;
        const int t=(d*inv)>>4;
        int gain=strength*(256-t)*(384-t)>>17;
        if(d<12) gain=gain*d/12;
        if(gain<4) continue;
        const int radius=4*256+d*spread;
        int l=(center-radius+255)>>8, end=(center+radius)>>8;
        if(end<0 || l>=width) continue;
        if(l<0) l=0;
        if(end>=width) end=width-1;
        int step=65536/radius;
        int u=((l*256-center)*step)>>8;
        Color* row=pixels+width*y;
        for(int x=l;x<=end;++x,u+=step) {
            const int v=256-((u*u)>>8);
            const int alpha=gain*v*v>>16;
            if(alpha>=4) row[x]=illuminate(row[x],alpha);
        }
    }
}

void glimmer(P p,int strength) {
    // Diffraction across the low sun. A fine core and soft near halo.
    for(int j=-2;j<=2;++j) {
        const int y=p.y+j;
        if(unsigned(y)>=height) continue;
        int half=j==0?67:abs(j)==1?45:31;
        for(int i=-half;i<=half;++i) {
            const int x=p.x+i;
            if(unsigned(x)>=width) continue;
            int v=half-abs(i);
            int a=strength*v/(half*(1+abs(j)*2));
            if(a<4) continue;
            Color& c=pixels[y*width+x];
            c=illuminate(c,a);
        }
    }
}
} // namespace

float sunsetLight(const SunDisc& sun) {
    if(!sun.palette || sun.radius<3) return 0;
    const Exposure e=meter(sun);
    const P origin=sun.center;
    const int visible=(e.left+2*e.middle+e.right)/4;
    if(visible<12) return 0;
    // The sun and its shafts share one projected centre, including during
    // steering, a crest, the garage orbit and the speed-dependent lens zoom.
    int offset=origin.x-width/2;
    const int axis=-offset*2-nearest(limit(offset*.055f,-1,1)*136);
    const int r=sun.radius;
    shaft({origin.x-r/3,origin.y+3},axis-123,63,5*r,100*e.left/256);
    shaft({origin.x,origin.y+4},axis,47,6*r,117*e.middle/256);
    shaft({origin.x+r/3,origin.y+3},axis+132,58,5*r,74*e.right/256);
    if(!trimEffects) {
        shaft({origin.x-r/2,origin.y+2},axis-230,24,4*r,73*e.left/256);
        shaft({origin.x+r/2,origin.y+3},axis+290,33,4*r,59*e.right/256);
        glimmer({origin.x,origin.y+6},visible*69/256);
    }
    return visible*(1.f/256);
}

namespace {
// Project the iris on the line connecting the bright source and optical
// centre. Angular position rotates the iris, field angle foreshortens it.
// Distances to the six/eight sides are in 8.8 pixels. The soft boundary
// keeps small, translucent outlines from blinking during a one-pixel pan.
struct LensAxis {
    float sx,sy,vx,vy,field;
    int nx,ny,exposure;
    bool coast;

    void iris(float t,float radius,unsigned tint,int gain,bool octagon=false) const {
        const float size=radius*(.87f+.42f*field);
        const int cx=nearest(256*(sx+t*vx)),cy=nearest(256*(sy+t*vy));
        const int extent=nearest(size*1.21f+1);
        const int x0=cx>>8,y0=cy>>8;
        if(x0+extent<0 || x0-extent>=width || y0+extent<0 || y0-extent>=height) return;
        const int r=nearest(size*256),squeeze=256+nearest(field*83);
        const int amount=gain*exposure;
        if(amount<20) return;
        // Let the warm reflections fade towards their centres. On RGB565
        // a uniform fill would blink on/off across the whole aperture at once.
        const int body=coast?174:144,fade=coast?(120<<12)/r:0;
        for(int y=y0-extent;y<=y0+extent;++y) {
            if(unsigned(y)>=height) continue;
            int dy=y*256-cy;
            for(int x=x0-extent;x<=x0+extent;++x) {
                if(unsigned(x)>=width) continue;
                int dx=x*256-cx;
                int u=(abs(dx*nx+dy*ny)>>8)*squeeze>>8;
                int v=abs(dy*nx-dx*ny)>>8;
                int d=octagon?((u+v)*181>>8):((u*128+v*222)>>8);
                if(d<u) d=u;
                if(octagon && d<v) d=v;
                int inset=r-d;
                if(inset<=-128) continue;
                int rim=inset<128?inset+128:inset<384?384-inset:0;
                int k=amount*(rim+body-((inset*fade)>>12))>>13;
                if(inset<0) k=k*(128+inset)>>7;
                if(k<=0) continue;
                unsigned red=(((tint>>16)*k+128)>>8),green=(((tint>>8&255)*k+64)>>7);
                unsigned blue=(((tint&255)*k+128)>>8);
                Color& c=pixels[y*width+x];
                c=addLight(c,Color((red<<11)|(green<<5)|blue));
            }
        }
    }
};
} // namespace

void lensFlare(P p,float exposure,LensStyle style) {
    if(exposure<=0) return;
    const float vx=view.cx-p.x,vy=height*.5f-p.y;
    const float len=sqrtf(vx*vx+vy*vy);
    if(len<3) return;
    const float field=limit(len/127,0,1);
    const bool coast=style==LensStyle::Coast;
    const int gain=nearest((coast?16:32)*exposure*(1-.47f*field));
    LensAxis axis{float(p.x),float(p.y),vx,vy,field,nearest(256*vx/len),nearest(256*vy/len),gain,coast};
    if(coast) {
        // Soft amber and peach reflections, with the widest beyond the car.
        axis.iris(.66f,6.5f,0xffdaa5,9);
        axis.iris(1.52f,6.2f,0xffbd93,10,true);
        if(!trimEffects) {
            axis.iris(.48f,2.8f,0xffefbc,11,true);
            axis.iris(1.73f,2.8f,0xffe7a5,11);
            axis.iris(2.16f,12.3f,0xffb887,7);
        }
        return;
    }
    axis.iris(.39f,2.4f,0x6dff92,14,true);
    axis.iris(.62f,5.5f,0x65baff,10);
    axis.iris(1.42f,4.6f,0xc488ff,9);
    if(!trimEffects) {
        axis.iris(.79f,8.2f,0xffc687,5,true);
        axis.iris(1.58f,1.9f,0x85e2ff,9,true);
        axis.iris(2.03f,12.8f,0xffaa58,4);
    }
}

// Rain on the camera lens.
namespace {
// A close-up bead images the scenery upside down. Bend the ray more at
// the edge of the cap. Both displacements are relative to its centre.
struct Tap {
    int16_t dst,src;
    int8_t rim;
    uint8_t opacity;
};
constexpr int radius=5;
constexpr int tapCount() {
    int n=0;
    for(int r=2;r<=radius;++r)
        for(int y=-r;y<=r;++y) for(int x=-r;x<=r;++x)
            n+=x*x+y*y<=r*r+r/2;
    return n;
}
struct Caps {
    Tap taps[tapCount()]{};
    int start[radius+2]{};
    constexpr Caps() {
        int n=0;
        for(int r=2;r<=radius;++r) {
            start[r]=n;
            for(int y=-r;y<=r;++y) for(int x=-r;x<=r;++x) {
                const int d=x*x+y*y,rr=r*r+r/2;
                if(d>rr) continue;
                const int angle=32*d/rr;
                const int bend=27+angle*21/32;
                const int sx=-x*bend/16, sy=-y*bend/16-1;
                int light=2;
                if(angle>20) light=y>0?19:-16;
                else if(angle>11) light=y>0?8:-7;
                // The white glint tracks a wet, convex upper lip.
                if(x==-(r+1)/3 && y==1-r) light=32;
                else if(x==1-(r+1)/3 && y==1-r && r>=3) light=25;
                else if(y==r-1 && x==r/3) light=29;
                taps[n++]={int16_t(y*width+x),int16_t(sy*width+sx),
                           int8_t(light),uint8_t(light==32?32:angle>28?24:26)};
            }
        }
        start[radius+1]=n;
    }
};
constexpr Caps caps;

void refract(int x,int y,int r,int alpha) {
    // The largest tap reaches 15 pixels horizontally, 16 vertically.
    if(x<16 || x>=width-16 || y<16 || y>=height-16 || alpha<=0) return;
    Color* center=pixels+y*width+x;
    const Color neon=x<width/2?rgb(0x69e7ff):rgb(0xffa3de);
    const Color shine=blend565(neon,center[-2*r*width+r],8);
    // Gather first so a refracted ray never reads a pixel it just wrote.
    Color samples[(radius*2+1)*(radius*2+1)];
    const Tap* t=caps.taps+caps.start[r];
    const int n=caps.start[r+1]-caps.start[r];
    for(int i=0;i<n;++i) samples[i]=center[t[i].src];
    for(int i=0;i<n;++i) {
        const Tap& p=t[i];
        Color& dst=center[p.dst];
        const Color glass=p.rim<0?blend565(samples[i],rgb(0x090e28),-p.rim):
            blend565(samples[i],p.rim==32?0xffff:shine,p.rim);
        dst=blend565(dst,glass,p.opacity*alpha>>5);
    }
}

// Surface tension leaves a narrow film above a sliding bead. Borrow the
// scenery from just beside the wet track rather than painting a solid line.
void runoff(int x,int y,int r,int dir,int fall,int alpha) {
    const int length=fall<15?fall:15;
    for(int i=0;i<length;++i) {
        const int cy=y-r-1-i;
        if(cy<1 || cy>=height) break;
        const int cx=x-dir*(i/6);
        Color* wet=pixels+cy*width+cx;
        const int opacity=alpha*(length-i)/30;
        wet[0]=blend565(wet[0],wet[-3],opacity);
        wet[1]=blend565(wet[1],wet[4],opacity);
        if(i<3) {
            wet[0]=blend565(wet[0],rgb(0x182455),opacity);
            wet[-1]=blend565(wet[-1],rgb(0x9ad9ff),opacity);
        }
    }
}

// Stagger the larger drops along the edges to keep the racing line clear.
struct Seat {uint8_t x,y,r;};
constexpr Seat seats[]={
    {34,19,5},{176,36,4},{64,51,4},{211,15,5},{110,15,3},
    {203,72,3},{28,66,3},{80,22,2},{157,10,2},{49,77,2},
    {185,16,2},{180,62,3}
};
} // namespace

void rainLens(bool inside) {
    if(inside) return;
    const bool demo=race.mode==Mode::Title || race.mode==Mode::Garage;
    // Distance integrates the effect of speed, avoiding jumps on braking.
    // No private timer or particle positions to restore after a pause.
    const unsigned clock=demo?race.timer:race.elapsed+unsigned(race.dist*10.f);
    const unsigned count=trimEffects?5:sizeof seats/sizeof seats[0];
    for(unsigned i=0;i<count;++i) {
        const Seat& seat=seats[i];
        const unsigned t=clock+(i*971+523)%2951;
        const unsigned life=2330+((i*1139)%1600);
        const int age=int((t%life)*256/life);
        if(age>224) continue;
        const unsigned seed=(t/life+17*i+7)*2654435761u;
        const int dir=seat.x<width/2?-1:1;
        const int fall=age>88?(age-88)*(age-88)/740:0;
        const int x=seat.x+int(seed>>28)-7+dir*(fall/6);
        const int y=seat.y+6+int((seed>>9)&7)+age/40+fall;
        const int opacity=age<16?age*2:age>192?224-age:32;
        refract(x,y,seat.r,opacity);
        if(fall>1 && seat.r>2 && !trimEffects) {
            runoff(x,y,seat.r,dir,fall,opacity);
            if(fall>10) refract(x-dir*(fall/7),y-fall,2,opacity/2);
        }
    }

    // Minute, low-contrast beads in the gaps between larger drops.
    for(unsigned i=1;i<=(trimEffects?7u:18u);++i) {
        const unsigned t=clock+611*i;
        const unsigned seed=(t/1920+i*31)*2246822519u;
        const int age=int(t%1920)/30;
        const int x=4+int(seed%231);
        const int y=10+int((seed>>9)%(x>78 && x<162?21:94))+age*age/510;
        const int light=(age<32?age:63-age)*2/3;
        Color* c=pixels+y*width+x;
        c[0]=blend565(c[0],0xffff,light);
        c[width]=blend565(c[width],rgb(0x161537),light);
        c[width+1]=blend565(c[width+1],c[-3*width-2],light);
    }
}

// Hot exhaust refracting the image behind each car.
namespace {
constexpr int8_t wave[32]={
    0,3,6,9,11,13,15,16,16,16,15,13,11,9,6,3,
    0,-3,-6,-9,-11,-13,-15,-16,-16,-16,-15,-13,-11,-9,-6,-3
};

inline Color swapPanel(Color c) {
#ifdef ARDUINO_ARCH_ESP32
    return __builtin_bswap16(c);
#else
    return c;
#endif
}

// The boost flame has a cyan envelope and a white core. Protect both
// even where tailGlow has already mixed them with the surrounding light.
inline bool jetPixel(Color c) {
    c=swapPanel(c);
    return (c&0x7e0)>=0x500 && (c&31)>=20;
}

// A small gain where the ripples focus light. Keep the sampled colour,
// leaving bright highlights alone to prevent carries between RGB565 lanes.
inline Color focused(Color c) {
    c=swapPanel(c);
    if(!(c&0x8410)) c+=((c&0xe79c)>>2);
    return swapPanel(c);
}

// The two projected points lie on the same axis as the tailpipe and jet.
// Sample only *later* rows, so the plume can refract the live framebuffer
// in place without reading back its own previous displacements.
void plume(P a,P b,int radius,int heat,unsigned phase,unsigned ripple,bool jet) {
    const int span=b.y-a.y;
    if(span<3 || a.y>=height-2 || b.y<=0) return;
    const int slope=(b.x-a.x)*256/span;
    const int step=4096/span;
    const int n=span<height-2-a.y?span:height-2-a.y;
    for(int j=a.y<0?-a.y:1;j<n;++j) {
        const int t=j*step;
        const int curl=wave[(phase-3*j)&31],eddy=wave[(ripple-5*j)&31];
        const int center=a.x+((j*slope+128)>>8)+(curl+eddy)/15;
        const int r=radius+((t*radius)>>12);
        const int power=heat*(4096-((t*t)>>12))>>12;
        const int gain=power*256/r;
        const int dx=((2*curl+eddy)*heat)/256;
        const bool focus=wave[(ripple-5*j+8)&31]+wave[(phase-3*j+8)&31]>10;
        const int dy=eddy>0?1:2;
        Color* row=pixels+(a.y+j)*width;
        for(int i=1-r;i<r;++i) {
            const int x=center+i;
            if(unsigned(x)>=width || unsigned(x+dx)>=width) continue;
            const Color bent=row[dy*width+x+dx];
            Color& dst=row[x];
            if(jet && jetPixel(dst)) continue;
            int amount=(gain*(r-abs(i)))>>8;
            if(jet && jetPixel(bent)) amount>>=2;
            dst=blend565(dst,focus?focused(bent):bent,amount);
        }
    }
}
} // namespace

void exhaustHaze(const Frame& f,bool player) {
    if(!player && (trimEffects || f.pos.z<7.5f || f.pos.z>13.f)) return;
    const bool demo=race.mode==Mode::Title || race.mode==Mode::Garage;
    const bool jet=player && race.boost;
    const unsigned ms=demo?race.timer:race.elapsed;
    const int heat=!player?17:jet?32:race.brake?10:demo?22:12+int(limit(race.speed*.33f,0,17));
    const float reach=.40f+heat*(trimEffects?.029f:.049f);
    for(int sign=-1;sign<=1;sign+=2) {
        const V outlet=f.at(sign*.57f,.08f,-1.96f);
        const V tip=outlet-f.forward*reach;
        if(outlet.z<nearPlane || tip.z<nearPlane) continue;
        const int radius=nearest(limit(view.lens*(.11f+.005f*heat)/outlet.z,2,7));
        const unsigned seed=sign<0?7:23;
        plume(view.screen(outlet),view.screen(tip),radius,heat,
              ms/16+seed,ms/9+seed*3,jet);
    }
}
} // namespace rush
