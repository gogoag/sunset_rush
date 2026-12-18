// g++ -std=c++17 -O2 -Wall -Wextra -Werror -ftrapv tools/orbit_check.cpp src/*.cpp -o build/orbit_check.exe
#ifdef NDEBUG
#undef NDEBUG
#endif
#include "../src/orbit.h"
#include "../src/reflections.h"
#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdio>

namespace {
using namespace rush;
constexpr int guard=256,size=width*height;
constexpr Color sentinel=0xabcd;
alignas(16) std::array<Color,size+2*guard> storage;
Color* const frame=storage.data()+guard;
int renders=0;
void tap(uint16_t key) {
    gameTick(0,0);
    gameTick(0,key);
    gameTick(0,0);
}
void checkFrame() {
    for(int i=0;i<guard;++i) {
        assert(storage[i]==sentinel && storage[guard+size+i]==sentinel);
    }
    for(int i=0;i<size;++i) assert(frame[i]!=0xf81f);
    ++renders;
}
void start() {
    storage.fill(sentinel);
    gameBegin(frame);
    assert(orbitSelfTest());
    tap(KeyGarage);tap(KeyLeft);
    assert(settings.course==orbitCourse);
    tap(KeyStart);
    for(int i=0;i<30;++i) gameTick(100,0);
    assert(race.mode==Mode::Racing && !race.padMs && race.lastPad<0);
}
void trackTest() {
    float stretch=0, roll=0, minBend=10, maxBend=0;
    for(int i=0;i<count;++i) {
        auto a=track[i],b=track[wrap(i+1)];
        float d=hypotf(a.x-b.x,a.z-b.z);
        stretch=std::max(stretch,fabsf(d-segment));
        assert(fabsf(a.dx*a.dx+a.dz*a.dz-1)<.00001f && a.bend>0);
        minBend=std::min(minBend,a.bend);
        maxBend=std::max(maxBend,a.bend);
        Tilt t=orbitTilt(i);
        assert(fabsf(t.c*t.c+t.s*t.s-1)<.00001f);
        assert(fabsf(t.s-orbitTilt(i+1).s)<.048f);
        assert(orbitTilt(i-count).s==t.s && orbitTilt(i+count).s==t.s);
        roll=std::max(roll,atan2f(t.s,t.c));
    }
    assert(stretch<.012f && maxBend/minBend>6);
    assert(roll>.78f && roll<.79f && orbitTilt(0).s==0);
    assert(orbitTilt(64).s>.57f && orbitTilt(64).s<.58f);
    assert(orbitTilt(128).s==0 && orbitTilt(192).s>.70f);
    std::printf("Closed oval, segment error %.4f m, peak bank %.1f degrees.\n",
        stretch,roll*(180/3.14159265f));
}
void testPads() {
    const Race grid=race;
    for(int q=Classic;q<=Shader;++q) {
        settings.quality=q;
        for(int pass=0;pass<laps;++pass) for(auto pad:orbitPads) {
            race=grid;
            race.lap=pass+1;
            int id=pass*count+pad.start;
            race.dist=id*segment-.10f;
            race.side=pad.lane;
            race.speed=79;
            race.charge=.25f;
            for(int i=0;i<rivals;++i) race.ai[i].dist=race.dist+310+i*11;
            Race approach=race;
            gameTick(10,KeyGas);
            assert(race.lastPad==id && race.padMs==padDuration && race.boost);
            assert(race.charge>=approach.charge && race.speed>90 && race.speed<=padSpeed);
            // Coasting still receives pad thrust even with no manual boost.
            gameTick(10,0);
            assert(race.speed==padSpeed && race.padMs==padDuration-10);
            gameTick(10,KeyBrake);
            assert(!race.padMs && !race.boost && race.speed<padSpeed);
            gameTick(10,KeyGas);
            assert(!race.padMs && !race.boost); // Cannot farm the same pad.
            race=approach;
            race.side+=.36f;
            gameTick(10,KeyGas);
            assert(!race.padMs && race.lastPad==-1);
            race=approach;
            gameTick(10,KeyBrake);
            assert(!race.padMs && !race.boost);
            race=approach;
            race.dist+=3;
            race.side+=.26f;
            race.steering=-1;
            gameTick(10,KeyGas|KeyLeft);
            assert(race.padMs==padDuration); // Lateral entry half-way along.
            race.side=1.07f;
            gameTick(10,KeyGas);
            assert(!race.padMs && !race.boost);
        }
    }
    race=grid;
    for(int i=0;i<500 && !race.padMs;++i) {
        gameTick(10,KeyGas);
        assert(!race.hit);
    }
    assert(race.lastPad==orbitPads[0].start && race.padMs==padDuration && race.charge==1);
    const Race hit=race;
    tap(KeyPause);
    gameTick(1800,KeyBrake|KeyBoost);
    assert(race.mode==Mode::Paused && race.padMs==hit.padMs && race.elapsed==hit.elapsed);
    tap(KeyGarage);tap(KeyRight);tap(KeyGarage);
    assert(race.mode==Mode::Paused && settings.course==orbitCourse && race.padMs==hit.padMs);
    tap(KeyStart);
    for(int i=0;i<padDuration/10-1;++i) {
        gameTick(10,KeyGas|KeyBoost);
        assert(!race.hit && race.boost && race.charge==1 && race.padMs>0);
    }
    gameTick(10,KeyGas);
    assert(!race.boost && race.padMs==0 && race.speed>79 && race.speed<padSpeed);
    for(int i=0;i<150 && !race.padMs;++i) gameTick(10,KeyGas);
    assert(race.padMs && race.lastPad==orbitPads[1].start && !race.hit);
    tap(KeyReset);
    assert(!race.boost && !race.padMs && race.lastPad==-1);
    std::puts("All pads, passes, detail levels, launch, charge, timing, pause, exit and brake passed.");
}
void lightTest() {
    settings.quality=Shader;
    view={127,120,58};
    auto visible=[](float d) {
        race.dist=d;
        auto sun=orbitSky(0,1,0,1,0);
        assert(sun.center.x==120+orbitAtlas::solarX && sun.strength==orbitDaylight(d));
        int core=0;
        for(int j=-9;j<=9;++j) for(int i=-9;i<=9;++i) {
            if(i*i+j*j>orbitAtlas::radius*orbitAtlas::radius) continue;
            Color c=frame[(sun.center.y+j)*width+sun.center.x+i];
            if(c==rgb(0xfffcf5) || c==rgb(0xfff7dc)) ++core;
        }
        std::array<Color,size> before;
        std::copy_n(frame,size,before.begin());
        orbitFlare(sun);
        int rays=0;
        for(int i=0;i<size;++i) rays+=before[i]!=frame[i];
        if(sun.strength==0) assert(!rays);
        if(sun.strength==1) assert(rays>90);
        checkFrame();
        return core;
    };
    int full=visible(150),rising=visible(length-50),dark=visible(length-220);
    assert(full==149 && rising>0 && rising<full && dark==0);
    assert(orbitDaylight(0)==orbitDaylight(length));
    for(int i=0;i<int(length);++i) {
        float a=orbitDaylight(float(i)),b=orbitDaylight(float(i+1));
        assert(a>=0 && a<=1 && fabsf(a-b)<.010f && a==orbitDaylight(float(i)+length));
    }
    std::printf("Full disc %d px, rising %d px, eclipsed %d px.\n",full,rising,dark);
}
void lensTest() {
    view={127,120,58};
    settings.quality=Shader;
    trimEffects=false;
    race.dist=150;
    for(int direction=-1;direction<=1;direction+=2) {
        // Mirror the sun across the optical axis and look for the moving
        // aperture on the opposite side, well clear of the thin streak.
        float angle=(orbitAtlas::solarX+direction*48)*6.283185307f/orbitAtlas::w;
        auto sun=orbitSky(sinf(angle),cosf(angle),0,1,0);
        assert(sun.center.x==120-direction*48);
        std::array<Color,size> before;
        std::copy_n(frame,size,before.begin());
        orbitFlare(sun);
        int moving=0,opposite=0;
        for(int y=80;y<116;++y) for(int x=0;x<width;++x) {
            if(frame[y*width+x]==before[y*width+x]) continue;
            if((x-120)*direction>20) ++moving;
            if((x-120)*direction< -20) ++opposite;
        }
        assert(moving>120 && opposite==0);
        checkFrame();
        std::copy(before.begin(),before.end(),frame);
        box(sun.center.x-8,sun.center.y-8,17,17,ink);
        std::copy_n(frame,size,before.begin());
        orbitFlare(sun);
        assert(std::equal(before.begin(),before.end(),frame));
    }
    // Sample a full revolution along the top of the sky, including bright
    // objects. Stars, atmosphere and the lit limb should leave a black field.
    int dark=0;
    for(int i=0;i<8;++i) {
        float a=i*6.283185307f/8;
        orbitSky(sinf(a),cosf(a),0,1,0);
        for(int y=0;y<24;++y)
            dark+=std::count(frame+y*width+56,frame+y*width+184,Color(0));
    }
    std::printf("Opposite lens motion, complete obstruction and sky (%d/%d black pixels).\n",dark,1024*24);
    assert(dark>1024*12);
}
void extremes() {
    const Race saved=race;
    for(int q=Classic;q<=Shader;++q) for(int j=-1;j<=1;j+=2) {
        settings.quality=q;
        for(int i=0;i<count;++i) {
            race=saved;
            race.dist=length+(i+.48f)*segment;
            race.lap=2; race.elapsed=9000+i*27;
            race.side=j*1.31f; race.steering=float(-j);
            race.speed=padSpeed; race.boost=true; race.padMs=630;
            race.hit=(i%3)?0:130;
            for(int k=0;k<rivals;++k) race.ai[k].dist=race.dist+7+k*13;
            trimEffects=bool(i&1);
            std::fill_n(frame,size,0xf81f);
            gameDraw();
            checkFrame();
            assert(raySamples<=960 && (q>=RayFX || !raySamples));
            assert(view.cy>=55 && view.cy<=60);
        }
    }
    race=saved;
}
}
int main() {
    start();trackTest();testPads();
    start();lightTest();lensTest();extremes();
    std::printf("Solar Orbit checks passed, %d guarded frames.\n",renders);
}
