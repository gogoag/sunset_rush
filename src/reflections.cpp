#include "reflections.h"
#include <stddef.h>

#ifdef __XTENSA__
#include "sdkconfig.h"
#endif

namespace rush {
namespace {
// Exclude hits at the reflecting surface itself.
constexpr float nearT = .0001f;
#if defined(__XTENSA__) && CONFIG_IDF_TARGET_ESP32S3
struct Limits { float farT, nearT; };
static_assert(sizeof(V) == 12 && offsetof(V,y) == 4 && offsetof(V,z) == 8, "V layout");
static_assert(sizeof(Ray) == 24 && offsetof(Ray,dir) == 12, "Ray layout");
static_assert(sizeof(Sphere) == 16 && offsetof(Sphere,radius) == 12, "Sphere layout");
static_assert(sizeof(RayHit) == 8 && offsetof(RayHit,index) == 4, "RayHit layout");
static_assert(offsetof(Limits,nearT) == 4, "Limits layout");
extern "C" void rush_trace_rays(RayHit*, const Ray*, int, const Sphere*, int, const Limits*);
bool useAsm;
#endif

RayHit reference(const Ray& ray, const Sphere* spheres, int n, float farT) {
    RayHit hit{farT,-1};
    for (int i=0; i<n; ++i) {
        const Sphere& s=spheres[i];
        if (s.radius<=0) continue;
        const V d=s.center-ray.origin;
        const float along=dot3(d,ray.dir);
        // Project onto the line first. This retains precision for tiny lights
        // in the distance compared to subtracting two large squared lengths.
        const V offset=d-ray.dir*along;
        const float h2=s.radius*s.radius-dot3(offset,offset);
        if (h2<0) continue;
        const float h=sqrtf(h2);
        float t=along-h;
        if (t<=nearT) t=along+h;
        if (t>nearT && t<hit.t) hit={t,i};
    }
    return hit;
}
} // namespace

bool rayAsmActive() {
#if defined(__XTENSA__) && CONFIG_IDF_TARGET_ESP32S3
    return useAsm;
#else
    return false;
#endif
}

void traceRays(RayHit* out, const Ray* rays, int n, const Sphere* spheres,
               int sphereCount, float maxDistance) {
    if (n<=0) return;
    if (sphereCount<=0) {
        for (int i=0; i<n; ++i) out[i]={maxDistance,-1};
        return;
    }
#if defined(__XTENSA__) && CONFIG_IDF_TARGET_ESP32S3
    if (useAsm) {
        const Limits limits{maxDistance,nearT};
        rush_trace_rays(out,rays,n,spheres,sphereCount,&limits);
        return;
    }
#endif
    for (int i=0; i<n; ++i) out[i]=reference(rays[i],spheres,sphereCount,maxDistance);
}

bool raySelfTest() {
    constexpr Sphere scene[]={
        {{0,0,14},2}, {{0,0,6},1}, {{3,4,0},1.5f}, {{0,0,-2},.5f}
    };
    constexpr Ray rays[]={
        {{0,0,0},{0,0,1}}, {{0,0,0},{0,0,-1}}, {{1,0,0},{0,0,1}},
        {{0,0,0},{.6f,.8f,0}}, {{0,.4f,6},{1,0,0}}, {{-5,0,0},{0,1,0}},
        {{0,0,8},{0,0,1}}, {{0,0,5},{0,0,1}}, {{.4f,.7f,2.5f},{0,0,1}}
    };
    constexpr int n=sizeof(rays)/sizeof(rays[0]);
    constexpr int m=sizeof(scene)/sizeof(scene[0]);
    constexpr int expected[n]={1,3,1,2,1,-1,0,1,1};
    RayHit hits[n+2]{};
    hits[0]=hits[n+1]={42,100};
#if defined(__XTENSA__) && CONFIG_IDF_TARGET_ESP32S3
    useAsm=true;
#endif
    traceRays(hits+1,rays,n,scene,m,20.f);
    bool ok=hits[0].t==42 && hits[0].index==100 &&
            hits[n+1].t==42 && hits[n+1].index==100;
    for (int i=0; i<n; ++i) {
        RayHit hit=hits[i+1];
        RayHit ref=reference(rays[i],scene,m,20.f);
        ok &= hit.index==expected[i] && hit.index==ref.index &&
              fabsf(hit.t-ref.t)<.0001f;
    }
    traceRays(hits,rays,1,scene,m,4.f);
    ok &= hits[0].t==4.f && hits[0].index==-1;
#if defined(__XTENSA__) && CONFIG_IDF_TARGET_ESP32S3
    useAsm=ok;
#endif
    return ok;
}

int raySamples;
namespace {
constexpr Color surfaces[][8]={
    {rgb(0x38375a),rgb(0x423e62),rgb(0x514966),rgb(0x4c4366),
     rgb(0x605275),rgb(0x695878),rgb(0x8b6685),rgb(0x826484)},
    {rgb(0x1d1b43),rgb(0x24214b),rgb(0x30295b),rgb(0x332b62),
     rgb(0x403669),rgb(0x483773),rgb(0x624783),rgb(0x624680)},
    {rgb(0x415474),rgb(0x4b5f7a),rgb(0x587292),rgb(0x5b7190),
     rgb(0x6984a2),rgb(0x6682a2),rgb(0x849fba),rgb(0x819db7)},
    {rgb(0x172943),rgb(0x1e324e),rgb(0x253d60),rgb(0x2a4164),
     rgb(0x48618a),rgb(0x39597f),rgb(0x506689),rgb(0x59739b)}
};
static_assert(sizeof(surfaces)/sizeof(*surfaces)==courses);
constexpr Color treads[][2]={
    {rgb(0x332f50),rgb(0x393659)}, {rgb(0x161638),rgb(0x211e48)}, {rgb(0x364863),rgb(0x405472)},
    {rgb(0x16213e),rgb(0x142c47)}
};
constexpr Color edges[]={rgb(0x302e51),rgb(0x11112f),rgb(0x35405a),rgb(0x0c1933)};
constexpr Color unlit[]={rgb(0x30294e),rgb(0x282544),rgb(0x151631),rgb(0x252343)};

// Material lookup in native framebuffer order. Only visible road pixels can
// reflect, so lights behind a bend never paint on vehicles, curbs or the HUD.
struct Mask {
    uint8_t bits[8192]{};
    constexpr void add(Color c){bits[c>>3]|=uint8_t(1u<<(c&7));}
    constexpr Mask(bool space){
        for(int i=0;i<courses;++i) if ((i==orbitCourse)==space) {
            for(auto c:surfaces[i]) add(c);
            for(auto c:treads[i]) add(c);
            add(edges[i]);
        }
        if (!space) for(auto c:unlit) add(c);
    }
    bool road(Color c) const {return (bits[c>>3]>>(c&7))&1;}
};
constexpr Mask mask(false),orbitMask(true);
const Mask& activeMask() {return settings.course==orbitCourse?orbitMask:mask;}
constexpr int maxLamps=36, budget=960;
struct Light {
    Sphere sphere;
    V normal;
    float plane;
    Color tint;
    Reflection type;
};
Light lights[maxLamps];
int head,total;

// Material IDs live in the framebuffer until shadeRoad(). Record only
// visible asphalt here so a weak reflection won't erase the grain below it.
constexpr int glintRadius=3, glintWidth=2*glintRadius+1, maxGlints=2*(rivals+1);
struct Glint {
    int start;
    Color tint;
    uint8_t weight[3][glintWidth];
};
Glint glints[maxGlints];
int glintCount;

inline Color native(Color c) {
#ifdef ARDUINO_ARCH_ESP32
    return __builtin_bswap16(c);
#else
    return c;
#endif
}

// A disk around the virtual image bounds the search. Every actual sample
// starts on the local road plane, then travels in the reflected direction.
// Resolve several vertical rays per column and filter into an elongated
// highlight, like a wet or icy surface with microscopic grooves.
void image(const Light& light) {
    const V n=light.normal;
    const Sphere& sphere=light.sphere;
    const float h=dot3(sphere.center,n)-light.plane;
    const V mirrored=sphere.center-n*(2*h);
    if(mirrored.z<2.5f || h<=0 || light.plane>=-.08f) return;
    const P center=view.screen(mirrored);
    const float projected=sphere.radius*view.lens/mirrored.z;
    const bool glint=light.type==Reflection::Glint;
    const int r=int(limit(projected+.7f,1,glint?glintRadius:10));
    const int stretch=settings.course==1 ? 3 : 2;
    const int tail=glint?1:stretch*r+2;
    if (center.x< -r || center.x>=width+r || center.y<24 || center.y>=height+tail) return;
    constexpr int capacity=21*3;
    static Ray rays[capacity];
    static RayHit hits[capacity];
    static int columns[capacity];
    int count=0;
    const float inv=1.f/view.lens;
    for(int x=-r;x<=r;++x) {
        if (unsigned(x+center.x)>=width) continue;
        for(int j=-1;j<=1;++j) {
            const V d{(center.x+x-view.cx)*inv,(center.y-view.cy+j*projected*.58f)*inv,1};
            const float a=dot3(n,d);
            if(a>=-.01f) continue;
            const V origin=d*(light.plane/a);
            if(origin.z<=nearPlane || origin.z>=mirrored.z+sphere.radius) continue;
            rays[count]={origin,reflect(unit(d),n)};
            columns[count++]=x+r;
        }
    }
    if (!count || raySamples+count>budget) return;
    traceRays(hits,rays,count,&sphere,1,110);
    raySamples+=count;
    int levels[21]{};
    for(int i=0;i<count;++i) if (hits[i].index>=0) {
        const V v=rays[i].origin+rays[i].dir*hits[i].t-sphere.center;
        const float incidence=limit(-dot3(v,rays[i].dir)/sphere.radius,0,1);
        levels[columns[i]]+=3+int(incidence*5);
    }
    if(glint) {
        if(glintCount>=maxGlints) return;
        Glint& g=glints[glintCount++];
        g={};
        g.start=(center.y-1)*width+center.x-r;
        g.tint=light.tint;
        for(int j=0;j<3;++j) {
            if(unsigned(center.y+j-1)>=height) continue;
            for(int k=0;k<=2*r;++k) {
                if(unsigned(center.x+k-r)>=width || !levels[k]) continue;
                if(!activeMask().road(pixels[g.start+j*width+k])) continue;
                // Three vertical samples, at most 24 units. Peak mix 3/32.
                g.weight[j][k]=(levels[k]*(j==1?2:1)+8)>>4;
            }
        }
        return;
    }
    const int shift=int(race.dist*4);
    for(int j=-tail;j<=tail+tail/2;++j) {
        const int y=center.y+j;
        if(unsigned(y)>=height) continue;
        const int fade=24-(j<0?-j*24:j*16)/tail;
        const unsigned noise=unsigned(shift+y*5+center.x)*0x9e3779b9u;
        const int offset=int(noise>>30)-1;
        const int strength=fade*(settings.course==1?25:16)+int(noise>>26)-40;
        for(int k=0;k<=2*r;++k) if (levels[k]>0) {
            int x=center.x+k-r+(j*j<=1?0:offset);
            if(unsigned(x)>=width) continue;
            Color& c=pixels[y*width+x];
            if(!activeMask().road(c)) continue;
            int level=(levels[k]*strength)>>9;
            if(level>0) c=blend565(c,light.tint,level);
        }
    }
}
}

const uint8_t* pavingMask(){return activeMask().bits;}
Color blend565(Color a,Color b,int weight) {
    // Expand into two lanes with guard bits. The weight is in [0,32].
    auto expand=[](uint32_t c){return (c|(c<<16))&0x07e0f81fu;};
    uint32_t x=expand(native(a)),y=expand(native(b));
    x=(x+(((y-x)*unsigned(weight))>>5))&0x07e0f81fu;
    return native(Color(x|(x>>16)));
}
Color pavement(bool dark,int distance,int alternate) {
    return dark?unlit[alternate]:surfaces[settings.course][distance*2+alternate];
}
Color wear(bool dark,bool alternate){return dark?unlit[3]:treads[settings.course][alternate];}
Color shoulder(bool dark){return dark?unlit[2]:edges[settings.course];}
void beginLights() {head=total=glintCount=raySamples=0;}
void lamp(V source,V surface,V normal,float radius,Color color,Reflection type) {
    if (settings.quality<RayFX || source.z<2.35f || source.z>54 ||
        fabsf(source.x)>source.z*1.32f+radius) return;
    lights[head]={{source,radius},normal,dot3(surface,normal),color,type};
    head=(head+1)%maxLamps;
    if(total<maxLamps) ++total;
}
void reflectRoad() {
    // Last submitted is the player. Prioritize the closest reflections.
    for(int k=1;k<=total && raySamples<budget;++k)
        image(lights[(head+maxLamps-k)%maxLamps]);
}
void applyGlints() {
    for(int i=0;i<glintCount;++i) {
        const Glint& g=glints[i];
        for(int j=0;j<3;++j) for(int k=0;k<glintWidth;++k) {
            if(!g.weight[j][k]) continue;
            Color& c=pixels[g.start+j*width+k];
            c=blend565(c,g.tint,g.weight[j][k]);
        }
    }
}
} // namespace rush
