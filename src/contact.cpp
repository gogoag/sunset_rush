#include "race.h"
#include "sound.h"
#include <math.h>

namespace rush {
namespace {
// Bumper to bumper, tyre to tyre. The render model spans +2.03 to -1.93 m
// along the road. Side coordinates use half-road widths throughout.
constexpr float bumper=3.96f, flank=2.20f/halfRoad;
constexpr float tolerance=.0006f, sideTolerance=.000001f;
struct Car { Opponent old,now; };

float gap(float from,float to) {
    const float d=to-from;
    return fabsf(d)<length*.5f ? d : d-roundf(d*(1.0f/length))*length;
}

// Let an AI driver steer around a slow or stopped car instead of sitting
// against its bumper. Use the same lateral rate limit as the lane controller.
void passSlowerCar(Car* cars,int i) {
    const auto& self=cars[i].old;
    float nearest=length;
    for (int j=0;j<=rivals;++j) {
        if (i==j) continue;
        const Opponent& other=cars[j].old;
        const float x=self.side-other.side;
        if (fabsf(x)>flank+.055f) continue;
        const float d=gap(self.dist,other.dist);
        if (d<bumper-tolerance || d>=nearest) continue;
        const float closing=self.speed-other.speed;
        if (d>5 && (closing<.8f || d>6+.45f*closing)) continue;
        float sign=fabsf(x)>.025f ? copysignf(1,x) : (other.side>0?-1.f:1.f);
        if (fabsf(other.side+sign*(flank+.055f))>.96f) sign=-sign;
        cars[i].now.side=self.side+.006f*sign;
        nearest=d;
    }
}

// Project the two proposed side positions onto the touching flanks, using
// only the inward travel of each car. A stationary driver cannot be shoved
// through the rail by holding a steering key against the other car.
void separateSides(Car& left,Car& right) {
    const float mid=(left.now.side+right.now.side-flank)*.5f;
    const float lo=fminf(left.now.side,left.old.side);
    const float hi=fmaxf(right.now.side,right.old.side)-flank;
    // Subtracting the width after adding it can put hi a few ULPs below
    // lo. Keep an already touching pair still when pressure persists.
    left.now.side=lo<=hi+sideTolerance ? limit(mid,lo,fmaxf(lo,hi))
                                       : limit(mid,-1.30f,1.30f-flank);
    right.now.side=left.now.side+flank;
}

bool resolvePair(Car& a,Car& b,bool player,Race& race) {
    const float side=b.now.side-a.now.side;
    if (fabsf(side)>=flank-sideTolerance) return false;
    const float z=gap(a.now.dist,b.now.dist);
    if (fabsf(z)>=bumper-tolerance) return false;

    // In 10 ms even maximum relative travel is under one car length or
    // width. The later of the two slab entry times selects the contact face.
    const float z0=gap(a.old.dist,b.old.dist);
    const float x0=b.old.side-a.old.side;
    const float dz=fabsf(z0)-bumper, dx=fabsf(x0)-flank;
    const bool rear=dz>=-tolerance && (dx<-sideTolerance ||
        dz*fabsf(side-x0) >= dx*fabsf(z-z0));
    if (rear) {
        Car& back=z0>0?a:b;
        const Car& front=z0>0?b:a;
        // Keep the lead car's progress and lap count unchanged. A faster
        // follower loses closing speed rather than taking a repeated penalty.
        back.now.dist=fmaxf(back.old.dist,back.now.dist-(bumper-fabsf(z)));
        if (player && !race.hit && back.now.speed-front.now.speed>1.f) {
            race.hit=360;
            soundCue(SoundCue::Crash);
        }
        back.now.speed=fminf(back.now.speed,front.now.speed);
    } else {
        if (x0<0) separateSides(b,a);
        else separateSides(a,b);
        // A sustained scrape remains solid after feedback expires.
        if (player && !race.hit && dx>sideTolerance) {
            a.now.speed*=.96f;
            race.hit=220;
            soundCue(SoundCue::Crash);
        }
    }
    return true;
}
} // namespace

void resolveContacts(Race& r,float oldDist,float oldSide,const Opponent* previousAI) {
    Car cars[rivals+1];
    cars[0]={{oldDist,oldSide,r.speed},{r.dist,r.side,r.speed}};
    for (int i=0;i<rivals;++i) cars[i+1]={previousAI[i],r.ai[i]};
    for (int i=1;i<=rivals;++i) passSlowerCar(cars,i);

    // One pass normally suffices. A queue braking nose to tail may propagate
    // a correction through all five opponents before reaching the player.
    for (int pass=0;pass<=rivals;++pass) {
        bool changed=false;
        for (int i=0;i<rivals;++i) for (int j=i+1;j<=rivals;++j)
            changed|=resolvePair(cars[i],cars[j],i==0,r);
        if (!changed) break;
    }
    r.side=cars[0].now.side;
    r.dist=cars[0].now.dist;
    r.speed=cars[0].now.speed;
    for (int i=0;i<rivals;++i) r.ai[i]=cars[i+1].now;
}
} // namespace rush
