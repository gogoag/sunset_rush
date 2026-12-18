// g++ -std=c++17 -O2 -Wall -Wextra -Werror -ftrapv tools/race_check.cpp src/*.cpp -o build/race_check.exe
#ifdef NDEBUG
#undef NDEBUG
#endif
#include "../src/race.h"
#include "../src/reflections.h"
#include <array>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <initializer_list>

namespace {
using namespace rush;
// Resolve contacts in isolation before replaying impacts through the game clock.
constexpr float flank=2.20f/halfRoad;
unsigned steps;

Race fixture(float distance=100.f) {
    Race r{};
    r.dist=distance;
    r.speed=50;
    for (int i=0;i<rivals;++i) r.ai[i]={distance+300.f+50*i,.6f,50};
    return r;
}

void step(Race& r,float steer=0,float aiSteer=0) {
    const Race prev=r;
    if (r.hit) r.hit-=10;
    r.side=limit(r.side+steer,-1.32f,1.32f);
    r.dist+=.01f*r.speed;
    for (auto& a:r.ai) {
        a.dist+=.01f*a.speed;
        a.side=limit(a.side+aiSteer,-1.30f,1.30f);
    }
    const float proposed=r.dist;
    resolveContacts(r,prev.dist,prev.side,prev.ai);
    ++steps;
    assert(r.dist>=prev.dist && r.dist<=proposed);
    assert(std::fabs(r.side)<=1.32f);
    assert(r.speed>=0 && r.speed<=prev.speed);
    Opponent cars[rivals+1]={{r.dist,r.side,r.speed}};
    for (int i=0;i<rivals;++i) {
        const auto& a=r.ai[i];
        assert(a.speed>=0 && a.speed<=prev.ai[i].speed);
        assert(a.dist>=prev.ai[i].dist && a.dist<=prev.ai[i].dist+.01f*prev.ai[i].speed);
        assert(std::fabs(a.side)<=1.32f);
        cars[i+1]=a;
    }
    for (int i=0;i<rivals;++i) for (int j=i+1;j<=rivals;++j) {
        const float d=std::remainder(cars[j].dist-cars[i].dist,length);
        const float x=cars[j].side-cars[i].side;
        assert(std::fabs(d)>=3.959f || std::fabs(x)>=flank-.00001f);
    }
}

void bumpers() {
    // The player would cross the line this frame if the blocker were ignored.
    for (int lap=1;lap<=laps;++lap) {
        Race r=fixture(lap*length-.28f);
        r.speed=79;
        r.ai[0]={3.75f,0,5};
        step(r);
        assert(r.hit && r.speed==5 && r.dist<length*lap);
        assert(r.ai[0].dist==3.8f);
    }
    // An AI vehicle catching up cannot shove the player through the finish.
    Race r=fixture(laps*length-.28f);
    r.speed=0;
    r.ai[0]={r.dist-4.01f,0,63};
    step(r);
    assert(r.hit && r.speed==0 && r.dist==laps*length-.28f && !r.ai[0].speed);

    // The timer suppresses repeat feedback, never the actual blocking.
    r=fixture();
    r.hit=150;
    r.ai[0]={104.f,0,40};
    step(r);
    assert(r.hit==140 && r.speed==40);
    // Passing in a clear lane must not trigger a speed penalty.
    r=fixture();
    r.ai[0]={104.f,flank+.01f,30};
    for (int i=0;i<60;++i) step(r);
    assert(!r.hit && r.dist>r.ai[0].dist+4 && r.speed==50);
}

void sides() {
    // Across the road centre, adding and then subtracting the flank width
    // can lose one bit. Holding the key must not make both cars creep.
    Race touch=fixture();
    touch.side=-.104480013f;
    const float lane=touch.side+flank;
    touch.ai[0]={touch.dist+1,lane,50};
    for (int tick=0;tick<100;++tick) step(touch,.015f);
    assert(std::fabs(touch.ai[0].side-lane)<.00001f && !touch.hit);
    for (int s : {-1,1}) {
        Race r=fixture();
        r.ai[0]={r.dist+1.f,s*(flank+.004f),50};
        step(r,.015f*s);
        assert(r.hit && r.speed<50 && std::fabs(r.side)<.005f);
        const float once=r.speed;
        r.ai[0].speed=once;
        for (int tick=0;tick<100;++tick) step(r,.015f*s);
        assert(!r.hit && r.speed==once);
        step(r,-.015f*s);
        assert((r.ai[0].side-r.side)*s>flank+.01f);

        // Simultaneous longitudinal and lateral entry. The later face wins.
        r=fixture();
        r.ai[0]={104.10f,s*(flank+.002f),30};
        step(r,.01f*s);
        assert(r.hit && r.speed==30);
        r=fixture();
        r.ai[0]={103.98f,s*(flank+.008f),30};
        step(r,.01f*s);
        assert(r.hit && r.speed>30);
    }
}

void traffic() {
    Race r=fixture();
    for (int i=0;i<rivals;++i) r.ai[i]={r.dist+3.97f*(i+1),0,i==rivals-1?0.f:50.f};
    step(r);
    assert(!r.speed && r.dist<100.06f);
    for (const auto& car:r.ai) assert(!car.speed);

    // Six abreast, moving into the player's side at the rail.
    r=fixture();
    r.side=1.31f;
    for (int i=0;i<rivals;++i)
        r.ai[i]={r.dist,r.side-(flank+.0005f)*(i+1),50};
    for (int i=0;i<50;++i) step(r,0,.006f);
    assert(r.side<=1.311f);

    // Once stopped behind a stalled player the AI must be able to pass.
    r=fixture();
    r.speed=0;
    r.ai[0]={96.f,0,45};
    for (int i=0;i<240;++i) {
        r.ai[0].speed+=.13f;
        step(r);
    }
    assert(r.ai[0].dist>r.dist+4 && !r.hit);
}

// Pause and resume with live contacts, FX, opponents and lap scoring.
using Image = std::array<uint16_t,width*height>;
alignas(16) Image frame, road, running, paused;
Projection camera;
int reflections, runs;

void press(uint16_t key) {
    gameTick(0,0);
    gameTick(0,key);
    gameTick(0,0);
}

// race.clock is the wall clock used for audio and menus. All simulation
// clocks, motion, cooldowns and lap accounting must freeze independently.
void unchanged(const Race& r,Mode expected=Mode::Paused) {
    assert(race.mode==expected && race.elapsed==r.elapsed && race.timer==r.timer);
    assert(race.lastLine==r.lastLine && race.lap==r.lap && race.rank==r.rank);
    assert(race.best==r.best && race.record==r.record);
    for (int i=0;i<laps;++i) assert(race.lapTime[i]==r.lapTime[i]);
    assert(race.side==r.side && race.dist==r.dist && race.speed==r.speed);
    assert(race.charge==r.charge && race.boost==r.boost && race.brake==r.brake);
    assert(race.padMs==r.padMs && race.lastPad==r.lastPad);
    assert(race.steering==r.steering && race.hit==r.hit && race.message==r.message);
    for (int i=0;i<rivals;++i) {
        assert(race.ai[i].side==r.ai[i].side && race.ai[i].dist==r.ai[i].dist);
        assert(race.ai[i].speed==r.ai[i].speed);
    }
}

void start(int course,int qualitySteps=0) {
    gameBegin(frame.data());
    press(KeyGarage);
    for (int i=0;i<course;++i) press(KeyRight);
    assert(settings.course==course);
    press(KeyBrake);
    assert(selection==1);
    const int initial=settings.quality;
    for (int i=0;i<qualitySteps;++i) press(KeyRight);
    press(KeyStart);
    assert(race.mode==Mode::Staging && settings.quality==(initial+qualitySteps)%qualityCount);
    for (int i=0;i<400 && race.mode==Mode::Staging;++i) gameTick(10,0);
    assert(race.mode==Mode::Racing && race.elapsed==0);
}

void sameRoad() {
    // Compare the unoverlaid scene, including the projection, spray, weather,
    // camera shake, exhaust, speed lines, reflected lights and shader phase.
    frame.fill(0xffff);
    scene();
    assert(view.lens==camera.lens && view.cx==camera.cx && view.cy==camera.cy);
    assert(raySamples==reflections && frame==road);
}

void freeze(const Race& r) {
    frame.fill(0);
    scene();
    road=frame;
    camera=view;
    reflections=raySamples;
    gameDraw();
    running=frame;
    gameTick(33,KeyPause);
    unchanged(r);
    gameDraw();
    paused=frame;
    assert(paused!=road && paused!=running);
    for (int i=0;i<8;++i) {
        // Holding P cannot re-trigger the toggle. Neither steering nor
        // accelerator input may consume time during a long pause.
        const uint16_t controls=i%2 ? KeyGas|KeyBoost|KeyRight : KeyBrake|KeyLeft;
        gameTick(i==3?30000:127,controls|(i<4?KeyPause:0));
        unchanged(r);
        frame.fill(0);
        gameDraw();
        assert(frame==paused);
    }
    sameRoad();
    unchanged(r);
}

void impact(int course,int qualitySteps) {
    start(course,qualitySteps);
    const uint16_t throttle=KeyGas|KeyBoost;
    for (int i=0;i<10;++i) gameTick(100,throttle);
    // Put one opponent in our lane and let the normal solver register a
    // rear-end impact. Leave seven milliseconds in the fixed-step accumulator.
    race.ai[0]={race.dist+4,race.side,15};
    gameTick(17,throttle|KeyRight);
    assert(race.hit>80 && race.boost && race.charge<1 && race.speed>12);
    const Race r=race;
    const Settings prefs=settings;
    freeze(r);

    press(KeyGarage);
    assert(race.mode==Mode::Garage && canResume());
    press(KeyRight);
    assert(!canResume() && settings.course!=prefs.course);
    press(KeyBrake); press(KeyRight);
    press(KeyBrake); press(KeyRight);
    gameTick(237,0);
    gameDraw();
    press(KeyGarage);
    unchanged(r);
    assert(settings.course==prefs.course && settings.paint==prefs.paint);
    assert(settings.quality==prefs.quality);
    gameDraw();
    assert(frame==paused);
    sameRoad();

    gameTick(80,KeyPause);
    unchanged(r,Mode::Racing);
    sameRoad();
    gameDraw();
    assert(frame==running);
    gameTick(2,KeyPause|throttle);
    unchanged(r,Mode::Racing);
    gameTick(1,throttle);
    assert(race.elapsed==r.elapsed+10 && race.hit==r.hit-10);
    assert(race.dist>r.dist && race.charge<r.charge);

    // Applying a paint change on the same course resumes this exact race.
    const Race beforePaint=race;
    press(KeyPause); press(KeyGarage);
    press(KeyBrake); press(KeyBrake);
    assert(selection==2 && canResume());
    press(KeyRight);
    gameTick(135,0);
    press(KeyStart);
    unchanged(beforePaint,Mode::Racing);
    assert(settings.paint!=prefs.paint && settings.course==prefs.course);
    gameTick(9,throttle);
    unchanged(beforePaint,Mode::Racing);
    gameTick(1,throttle);
    assert(race.elapsed==beforePaint.elapsed+10);
    ++runs;
}

Race finish(int course,bool pause) {
    start(course);
    bool stopped=false;
    for (int i=0;i<24000 && race.mode==Mode::Racing;++i) {
        if (pause && !stopped && race.dist>=laps*length-1) {
            const Race r=race;
            assert(race.lap==laps && !race.lapTime[laps-1]);
            freeze(r);
            gameTick(240,KeyStart);
            unchanged(r,Mode::Racing);
            sameRoad();
            stopped=true;
        }
        uint16_t keys=KeyGas;
        if (race.side>.04f) keys|=KeyLeft;
        if (race.side<-.04f) keys|=KeyRight;
        gameTick(10,keys);
    }
    assert(stopped==pause && race.mode==Mode::Results);
    assert(race.elapsed==race.lastLine && race.best==race.elapsed);
    return race;
}
} // namespace

int main() {
    bumpers();
    sides();
    traffic();
    std::printf("All contact checks passed, %u steps.\n",steps);

    for (int c=0;c<courses;++c) {
        for (int q=0;q<qualityCount;++q) impact(c,q);
        const Race baseline=finish(c,false);
        finish(c,true);
        unchanged(baseline,Mode::Results);
        std::printf("%s finished in %u ms with and without pause.\n",
                    courseName(c),unsigned(race.elapsed));
    }
    std::printf("Pause checks passed for %d impact and garage scenarios.\n",runs);
}
