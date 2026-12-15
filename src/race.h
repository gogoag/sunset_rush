#pragma once
#include "game.h"
namespace rush {

constexpr int width=240, height=135, count=256, rivals=5, laps=3;
constexpr float segment=5.0f, length=count*segment, halfRoad=6.2f;
enum class Mode : uint8_t { Title, Staging, Racing, Paused, Results };
struct TrackPoint {
    float x, y, z, dx, dz, bend;
};
struct Opponent {
    float dist, side, speed;
};
struct Race {
    Mode mode;
    uint32_t clock, timer, elapsed, lastLine, lapTime[laps], best;
    float dist, side, speed, steering, charge;
    Opponent ai[rivals];
    int lap, rank, hit, message;
    bool boost, brake, muted, record, asmOK, transformOK;
};
extern Race race;
extern TrackPoint track[count];
extern uint16_t* pixels;
inline int wrap(int n) {return unsigned(n) & (count-1);}
inline float limit(float x, float a, float b) {return x<a?a:x>b?b:x;}
inline float mix(float a,float b,float t) {return a+(b-a)*t;}
void scene();
void overlay();
}
