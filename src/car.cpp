#include "view.h"

namespace rush {
namespace {
struct Paint {Color edge, sun, body, shade, dark;};
constexpr Paint paints[]={
    {rgb(0xffefbc),rgb(0xff7749),rgb(0xff2341),rgb(0xb30e48),rgb(0x610f40)},
    {rgb(0xeaffff),rgb(0x72ffff),rgb(0x1ad3ed),rgb(0x137db6),rgb(0x153575)},
    {rgb(0xfffecd),rgb(0xffdf58),rgb(0xffa91c),rgb(0xdf552c),rgb(0x8d2244)},
    {rgb(0xffc6fb),rgb(0xff8ef7),rgb(0xd854f2),rgb(0x8022ae),rgb(0x461c74)},
    {rgb(0xf5ffb0),rgb(0xd7ff6e),rgb(0x8edb32),rgb(0x258954),rgb(0x164764)},
    {0xffff,rgb(0xeee6fe),rgb(0xc0d5fd),rgb(0x768ad5),rgb(0x453e8b)}
};
constexpr Color rubber=rgb(0x100c22),glass=rgb(0x18224e),chrome=rgb(0xbbb3d3);
struct Profile {float z,half,shoulder,belt;};
constexpr Profile shell[]={
    { 2.03f,0.89f,0.45f,0.37f}, { 1.36f,1.04f,0.71f,0.56f},
    { 0.63f,0.99f,0.78f,0.60f}, {-0.58f,1.00f,0.83f,0.64f},
    {-1.31f,1.10f,0.87f,0.68f}, {-1.92f,1.03f,0.81f,0.66f}
};

// A tyre is an octagonal cylinder with an inset sidewall, rim and hub.
// Axis directions are shared with the suspension so all four contact patches
// follow the same pitch and bank as the road.
void wheel(const Frame& f,float side,float axle,bool visible) {
    constexpr float circle[9]={0,0.7071f,1,0.7071f,0,-0.7071f,-1,-0.7071f,0};
    const V hub=f.at(side*1.09f,0.34f,axle),inner=f.right*(-0.31f*side);
    V ring[9];
    ring[0]=hub+f.forward*0.34f;
    for (int i=1;i<=8;++i) {
        const V radial=f.up*circle[i]+f.forward*circle[(i+2)&7];
        ring[i]=hub+radial*0.34f;
        if (i>=5) face(ring[i-1],ring[i],ring[i]+inner,ring[i-1]+inner,rubber);
    }
    if (!visible) return;
    for(int i=0;i<8;++i) {
        const V a=ring[i]-hub,b=ring[i+1]-hub;
        face(ring[i],ring[i+1],hub+b*0.62f,hub+a*0.62f,rubber);
        facet(hub,hub+a*0.62f,hub+b*0.62f,i&1?chrome:rgb(0x686589));
    }
    V r=f.forward*0.081f,u=f.up*0.081f;
    face(hub-r-u,hub+r-u,hub+r+u,hub-r+u,ink);
}

void distant(const Frame& f, Paint p) {
    auto at=[&](float x,float y,float z){return f.at(x,y,z);};
    face(at(-1.04f,0,-1.9f),at(1.04f,0,-1.9f),at(1.04f,.78f,-1.9f),at(-1.04f,.78f,-1.9f),rubber);
    for(int s=-1;s<=1;s+=2) {
        face(at(s,0,-1.9f),at(s,.72f,-1.9f),at(s,.7f,1.9f),at(s,0,1.9f),p.shade);
    }
    face(at(-1.06f,.26f,-1.94f),at(1.06f,.26f,-1.94f),at(1.06f,.84f,-1.94f),at(-1.06f,.84f,-1.94f),p.body);
    face(at(-1.02f,.84f,-1.94f),at(1.02f,.84f,-1.94f),at(.73f,1.32f,.5f),at(-.73f,1.32f,.5f),p.sun);
    face(at(-.84f,.86f,-1.42f),at(.84f,.86f,-1.42f),at(.65f,1.26f,-.45f),at(-.65f,1.26f,-.45f),glass);
    if (f.pos.z<38) {
        face(at(-.88f,.44f,-1.95f),at(.88f,.44f,-1.95f),at(.88f,.65f,-1.95f),at(-.88f,.65f,-1.95f),ink);
        for(int i=-1;i<=1;i+=2)
            face(at(.52f*i,.49f,-1.96f),at(.88f*i,.49f,-1.96f),at(.88f*i,.65f,-1.96f),at(.52f*i,.65f,-1.96f),pink);
    }
}
} // namespace

void car(const Frame& f,int paint,bool inTunnel) {
    if (f.pos.z<1.45f || fabsf(f.pos.x)>f.pos.z*1.15f+3.5f) return;
    const bool player=paint==0;
    Paint p=paints[paint];
    if (inTunnel) {
        p.sun=p.body; p.body=p.shade; p.shade=p.dark; p.edge=aqua;
    }
    auto at=[&](float x,float y,float z){return f.at(x,y,z);};
    // Project the contact shadow onto the inclined road plane.
    face(at(-1.41f,.01f,-2.12f),at(1.13f,.01f,-2.12f),
         at(1.14f,.01f,1.66f),at(-1.69f,.01f,1.66f),rgb(0x2c2147));
    face(at(-1.05f,.02f,-1.95f),at(1.06f,.02f,-1.95f),
         at(1.1f,.02f,1.63f),at(-1.11f,.02f,1.63f),ink);
    if (!player && f.pos.z>19) {distant(f,p); return;}

    const float eye=-dot3(f.pos,f.right);
    const float side=eye>0?1.0f:-1.0f;
    // Build the shoulders, rocker panels and deck from successive cross sections.
    for (int i=0;i<5;++i) {
        Profile a=shell[i], b=shell[i+1];
        for (int j=-1;j<=1;j+=2) {
            const float s=side*j;
            const V a0=at(s*a.half,.145f,a.z), b0=at(s*b.half,.145f,b.z);
            const V a1=at(s*a.half,a.belt,a.z), b1=at(s*b.half,b.belt,b.z);
            const V a2=at(s*(a.half-.095f),a.shoulder,a.z), b2=at(s*(b.half-.095f),b.shoulder,b.z);
            face(a0,b0,b1,a1,i==2?p.shade:p.body);
            face(a1,b1,b2,a2,s>0?p.sun:p.body);
        }
        face(at(.095f-a.half,a.shoulder,a.z),at(a.half-.095f,a.shoulder,a.z),
             at(b.half-.095f,b.shoulder,b.z),at(.095f-b.half,b.shoulder,b.z),p.sun);
    }

    // Canopy, sloping windscreen, side glass and roof.
    face(at(-.87f,.79f,.95f),at(.87f,.79f,.95f),at(.69f,1.32f,.27f),at(-.69f,1.32f,.27f),glass);
    for (int i=-1;i<=1;i+=2) {
        const float s=side*i;
        face(at(.87f*s,.79f,.95f),at(.69f*s,1.32f,.27f),
             at(.71f*s,1.34f,-.62f),at(.87f*s,.85f,-1.53f),p.body);
        face(at(.85f*s,.84f,.80f),at(.705f*s,1.26f,.22f),
             at(.72f*s,1.26f,-.55f),at(.86f*s,.86f,-1.23f),glass);
        face(at(.83f*s,.81f,.58f),at(1.17f*s,.84f,.51f),
             at(1.16f*s,.97f,.49f),at(.98f*s,.97f,.53f),p.body);
    }
    face(at(-.69f,1.32f,.27f),at(.69f,1.32f,.27f),at(.71f,1.34f,-.62f),at(-.71f,1.34f,-.62f),p.edge);
    face(at(-.67f,1.33f,.18f),at(.67f,1.33f,.18f),at(.7f,1.35f,-.61f),at(-.7f,1.35f,-.61f),p.body);
    face(at(-.71f,1.34f,-.62f),at(.71f,1.34f,-.62f),at(.91f,.84f,-1.59f),at(-.91f,.84f,-1.59f),p.sun);
    auto window=[&](float x,float t){return at(x,1.30f-.43f*t,-.69f-.82f*t);};
    face(window(-.67f,0),window(.67f,0),window(.81f,1),window(-.81f,1),glass);
    const float glint=limit(eye*.05f,-.18f,.18f);
    face(window(-.35f+glint,0),window(.13f+glint,0),window(-.24f+glint,1),window(-.60f+glint,1),rgb(0x5f5896));
    face(window(-.65f,0),window(.65f,0),window(.65f,.09f),window(-.65f,.09f),rgb(0x94b2ef));

    wheel(f,-side,-1.22f,false);
    if (fabsf(eye)>.93f) {
        face(at(side*1.01f,.21f,-.85f),at(side*1.01f,.52f,-.65f),
             at(side*1.01f,.33f,.72f),at(side*1.01f,.21f,.76f),p.dark);
        wheel(f,side,1.32f,true);
    }
    wheel(f,side,-1.22f,fabsf(eye)>.93f);

    // Tail fascia. All details have world dimensions and share the camera.
    auto tail=[&](float l,float y,float r,float top,Color c,float z=-1.93f) {
        face(at(l,y,z),at(r,y,z),at(r,top,z),at(l,top,z),c);
    };
    tail(-1.01f,.12f,1.01f,.81f,p.shade);
    tail(-.98f,.09f,.98f,.17f,ink);
    tail(-1.05f,.26f,1.05f,.72f,p.body);
    tail(-1.01f,.72f,1.01f,.81f,p.sun);
    tail(-.96f,.41f,.96f,.71f,rubber);
    tail(-.9f,.10f,.9f,.22f,rubber);
    tail(-.23f,.26f,.23f,.47f,ink);
    tail(-.18f,.29f,.18f,.41f,snow);
    tail(-.08f,.32f,.08f,.36f,p.dark);
    const bool braking=player && race.brake;
    for (int s=-1;s<=1;s+=2) {
        tail(.35f*s,.47f,.9f*s,.65f,braking?snow:rgb(0xff2743));
        tail(.35f*s,.60f,.9f*s,.65f,braking?0xffff:rgb(0xffac70));
        tail(.61f*s,.49f,.66f*s,.65f,p.dark);
        tail(.44f*s,.13f,.70f*s,.25f,chrome);
        tail(.49f*s,.13f,.66f*s,.22f,rubber);
        if (player && race.boost && race.mode==Mode::Racing) {
            const float len=.80f+float((race.elapsed/40+s*5)%7)*.061f;
            facet(at(.39f*s,.21f,-1.95f),at(.78f*s,.21f,-1.95f),at(.57f*s,.08f,-1.95f-len),rgb(0x2cd8ff));
            facet(at(.47f*s,.20f,-1.96f),at(.69f*s,.20f,-1.96f),at(.57f*s,.11f,-1.95f-len*.65f),snow);
        }
    }
    // Small wing with two end plates, deliberately below the window line.
    tail(-.77f,.77f,-.69f,.98f,ink,-1.81f); tail(.69f,.77f,.77f,.98f,ink,-1.81f);
    face(at(-1.08f,1,-1.63f),at(1.08f,1,-1.63f),at(1.08f,1,-1.93f),at(-1.08f,1,-1.93f),p.edge);
    tail(-1.08f,.91f,1.08f,1,ink);
    for (int s=-1;s<=1;s+=2)
        face(at(1.08f*s,.89f,-1.60f),at(1.08f*s,1.06f,-1.60f),at(1.08f*s,1.05f,-1.96f),at(1.08f*s,.86f,-1.96f),p.shade);
}
} // namespace rush
