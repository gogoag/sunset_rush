#include "orbit.h"
#include "reflections.h"
#include "surface.h"
#include "sound.h"

namespace rush {
namespace {
// ds/dt in units of the semi-minor axis of a 1:1.85 ellipse.
constexpr float ratio=1.85f, pi=3.14159265f;
float arc(float t) {
    const float x=sinf(t), z=ratio*cosf(t);
    return sqrtf(x*x+z*z);
}
}

void buildOrbit() {
    // Integrate one quadrant by arc length, then mirror it. Equal steps in
    // polar angle would make pads and corner speeds vary by nearly a factor of 2.
    constexpr int quarter=count/4, samples=128;
    float total=0;
    for(int i=0;i<samples;++i) total+=arc((i+.5f)*pi/(2*samples));
    const float interval=total*(pi/(2*samples*quarter));
    const float minor=segment/interval;
    float t=0;
    for(int i=0;i<=quarter;++i) {
        const float x=i==quarter?0:cosf(t), z=i==quarter?1:sinf(t);
        const float speed=sqrtf(z*z+ratio*ratio*x*x);
        for(int k=0;k<4;++k) {
            const int id=wrap((k+(k&1))*quarter+(k&1?-i:i));
            const float u=k==1 || k==2?-x:x, v=k>=2?-z:z;
            const float a=id*(2*pi/count);
            const float h=4.2f*sinf(2*a-.45f)+2.4f*sinf(3*a+.5f)-1.6f*sinf(4*a);
            track[id]={minor*(1-u),h,minor*ratio*v,v/speed,ratio*u/speed,
                       interval*ratio/(speed*speed*speed)};
        }
        t+=interval/arc(t+.5f*interval/speed);
    }
}

Tilt orbitTilt(float section) {
    // A flat launch straight, a 35 degree sweep and a 45 degree high bank.
    // Zero derivatives at the joins prevent a kick at the transition or line.
    float t=section-floorf(section/count)*count;
    const bool high=t>=count/2;
    if (high) t-=count/2;
    const float u=limit((40-fabsf(t-64))/31,0,1);
    const float slope=u*u*(3-2*u)*(high?1.f:.70f);
    const float c=1/sqrtf(1+slope*slope);
    return {c,c*slope};
}

float orbitClearance(float distance) {
    // The nearby globe has a small parallax relative to the distant star.
    // Limit it to a few degrees, even at the extreme ends of the ellipse.
    const float section=(distance-floorf(distance/length)*length)/segment;
    const int i=int(floorf(section));
    const TrackPoint& a=track[wrap(i)];
    const TrackPoint& b=track[wrap(i+1)];
    const float z=mix(a.z,b.z,section-i), x=mix(a.x,b.x,section-i);
    return limit(3.3f+.073f*z-.024f*x,-12,9);
}

float orbitDaylight(float distance) {
    // Smooth approximation to the area of a disc above a straight limb.
    const float t=limit(.5f+orbitClearance(distance)/(2*orbitAtlas::radius),0,1);
    return t*t*(3-2*t);
}

void checkPad(Race& r) {
    // Called after contact resolution. A 10 ms step at top speed covers
    // 91 cm, far less than the length of one pad. Entering from the side
    // counts too. Braking on the strip can't restart a spent pad.
    if (r.brake || r.speed<1 || r.hit) return;
    const int section=int(r.dist/segment);
    const int local=wrap(section);
    for(const auto& pad:orbitPads) {
        const int part=local-pad.start;
        if (unsigned(part)>=padSections || fabsf(r.side-pad.lane)>padHalf) continue;
        const int token=section-part;
        if (r.lastPad==token) return;
        r.lastPad=token;
        r.padMs=padDuration;
        r.speed=fminf(padSpeed,r.speed+12);
        r.boost=true;
        soundCue(SoundCue::Boost);
        return;
    }
}

// The flight deck and its luminous boost pads.
namespace {
constexpr Color steel=rgb(0x5b6886),bright=rgb(0xd8f5ff);
constexpr Color hull=rgb(0x232e51),shadow=rgb(0x0b1129),ice=rgb(0x55f0ff);
constexpr Color amber=rgb(0xffac56),ion=rgb(0x19ffe3);

void booster(const Roadside& s,const BoostPad& pad,int index) {
    const float x=pad.lane,w=padHalf;
    const unsigned time=race.mode==Mode::Title || race.mode==Mode::Garage?race.timer:race.elapsed;
    const bool pulse=int((time/95)%padSections)==index;
    s.band(x-w-.035f,x+w+.035f,shadow);
    s.band(x-w,x+w,pulse?rgb(0x25ecff):rgb(0x019abf));
    s.band(x-w+.03f,x+w-.03f,pulse?rgb(0x027baf):rgb(0x114993));
    for(int j=-1;j<=1;j+=2) {
        float end=x+(w-.056f)*j;
        float rim=x+(w-.018f)*j;
        auto at=[&](float u,float t) {return s.a.at(u)*(1-t)+s.b.at(u)*t;};
        face(at(end,.02f),at(x,.39f),at(x,.94f),at(end,.57f),ion);
        face(at(end,.22f),at(x,.59f),at(x,.89f),at(end,.52f),pulse?0xffff:rgb(0xb9ffff));
        stroke(s.a.at(rim),s.b.at(rim),pulse?0xffff:ice);
    }
    if(settings.quality>=RayFX && s.a.mid.z>2 && s.a.mid.z<38) {
        V spot=s.a.at(x,.26f);
        lamp(spot,s.a.mid,s.a.up,.77f,ion);
        if(pulse && settings.quality==Shader && !trimEffects && spot.z>2)
            lightHalo(view.screen(spot),nearest(limit(96/spot.z,3,11)),ion,9,true);
    }
}

// Low, continuous guide lights keep the view above the deck unobstructed.
void barrier(const Roadside& s,int j,int id) {
    const float d=float(j), edge=d*1.39f;
    const Color light=j<0?amber:ice;
    s.wall(edge,-.42f,.14f,shadow);
    s.wall(edge,.14f,.31f,(id&2)?steel:hull);
    stroke(s.a.at(edge,.33f),s.b.at(edge,.33f),light);
    if (s.a.mid.z>72) return;
    if (!(id&1)) {
        s.crossbar(edge-d*.04f,edge+d*.03f,.04f,.63f,shadow);
        s.crossbar(edge-d*.035f,edge+d*.025f,.42f,.21f,bright);
    }
    const int arc=id&127;
    if(j<0 && arc>=35 && arc<=87 && !(id&3)) {
        // Chevron boards climb the outside of each banked turn.
        auto at=[&](float t,float h){return s.a.at(-1.45f+t,h);};
        face(at(-.11f,.6f),at(.11f,.6f),at(.11f,1.92f),at(-.11f,1.92f),shadow);
        for(int k=-1;k<=1;k+=2) {
            face(at(.00f,1.26f),at(.10f,1.26f),at(-.007f,1.26f+k*.53f),
                 at(-.10f,1.26f+k*.53f),amber);
        }
    }
    if (!(id&3)) {
        V source=s.a.at(edge,.55f);
        lamp(source,s.a.mid,s.a.up,.62f,light);
        if(settings.quality==Shader && !trimEffects && source.z>2 && source.z<39) {
            P p=view.screen(source);
            lightHalo(p,nearest(limit(52/source.z,2,7)),light,14,true);
            dot(p.x,p.y,0xffff);
        }
    }
}
} // namespace

void orbitDeck(const Roadside& s,int id) {
    const float z=s.a.mid.z;
    const int far=z>87?3:z>51?2:z>26?1:0;
    // Keep the deck continuous and free of lane markings. Only the rails
    // and energy pads interrupt the silhouette of the banked surface.
    s.band(-1.40f,-1,hull);
    s.band(1,1.40f,hull);
    Color surface=pavement(false,far,false);
    if (far>=2 || settings.quality!=Shader) {
        int shade=nearest(16*(1-orbitDaylight((id+.5f)*segment)));
        surface=blend565(surface,rgb(0x101631),shade);
    }
    s.band(-1,1,surface);
    for (const auto& pad:orbitPads) {
        if(unsigned(id-pad.start)<padSections) {booster(s,pad,id-pad.start);break;}
    }
}
void orbitFixtures(const Roadside& s,int id) {
    barrier(s,-1,id);
    barrier(s,1,id);
}
} // namespace rush
