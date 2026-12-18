// g++ -std=c++17 -O2 -Wall -Wextra -Werror -ftrapv tools/shadow_check.cpp src/*.cpp -o build/shadow_check.exe
#ifdef NDEBUG
#undef NDEBUG
#endif
#include "../src/shadows.h"
#include <algorithm>
#include <array>
#include <cassert>
#include <cstdio>

namespace {
using namespace rush;
constexpr int size=width*height, guard=width*2;
constexpr Color sentinel=0xa55a;
using Image=std::array<Color,size>;
alignas(16) Color storage[size+2*guard];
Color* const frame=storage+guard;
Image clear,shaded;
int renders;

void render(bool optics,bool shadows,Color fill) {
    std::fill_n(frame,size,fill);
    scene({optics,shadows});
    ++renders;
    for(int i=0;i<guard;++i)
        assert(storage[i]==sentinel && storage[guard+size+i]==sentinel);
}

void tap(uint16_t key) {
    gameTick(0,key);
    gameTick(0,0);
}

void arrange(float dist,float side=0) {
    race.dist=dist;
    race.speed=55;
    race.side=side;
    race.steering=limit(track[wrap(int(dist/segment))].bend*6-side,-1,1);
    race.elapsed=32000;
    for(int i=0;i<rivals;++i)
        race.ai[i]={dist+23+18*i,(i&1)?.5f:-.5f,48.f};
}

int brightness(Color c) {
#ifdef ARDUINO_ARCH_ESP32
    c=__builtin_bswap16(c);
#endif
    return 3*(c>>11)+3*((c>>5)&63)+(c&31);
}

// The shadow toggle must not alter non-sunset courses or lower qualities.
void unaffected() {
    for(int q=Classic;q<=Shader;++q) {
        settings.quality=uint8_t(q);
        for(int i=0;i<count;i+=11) {
            trimEffects=(i&1)!=0;
            arrange((i+.5f)*segment);
            const bool optics=q!=Shader || settings.course!=0;
            render(optics,false,0);
            std::copy_n(frame,size,clear.begin());
            render(optics,true,0xffff);
            assert(std::equal(clear.begin(),clear.end(),frame));
        }
    }
}

void repeat() {
    render(true,true,0xffff);
    assert(std::equal(shaded.begin(),shaded.end(),frame));
}

void sweep(bool trim) {
    trimEffects=trim;
    int total=0,covered=0,lower=0,darker=0,edges=0,visible=0;
    std::array<int,count> differences{};
    for(int i=0;i<count;++i) {
        arrange(length+(i+.25f)*segment);
        render(true,false,0);
        std::copy_n(frame,size,clear.begin());
        render(true,true,0);
        std::copy_n(frame,size,shaded.begin());
        // The top of the sky is outside the receiving road at every bend.
        assert(std::equal(clear.begin(),clear.begin()+width*12,shaded.begin()));
        for(int j=0;j<size;++j) {
            if(clear[j]==shaded[j]) continue;
            ++differences[i];
            if(brightness(shaded[j])<brightness(clear[j])) ++darker;
            if(j<size/2) continue;
            ++lower;
            // Direct sunlight may be attenuated, but painted markings
            // must still be legible where shadows cross them.
            if(clear[j]==coastWhite || clear[j]==coastYellow) {
                ++edges;
                if(3*brightness(shaded[j])>=brightness(clear[j])) ++visible;
            }
        }
        total+=differences[i];
        covered+=differences[i]>0;
        // Render an unrelated view in between, including the lap seam.
        const Race saved=race;
        arrange(i==0?0.f:(i==count-1?length-.01f:i*segment),i&1?1.29f:-1.29f);
        trimEffects=!trim;
        render(true,true,0);
        race=saved;
        trimEffects=trim;
        repeat();
        if(i%17==0) {
            tap(KeyPause);
            assert(race.mode==Mode::Paused);
            gameTick(1750,KeyBoost|KeyRight|KeyGas);
            repeat();
            tap(KeyStart);
            assert(race.mode==Mode::Racing);
            repeat();
        }
    }
    const int peak=*std::max_element(differences.begin(),differences.end());
    std::printf("Sunset trim=%d, mean %.1f changed pixels, max %d, covered %d/%d, "
                "darker %d/%d, legible markings %d/%d. Sample segments:",
                int(trim),double(total)/count,peak,covered,count,darker,total,visible,edges);
    for(int start=0;start<count;start+=count/4) {
        auto first=differences.begin()+start;
        auto best=std::max_element(first,first+count/4);
        if(*best) std::printf(" %d(%d)",int(best-differences.begin()),*best);
    }
    std::puts("");
    if(!trim) {
        assert(covered>1 && lower>0);
        assert(peak>*std::min_element(differences.begin(),differences.end()));
    }
    if(total) assert(2*darker>total);
    if(edges) assert(2*visible>=edges);
}
// With a fixed flat road isolate the light direction, the height of the
// source, overlap and foreground rejection from all game camera motion.
void projectionTest() {
    view={128,120,49};
    trimEffects=false;
    constexpr V up{0,-1,0},right{1,0,0},forward{0,0,1};
    RoadEdge road[12];
    for(int i=0;i<12;++i)
        road[i]={{0,2.4f,3+segment*i},right*halfRoad,up};
    auto cast=[&](int kind,V sun,int copies=1,Color material=coastWhite,int start=0) {
        std::fill_n(frame,size,material);
        beginShadows(sun,road,12,start,true);
        for(int i=0;i<copies;++i) {
            if(kind==0) {
                V foot{8.8f,2.4f,34};
                palmShadow(foot,foot+up*6,up,right*halfRoad,6);
            } else if(kind==1) villaShadow({-16,1.4f,40},right,up,forward,5);
            else lighthouseShadow({20,3.9f,48},up);
        }
        maskShadows();
        applyShadows();
        return size-std::count(frame,frame+size,material);
    };
    for(int k=0;k<3;++k) {
        const float side=k==1?-.54f:.54f;
        V low{side,-.18f,1};
        auto n=cast(k,low);
        assert(n>0);
        std::copy_n(frame,size,shaded.begin());
        assert(cast(k,low,2)==n);
        assert(std::equal(shaded.begin(),shaded.end(),frame));
        assert(cast(k,{-side,-.18f,1})==0);
        assert(cast(k,{side,-.74f,1})<n);
        assert(cast(k,low,1,snow)==0);
        assert(cast(k,low,1,coastWhite,100)==0);
    }
    std::puts("Palm, villa and lighthouse projection, overlap and masking passed.");
}
} // namespace

int main() {
    std::fill_n(storage,size+2*guard,sentinel);
    for(int course=0;course<courses;++course) {
        gameBegin(frame);
        tap(KeyGarage);
        for(int n=0;n<course;++n) tap(KeyRight);
        tap(KeyStart);
        for(int i=0;i<30;++i) gameTick(100,0);
        assert(race.mode==Mode::Racing && settings.course==course);
        unaffected();
        if(course==0) {sweep(false);sweep(true);projectionTest();}
    }
    std::printf("Shadow checks passed, %d guarded scenes.\n",renders);
}
