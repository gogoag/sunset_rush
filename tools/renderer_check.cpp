// g++ -std=c++17 -O2 -Wall -Wextra -Werror -ftrapv tools/renderer_check.cpp src/*.cpp -o build/renderer_check.exe
#ifdef NDEBUG
#undef NDEBUG
#endif
#include "../src/reflections.h"
#include "../src/surface.h"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>

namespace {
using namespace rush;
void rayBoundaries() {
    assert(raySelfTest());
    assert(!rayAsmActive()); // This executable checks the desktop reference.
    constexpr Ray ray{{1,2,3},{0,0,1}};
    constexpr Sphere s[]={
        {{1,2,-7},1}, {{1,2,3},0}, {{1,2,3},-1},
        {{1,2,15},2}, {{1,2,10},1}, {{1,2,10},1}
    };
    RayHit h{100,100};
    traceRays(&h,nullptr,0,nullptr,0);
    assert(h.index==100 && h.t==100);
    traceRays(&h,&ray,1,nullptr,0);
    assert(h.index==-1 && h.t==180);
    traceRays(&h,&ray,1,s,6);
    assert(h.index==4 && h.t==6);
    traceRays(&h,&ray,1,s,6,6.f);
    assert(h.index==-1 && h.t==6);
    const V d=reflect({0,.8f,.6f},{0,-1,0});
    assert(d.x==0 && d.y==-.8f && d.z==.6f);
    const Ray reflected{{0,0,0},d};
    const Sphere lamp{{0,-80,60},.15f};
    traceRays(&h,&reflected,1,&lamp,1);
    assert(h.index==0 && std::abs(h.t-99.85f)<.0001f);
}

// Independent double-precision quadratic including the actual direction norm.
RayHit oracle(const Ray& r,const Sphere* spheres,int count,float clip) {
    auto dot=[](V u,V v) {
        return double(u.x)*v.x + double(u.y)*v.y + double(u.z)*v.z;
    };
    double best=clip;
    int id=-1;
    for (int i=0;i<count;++i) {
        V d=r.origin-spheres[i].center;
        double radius=spheres[i].radius;
        double a=dot(r.dir,r.dir), b=2*dot(d,r.dir), c=dot(d,d)-radius*radius;
        double delta=b*b-4*a*c;
        if (delta<0) continue;
        double root=std::sqrt(delta);
        double t=(-b-root)/(2*a);
        if (t<=.0001) t=(-b+root)/(2*a);
        if (t>.0001 && t<best) {best=t;id=i;}
    }
    return {float(best),id};
}

unsigned seed=43919;
float sample(float distance) {
    seed=1664525u*seed+1013904223u;
    return (float(seed>>8)/8388608.f-1)*distance;
}

void stressRays() {
    constexpr int n=65, m=12;
    alignas(16) Ray rays[n];
    alignas(16) Sphere spheres[m];
    alignas(16) RayHit hits[n+2];
    int total=0, contacts=0;
    for (int pass=0;pass<3000;++pass) {
        int size=1+pass%n;
        int objects=1+pass%m;
        float range=70+sample(60);
        for (int j=0;j<objects;++j)
            spheres[j]={{sample(7),sample(4),50+sample(60)},2+sample(1.99f)};
        for (int i=0;i<size;++i) {
            const V origin{sample(5),sample(4),sample(10)};
            V target=spheres[i%objects].center;
            if (i&1) target=target+V{sample(7),sample(4),0};
            rays[i]={origin,unit(target-origin)};
        }
        hits[0]=hits[size+1]={13,17};
        traceRays(hits+1,rays,size,spheres,objects,range);
        assert(hits[0].t==13 && hits[0].index==17);
        assert(hits[size+1].t==13 && hits[size+1].index==17);
        for (int i=0;i<size;++i) {
            RayHit expect=oracle(rays[i],spheres,objects,range);
            assert(expect.index==hits[i+1].index);
            assert(std::abs(expect.t-hits[i+1].t)<.0001f);
            contacts+=expect.index>=0;
        }
        total+=size;
    }
    assert(contacts>0 && contacts<total);
    std::printf("Ray tests passed, %d rays (%d hits, %d misses).\n",
                total,contacts,total-contacts);
}

// Use only the natural alignment of each element, including the pixel buffer.
alignas(16) uint8_t maskStorage[8193], grainStorage[65];
alignas(16) uint16_t rampStorage[513];
uint8_t* const mask=maskStorage+1;
uint8_t* const grain=grainStorage+1;
uint16_t* const ramp=rampStorage+1;
unsigned rows, checkedPixels, shaded;

uint16_t pixel(uint16_t c,bool swap) {
    return swap ? uint16_t(c>>8 | c<<8) : c;
}

void checkRow(int n, int offset, uint16_t start, bool swap, uint32_t u, uint32_t du) {
    alignas(16) uint16_t dest[256], expected[256];
    std::fill_n(dest,256,0x5aef);
    for (int x=0;x<n;++x) dest[offset+x]=pixel(uint16_t(start+x),swap);
    std::copy_n(dest,256,expected);
    for (int x=0;x<n;++x) {
        uint16_t& c=expected[offset+x];
        if ((mask[c/8]>>(c%8))%2==0) continue;
        // Compute each coordinate independently, including backwards steps.
        const auto pos=uint32_t(uint64_t(u)+uint64_t(du)*x);
        const unsigned texel=pos/65536%128;
        const unsigned variant=grain[pos/16384%64];
        c=ramp[texel*4+variant];
        ++shaded;
    }
    ShadeRow row{mask,ramp,grain,u,du};
    shadeRow(dest+offset,n,row);
    assert(std::equal(dest,dest+256,expected));
    assert(row.u==u && row.du==du);
    ++rows;
    checkedPixels+=n;
}

void checkShading() {
    assert(shadeSelfTest());
    assert(!shadeAsmActive()); // Desktop reference.
    shadeRow(nullptr,0,{});
    shadeRow(nullptr,-1,{});

    for (bool swap : {false,true}) {
        for (int i=0;i<512;++i) ramp[i]=pixel(uint16_t(0x8001u+2027*i),swap);
        for (int i=0;i<64;++i) grain[i]=uint8_t((i+2*(i/5))%4);
        for (int pattern=0;pattern<4;++pattern) {
            // Exhaust the entire colour space with no pixels, all pixels,
            // and two complementary subsets marked for road shading.
            for (int i=0;i<8192;++i) {
                uint8_t bits=uint8_t(i*37u+0x83u);
                mask[i]=pattern==0 ? 0 : pattern==1 ? 255 : pattern==2 ? bits : uint8_t(~bits);
            }
            for (int i=0;i<65536;i+=240)
                checkRow(std::min(240,65536-i),1+i/240%8,uint16_t(i),swap,
                      0xffffc000u+uint32_t(i)*0xf0101u,0x1cdeb);
            for (int n=0;n<=240;++n)
                checkRow(n,1+n%8,uint16_t(n*271),swap,0xffffffffu-n,n%2 ? 0u-0xabcdu : 0u);
        }
        // All 512 ramp entries, including the last grain cell at u = -1.
        std::fill_n(mask,8192,0xff);
        for (int i=0;i<64;++i) grain[i]=uint8_t(i%4);
        for (int i=0;i<4;++i)
            checkRow(128,1,0xffc0,swap,0xffffffffu-i*16384u,65536);
    }
    std::printf("Shade checks passed: %u rows, %u pixels, %u shaded.\n",rows,checkedPixels,shaded);
}
} // namespace

int main() {
    rayBoundaries();
    stressRays();
    checkShading();
}
