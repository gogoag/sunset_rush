#include "race.h"
#include "sound.h"
#include "raster.h"
#include "transform.h"
#include <math.h>

namespace rush {
Race race;
TrackPoint track[count];
uint16_t* pixels;

namespace {
uint16_t previous;
uint32_t leftover;
constexpr float twoPi = 6.28318530718f;
constexpr float step = 0.01f;
constexpr int gridMs = 3000;

// Opposite tangents half a lap apart make the integral close exactly.
// The elevation is independently periodic so the second half drives differently.
float heading(float t) {
    return t - 0.21f*sinf(2*t) + 0.21f*sinf(4*t-0.45f)
             - 0.32f*sinf(6*t+0.65f) + 0.05f*sinf(8*t-1.4f);
}
void buildCourse() {
    float x=0, z=0;
    for (int i=0; i<count; ++i) {
        float t = twoPi*i/count;
        float a = heading(t);
        track[i] = {x, 5.6f*sinf(3*t-0.4f) + 2.5f*sinf(5*t+1.7f) - 2.4f*cosf(2*t), z,
                    sinf(a), cosf(a), heading(t+twoPi/count)-a};
        float middle = heading(t+twoPi/(count*2));
        x += segment * sinf(middle);
        z += segment * cosf(middle);
    }
}

void grid() {
    const bool muted=race.muted, ok=race.asmOK, transformOK=race.transformOK;
    const auto best=race.best, clock=race.clock;
    race = {};
    race.muted=muted; race.asmOK=ok; race.best=best; race.clock=clock;
    race.transformOK=transformOK;
    race.mode=Mode::Staging;
    race.charge=1;
    race.lap=1; race.rank=1+rivals;
    for (int i=0;i<rivals;++i) {
        race.ai[i] = {11.0f+11*i, (i&1)?0.42f:-0.42f, 0};
    }
    leftover=0;
}
void finishLap() {
    race.lapTime[race.lap-1]=race.elapsed-race.lastLine;
    race.lastLine=race.elapsed;
    if (race.lap == laps) {
        race.mode=Mode::Results;
        race.timer=0;
        race.record=!race.best || race.elapsed<race.best;
        if (race.record) race.best=race.elapsed;
        soundCue(SoundCue::Finish);
    } else {
        ++race.lap;
        race.message=1500;
        soundCue(SoundCue::Lap);
    }
}

void raceStep(uint16_t keys) {
    Race& r=race;
    r.elapsed+=10;
    if (r.hit>0) r.hit-=10;
    if (r.message>0) r.message-=10;
    const bool gas=keys & KeyGas;
    const bool off=fabsf(r.side)>1.0f;
    r.brake=keys & KeyBrake;
    const bool ignite=gas && !r.brake && !off && (keys & KeyBoost)
                     && r.charge > (r.boost?0.0f:0.12f);
    if (ignite && !r.boost) soundCue(SoundCue::Boost);
    r.boost=ignite;
    if (ignite) r.charge=limit(r.charge-0.32f*step,0,1);
    else if (!off && !(keys & KeyBoost)) r.charge=limit(r.charge+0.048f*step,0,1);

    const float target=off?24.0f:ignite?79.0f:62.5f;
    float acc=r.brake?-36.0f:!gas?-10.0f:ignite?26.0f:17.0f-r.speed*0.11f;
    if (r.speed>target) acc=off?-42.0f:r.brake?-36.0f:-19.0f;
    r.speed=limit(r.speed+acc*step,0,79);
    float steer = float(bool(keys & KeyRight))-float(bool(keys & KeyLeft));
    r.steering += (steer-r.steering)*0.125f;
    const float t=r.dist/segment;
    const float turn=mix(track[wrap(int(t))].bend,track[wrap(int(t)+1)].bend,t-int(t));
    // Lateral position is in half-road widths. Centrifugal drift grows with v^2.
    const float grip=limit(r.speed*0.13f,0,1)*(1.08f+0.007f*r.speed);
    r.side += (r.steering*grip-turn*r.speed*r.speed*0.0034f)*step;
    if (fabsf(r.side)>1.32f) {
        r.side=copysignf(1.29f,r.side);
        if (!r.hit && r.speed>10) {
            r.speed*=0.72f;
            r.hit=420;
            soundCue(SoundCue::Crash);
        }
    }
    const float oldDist=r.dist;
    r.dist += r.speed*step;
    for (int i=0;i<rivals;++i) {
        Opponent& a=r.ai[i];
        const float bend=track[wrap(int(a.dist/segment)+2)].bend;
        const float cruise=51.8f+2.8f*i-69.0f*fabsf(bend);
        a.speed += limit(cruise-a.speed, -12*step,(12.8f+0.84f*i)*step);
        float lane=(i&1?0.42f:-0.42f)+0.19f*sinf(0.024f*a.dist+1.7f*i)+bend*2;
        a.side += limit(lane-a.side,-0.006f,0.006f);
        const float oldLead = a.dist-oldDist;
        a.dist+=a.speed*step;
        const float lead=oldLead-roundf(oldLead/length)*length;
        if (r.hit==0 && lead>=3.65f && lead+(a.speed-r.speed)*step<3.65f
            && fabsf(a.side-r.side)<0.343f) {
            r.speed *= 0.65f;
            r.side = limit(r.side+(r.side<a.side?-0.16f:0.16f),-1.3f,1.3f);
            r.hit=580;
            soundCue(SoundCue::Crash);
        }
    }
    r.rank=1;
    for (const auto& a:r.ai) if (a.dist>r.dist) ++r.rank;
    if (r.dist>=r.lap*length) finishLap();
}
void advance(uint16_t keys) {
    Race& r=race;
    r.timer+=10;
    switch (r.mode) {
        case Mode::Title:
            r.dist=segment*5+fmodf(r.timer*0.012f,length);
            r.steering=0.32f*sinf(r.timer*0.0008f);
            for (int i=0;i<rivals;++i) r.ai[i].dist=r.dist+35+17*i;
            break;
        case Mode::Staging:
            if (r.timer>=gridMs) {
                r.mode=Mode::Racing; r.timer=0;
                soundCue(SoundCue::Go);
            } else if (!(r.timer%1000)) soundCue(SoundCue::Tick);
            break;
        case Mode::Racing: raceStep(keys); break;
        default: break;
    }
}
} // namespace
} // namespace rush

