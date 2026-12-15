#include "view.h"
#include "horizon.h"
#include "transform.h"

namespace rush {
namespace {
constexpr int depth=34;
constexpr int startTunnel=100, endTunnel=125;
bool tunnel(int i) {return i>=startTunnel && i<endTunnel;}
bool bridge(int i) {return (i&127)>=40 && (i&127)<72;}
float bank(float bend) {return limit(1.38f*bend,-0.075f,0.115f);}

struct Camera : ViewPose {
    float sp,cp,sr,cr;
    V rotate(float x,float y,float z) const {
        const float v=cp*y+sp*z;
        return {cr*x-sr*v,sr*x+cr*v,cp*z-sp*y};
    }
} cam;
V vertical;

struct Section {
    V mid,across;
    V at(float side,float h=0) const {return mid+across*side+vertical*h;}
};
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
void follow() {
    const TrackPoint p=sample(race.dist);
    const TrackPoint ahead=sample(race.dist+14);
    const bool title=race.mode==Mode::Title;
    const float speed=title?0.63f:limit(race.speed/65,0,1);
    const float turn=limit(p.bend*12.5f,-.85f,1);
    const float steer=speed*race.steering;
    const float orbit=title?.53f*cosf(.00062f*race.timer):.274f*turn*speed+.070f*steer;
    // Counter the swing of the bumper, keeping both tyres clear of the HUD.
    const float pan=title?-.17f*orbit:.14f*orbit+ahead.bend*.12f-race.side*.032f-steer*.022f;
    const float back=title?6.76f:6.37f+.31f*speed;
    const float along=back*cosf(orbit);
    const float side=race.side*halfRoad;
    const float lateral=limit(side+back*sinf(orbit),-8.25f,8.25f);
    const float yaw=pan-atan2f(lateral-side,along);
    float u=sinf(yaw),v=cosf(yaw);
    cam.dx=p.dx*v+p.dz*u;
    cam.dz=p.dz*v-p.dx*u;
    const float rise=grade(race.dist);
    cam.x=p.x-along*p.dx+p.dz*lateral;
    cam.z=p.z-along*p.dz-p.dx*lateral;
    cam.y=p.y-along*rise-side*bank(p.bend)+(title?1.67f:2.30f+.14f*speed);
    const float pitch=limit(.76f*rise+.24f*(ahead.y-p.y)/14,-.14f,.128f);
    const float roll=-.042f*turn*speed-.016f*steer;
    cam.cp=1.0f/sqrtf(1+pitch*pitch); cam.sp=pitch*cam.cp;
    cam.cr=1.0f/sqrtf(1+roll*roll); cam.sr=roll*cam.cr;
    int shake=0,bounce=0;
    if (race.hit && race.mode==Mode::Racing) shake=int((race.elapsed/33)%5)-2;
    if (fabsf(race.side)>1 && race.speed>14) bounce=int((race.elapsed/37)%3)-1;
    view={title?140.0f:133.0f-6*speed-limit((race.speed-62)*.70f,0,11),120+shake,(title?62:51)+bounce};
    vertical=cam.rotate(0,-1,0);
    horizon(view.cy+nearest(pitch*view.lens/cam.cr),cam.dx,cam.dz,roll,view.lens);
}
Section fromRow(const ViewRow& row,float bend) {
    return {cam.rotate(row.x,row.y,row.z),cam.rotate(row.rightX,halfRoad*bank(bend),row.rightZ)};
}

void vehicle(float d,float side,int paint) {
    TrackPoint p=sample(d);
    ViewRow r;
    transformRows(&r,&p,1,cam);
    const Section s=fromRow(r,p.bend);
    V right=unit(s.across);
    V forward=cam.rotate(-r.rightZ/halfRoad,-grade(d),r.rightX/halfRoad);
    V up=unit(cross(right,forward));
    forward=cross(up,right);
    const float yaw=paint?0.0f:race.steering*limit(race.speed*.004f,0,.17f);
    const float sn=sinf(yaw),cs=cosf(yaw);
    const V nose=forward*cs+right*sn;
    const V across=right*cs-forward*sn;
    car({s.at(side),across,up,nose},paint,tunnel(wrap(int(floorf(d/segment)))));
}

// Bands between successive banked cross sections.
struct Slice {
    const Section &a,&b;
    void band(float l,float r,Color color,float h=0) const {
        face(a.at(l,h),a.at(r,h),b.at(r,h),b.at(l,h),color);
    }
    void wall(float side,float h0,float h1,Color color) const {
        face(a.at(side,h0),b.at(side,h0),b.at(side,h1),a.at(side,h1),color);
    }
    void crossbar(float l,float r,float y,float h,Color color) const {
        face(a.at(l,y),a.at(r,y),a.at(r,y+h),a.at(l,y+h),color);
    }
};

void asphalt(const Slice& s,int id) {
    const bool dark=tunnel(id), alt=(id&1), water=bridge(id);
    const float z=s.a.mid.z;
    const int far=z>98?3:z>58?2:z>30?1:0;
    constexpr Color tarmac[4][2]={{rgb(0x38375a),rgb(0x423e62)},{rgb(0x514966),rgb(0x4c4366)},
                                  {rgb(0x605275),rgb(0x695878)},{rgb(0x8b6685),rgb(0x826484)}};
    if (!water && !dark) {
        s.band(-4.2f,-1.18f,id&2?rgb(0x108878):rgb(0x167968));
        s.band(1.18f,(id&64)?3.9f:1.72f,id&2?rgb(0x1c9d87):rgb(0x18917f));
    }
    Color verge=dark?rgb(0x272047):water?rgb(0x817d9a):id&2?rgb(0xe7916f):rgb(0xffad78);
    float apron=dark?1.58f:water?1.44f:1.26f;
    s.band(-apron,-1,verge); s.band(1,apron,verge);
    s.band(-1,1,dark?(alt?rgb(0x282544):rgb(0x30294e)):tarmac[far][alt]);
    if (z<44) {
        // Longitudinal lanes worn into the pavement and tapered shadow edges.
        for (int i=-1;i<=1;i+=2) {
            float side=float(i);
            s.band(.88f*side,.997f*side,dark?rgb(0x151631):rgb(0x302e51));
            s.band(.10f*side,.207f*side,dark?rgb(0x252343):alt?rgb(0x393659):rgb(0x332f50));
        }
    }
    for (int i=-1;i<=1;i+=2) {
        float side=float(i);
        s.band(.994f*side,1.098f*side,alt?snow:pink);
        s.band(.941f*side,.965f*side,dark?aqua:gold);
        if (alt) s.band(.316f*side,.348f*side,dark?rgb(0xbecefc):snow);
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
    s.wall(e,0,.76f,id&1?rgb(0x3c375b):rgb(0x5c5472));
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
    const int k=(id&127)-44;
    auto cable=[](int n) {
        if (n<0) return 13.0f+3.1f*n;
        if (n>16) return 13.0f-(n-16)*1.125f;
        float t=float(n-8);
        return 3.3f+.152f*t*t;
    };
    const bool tower=k==0 || k==16;
    const Color sunbeam=rgb(0xff9157), steel=rgb(0xcb3153), shade=rgb(0x852751);
    if (tower) {
        // A single slanted strip of shade below each tower.
        face(s.a.at(-1.41f),s.a.at(1.38f),s.b.at(.98f),s.b.at(.46f),rgb(0x302849));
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
        }
    }
    s.band(-1,1,rib?rgb(0x34315e):rgb(0x161432),6.25f);
    if (rib) {
        s.band(-.78f,-.28f,lamp,6.235f);
        s.band(.28f,.78f,lamp,6.235f);
    }
    if (id==startTunnel) {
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
    const V trunk=a.across*.024f;
    face(base-trunk,base+trunk,top+trunk*.43f,top-trunk*.43f,rgb(0x392345));
    face(base,base+trunk,top+trunk*.43f,top,rgb(0x975166));
    wire(base,top,rgb(0x462541));
    const V depthVec=unit(cross(vertical,a.across));
    constexpr float dx[]={1,.71f,0,-.71f,-1,-.71f,0,.71f};
    for (int i=0;i<8;++i) {
        int k=(i+id)&7;
        V dir=a.across*(dx[k]/halfRoad)+depthVec*dx[(k+2)&7];
        V mid=top+dir*(h*.28f)+vertical*(k&1?.05f:.85f);
        V tip=top+dir*(h*.50f)-vertical*(k&1?1.80f:.35f);
        V edge=mid+cross(dir,vertical)*.64f-vertical*.49f;
        facet(top,mid,edge,k&1?rgb(0x17425a):rgb(0x158477));
        facet(mid,tip,edge,k&1?rgb(0x122d47):rgb(0x165e63));
    }
}

void verge(const Slice& s,int id) {
    const int k=id&127;
    if (k>=75 && k<100) {
        // Low-poly sea cliffs, with an irregular ridge that meets the tunnel.
        auto ridge=[](int i) {return (i==100)?9.0f:4.4f+((i*i*7+3*i)%13)*.54f;};
        const V a=s.a.at(-1.49f), b=s.b.at(-1.49f);
        const V c=s.b.at(-2.35f,ridge(k+1)), d=s.a.at(-2.35f,ridge(k));
        facet(a,b,d,id&2?rgb(0x81456a):rgb(0x6b3d69));
        facet(d,b,c,id&2?rgb(0xb25a6e):rgb(0x96526e));
        if (id%3==1) facet(a,d,s.a.at(-1.62f,3.4f),rgb(0xde7768));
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
    if (id%4==1) {
        for (int i=-1;i<=1;i+=2) {
            float e=i*1.18f;
            s.crossbar(e-.017f,e+.017f,0,.8f,snow);
            s.crossbar(e-.017f,e+.017f,.54f,.26f,pink);
        }
    }
    if (id%5==3 && (k<75 || k>=100)) palm(s.a,-1.68f,id);
    if (id%6==4) palm(s.a,1.63f,id+1);
}
} // namespace

void scene() {
    follow();
    int base=int(race.dist/segment)-2;
    const int start=wrap(base);
    int first=count-start;
    if (first>depth+1) first=depth+1;
    transformRows(rows,track+start,first,cam);
    if (first<=depth) transformRows(rows+first,track,depth+1-first,cam);
    int used=0;
    for (;used<=depth;++used) {
        if (used>=4 && (rows[used].z<rows[used-1].z || rows[used].rightX<.45f)) break;
        road[used]=fromRow(rows[used],track[wrap(base+used)].bend);
    }
    float ahead[rivals];
    for (int i=0;i<rivals;++i) {
        float d=race.ai[i].dist-race.dist;
        ahead[i]=d-floorf((d+5)/length)*length;
    }
    for (int i=used-2;i>=0;--i) {
        int id=wrap(base+i);
        Slice s{road[i],road[i+1]};
        asphalt(s,id);
        if (bridge(id)) viaduct(s,id);
        else if (tunnel(id)) gallery(s,id);
        else if (id==0) finishGate(s);
        else verge(s,id);
        const float lo=(base+i)*segment-race.dist;
        for (int j=0;j<rivals;++j) {
            const float rear=ahead[j]-2.14f;
            if (rear>=lo && rear<lo+segment) vehicle(race.dist+ahead[j],race.ai[j].side,j+1);
        }
    }
    if (race.boost && race.mode==Mode::Racing) {
        for (int i=0;i<10;++i) {
            unsigned v=(race.elapsed/60+37*i)*2654435761u;
            int x=int((v>>8)%52),y=int((v>>17)%52)+67;
            if (i&1) x=239-x;
            line({x,y},{x+(x-120)/6,y+(y-52)/6},i%3?aqua:snow);
        }
    }
    vehicle(race.dist,race.side,0);
}
} // namespace rush
