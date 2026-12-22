#include "view.h"
#include "optics.h"
#include "reflections.h"
#include "surface.h"
#include "roadside.h"
#include "shadows.h"
#include "orbit.h"

namespace rush {
namespace {
constexpr int depth=34;
bool tunnel(int i) {
    if(settings.course==orbitCourse) return false;
    if(settings.course==1) return (i>=66 && i<80) || (i>=182 && i<198);
    if(settings.course==2) return (i>=41 && i<61) || (i>=146 && i<164);
    return coastTunnel(i);
}
int bridgeOffset(int i) {
    if(settings.course==1) return ((i+110)&127)-4;
    if(settings.course==2) return i-88;
    return (i&127)-40;
}
bool bridge(int i) {return unsigned(bridgeOffset(i))<32;}
float bank(float bend) {return limit(1.38f*bend,-0.075f,0.115f);}

struct Camera : ViewPose {
    float sp,cp,sr,cr;
    V rotate(float x,float y,float z) const {
        const float v=cp*y+sp*z;
        return {cr*x-sr*v,sr*x+cr*v,cp*z-sp*y};
    }
} cam;
V vertical;

using Section=RoadEdge;
using Slice=Roadside;
ViewRow rows[depth+1];
Section road[depth+1];

TrackPoint sample(float distance) {
    float t=distance/segment;
    const int i=int(floorf(t));
    t-=i;
    const TrackPoint& a=track[wrap(i)];
    const TrackPoint& b=track[wrap(i+1)];
    return {mix(a.x,b.x,t),mix(a.y,b.y,t),mix(a.z,b.z,t),
            mix(a.dx,b.dx,t),mix(a.dz,b.dz,t),mix(a.bend,b.bend,t)};
}
float grade(float d) {
    return (sample(d+segment).y-sample(d-segment).y)/(2*segment);
}

// Tangential chase rig. The camera follows a short arc around the car while
// looking further into the corner. Body and scenery use the same eye point.
SunDisc follow(bool coastal,V& sun,Sunrise& sunrise) {
    const TrackPoint p=sample(race.dist);
    const TrackPoint ahead=sample(race.dist+14);
    const bool garage=race.mode==Mode::Garage;
    const bool title=race.mode==Mode::Title || garage;
    const float speed=title?0.63f:limit(race.speed/65,0,1);
    const float turn=limit(p.bend*12.5f,-.85f,1);
    const float steer=speed*race.steering;
    const bool space=settings.course==orbitCourse;
    const float orbit=title?.53f*cosf(.00062f*race.timer):
        space?-.095f*turn*speed+.025f*steer:.274f*turn*speed+.070f*steer;
    // Counter the swing of the bumper, keeping both tyres clear of the HUD.
    const float pan=title?-.17f*orbit:space?.065f*turn*speed-race.side*.026f:
        .14f*orbit+ahead.bend*.12f-race.side*.032f-steer*.022f;
    const float back=title?7.12f:6.82f+.18f*speed;
    const float along=back*cosf(orbit);
    const float side=race.side*halfRoad;
    const Tilt tilt=space?orbitTilt(race.dist/segment):Tilt{1,0};
    // Follow only part of the camber. Moving the eye around the car by
    // the same angle keeps the rear axle anchored when the horizon tilts.
    const float roll=(space?-.49f*tilt.s/tilt.c:0)-.042f*turn*speed-.016f*steer;
    cam.cr=1.0f/sqrtf(1+roll*roll); cam.sr=roll*cam.cr;
    const float eye=title?1.67f:2.30f+.14f*speed;
    const float swing=back*sinf(orbit);
    const float lateral=space?side*tilt.c+swing-eye*cam.sr:limit(side+swing,-8.25f,8.25f);
    const float yaw=pan-atan2f(space?swing:lateral-side,along);
    float u=sinf(yaw),v=cosf(yaw);
    cam.dx=p.dx*v+p.dz*u;
    cam.dz=p.dz*v-p.dx*u;
    const float rise=grade(race.dist);
    cam.x=p.x-along*p.dx+p.dz*lateral;
    cam.z=p.z-along*p.dz-p.dx*lateral;
    cam.y=p.y-along*rise-side*(space?tilt.s:bank(p.bend))+eye*(space?cam.cr:1);
    const float pitch=limit(.76f*rise+.24f*(ahead.y-p.y)/14,-.14f,.128f);
    cam.cp=1.0f/sqrtf(1+pitch*pitch); cam.sp=pitch*cam.cp;
    int shake=0,bounce=0;
    if (race.hit && (race.mode==Mode::Racing || race.mode==Mode::Paused)) shake=int((race.elapsed/33)%5)-2;
    if (fabsf(race.side)>1 && race.speed>14) bounce=int((race.elapsed/37)%3)-1;
    view={title?140.0f:133.0f-6*speed-limit((race.speed-62)*.70f,0,11),
          garage?179:120+shake,(title?61:49)+bounce};
    vertical=cam.rotate(0,-1,0);
    if(space) {
        if(!title) view.cy+=9;
        sunrise=orbitSky(title?cam.dx:p.dx,title?cam.dz:p.dz,pitch,cam.cr,cam.sr);
        return {};
    }
    if(coastal) {
        // Sweep the sunset over the inland side on the eastbound bends.
        // Choose the bearing from the road tangent, then rotate that vector
        // with the camera so steering and FOV do not drag shadows sideways.
        const float east=p.dx>0?p.dx*p.dx:0;
        const float bearing=(45-52*p.dx+8*p.dz-108*east)/128.f;
        sun=title ? cam.rotate(bearing,-.18f,1)
                  : cam.rotate(bearing*v-u,-.18f,v+bearing*u);
    }
    return horizon(view.cy+nearest(pitch*view.lens/cam.cr),cam.dx,cam.dz,roll,view.lens,sun);
}
Section fromRow(const ViewRow& row,float bend,float section) {
    if(settings.course==orbitCourse) {
        const Tilt t=orbitTilt(section);
        return {cam.rotate(row.x,row.y,row.z),
                cam.rotate(row.rightX*t.c,halfRoad*t.s,row.rightZ*t.c),
                cam.rotate(row.rightX*t.s/halfRoad,-t.c,row.rightZ*t.s/halfRoad)};
    }
    return {cam.rotate(row.x,row.y,row.z),cam.rotate(row.rightX,halfRoad*bank(bend),row.rightZ),vertical};
}

// Past the normal draw distance there is no terrain to hide the far end
// of the road. Follow the actual ellipse with a coarse ribbon all the
// way to the edge of the view, even when it turns back towards the camera.
void distantOrbit(int start,const Section& first) {
    Section a=first;
    for(int k=3;k<=144;k+=3) {
        const int id=wrap(start+k);
        ViewRow row;
        transformRows(&row,track+id,1,cam);
        const Section b=fromRow(row,track[id].bend,float(id));
        if(a.mid.z<2 || b.mid.z<2) break;
        const float x=view.cx+view.lens*a.mid.x/a.mid.z;
        if(x>width+view.lens*10/a.mid.z || x< -view.lens*10/a.mid.z) break;
        const Slice s{a,b};
        const Color panel=blend565(rgb(0x253251),rgb(0x4e6286),nearest(32*orbitDaylight(id*segment)));
        const int fog=nearest(limit((a.mid.z-120)*.082f,0,19));
        constexpr Color voidTint=rgb(0x0a1228);
        s.band(-1.39f,1.39f,blend565(panel,voidTint,fog));
        stroke(a.at(-1.39f,.33f),b.at(-1.39f,.33f),blend565(rgb(0xd99550),voidTint,fog));
        stroke(a.at(1.39f,.33f),b.at(1.39f,.33f),blend565(rgb(0x5ac5ee),voidTint,fog));
        a=b;
    }
}

Frame chassis(float d,float side,bool player) {
    TrackPoint p=sample(d);
    ViewRow r;
    transformRows(&r,&p,1,cam);
    const float section=d/segment;
    const Section s=fromRow(r,p.bend,section);
    V right=unit(s.across);
    float pitch=grade(d);
    if(settings.course==orbitCourse)
        pitch-=side*halfRoad*(orbitTilt(section+1).s-orbitTilt(section-1).s)/(2*segment);
    V forward=cam.rotate(-r.rightZ/halfRoad,-pitch,r.rightX/halfRoad);
    V up=unit(cross(right,forward));
    forward=cross(up,right);
    const float yaw=player?race.steering*limit(race.speed*.004f,0,.17f):0.0f;
    const float sn=sinf(yaw),cs=cosf(yaw);
    const V nose=forward*cs+right*sn;
    const V across=right*cs-forward*sn;
    return {s.at(side),across,up,nose};
}
void taillights(const Frame& f,bool player) {
    if(settings.quality<RayFX || f.pos.z>44) return;
    // On the coast and mountain, keep only a faint pool at the bumper.
    // The actual LEDs and exhaust are drawn separately on the car.
    const bool faint=settings.course==0 || settings.course==2;
    const bool jet=player && race.boost;
    const float radius=jet?.32f:player && race.brake?.38f:.27f;
    for(int j=-1;j<=1;j+=2) {
        V spot=f.at(.62f*j,faint?.16f:.56f,-1.95f);
        lamp(spot,f.pos,f.up,faint?radius*.46f:radius,
             jet?rgb(0x41eaff):rgb(0xff3951),faint?Reflection::Glint:Reflection::Streak);
    }
}

void asphalt(const Slice& s,int id,bool coastal) {
    const bool dark=tunnel(id), alt=(id&1), water=bridge(id);
    const float z=s.a.mid.z;
    const int far=z>98?3:z>58?2:z>30?1:0;
    bool city=settings.course==1,alpine=settings.course==2;
    if (!water && !dark && settings.quality!=Shader) {
        Color ground=city?(id&2?rgb(0x242546):rgb(0x2e2857)):
                     alpine?(id&2?rgb(0xceeaff):rgb(0xbbdbf7)):(id&2?rgb(0x108878):rgb(0x167968));
        s.band(-4.2f,-1.18f,ground);
        s.band(1.18f,(id&64)?3.9f:1.72f,settings.course?ground:(id&2?rgb(0x1c9d87):rgb(0x18917f)));
    }
    Color verge=dark?rgb(0x27254a):city?rgb(0x363269):alpine?rgb(0xf5fcff):
                water?rgb(0x817d9a):id&2?coastShoulderA:coastShoulderB;
    float apron=dark?1.58f:water?1.44f:1.26f;
    s.band(-apron,-1,verge); s.band(1,apron,verge);
    s.band(-1,1,pavement(dark,far,alt));
    if (z<44) {
        // Longitudinal lanes worn into the pavement and tapered shadow edges.
        for (int i=-1;i<=1;i+=2) {
            float side=float(i);
            s.band(.88f*side,.997f*side,shoulder(dark));
            s.band(.10f*side,.207f*side,wear(dark,alt));
        }
    }
    for (int i=-1;i<=1;i+=2) {
        float side=float(i);
        s.band(.994f*side,1.098f*side,city?(alt?rgb(0xbb2d87):rgb(0x512864)):
               alpine?(alt?rgb(0x2c87d9):snow):coastal?(alt?coastWhite:coastRed):(alt?snow:pink));
        s.band(.941f*side,.965f*side,dark||city?aqua:coastal?coastYellow:gold);
        if (alt) s.band(.316f*side,.348f*side,dark||city?rgb(0xbecefc):coastal?coastWhite:snow);
    }
    if (id==0 || id==255) {
        const Section& edge=id==0?s.a:s.b;
        const Section& to=id==0?s.b:s.a;
        for (int i=0;i<16;++i) {
            float x=-1+i*.125f;
            V l=edge.at(x),r=edge.at(x+.125f);
            face(l,r,r+(to.at(x+.125f)-r)*.145f,l+(to.at(x)-l)*.145f,
                 ((i+id)&1)?ink:snow);
        }
    }
}

void rail(const Slice& s,float side,int id) {
    const float e=1.425f*side;
    if(settings.quality==Shader) {
        bool night=settings.course==1,ice=settings.course==2;
        const Color shine=night?(side<0?aqua:rgb(0xff539f)):ice?rgb(0xe0fbff):rgb(0xff9268);
        s.band(1.09f*side,e,night?rgb(0x302656):ice?rgb(0xbacdec):rgb(0x835772));
        s.wall(e,0,.27f,night?rgb(0x180f36):ice?rgb(0x586994):rgb(0x663d5d));
        s.wall(e,.66f,.77f,ink);
        stroke(s.a.at(e,.79f),s.b.at(e,.79f),shine);
        stroke(s.a.at(e,.28f),s.b.at(e,.28f),shine);
        s.crossbar(e-.019f,e+.019f,0,.88f,ink);
        if(s.a.mid.z<50) {
            V k=s.a.at(e,.83f);
            stroke(k,k+s.a.up*.14f,shine);
            stroke(s.a.at(e,.66f),s.b.at(e,.27f),night?rgb(0x383272):rgb(0x744565));
        }
        return;
    }
    s.wall(e,0,.76f,id&1?rgb(0x3c3a5b):rgb(0x5c5472));
    s.wall(e,.54f,.68f,id&1?rgb(0x40dce9):rgb(0x7cfaf5));
    s.band(e,1.49f*side,rgb(0xe0c4ce),.76f);
    s.crossbar(e-.017f,e+.017f,.0f,.80f,ink);
}

// Keep thin objects connected when their projected width drops below one pixel.
void wire(V a,V b,Color c) {
    if (a.z<nearPlane || b.z<nearPlane) return;
    P l=view.screen(a),r=view.screen(b);
    if ((l.x<0 && r.x<0) || (l.y<0 && r.y<0) ||
        (l.x>=width && r.x>=width) || (l.y>=height && r.y>=height)) return;
    line(l,r,c);
}
void viaduct(const Slice& s,int id) {
    const int k=bridgeOffset(id)-4;
    auto cable=[](int n) {
        if (n<0) return 13.0f+3.1f*n;
        if (n>16) return 13.0f-(n-16)*1.125f;
        float t=float(n-8);
        return 3.3f+.152f*t*t;
    };
    const bool tower=k==0 || k==16;
    const bool city=settings.course==1, ice=settings.course==2;
    const Color sunbeam=city?aqua:ice?snow:rgb(0xff9157),
                steel=city?rgb(0xbb399a):ice?rgb(0x4270a1):rgb(0xcb3153),
                shade=city?rgb(0x462372):ice?rgb(0x263e65):rgb(0x852751);
    if (tower) {
        // A single slanted strip of shade below each tower.
        face(s.a.at(-1.41f),s.a.at(1.38f),s.b.at(.98f),s.b.at(.46f),rgb(0x302650));
    }
    for (int j=-1;j<=1;j+=2) {
        float side=float(j), e=side*1.47f;
        float a=cable(k),b=cable(k+1);
        s.crossbar(e-.010f,e+.010f,0,a,shade);
        wire(s.a.at(e),s.a.at(e,a),shade);
        face(s.a.at(e,a),s.b.at(e,b),s.b.at(e,b+.19f),s.a.at(e,a+.19f),steel);
        wire(s.a.at(e,a),s.b.at(e,b),steel);
        if (tower) {
            float inner=1.345f*side,outer=1.57f*side;
            const V inset=(s.b.at(inner)-s.a.at(inner))*.29f;
            face(s.a.at(inner),s.a.at(inner)+inset,s.a.at(inner,13.9f)+inset,s.a.at(inner,13.9f),shade);
            s.crossbar(inner,outer,0,13.9f,steel);
            s.crossbar(inner,inner+.035f*side,0,13.9f,sunbeam);
            s.crossbar(inner,outer,13.4f,.28f,snow);
            face(s.a.at(inner,6.4f),s.a.at(inner,7.4f),s.a.at(side*.72f,10.3f),
                 s.a.at(side*.51f,10.3f),steel);
            lamp(s.a.at(inner,4.2f),s.a.mid,unit(cross(s.a.across,s.b.mid-s.a.mid)),.87f,sunbeam);
        }
        rail(s,side,id);
    }
    if (tower) {
        s.band(-1.35f,1.35f,shade,9.25f);
        s.crossbar(-1.45f,1.45f,9.25f,1.1f,steel);
        s.crossbar(-1.45f,1.45f,10.12f,.23f,sunbeam);
        s.crossbar(-1.43f,1.43f,12.6f,.63f,steel);
    }
}

void ridgePortal(const Section& e,bool ice) {
    const Color sunlit=ice?rgb(0x98c6ef):rgb(0xd57168);
    const Color shade=ice?rgb(0x5879a7):rgb(0x7c4266);
    const Color side=ice?rgb(0x425d8b):rgb(0x552e58);
    const Color cap=ice?rgb(0xe3f7ff):rgb(0xfb9868);
    const V peak=e.at(-.71f,ice?19.8f:16.6f);
    const V notch=e.at(.67f,10.77f);
    for(int d=-1;d<=1;d+=2) {
        V foot=e.at(5.2f*d,-2.85f),corner=e.at(2.15f*d,-.9f);
        V high=e.at(2.18f*d,8.42f),ridge=e.at(2.65f*d,d>0?13.4f:11.2f);
        V tip=e.at(3.35f*d,8.69f);
        facet(foot,tip,corner,side);
        facet(tip,high,corner,shade);
        facet(tip,ridge,high,sunlit);
        facet(high,ridge,notch,d>0?shade:sunlit);
        if(d<0) {
            facet(ridge,peak,notch,shade);
            facet(peak,ridge+(peak-ridge)*.46f,notch+(peak-notch)*.55f,cap);
        }
        if(ice) facet(ridge,tip+(ridge-tip)*.61f,high+(ridge-high)*.39f,cap);
    }
    facet(e.at(-2.18f,8.42f),notch,e.at(2.18f,8.42f),shade);
}

void gallery(const Slice& s,int id) {
    const bool rib=(id%3==0);
    constexpr Color stone=rgb(0x34315e),lit=rgb(0x706391);
    const Color lamp=(id%6<3)?rgb(0x38edf3):rgb(0xff4379);
    for (int j=-1;j<=1;j+=2) {
        float d=float(j),w=1.56f*d;
        s.wall(w,0,3.7f,rib?lit:stone);
        face(s.a.at(w,3.7f),s.b.at(w,3.7f),s.b.at(d,6.25f),s.a.at(d,6.25f),rib?stone:rgb(0x201c43));
        s.wall(w,.25f,.6f,lamp);
        if (rib) {
            s.wall(w,2.92f,3.28f,snow);
            s.crossbar(w,w-.028f*d,0,3.7f,ink);
            s.band(.68f*d,.76f*d,rgb(0x43365b));
            rush::lamp(s.a.at(.54f*d,6.22f),s.a.mid,unit(cross(s.a.across,s.b.mid-s.a.mid)),1.06f,lamp);
        }
    }
    s.band(-1,1,rib?rgb(0x34315e):rgb(0x161032),6.25f);
    if (rib) {
        s.band(-.78f,-.28f,lamp,6.235f);
        s.band(.28f,.78f,lamp,6.235f);
    }
    if (!tunnel(wrap(id-1))) {
        if(settings.quality==Shader) {
            if(settings.course==1) harborPortal(s.a);
            else ridgePortal(s.a,settings.course==2);
        }
        s.crossbar(-2.2f,2.2f,6.25f,2.2f,stone);
        s.crossbar(-2.25f,2.25f,8.3f,.27f,lit);
        s.crossbar(-1,1,6.25f,.22f,aqua);
        for (int j=-1;j<=1;j+=2) {
            float d=float(j);
            s.crossbar(1.56f*d,2.2f*d,0,6.3f,stone);
            facet(s.a.at(d,6.25f),s.a.at(1.56f*d,6.25f),s.a.at(1.56f*d,3.7f),stone);
            s.crossbar(1.56f*d,1.62f*d,0,3.72f,aqua);
            face(s.a.at(d,6.25f),s.a.at(1.56f*d,3.7f),s.a.at(1.62f*d,3.7f),s.a.at(1.06f*d,6.25f),aqua);
        }
    }
}

void finishGate(const Slice& s) {
    for (int i=-1;i<=1;i+=2) {
        float e=1.43f*i;
        s.crossbar(e-.054f,e+.054f,0,6.2f,ink);
        s.crossbar(e-.017f,e+.017f,0,6.2f,pink);
    }
    s.band(-1.46f,1.46f,ink,4.85f);
    s.crossbar(-1.48f,1.48f,4.85f,1.55f,ink);
    s.crossbar(-1.48f,1.48f,6.27f,.13f,pink);
    for (int k=0;k<28;++k) {
        float x=-1.4f+k*.1f;
        s.crossbar(x,x+.1f,k&1?4.97f:5.57f,.60f,snow);
    }
}
void palm(const Section& a,float side,int id) {
    const float h=4.4f+float(id%4)*.78f;
    V base=a.at(side),top=a.at(side+(side>0?.085f:-.085f),h);
    const bool shade=settings.quality==Shader;
    if (shade) {
        base=base-vertical*.46f;
        top=top+vertical*(float(id*11%7)*.22f);
        palmShadow(base,top,vertical,a.across,h);
        if(base.z<1.7f || fabsf(base.x)>base.z*1.23f+3.8f) return;
    }
    const V trunk=a.across*.024f;
    face(base-trunk,base+trunk,top+trunk*.43f,top-trunk*.43f,rgb(0x392345));
    face(base,base+trunk,top+trunk*.43f,top,rgb(0x975166));
    wire(base,top,rgb(0x462541));
    const V depthVec=unit(cross(vertical,a.across));
    constexpr float dx[]={1,.71f,0,-.71f,-1,-.71f,0,.71f};
    for (int i=0;i<8;i+=shade && (base.z>55 || trimEffects)?2:1) {
        int k=(i+id)&7;
        V dir=a.across*(dx[k]/halfRoad)+depthVec*dx[(k+2)&7];
        V mid=top+dir*(h*.28f)+vertical*(k&1?.05f:.85f);
        V tip=top+dir*(h*.50f)-vertical*(k&1?1.80f:.35f);
        V edge=mid+cross(dir,vertical)*.64f-vertical*.49f;
        facet(top,mid,edge,k&1?rgb(0x17425a):rgb(0x158477));
        facet(mid,tip,edge,k&1?rgb(0x122d47):rgb(0x165e63));
        if (shade && base.z<35 && !trimEffects && !(k&1)) {
            stroke(top,mid,rgb(0x6fa469));stroke(mid,tip,rgb(0x2f9571));
        }
    }
}

void pine(const Section& a,float side,int id) {
    const float h=4.1f+(id*7%11)*.49f;
    const V base=a.at(side),sideVec=a.across*(.17f/halfRoad);
    face(base-sideVec,base+sideVec,base+sideVec+vertical*2,base-sideVec+vertical*2,rgb(0x624864));
    for(int layer=0;layer<3;++layer) {
        V foot=base+vertical*(h*(.16f+layer*.19f));
        V top=foot+vertical*(h*(.43f-layer*.012f));
        V w=a.across*(h*(.264f-layer*.046f)/halfRoad);
        V tip=foot-vertical*(h*.037f);
        facet(foot-w,tip,top,rgb(0x154061));
        facet(foot+w,tip,top,rgb(0x1c637a));
        V snowline=foot+(top-foot)*.36f;
        facet(snowline-w*.63f,snowline-vertical*.18f,top,rgb(0x89bded));
        facet(snowline+w*.63f,snowline-vertical*.18f,top,rgb(0xf2fcff));
    }
}

void beacon(const Slice& s,float side) {
    const bool night=settings.course==1;
    const float e=1.34f*side;
    const float height=night?5.4f:4.7f;
    const Color lit=night?(side<0?rgb(0x58fdff):rgb(0xff58b2)):rgb(0xffc14a);
    const Color post=night?rgb(0x191836):rgb(0x393456);
    s.crossbar(e-.021f,e+.021f,0,height,post);
    s.crossbar(e,e-.012f*side,.63f,height-.72f,night?lit:rgb(0x986681));
    V a=s.a.at(e,height-.81f),b=s.a.at(.99f*side,height);
    face(a,b,b+vertical*.15f,a+vertical*.15f,post);
    wire(a,b,post);
    s.crossbar(side*.65f,side*1.01f,height-.14f,.36f,post);
    s.crossbar(side*.67f,side*.99f,height-.14f,.18f,lit);
    V light=s.a.at(.83f*side,height-.04f);
    wire(light-s.a.across*.075f,light+s.a.across*.075f,snow);
    if (settings.quality!=Classic && light.z>4) {
        P p=view.screen(light);
        int r=nearest(limit(72/light.z,1,7));
        for (int k=-r;k<=r;++k) {
            int y=p.y+k;
            if(unsigned(y)>=135) continue;
            for(int x=-2*r;x<=2*r;++x) {
                if(unsigned(p.x+x)>=width) continue;
                int d=abs(x)+abs(k)*2;
                if (d>=2*r) continue;
                auto& c=pixels[y*width+p.x+x];
                c=blend565(c,lit,15-7*d/r);
            }
        }
        dot(p.x,p.y,0xffff);
    }
    lamp(light,s.a.mid,unit(cross(s.a.across,s.b.mid-s.a.mid)),night?.72f:.60f,lit);
}

void verge(const Slice& s,int id) {
    const int k=id&127;
    const bool city=settings.course==1, ice=settings.course==2;
    const bool scenery=settings.quality==Shader;
    if(scenery) {
        if (city) {
            glassTowers(s,id);
            harborRoadside(s,id);
        }
        else if(ice) alpineRoadside(s,id);
        else coastalRoadside(s,id);
    }
    if (!scenery && !city && (ice?(id%103>=57):(k>=75 && k<100))) {
        // Low-poly sea cliffs, with an irregular ridge that meets the tunnel.
        auto ridge=[](int i) {return (i==100)?9.0f:4.4f+((i*i*7+3*i)%13)*.54f;};
        const V a=s.a.at(-1.49f), b=s.b.at(-1.49f);
        const V c=s.b.at(-2.35f,ridge(k+1)), d=s.a.at(-2.35f,ridge(k));
        facet(a,b,d,ice?rgb(0x496698):id&2?rgb(0x81456a):rgb(0x6b3d69));
        facet(d,b,c,ice?rgb(0x789bd1):id&2?rgb(0xb25a6e):rgb(0x96526e));
        if(ice) facet(d,c,b+(a-b)*.25f+vertical*2.9f,rgb(0xe6f6ff));
        if (id%3==1) facet(a,d,s.a.at(-1.62f,3.4f),ice?rgb(0xaccce7):rgb(0xde7768));
    }
    if (s.a.mid.z<1.9f) return;
    float turn=track[wrap(id+1)].bend;
    if (id%3==0 && fabsf(turn)>(turn>0?.05f:.024f)) {
        float side=turn>0?-1.0f:1.0f;
        float e=side*1.34f;
        s.crossbar(e-.018f,e+.018f,0,.62f,ink);
        s.crossbar(e-.153f,e+.153f,.60f,1.49f,ink);
        s.crossbar(e-.14f,e+.14f,.68f,1.33f,gold);
        auto v=[&](float x,float h){return s.a.at(e-x*side,h);};
        face(v(-.10f,.74f),v(-.006f,.74f),v(.10f,1.34f),v(.006f,1.34f),ink);
        face(v(.006f,1.34f),v(.10f,1.34f),v(-.006f,1.96f),v(-.10f,1.96f),ink);
    }
    if(scenery) {
        if(city && id%4==0) {beacon(s,-1);beacon(s,1);}
        if(!city && !ice) {
            if(id%6==0) beacon(s,(id%12)?-1.f:1.f);
            if(id%5==3 && (k<74 || k>=105)) palm(s.a,-1.43f,id);
            if(id%7==2 || id%13==0) palm(s.a,1.41f,id+3);
        }
        return;
    }
    if (id%4==1) {
        for (int i=-1;i<=1;i+=2) {
            float e=i*1.18f;
            s.crossbar(e-.017f,e+.017f,0,.8f,snow);
            s.crossbar(e-.017f,e+.017f,.54f,.26f,pink);
        }
    }
    if (city) {
        for (int i=-1;i<=1;i+=2) {
            float w=i*1.30f;
            s.wall(w,.05f,.67f,rgb(0x161332));
            s.wall(w,.56f,.71f,i<0?rgb(0x3adbe9):rgb(0xed418d));
            if (id%4==0) beacon(s,float(i));
        }
    } else if (ice) {
        if(id%3==1) pine(s.a,1.71f,id);
        if(id%4==0) pine(s.a,-1.77f,id+3);
        if(id%6==2) {
            s.crossbar(1.17f,1.23f,0,2.6f,rgb(0x334463));
            s.crossbar(1.18f,1.22f,.6f,2,rgb(0xf95723));
            s.crossbar(1.17f,1.23f,1.78f,.22f,snow);
            lamp(s.a.at(1.20f,1.77f),s.a.mid,unit(cross(s.a.across,s.b.mid-s.a.mid)),.49f,gold);
        }
    } else {
        if (id%5==3 && (k<75 || k>=100)) palm(s.a,-1.68f,id);
        if (id%6==4) palm(s.a,1.63f,id+1);
        if (id%6==0 && settings.quality!=Classic) beacon(s,(id%12)?-1.f:1.f);
    }
}
void weather() {
    if (settings.quality==Classic || settings.course==0 || settings.course==orbitCourse ||
        tunnel(wrap(int(race.dist/segment)))) return;
    const bool flakes=settings.course==2;
    const unsigned time=race.mode==Mode::Title || race.mode==Mode::Garage?race.timer:race.elapsed;
    for(unsigned i=1;i<=54;++i) {
        const unsigned seed=i*2654435761u;
        int depth=2+(seed>>28);
        int x=int(((seed>>8)+time/(flakes?83:35)+unsigned(race.dist*depth*.12f))%251)-6;
        int y=int(((seed>>4)+time*depth/(flakes?330u:68u))%145)-5;
        x-=nearest(3*race.steering);
        if(flakes) {
            dot(x,y,snow);
            if (depth>13) {dot(x+1,y,0xffff);dot(x,y+1,rgb(0xbadfff));}
        } else {
            line({x,y},{x-1,y+depth/4},depth>12?rgb(0x818ec3):rgb(0x4a548e));
        }
    }
}

// Project individual flecks from the tyre contact patches. The phase is a
// function of simulation time, so pause and replay never advance particles.
void tyreSpray(const Frame& f,bool inside) {
    if(settings.quality==Classic || (race.mode!=Mode::Racing && race.mode!=Mode::Paused) || race.speed<12) return;
    bool dirt=fabsf(race.side)>1;
    const bool skid=race.brake && race.speed>37;
    const bool wet=settings.course==1 && !inside;
    if (!dirt && !skid && !wet && !race.hit) return;
    const bool spark=race.hit>80 || (dirt && settings.course==orbitCourse);
    const int n=spark?11:dirt?8:skid?6:4;
    for(int sign=-1;sign<=1;sign+=2) {
        for(int i=0;i<n;++i) {
            unsigned seed=unsigned(i+13*(sign+1))*0x9e3779b9u;
            float t=float((race.elapsed+(seed>>18))%270)*.0037f;
            float a=float((seed>>8)&15)*.0667f;
            V v=f.at(sign*(.94f+(.36f+a)*t),.08f+t*(1-t)*(spark?2.9f:.82f),
                     -1.39f-t*(1.4f+1.7f*a));
            if (v.z<1.5f) continue;
            P p=view.screen(v);
            if (unsigned(p.x)>=width || unsigned(p.y)>=height) continue;
            if (spark) {
                line(p,{p.x+sign*(i%3),p.y+i%4},i%2?gold:rgb(0xff8240));
                dot(p.x,p.y,snow);
            } else {
                Color c=dirt && settings.course!=2 ? rgb(0xffb26e):rgb(0xc9efff);
                auto& bg=pixels[p.y*width+p.x];
                bg=blend565(bg,c,wet?11:19);
            }
        }
    }
}
} // namespace

void scene(SceneOptions options) {
    const bool shade=settings.quality==Shader;
    const bool optics=options.optics && shade;
    const bool coastal=optics && settings.course==0;
    const bool space=settings.course==orbitCourse;
    V sun{};
    Sunrise sunrise{};
    const SunDisc disc=follow(coastal,sun,sunrise);
    beginLights();
    if (shade) beginSurface(coastal?limit(76*sun.x/sun.z,-62,62):space?
                            limit((sunrise.center.x-view.cx)*.65f,-83,83):29-46*cam.dx+8*cam.dz);
    int base=int(race.dist/segment)-2;
    const int start=wrap(base);
    int first=count-start;
    if (first>depth+1) first=depth+1;
    transformRows(rows,track+start,first,cam);
    if (first<=depth) transformRows(rows+first,track,depth+1-first,cam);
    int used=0;
    for (;used<=depth;++used) {
        if (used>=4 && (rows[used].z<rows[used-1].z || rows[used].rightX<.45f)) break;
        road[used]=fromRow(rows[used],track[wrap(base+used)].bend,float(base+used));
    }
    if(space && used) distantOrbit(base+used-1,road[used-1]);
    int strength=32;
    if(space && optics) {
        // A low, distant source projects long silhouettes on the bank.
        // Fade them out as the star leaves the forward hemisphere.
        float x=(sunrise.center.x-120)/150.f;
        float y=(sunrise.center.y-58)/150.f;
        sun={x,y,1};
        strength=nearest(32*sunrise.strength*limit((1.35f-fabsf(x))*2,0,1));
    }
    const bool cast=(coastal && options.coastShadows) || (space && optics && strength>1);
    beginShadows(sun,road,used,base,cast);
    float ahead[rivals];
    int order[rivals];
    for (int i=0;i<rivals;++i) {
        float d=race.ai[i].dist-race.dist;
        ahead[i]=d-floorf((d+5)/length)*length;
        int k=i;
        while(k && ahead[order[k-1]]<ahead[i]) {order[k]=order[k-1];--k;}
        order[k]=i;
    }
    for (int i=used-2;i>=0;--i) {
        int id=wrap(base+i);
        Slice s{road[i],road[i+1]};
        if (space) {
            orbitDeck(s,id);
            orbitFixtures(s,id);
            if(id==0) finishGate(s);
        } else {
            if (shade) roadSection(s.a.mid,s.b.mid,s.a.across,s.b.across,id,tunnel(id));
            asphalt(s,id,coastal);
            if (bridge(id)) viaduct(s,id);
            else if (tunnel(id)) gallery(s,id);
            else if (id==0) {if (shade) verge(s,id); finishGate(s);}
            else verge(s,id);
        }
        const float lo=(base+i)*segment-race.dist;
        for (int k=0;k<rivals;++k) {
            const int j=order[k];
            const float rear=ahead[j]-2.14f;
            if (rear<lo || rear>=lo+segment) continue;
            // Never put the camera inside a following car at bumper contact.
            if (ahead[j]<-1.5f && fabsf(race.ai[j].side-race.side)<.36f) continue;
            Frame f=chassis(race.dist+ahead[j],race.ai[j].side,false);
            if(space && cast) vehicleShadow(f);
            taillights(f,false);
            car(f,j+1,tunnel(id));
            if(shade && f.pos.z>8 && f.pos.z<27) tailGlow(f,false);
            if(optics && f.pos.z>8 && f.pos.z<19) exhaustHaze(f,false);
        }
    }
    if (race.boost && (race.mode==Mode::Racing || race.mode==Mode::Paused)) {
        for (int i=0;i<10;++i) {
            unsigned v=(race.elapsed/60+37*i)*2654435761u;
            int x=int((v>>8)%52),y=int((v>>17)%52)+67;
            if (i&1) x=239-x;
            line({x,y},{x+(x-120)/6,y+(y-52)/6},i%3?aqua:snow);
        }
    }
    Frame player=chassis(race.dist,race.side,true);
    if(space && cast) vehicleShadow(player);
    taillights(player,true);
    if(cast) maskShadows();
    reflectRoad();
    if(shade && space) shadeOrbit(road,used,base);
    else if(shade) shadeRoad();
    applyGlints();
    if(cast) applyShadows(strength);
    weather();
    const bool inside=tunnel(wrap(int(floorf(race.dist/segment))));
    // Measure the unobstructed part once, before painting light shafts.
    // Lens reflections belong over the car and spray, but below the HUD.
    const float exposure=coastal && !inside && disc.radius ? sunsetLight(disc) : 0;
    car(player,0,inside);
    if(shade) tailGlow(player,true);
    if(optics) exhaustHaze(player,true);
    tyreSpray(player,inside);
    if(exposure>0 && options.coastFlare) lensFlare(disc.center,exposure,LensStyle::Coast);
    if(optics && space) orbitFlare(sunrise);
    if(optics && settings.course==1) rainLens(inside);
}
} // namespace rush
