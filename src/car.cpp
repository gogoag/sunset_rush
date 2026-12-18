#include "reflections.h"
#include "orbit.h"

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

// The hero car is close enough to resolve small reflections. Walk just the
// visible spans of its convex panels, interpolating local UVs instead of
// sampling a screen-aligned texture. U spans -1..1 and V runs top to bottom.
struct PanelPoint {float x,y,u,v;};
template<class Shade>
void panel(V a,V b,V c,V d,Shade shade) {
    if (a.z<nearPlane || b.z<nearPlane || c.z<nearPlane || d.z<nearPlane) return;
    auto project=[](V p,float u,float v) {
        const float k=view.lens/p.z;
        return PanelPoint{view.cx+p.x*k,view.cy+p.y*k,u,v};
    };
    const PanelPoint corners[]={project(a,-1,0),project(b,1,0),project(c,1,1),project(d,-1,1)};
    int first=height,last=0;
    for (auto& p:corners) {
        int y=nearest(p.y);
        if (y<first) first=y;
        if (y>last) last=y;
    }
    for (int y=first<0?0:first;y<last && y<height;++y) {
        PanelPoint ends[2];
        int n=0;
        const float row=y+.5f;
        for (int i=0;i<4 && n<2;++i) {
            const auto &p=corners[i],&q=corners[(i+1)&3];
            if ((p.y>row)==(q.y>row)) continue;
            const float f=(row-p.y)/(q.y-p.y);
            ends[n++]={mix(p.x,q.x,f),row,mix(p.u,q.u,f),mix(p.v,q.v,f)};
        }
        if (n!=2) continue;
        const int left=ends[0].x>ends[1].x;
        const auto &l=ends[left],&r=ends[1-left];
        int x0=nearest(l.x),x1=nearest(r.x);
        if (x0<0) x0=0;
        if (x1>width) x1=width;
        if (x1<=x0) continue;
        const float inv=1.f/(r.x-l.x),du=(r.u-l.u)*inv,dv=(r.v-l.v)*inv;
        float u=l.u+(x0+.5f-l.x)*du,v=l.v+(x0+.5f-l.x)*dv;
        auto* rowPixels=pixels+y*width;
        for (int x=x0;x<x1;++x,u+=du,v+=dv) rowPixels[x]=shade(u,v);
    }
}

Color tint(Color a,Color b,float amount) {
    return blend565(a,b,int(32*limit(amount,0,1)+.5f));
}
// Continuous lobes keep specular highlights stable at sub-pixel speeds.
float sheen(float d) {
    float k=limit(1-d*d,0,1);
    return k*k;
}
float ridge(float x) {
    x+=16; // all samples are positive for the car's local coordinates
    return fabsf(2*(x-int(x))-1);
}
struct Finish {
    float yaw, light, sweep;
    Color glint, sky, horizon;
    bool tunnel;

    void setup(float eye,bool inside) {
        tunnel=inside;
        float t=race.dist/segment;
        const TrackPoint &a=track[wrap(int(t))],&b=track[wrap(int(t)+1)];
        float heading=.57f*mix(a.dx,b.dx,t-int(t))+.36f*mix(a.dz,b.dz,t-int(t));
        yaw=limit(.13f*eye,-.6f,.6f);
        light=heading+.6f*yaw;
        sweep=0;
        if (inside) {
            // Alternating light banks in the tunnel repeat every six segments.
            sweep=sinf(race.dist*(6.2831853f/(6*segment)));
            glint=tint(rgb(0xff4f9c),aqua,.5f+.5f*sweep);
            sky=rgb(0x0c1234); horizon=rgb(0x47357a);
        } else if (settings.course==1) {
            glint=rgb(0x8dffff); sky=rgb(0x181d47); horizon=rgb(0xe658b9);
        } else if (settings.course==2) {
            glint=rgb(0xeaffff); sky=rgb(0x164387); horizon=rgb(0x8cdcff);
        } else if (settings.course==orbitCourse) {
            int sun=nearest(32*orbitDaylight(race.dist));
            glint=blend565(rgb(0x648fc7),rgb(0xffe7b2),sun);
            sky=rgb(0x070d22); horizon=blend565(rgb(0x1e3469),rgb(0x4d89cf),sun);
        } else {
            glint=rgb(0xfff3c4); sky=rgb(0x602381); horizon=rgb(0xff765c);
        }
    }