void gameBegin(uint16_t* fb) {
    using namespace rush;
    pixels=fb;
    race={};
    race.asmOK=rasterSelfTest(fb);
    race.transformOK=transformSelfTest();
    soundBegin();
    buildCourse();
    previous=0;
    grid();
    race.mode=Mode::Title;
    advance(0);
}

void gameTick(uint32_t elapsedMs,uint16_t held) {
    using namespace rush;
    const uint16_t pressed=held&~previous;
    previous=held;
    race.clock+=elapsedMs;
    if (pressed & KeyMute) race.muted=!race.muted;
    if (((race.mode==Mode::Title || race.mode==Mode::Results) && (pressed & KeyStart))
        || (pressed & KeyReset)) {
        grid();
        soundCue(SoundCue::Tick);
        elapsedMs=0;
    } else if ((race.mode==Mode::Racing && (pressed & KeyPause))
        || (race.mode==Mode::Paused && (pressed & (KeyPause|KeyStart)))) {
        race.mode=race.mode==Mode::Paused ? Mode::Racing : Mode::Paused;
        soundCue(SoundCue::Select);
        elapsedMs=0;
    }
    // Fixed step, discard long stalls such as dragging the desktop window.
    if (race.mode!=Mode::Paused) {
        leftover+=elapsedMs>240?240:elapsedMs;
        while (leftover>=10) { leftover-=10; advance(held); }
    }
    soundUpdate(race.clock,race.speed/79.0f,race.mode==Mode::Racing,race.muted);
}
void gameDraw(uint16_t* nextBuffer) {
    using namespace rush;
    if (nextBuffer) pixels=nextBuffer;
    scene();
    overlay();
}
