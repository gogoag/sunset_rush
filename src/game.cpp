#include "race.h"
#include "sound.h"
#include "view.h"
#include "reflections.h"
#include "surface.h"
#include "orbit.h"
#include <math.h>

namespace rush {
Race race;
TrackPoint track[count];
uint16_t* pixels;
int selection,displayFps;
unsigned meanDrawUs,peakDrawUs;
bool trimEffects;

namespace {
Race savedRace;
Settings savedSettings;
uint32_t savedLeftover;
uint16_t previous;
uint32_t leftover;
constexpr float twoPi = 6.28318530718f;
constexpr float step = 0.01f;
constexpr int gridMs = 3000;

// Opposite tangents half a lap apart make the integral close exactly.
// The elevation is independently periodic so the second half drives differently.
float heading(float t) {
    if (settings.course==1)
        return t+.37f*sinf(2*t-.41f)-.14f*sinf(4*t)+.135f*sinf(8*t-1)+.044f*sinf(12*t);
    if (settings.course==2)
        return t-.36f*sinf(3*t-.4f)+.24f*sinf(6*t+.45f)-.081f*sinf(12*t+2);
    return t - 0.21f*sinf(2*t) + 0.21f*sinf(4*t-0.45f)
             - 0.32f*sinf(6*t+0.65f) + 0.05f*sinf(8*t-1.4f);
}
float elevation(float t) {
    if (settings.course==1) return 2.7f*sinf(2*t-.35f)+1.9f*sinf(5*t)+.85f*cosf(8*t);
    if (settings.course==2) return 10.5f*sinf(2*t+.9f)+2.3f*sinf(4*t-1.7f)+.85f*cosf(8*t);
    return 5.6f*sinf(3*t-.4f)+2.5f*sinf(5*t+1.7f)-2.4f*cosf(2*t);
}
void buildCourse() {
    if (settings.course==orbitCourse) {buildOrbit(); return;}
    float x=0, z=0;
    for (int i=0; i<count; ++i) {
        float t = twoPi*i/count;
        float a = heading(t);
        track[i] = {x, elevation(t), z,
                    sinf(a), cosf(a), heading(t+twoPi/count)-a};
        float middle = heading(t+twoPi/(count*2));
        x += segment * sinf(middle);
        z += segment * cosf(middle);
    }
}

void grid() {
    const bool muted=race.muted, ok=race.asmOK, transformOK=race.transformOK;
    const bool rayOK=race.rayOK;
    const auto best=settings.best[settings.course], clock=race.clock;
    race = {};
    race.muted=muted; race.asmOK=ok; race.best=best; race.clock=clock;
    race.transformOK=transformOK;
    race.rayOK=rayOK;
    race.mode=Mode::Staging;
    race.lastPad=-1;
    race.charge=1;
    race.lap=1; race.rank=1+rivals;
    const float lane=settings.course==orbitCourse?.70f:.42f;
    for (int i=0;i<rivals;++i) {
        race.ai[i] = {11.0f+11*i, (i&1)?lane:-lane, 0};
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
        if (race.record) {
            settings.best[settings.course]=race.best=race.elapsed;
            saveSettings();
        }
        soundCue(SoundCue::Finish);
    } else {
        ++race.lap;
        race.message=1500;
        soundCue(SoundCue::Lap);
    }
}

void raceStep(uint16_t keys) {
    Race& r=race;
    const float oldDist=r.dist,oldSide=r.side;
    Opponent previousAI[rivals];
    r.elapsed+=10;
    if (r.hit>0) r.hit-=10;
    if (r.message>0) r.message-=10;
    const bool gas=keys & KeyGas;
    const bool off=fabsf(r.side)>1.0f;
    r.brake=keys & KeyBrake;
    const bool orbit=settings.course==orbitCourse;
    const bool manual=r.boost && !r.padMs;
    if (r.padMs) r.padMs=(off || r.brake || r.hit) ? 0 : r.padMs-10;
    const bool pad=r.padMs>0;
    const bool ignite=!pad && gas && !r.brake && !off && (keys & KeyBoost)
                     && r.charge > (manual?0.0f:0.12f);
    if (ignite && !manual) soundCue(SoundCue::Boost);
    r.boost=ignite || pad;
    if (ignite) r.charge=limit(r.charge-0.32f*step,0,1);
    else if (!off && (pad || !(keys & KeyBoost))) r.charge=limit(r.charge+0.048f*step,0,1);

    const float target=off?24.0f:pad?padSpeed:ignite?79.0f:62.5f;
    float acc=r.brake?-36.0f:pad?39.0f:!gas?-10.0f:ignite?26.0f:17.0f-r.speed*0.11f;
    if (r.speed>target) acc=off?-42.0f:r.brake?-36.0f:-19.0f;
    r.speed=limit(r.speed+acc*step,0,orbit?padSpeed:79.f);
    float steer = float(bool(keys & KeyRight))-float(bool(keys & KeyLeft));
    r.steering += (steer-r.steering)*0.125f;
    const float t=r.dist/segment;
    const float turn=mix(track[wrap(int(t))].bend,track[wrap(int(t)+1)].bend,t-int(t));
    // Lateral position is in half-road widths. Centrifugal drift grows with v^2.
    const float grip=limit(r.speed*0.13f,0,1)*(1.08f+0.007f*r.speed);
    // The inclined deck holds the car through both fast bends, leaving
    // enough steering authority to change lanes even at full pad speed.
    const float drift=orbit?.78f-.56f*orbitTilt(t).s:1;
    r.side += (r.steering*grip-turn*r.speed*r.speed*0.0034f*drift)*step;
    if (fabsf(r.side)>1.32f) {
        r.side=copysignf(1.29f,r.side);
        if (!r.hit && r.speed>10) {
            r.speed*=0.72f;
            r.hit=420;
            soundCue(SoundCue::Crash);
        }
    }
    r.dist += r.speed*step;
    for (int i=0;i<rivals;++i) {
        Opponent& a=r.ai[i];
        previousAI[i]=a;
        const float bend=track[wrap(int(a.dist/segment)+2)].bend;
        const float cruise=51.8f+2.8f*i-69.0f*fabsf(bend);
        a.speed += limit(cruise-a.speed, -12*step,(12.8f+0.84f*i)*step);
        float lane=(i&1?0.42f:-0.42f)+0.19f*sinf(0.024f*a.dist+1.7f*i)+bend*2;
        // Leave the launch pad clear on the first straight. Blend into
        // normal racing lines before the first high bank.
        if (orbit && a.dist<258)
            lane=mix(i&1?.70f:-.70f,lane,limit((a.dist-180)/78,0,1));
        a.side += limit(lane-a.side,-0.006f,0.006f);
        a.dist+=a.speed*step;
    }
    resolveContacts(r,oldDist,oldSide,previousAI);
    if (orbit) {
        if (r.padMs && (r.hit || fabsf(r.side)>1)) {r.padMs=0; r.boost=false;}
        checkPad(r);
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
        case Mode::Garage:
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

void openGarage() {
    savedRace=race; savedSettings=settings; savedLeftover=leftover;
    grid();
    selection=0;
    race.mode=Mode::Garage;
    advance(0);
}
void garageKeys(uint16_t pressed) {
    if (pressed&KeyGarage) {
        settings=savedSettings;
        const uint32_t now=race.clock;
        race=savedRace; race.clock=now;
        leftover=savedLeftover;
        buildCourse();
    } else if (pressed&KeyStart) {
        if (settings.course!=savedSettings.course || settings.paint!=savedSettings.paint ||
            settings.quality!=savedSettings.quality || settings.telemetry!=savedSettings.telemetry)
            saveSettings();
        if (canResume()) {
            const uint32_t now=race.clock;
            race=savedRace; race.clock=now;
            leftover=savedLeftover;
            race.mode=Mode::Racing;
        } else grid();
    } else if (pressed&(KeyGas|KeyBrake)) {
        selection=(selection+((pressed&KeyGas)?3:1))%4;
    } else if (pressed&(KeyLeft|KeyRight)) {
        const int dir=(pressed&KeyLeft)?-1:1;
        if (selection==0) {
            settings.course=(settings.course+dir+courses)%courses;
            race.best=settings.best[settings.course];
            buildCourse();
            race.timer=0;
            advance(0);
        } else if (selection==1) settings.quality=(settings.quality+dir+qualityCount)%qualityCount;
        else if (selection==2) settings.paint=(settings.paint+dir+6)%6;
        else settings.telemetry=!settings.telemetry;
    } else return;
    soundCue(SoundCue::Select);
}
} // namespace
bool canResume() {return savedRace.mode==Mode::Paused && settings.course==savedSettings.course;}
} // namespace rush

void gameBegin(uint16_t* fb) {
    using namespace rush;
    pixels=fb;
    race={};
    trimEffects=false;
    loadSettings();
    race.asmOK=rasterSelfTest(fb);
    race.transformOK=transformSelfTest();
    race.rayOK=raySelfTest();
    shadeSelfTest();
    orbitSelfTest();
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
    if (race.mode==Mode::Garage) {
        garageKeys(pressed);
        if (race.mode!=Mode::Garage) return;
        leftover+=elapsedMs>240?240:elapsedMs;
        while (leftover>=10) {leftover-=10; advance(0);}
        soundUpdate(race.clock,0,false,race.muted);
        return;
    }
    if ((pressed&KeyGarage) && (race.mode==Mode::Title || race.mode==Mode::Results ||
                               race.mode==Mode::Paused)) {
        openGarage();
        soundCue(SoundCue::Select);
        return;
    }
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
    soundUpdate(race.clock,limit(race.speed/79.0f,0,1),race.mode==Mode::Racing,race.muted);
}
void gameDraw(uint16_t* nextBuffer) {
    using namespace rush;
    if (nextBuffer) pixels=nextBuffer;
    scene();
    overlay();
}