    Color window(float u,float t) const {
        // A curved panoramic reflection follows steering and world heading.
        const float x=u-light*.56f, y=t+u*u*.12f-.16f*u*yaw;
        Color c=tint(sky,horizon,y*1.6f);
        if (tunnel) {
            float bank=fabsf(u-yaw*.47f)-.32f-.40f*t;
            const float k=sheen(4*bank);
            c=tint(c,glint,k*(.69f+.30f*sweep));
            c=tint(c,snow,sheen(11*bank)*.8f);
        } else if (settings.course==1) {
            // Individual neon silhouettes reflected in smoked glass.
            const float s=12+x*4.3f;
            const int i=int(s);
            const float edge=.29f+.064f*((i*i+3*i+2)%7);
            if (y>edge) {
                c=rgb(0x151a44);
                if (s-i<.23f || y-edge<.08f)
                    c=i&1?rgb(0x55faff):rgb(0xff5aba);
            }
        } else if(settings.course==orbitCourse) {
            float arc=.47f+.19f*x*x;
            if(y>arc) c=tint(rgb(0x4899df),rgb(0x0c2453),2.8f*(y-arc));
            c=tint(c,rgb(0xb9fdff),sheen(13*(y-arc)));
            c=tint(c,glint,sheen(8*(x+.18f))*sheen(9*(y-.37f)));
        } else {
            const bool ice=settings.course==2;
            const float edge=.44f+.24f*ridge(1.34f*x)+.09f*ridge(3.7f*x);
            if (y>edge) {
                c=ice?rgb(0x335e9a):rgb(0x462453);
                if (y-edge<.16f) c=ice?rgb(0xddfaff):rgb(0x963f70);
            } else if (!ice) {
                const float dx=(x-.29f)*6.1f,dy=(y-.39f)*3.9f;
                c=tint(c,glint,2.5f-1.7f*(dx*dx+dy*dy));
            }
        }
        const float streak=u+.48f*t+.26f-.60f*yaw;
        c=tint(c,glint,.40f*sheen(3.2f*streak)+.84f*sheen(11*(streak-.27f)));
        return tint(c,rubber,.035f+.51f*u*u+.25f*t*t);
    }

    Color coat(Paint p,float u,float v,bool roof) const {
        const float k=u-.71f*light+.30f*v;
        Color c=tint(p.sun,p.body,roof?.38f+v*.62f:3.8f*v);
        c=tint(c,p.dark,.39f*u*u+(roof?0:.43f*v*v));
        if (roof && fabsf(fabsf(u)-.24f)<.096f) c=p.edge;
        const float flash=.27f*sheen(1.63f*k)+.35f*sheen(7*(k+.17f));
        return tint(c,glint,flash+(v<.09f?.41f:0));
    }

    Color flank(Paint p,float z,float v) const {
        const float spec=sheen(z-light+v*.53f);
        Color c=tint(p.body,p.shade,v);
        c=tint(c,p.dark,4*(v-.54f));
        return tint(c,glint,.32f*spec+.45f*sheen((v-.06f)*6));
    }
};

