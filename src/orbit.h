#pragma once
#include "roadside.h"

namespace rush {
// Start section, normalized lane centre. The geometry, radar and trigger use
// this same list. The first set is reachable from the grid with just throttle.
struct BoostPad {int start; float lane;};
constexpr BoostPad orbitPads[]={
    {14,0}, {45,-.51f}, {86,.51f}, {117,0},
    {147,.51f}, {177,-.51f}, {211,0}, {239,.51f}
};
constexpr int padSections=3, padDuration=1250;
constexpr float padHalf=.255f, padSpeed=91.f;

struct Tilt {float c,s;};
void buildOrbit();
bool orbitSelfTest();
bool orbitAsmActive();
Tilt orbitTilt(float section);
void checkPad(Race& r);
void orbitDeck(const Roadside& s,int id);
void orbitFixtures(const Roadside& s,int id);
// Signed angular clearance from the planet's limb, in panorama texels.
// Sample the same penumbra at the camera, the cars and the deck ahead.
float orbitClearance(float distance);
float orbitDaylight(float distance);
struct Sunrise {P center; float strength;};
Sunrise orbitSky(float dx,float dz,float pitch,float cr,float sr);
void orbitFlare(Sunrise sun);

// Asset layout shared by the renderer and tools/make_sky.cpp. The arrays
// are defined once in the generated translation unit orbit_assets.cpp.
namespace orbitAtlas {
constexpr int w=1024,h=256,level=110;
constexpr int solarX=39,solarY=86,radius=7;
constexpr int coronaRadius=57,coronaSize=2*coronaRadius+1;
constexpr int earthX=124,earthY=260,earthRadius=194;
extern const Color colors[256];
extern const char atlas[],corona[];
} // namespace orbitAtlas
} // namespace rush
