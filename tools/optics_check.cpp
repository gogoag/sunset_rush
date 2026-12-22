// g++ -std=c++17 -O2 -Wall -Wextra -Werror -ftrapv tools/optics_check.cpp src/*.cpp -o build/optics_check.exe
#ifdef NDEBUG
#undef NDEBUG
#endif
#include "../src/optics.h"
#include "../src/roadside.h"
#include "../src/reflections.h"
#include <algorithm>
#include <array>
#include <cassert>
#include <chrono>
#include <cstdio>

namespace {
using namespace rush;
constexpr int size=width*height, guard=width*2;
constexpr uint16_t marker=0xa55a;
using Image=std::array<uint16_t,size>;
alignas(16) uint16_t storage[guard+size+guard];
uint16_t* const image=storage+guard;
Image before,after;
unsigned renders;

void tap(uint16_t key) {
    gameTick(0,0);
    gameTick(0,key);
    gameTick(0,0);
}

void checkGuard() {
    for(int i=0;i<guard;++i) {
        assert(storage[i]==marker && storage[guard+size+i]==marker);
    }
}

// Run the real facade projection in a controlled camera pose, without HUD,
// weather or any other geometry. Equal screen translations of a flat wall
// should move its trim rigidly, but change the reflection inside a pane.
void shoot(int id,float x,float z) {
    RoadEdge a{{x,2.5f,z},{halfRoad,0,0},{0,-1,0}};
    RoadEdge b=a;
    b.mid.z+=segment;
    std::fill_n(image,size,0);
    glassTowers({a,b},id);
    checkGuard();
}

void checkColors(int id,bool right) {
    int lit=0;
    const uint8_t* mask=pavingMask();
    for (int i=0;i<size;++i) if(Color c=image[i]) {
        assert((i%width>=view.cx)==right);
        assert(!(mask[c>>3] & (1u<<(c&7))));
        if(c==rgb(0xff66ba) || c==rgb(0x69f8ff)) ++lit;
    }
    assert(lit>2);
    std::printf("Facade %d has %d neon pixels.\n",id,lit);
}

void glassFacade() {
    pixels=image;
    view={120.f,120,60};
    // Anchor 8 has an 11 m deep block. Its front is exactly 40 m away.
    shoot(8,0,51);
    checkColors(8,false);
    std::copy_n(image,size,before.begin());
    shoot(8,4,51);
    int changed=0,fixed=0;
    for(int y=17;y<68;++y) for(int x=25;x<57;++x) {
        Color a=before[y*width+x],b=image[y*width+x+12];
        if(a!=b) ++changed;
        if(a==b && a!=0) ++fixed;
    }
    assert(changed>100 && fixed>100);
    shoot(8,0,51);
    assert(std::equal(image,image+size,before.begin()));
    shoot(13,0,56);
    checkColors(13,true);
    for(bool reduced:{false,true}) {
        trimEffects=reduced;
        for(int id=0;id<count;++id) for(int z=-4;z<150;z+=3) {
            shoot(id,-8,float(z));
            shoot(id,8,float(z));
        }
    }
    std::printf("Glass checks passed. After alignment: %d changed, %d fixed.\n",changed,fixed);
}

// Project a single lamp at the centre and at clipped viewport edges.
// Preserve a non-road pixel and blend only after the road material changes.
void bumperGlints() {
    pixels=image;
    view={128,120,49};
    constexpr Color grain=rgb(0x405678);
    for(int course:{0,2}) for(int quality:{RayFX,Shader}) {
        settings.course=course;
        settings.quality=quality;
        const Color road=pavement(false,0,0);
        const Color base=quality==Shader?grain:road;
        for(P p:{P{120,104},P{0,104},P{239,134}}) {
            const int center=p.y*width+p.x;
            const float x=(p.x-view.cx)*5.f/view.lens,y=(p.y-view.cy)*5.f/view.lens;
            std::fill_n(image,size,road);
            image[center]=snow;
            beginLights();
            const Color tint=rgb(0xff3951);
            lamp({x,y-.32f,5},{x,y-.16f,5},{0,-1,0},.125f,tint,Reflection::Glint);
            reflectRoad();
            assert(raySamples>0 && std::count(image,image+size,road)==size-1);
            std::replace(image,image+size,road,base);
            applyGlints();
            assert(image[center]==snow);
            int changed=0;
            for(int i=0;i<size;++i) if(i!=center && image[i]!=base) {
                assert(abs(i%width-p.x)<=3 && abs(i/width-p.y)<=1);
                assert(image[i]==blend565(base,tint,1) || image[i]==blend565(base,tint,2) ||
                       image[i]==blend565(base,tint,3));
                ++changed;
            }
            assert(changed>0 && changed<=20);
            beginLights();
            std::fill_n(image,size,base);
            applyGlints();
            assert(std::count(image,image+size,base)==size);
            checkGuard();
        }
    }
    std::puts("Bumper glints passed: road mask, intensity, clipping and frame reset.");
}

double render(SceneOptions options,uint16_t background=0) {
    std::fill_n(image,size,background);
    const auto start=std::chrono::steady_clock::now();
    scene(options);
    const auto stop=std::chrono::steady_clock::now();
    checkGuard();
    ++renders;
    return std::chrono::duration<double,std::micro>(stop-start).count();
}

void match(const Image& expected,bool optics=true) {
    render({optics},0xffff);
    assert(std::equal(expected.begin(),expected.end(),image));
}

void pauseAndResume() {
    const uint32_t elapsed=race.elapsed;
    tap(KeyPause);
    assert(race.mode==Mode::Paused);
    gameTick(3079,KeyGas|KeyRight|KeyBoost);
    assert(race.elapsed==elapsed);
    match(after);
    tap(KeyStart);
    assert(race.mode==Mode::Racing && race.elapsed==elapsed);
    match(after);
}

void viewpoint(int i) {
    // Sample the approach, inside and exit of every tunnel and bridge.
    // Include both shoulders and steep steering angles for clipping.
    race.dist=length+(i+.25f)*segment;
    race.lap=2;
    race.elapsed=24000+80*i;
    race.side=i%8==0?-1.29f:i%8==1?1.29f:0;
    race.steering=race.side==0?limit(track[i].bend*6,-1,1):(race.side<0?1.f:-1.f);
    race.hit=i%8==1?240:0;
    race.boost=i%8==3;
    race.brake=i%8==6;
    race.speed=race.boost?78.f:56.f;
    for(int j=0;j<rivals;++j) {
        race.ai[j]={race.dist+6+18*j,(j&1)?.52f:-.52f,48.f};
    }
}

void lowerQualities() {
    for(int q=Classic;q<Shader;++q) {
        settings.quality=uint8_t(q);
        for(int i=0;i<count;i+=13) {
            viewpoint(i);
            render({false});
            std::copy_n(image,size,before.begin());
            match(before);
        }
    }
    settings.quality=Shader;
}

void occludedSun() {
    // Make the disk completely invisible behind a solid wall. A bright
    // patch elsewhere in the sky must not turn the shafts back on.
    const SunDisc sun=horizon(49,0,1,0,128);
    assert(sun.palette && sun.radius>0);
    const float clear=sunsetLight(sun);
    horizon(49,0,1,0,128);
    box(0,0,sun.center.x,height,ink);
    const float partial=sunsetLight(sun);
    assert(clear<=1 && clear>partial && partial>0);
    std::fill_n(image,size,ink);
    box(0,0,60,40,sun.palette[0]);
    std::copy_n(image,size,before.begin());
    assert(sunsetLight(sun)==0);
    assert(std::equal(before.begin(),before.end(),image));
    checkGuard();
}

// Compare the two lenses at identical source positions on black. Count
// RGB565 steps with R/B scaled to the same range as G, before GIF encoding.
void compareLenses() {
    view={128,120,49};
    for(int x:{45,195}) {
        auto measure=[&](LensStyle style,float light) {
            std::fill_n(image,size,0);
            lensFlare({x,25},light,style);
            checkGuard();
            int sum=0,peak=0;
            for(int i=0;i<size;++i) {
                Color c=image[i];
                if(!c) continue;
                int value=2*(c>>11)+((c>>5)&63)+2*(c&31);
                sum+=value;
                peak=std::max(peak,value);
                if(i/width>height/2+6)
                    assert((i%width-view.cx)*(x-view.cx)<0);
            }
            return std::array<int,2>{sum,peak};
        };
        trimEffects=false;
        const auto coast=measure(LensStyle::Coast,1);
        const auto orbit=measure(LensStyle::Orbit,1);
        const auto partial=measure(LensStyle::Coast,.5f);
        assert(measure(LensStyle::Coast,0)[0]==0);
        assert(partial[0]>0 && partial[0]<coast[0]);
        assert(4*coast[0]<3*orbit[0] && 4*coast[1]<3*orbit[1]);
        trimEffects=true;
        const auto reduced=measure(LensStyle::Coast,1);
        assert(reduced[0]>0 && reduced[0]<coast[0]);
    }
    trimEffects=false;
}

int sweep(bool trimmed) {
    trimEffects=trimmed;
    int total=0,peak=0,upper=0,left=0,right=0,tail=0;
    int flarePixels=0,flareViews=0;
    std::array<double,count> timings[2];
    for(int i=0;i<count;++i) {
        viewpoint(i);
        // Alternate order to avoid always running one path on a warm cache.
        for(int pass=0;pass<2;++pass) {
            const bool enabled=(i+pass)&1;
            timings[enabled][i]=render({enabled});
            std::copy_n(image,size,(enabled?after:before).begin());
        }
        int changed=0;
        for(int k=0;k<size;++k) if(before[k]!=after[k]) {
            const int x=k%width,y=k/width;
            ++changed;
            if(y<height/3) {
                ++upper;
                if(x<width/4) ++left;
                if(x>=width*3/4) ++right;
            }
            if(y>=height*3/4 && x>=width/4 && x<width*3/4) ++tail;
        }
        // Rerender exactly the same tick, changing only the coastal lens.
        render({true,true,false});
        int flare=0;
        for(int k=0;k<size;++k) if(image[k]!=after[k]) {
            assert(settings.course==0 && !coastTunnel(i));
            assert((after[k]>>11)>=(image[k]>>11));
            assert((after[k]&0x7e0)>=(image[k]&0x7e0));
            assert((after[k]&31)>=(image[k]&31));
            ++flare;
        }
        flarePixels+=flare;
        if(flare) ++flareViews;
        total+=changed;
        peak=std::max(peak,changed);
        // An intervening quality change or wall-clock advance must not move
        // a bead or a heat ripple until the simulation itself advances.
        trimEffects=!trimmed;
        render({true});
        trimEffects=trimmed;
        match(after);
        if(i%17==0) pauseAndResume();
    }
    if(!trimmed) {
        assert(tail>0);                              // Behind the player.
        if(settings.course==0) assert(upper>0);     // Low sun in the sky.
        if(settings.course==1) assert(left && right); // Both lens edges.
    }
    if(settings.course==0) {
        assert(flareViews>0);
        std::printf("Coast lens trim=%d, %d/%d views, mean %.1f changed pixels.\n",
                    int(trimmed),flareViews,count,double(flarePixels)/count);
    }
    for(auto& t:timings) std::sort(t.begin(),t.end());
    std::printf("%-13s trim=%d  changed pixels mean %.1f, max %d, "
                "PC median scene time off/on %.1f/%.1f us\n",
                courseName(settings.course),int(trimmed),double(total)/count,peak,
                timings[0][count/2],timings[1][count/2]);
    return flarePixels;
}
} // namespace

int main() {
    std::fill_n(storage,guard+size+guard,marker);
    glassFacade();
    bumperGlints();
    for(int c=0;c<courses;++c) {
        gameBegin(image);
        tap(KeyGarage);
        for(int i=0;i<c;++i) tap(KeyRight);
        tap(KeyStart);
        for(int i=0;i<30;++i) gameTick(100,0);
        assert(race.mode==Mode::Racing && settings.course==c);
        lowerQualities();
        if(c==0) {
            occludedSun();
            compareLenses();
        }
        const int full=sweep(false),reduced=sweep(true);
        if(c==0) assert(full>reduced && reduced>0);
    }
    std::printf("Optics checks passed, %u guarded scenes. Timings are PC-only.\n",renders);
}