// A tyre is an octagonal cylinder with an inset sidewall, rim and hub.
// Axis directions are shared with the suspension so all four contact patches
// follow the same pitch and bank as the road.
void wheel(const Frame& f,float side,float axle,bool visible,bool alloy) {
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
        const Color rim=alloy?(i&1?(i<4?rgb(0xf0faff):chrome):rgb(0x393754)):
                              (i&1?chrome:rgb(0x686589));
        facet(hub,hub+a*0.62f,hub+b*0.62f,rim);
    }
    V r=f.forward*0.081f,u=f.up*0.081f;
    face(hub-r-u,hub+r-u,hub+r+u,hub-r+u,alloy?rgb(0xff6849):ink);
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
    const bool shader=settings.quality==Shader;
    const bool polished=shader && player;
    // Swap the selected livery with its owner so all six remain distinct.
    Paint p=paints[player?settings.paint:paint==settings.paint?0:paint];
    if (inTunnel) {
        p.sun=p.body; p.body=p.shade; p.shade=p.dark; p.edge=aqua;
    }
    if (settings.course==orbitCourse) {
        // A rival can already be in direct light while we are still in
        // the planet's shadow. Use each car's own orbital position.
        const float day=orbitDaylight(player?race.dist:race.ai[paint-1].dist);
        const Color bounce=rgb(0x17264b);
        const int shade=nearest((1-day)*14);
        p.sun=blend565(p.sun,bounce,shade+1);
        p.body=blend565(p.body,bounce,shade+2);
        p.shade=blend565(p.shade,rgb(0x0b1230),shade+3);
        p.edge=blend565(p.edge,day>.5f?rgb(0xffeac4):rgb(0x688cc5),4+shade);
    } else if (shader) {
        const bool dark=inTunnel || settings.course==1;
        Color light=dark?rgb(0x5ebafe):settings.course==2?rgb(0xa6e5ff):rgb(0xffb265);
        p.sun=blend565(p.sun,light,dark?8:5);
        p.body=blend565(p.body,light,dark?4:2);
        p.shade=blend565(p.shade,ink,dark?7:3);
        p.edge=blend565(p.edge,light,dark?17:5);
    }
    auto at=[&](float x,float y,float z){return f.at(x,y,z);};
    // Project the contact shadow onto the inclined road plane.
    if(settings.course!=orbitCourse)
        face(at(-1.41f,.01f,-2.12f),at(1.13f,.01f,-2.12f),
             at(1.14f,.01f,1.66f),at(-1.69f,.01f,1.66f),rgb(0x2c2147));
    face(at(-1.05f,.02f,-1.95f),at(1.06f,.02f,-1.95f),
         at(1.1f,.02f,1.63f),at(-1.11f,.02f,1.63f),settings.course==orbitCourse?rgb(0x050b19):ink);
    if (!player && f.pos.z>19) {distant(f,p); return;}

    const float eye=-dot3(f.pos,f.right);
    const float side=eye>0?1.0f:-1.0f;
    Finish finish{};
    if (polished) finish.setup(eye,inTunnel);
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
            if (polished && s==side && fabsf(eye)>.93f) {
                panel(a1,b1,b0,a0,[&](float u,float v) {
                    return finish.flank(p,mix(a.z,b.z,.5f+.5f*u),v);
                });
                face(a1,b1,b1+(b2-b1)*.23f,a1+(a2-a1)*.23f,
                     tint(p.sun,finish.glint,.38f+.35f*sheen(i-2+finish.light)));
            }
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
        if (polished && s==side) {
            face(at(.81f*s,.98f,.64f),at(.705f*s,1.26f,.22f),
                 at(.72f*s,1.26f,-.55f),at(.80f*s,1,-.96f),
                 tint(finish.sky,finish.horizon,.54f));
            facet(at(.86f*s,.86f,-.51f),at(.72f*s,1.26f,-.10f),
                  at(.72f*s,1.26f,-.28f),tint(glass,finish.glint,.52f));
        }
        face(at(.83f*s,.81f,.58f),at(1.17f*s,.84f,.51f),
             at(1.16f*s,.97f,.49f),at(.98f*s,.97f,.53f),p.body);
    }
    face(at(-.69f,1.32f,.27f),at(.69f,1.32f,.27f),at(.71f,1.34f,-.62f),at(-.71f,1.34f,-.62f),p.edge);
    face(at(-.67f,1.33f,.18f),at(.67f,1.33f,.18f),at(.7f,1.35f,-.61f),at(-.7f,1.35f,-.61f),p.body);
    face(at(-.71f,1.34f,-.62f),at(.71f,1.34f,-.62f),at(.91f,.84f,-1.59f),at(-.91f,.84f,-1.59f),p.sun);
    auto window=[&](float x,float t){return at(x,1.30f-.43f*t,-.69f-.82f*t);};
    face(window(-.67f,0),window(.67f,0),window(.81f,1),window(-.81f,1),glass);
    if (polished) {
        panel(at(-.67f,1.33f,.18f),at(.67f,1.33f,.18f),at(.7f,1.35f,-.61f),at(-.7f,1.35f,-.61f),
              [&](float u,float v){return finish.coat(p,u,v,true);});
        panel(window(-.67f,0),window(.67f,0),window(.81f,1),window(-.81f,1),
              [&](float u,float v){return finish.window(u,v);});
    } else {
        const float glint=limit(eye*.05f,-.18f,.18f);
        Color reflection=settings.course==1?rgb(0x2472bc):settings.course==2?rgb(0x589ecc):
                         settings.course==orbitCourse?rgb(0x2e5485):rgb(0x885680);
        face(window(-.35f+glint,0),window(.13f+glint,0),window(-.24f+glint,1),window(-.60f+glint,1),reflection);
        if (settings.quality!=Classic) {
            const float linePos=glint+.36f;
            face(window(linePos,0),window(linePos+.10f,0),window(linePos-.22f,1),window(linePos-.34f,1),
             inTunnel || settings.course==1 || settings.course==orbitCourse?aqua:rgb(0xf8b0a4));
            for (int j=-1;j<=1;j+=2) {
                float x=j*.17f;
                face(at(x-.07f,1.34f,.17f),at(x+.07f,1.34f,.17f),
                     at(x+.07f,1.36f,-.60f),at(x-.07f,1.36f,-.60f),p.edge);
            }
        }
    }
    face(window(-.65f,0),window(.65f,0),window(.65f,.09f),window(-.65f,.09f),
         polished?tint(finish.sky,finish.glint,.68f):rgb(0x94b2ef));

    wheel(f,-side,-1.22f,false,polished);
    if (fabsf(eye)>.93f) {
        face(at(side*1.01f,.21f,-.85f),at(side*1.01f,.52f,-.65f),
             at(side*1.01f,.33f,.72f),at(side*1.01f,.21f,.76f),p.dark);
        wheel(f,side,1.32f,true,polished);
    }
    wheel(f,side,-1.22f,fabsf(eye)>.93f,polished);

    // Tail fascia. All details have world dimensions and share the camera.
    auto tail=[&](float l,float y,float r,float top,Color c,float z=-1.93f) {
        face(at(l,y,z),at(r,y,z),at(r,top,z),at(l,top,z),c);
    };
    tail(-1.01f,.12f,1.01f,.81f,p.shade);
    tail(-.98f,.09f,.98f,.17f,ink);
    tail(-1.05f,.26f,1.05f,.72f,p.body);
    tail(-1.01f,.72f,1.01f,.81f,p.sun);
    if (polished) {
        panel(at(-1.01f,.81f,-1.93f),at(1.01f,.81f,-1.93f),
              at(1.05f,.26f,-1.93f),at(-1.05f,.26f,-1.93f),
              [&](float u,float v){return finish.coat(p,u,v,false);});
    }
    tail(-.96f,.41f,.96f,.71f,rubber);
    tail(-.9f,.10f,.9f,.22f,rubber);
    tail(-.23f,.26f,.23f,.47f,ink);
    tail(-.18f,.29f,.18f,.41f,snow);
    tail(-.08f,.32f,.08f,.36f,p.dark);
    const bool braking=player && race.brake;
    if (polished) {
        tail(-.92f,.50f,.92f,.66f,rgb(0x5d1232));
        tail(-.34f,.55f,.34f,.59f,braking?pink:rgb(0xab143b));
        tail(-.11f,.49f,.11f,.65f,rubber);
        facet(at(-.08f,.62f,-1.94f),at(.08f,.62f,-1.94f),at(0,.51f,-1.94f),chrome);
        for (int i=-2;i<=2;++i) tail(i*.14f-.024f,.07f,i*.14f+.024f,.19f,rgb(0x393258));
    }
    for (int s=-1;s<=1;s+=2) {
        tail(.35f*s,.47f,.9f*s,.65f,braking?snow:rgb(0xff2743));
        tail(.35f*s,.60f,.9f*s,.65f,braking?0xffff:rgb(0xffac70));
        tail(.61f*s,.49f,.66f*s,.65f,p.dark);
        if (polished) {
            tail(.40f*s,.52f,.86f*s,.56f,braking?rgb(0xff6943):rgb(0x951332));
            tail(.62f*s,.46f,.66f*s,.66f,rubber);
            tail(.80f*s,.49f,.84f*s,.66f,rubber);
            tail(.46f*s,.58f,.57f*s,.63f,braking?0xffff:snow);
            tail(.72f*s,.58f,.77f*s,.63f,braking?0xffff:snow);
        }
        tail(.44f*s,.13f,.70f*s,.25f,chrome);
        tail(.49f*s,.13f,.66f*s,.22f,rubber);
        if (player && race.boost && (race.mode==Mode::Racing || race.mode==Mode::Paused)) {
            const float len=.80f+float((race.elapsed/40+s*5)%7)*.061f;
            facet(at(.39f*s,.21f,-1.95f),at(.78f*s,.21f,-1.95f),at(.57f*s,.08f,-1.95f-len),rgb(0x2cd8ff));
            facet(at(.47f*s,.20f,-1.96f),at(.69f*s,.20f,-1.96f),at(.57f*s,.11f,-1.95f-len*.65f),snow);
        }
    }
    // Small wing with two end plates, deliberately below the window line.
    tail(-.77f,.77f,-.69f,.98f,ink,-1.81f); tail(.69f,.77f,.77f,.98f,ink,-1.81f);
    face(at(-1.08f,1,-1.63f),at(1.08f,1,-1.63f),at(1.08f,1,-1.93f),at(-1.08f,1,-1.93f),p.edge);
    tail(-1.08f,.91f,1.08f,1,ink);
    if (polished) {
        panel(at(-1.08f,1,-1.63f),at(1.08f,1,-1.63f),at(1.08f,1,-1.93f),at(-1.08f,1,-1.93f),
              [&](float u,float v){return tint(p.sun,p.edge,.17f+.66f*sheen(1.5f*(u-.72f*finish.light))+.18f*v);});
        tail(-1.04f,.96f,1.04f,1,tint(p.body,finish.glint,.36f));
        tail(-.26f,.92f,.26f,.97f,braking?snow:rgb(0xff2743));
    }
    for (int s=-1;s<=1;s+=2)
        face(at(1.08f*s,.89f,-1.60f),at(1.08f*s,1.06f,-1.60f),at(1.08f*s,1.05f,-1.96f),at(1.08f*s,.86f,-1.96f),p.shade);
}
} // namespace rush
