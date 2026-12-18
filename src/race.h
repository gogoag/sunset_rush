#pragma once
#include "game.h"
#include "settings.h"

namespace rush {
constexpr int width=240, height=135, count=256, rivals=5, laps=3;
constexpr float segment=5.0f, length=count*segment, halfRoad=6.2f;
enum class Mode : uint8_t { Title, Staging, Racing, Paused, Results, Garage };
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
    // Pads are keyed by absolute section, so a lap re-arms each one.
    int padMs, lastPad;
    bool boost, brake, muted, record, asmOK, transformOK, rayOK;
};
extern Race race;
extern TrackPoint track[count];
extern uint16_t* pixels;
extern int selection, displayFps;
extern unsigned meanDrawUs, peakDrawUs;
extern bool trimEffects;
bool canResume();
inline int wrap(int n) {return unsigned(n) & (count-1);}
inline float limit(float x, float a, float b) {return x<a?a:x>b?b:x;}
inline float mix(float a,float b,float t) {return a+(b-a)*t;}
// Headless previews can draw a second view at the same simulation tick.
struct SceneOptions {
    bool optics=true,coastShadows=true,coastFlare=true;
};
void scene(SceneOptions options={});
void overlay();

// Pass the pre-step positions and the newly integrated race. Distances stay
// cumulative so the caller can process ranks and lap timing after resolution.
void resolveContacts(Race& r,float oldDist,float oldSide,const Opponent* previousAI);
} // namespace rush
