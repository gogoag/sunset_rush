#pragma once
#include "view.h"

namespace rush {
struct Ray { V origin, dir; };      // Unit directions in camera space.
struct Sphere { V center; float radius; };
struct RayHit { float t; int index; };

// incident points towards the sampled surface, normal is unit length.
inline V reflect(V incident, V normal) {
    return incident - normal * (2.f * dot3(incident, normal));
}

// Nearest surface in (0.0001 m, maxDistance). An origin inside a sphere
// uses the exit surface. Empty scenes and misses yield {maxDistance, -1}.
// Use separate arrays with normal float alignment. No allocation or scratch
// buffer is needed, so the caller may submit e.g. one wet road row at a time.
void traceRays(RayHit* out, const Ray* rays, int n, const Sphere* spheres,
               int sphereCount, float maxDistance = 180.f);
bool raySelfTest();
bool rayAsmActive();

const uint8_t* pavingMask();
extern int raySamples;
void beginLights();
// An emitter in camera space, with the local tangent plane of the road.
enum class Reflection : uint8_t { Streak, Glint };
void lamp(V source,V road,V normal,float radius,Color color,Reflection type=Reflection::Streak);
void reflectRoad();
void applyGlints();
Color pavement(bool dark,int distance,int alternate);
Color wear(bool dark,bool alternate);
Color shoulder(bool dark);
Color blend565(Color base,Color light,int weight);
} // namespace rush
