#include "roadside.h"

namespace rush {
namespace {
// Elevation of each bank above the road at 40 m intervals around the lap.
// Negative heights give a snow shelf above the lake. The ridge changes sides
// on the switchbacks and rises around both tunnel portals.
constexpr int8_t heights[][2]={
    {1,1},{1,-1},{-3,5},{1,2},{5,-3},{9,4},{8,7},{7,6},
    {5,1},{1,-3},{1,-4},{4,-5},{0,0},{0,0},{0,0},{4,-4},
    {8,-4},{4,-3},{7,4},{8,6},{7,5},{4,-2},{1,-3},{-2,5},
    {0,2},{1,-3},{5,-4},{8,-4},{2,-2},{1,1},{2,2},{2,1}
};
static_assert(sizeof heights/sizeof heights[0]==count/8);

constexpr Color fresh=rgb(0xf6fdff), drift=rgb(0xd4edff), blue=rgb(0x9fc6e9);
constexpr Color ice=rgb(0x7eaace), granite=rgb(0x485f80), shale=rgb(0x637fa2);
constexpr Color bark=rgb(0x463747), pine=rgb(0x113852), spruce=rgb(0x1f706f);
constexpr Color orange=rgb(0xff5e25);

struct Bank {float foot,lip,ridge,high; unsigned seed;};
// Shared vertices, including the last section to the first. Store only
// terrain parameters in flash, never a per-frame copy of the full course.
struct Hills {
    Bank data[2][count]{};
    constexpr Hills() {
        unsigned seed=103;
        for (int j=0;j<2;++j) for (int i=0;i<count;++i) {
            seed=seed*1664525u+1013904223u;
            const int k=i/8,h=heights[k][j];
            float z=h+(heights[(k+1)%(count/8)][j]-h)*(i%8)*.125f;
            data[j][i]={1.84f+.035f*((seed>>24)&15),.14f+.024f*((seed>>20)&15),
                        (z>2?3.10f:3.83f)+.039f*((seed>>15)&15),
                        z*(.79f+.028f*((seed>>11)&15)),seed};
        }
    }
};
constexpr Hills hills;

struct Edge {
    V snowline,foot,crest;
    Edge(const RoadEdge& e,float sign,const Bank& p) {
        // The verge follows the road banking. Beyond it, use horizontal
        // distance so that banking cannot lift the lake side into a wall.
        const V flat=(e.across-e.up*dot3(e.up,e.across))*sign;
        snowline=e.at(sign*1.18f);
        foot=snowline+flat*(p.foot-1.18f)+e.up*p.lip;
        crest=snowline+flat*(p.ridge-1.18f)+e.up*p.high;
    }
};

bool visible(V p,float r) {
    return p.z>2.4f && (p.x+r)*view.lens>-view.cx*p.z &&
           (p.x-r)*view.lens<(width-view.cx)*p.z;
}

void ground(const Edge& a,const Edge& b,const Bank& p,const Bank& q,bool details) {
    const bool cut=p.high+q.high>4.8f;
    if (cut) {
        // Split the rock face diagonally, with a broken snow cornice.
        const bool sun=q.high>p.high;
        facet(a.foot,b.foot,b.crest,sun?shale:granite);
        facet(a.foot,b.crest,a.crest,sun?ice:shale);
        V lip=a.crest+(a.foot-a.crest)*(.16f+.025f*(p.seed>>29));
        V end=b.crest+(b.foot-b.crest)*(.16f+.025f*(q.seed>>29));
        face(lip,end,b.crest,a.crest,sun?fresh:drift);
        if (details) {
            V spur=lip+(a.foot-lip)*(.53f+.018f*(p.seed>>28))+(end-lip)*.2f;
            facet(lip,end,spur,sun?blue:ice);
            facet(a.foot,b.foot,spur,blue);
        }
    } else {
        const bool shelf=p.high+q.high< -2;
        facet(a.foot,b.foot,b.crest,shelf?blue:drift);
        facet(a.foot,b.crest,a.crest,shelf?ice:fresh);
    }
    facet(a.snowline,b.snowline,b.foot,drift);
    facet(a.snowline,b.foot,a.foot,cut?blue:fresh);
    if (details && a.snowline.z>2.f) {
        V l=a.snowline+(a.foot-a.snowline)*.22f;
        V r=b.snowline+(b.foot-b.snowline)*.22f;
        stroke(l,r,rgb(0xbcd9f1));
        if ((p.seed&2) && a.snowline.z<29.f)
            stroke(a.snowline+(l-a.snowline)*.62f,b.snowline+(r-b.snowline)*.62f,fresh);
    }
}

// A fir has stacked pyramids with drooping boughs. Only two adjoining
// facets face the camera. Their common ridge is a real corner in 3D.
void fir(V base,V up,V across,V along,float h,bool detail) {
    V x=across*(dot3(base,across)>0?-1.f:1.f);
    V z=along*(dot3(base,along)>0?-1.f:1.f);
    if (base.z>83) {
        facet(base-x*(h*.19f),base+x*(h*.19f),base+up*h,rgb(0x325478));
        return;
    }
    if (detail && base.z<35.f) {
        V w=across*.096f,top=base+up*(h*.27f);
        face(base-w,base+w,top+w,top-w,bark);
    } else stroke(base,base+up*(h*.26f),bark);
    int layers=detail?3:2;
    for (int i=0;i<layers;++i) {
        float t=float(i)/(layers-1), w=h*(.151f-.057f*t);
        V center=base+up*(h*(.13f+.46f*t));
        V peak=base+up*(h*(.62f+.38f*t));
        V a=center+(x-z)*w,b=center+(z-x)*w;
        V tip=center+(x+z)*w-up*(h*.057f);
        facet(a,tip,peak,pine);
        facet(tip,b,peak,spruce);
        if (detail || i) {
            V snowTip=peak+(tip-peak)*(.78f-.17f*t);
            facet(peak,peak+(a-peak)*.63f,snowTip,blue);
            facet(peak,snowTip,peak+(b-peak)*.75f,fresh);
        }
    }
}

void chalet(V base,V up,V out,V along,bool detail) {
    // Timber walls, an overhanging pitched roof and a deep foundation.
    auto v=[&](float x,float y,float z){return base+out*x+up*y+along*z;};
    const V a=v(-1,-.38f,-2),b=v(4,-.38f,-2),c=v(-1,-.38f,2);
    const V left=v(-1,2.95f,-2),right=v(4,2.95f,-2),corner=v(-1,2.95f,2);
    face(a,b,right,left,rgb(0x85443d));
    face(a,c,corner,left,rgb(0x59313a));
    const V top=v(1.5f,5.1f,-2.3f),rear=v(1.5f,5.1f,2.3f);
    const V front=v(-1.54f,2.78f,-2.3f),end=v(4.54f,2.78f,-2.3f);
    facet(front,end,top,rgb(0xa55c41));
    face(front,v(-1.54f,2.78f,2.3f),rear,top,drift);
    stroke(front,top,fresh); stroke(end,top,fresh);
    if (!detail) return;
    face(v(-1,2.42f,-2),v(4,2.42f,-2),right,left,bark);
    for (int k=-1;k<=1;k+=2) {
        face(v(-1,.71f,k-.52f),v(-1,.71f,k+.52f),
             v(-1,1.76f,k+.52f),v(-1,1.76f,k-.52f),rgb(0xffb655));
        stroke(v(-1,.71f,k),v(-1,1.76f,k),bark);
    }
    stroke(v(-1,.23f,-2),v(-1,.23f,2),granite);
    stroke(v(-1,.23f,-2),v(4,.23f,-2),granite);
    for (int k=0;k<3;++k) {
        float x=-.5f+k*1.55f;
        face(v(x,.65f,-2),v(x+.9f,.65f,-2),v(x+.9f,1.76f,-2),v(x,1.76f,-2),rgb(0xffce77));
    }
    face(v(.8f,3.05f,-2.31f),v(2.2f,3.05f,-2.31f),
         v(2.2f,3.78f,-2.31f),v(.8f,3.78f,-2.31f),bark);
    face(v(2.4f,4,1),v(2.94f,4,1),v(2.94f,5.7f,1),v(2.4f,5.7f,1),bark);
}

void markers(const Roadside& s,int id,float sign,bool rail,bool detail) {
    const float d=1.37f*sign;
    if (rail) {
        s.wall(d,.39f,.75f,rgb(0x516782));
        stroke(s.a.at(d,.74f),s.b.at(d,.74f),fresh);
        if (detail) {
            s.crossbar(d-.021f,d+.021f,0,.73f,granite);
            if (!(id&1)) s.crossbar(d-.023f,d+.023f,.54f,.17f,orange);
        }
    } else if (detail && !(id&3)) {
        s.crossbar(d-.017f,d+.017f,0,1.54f,granite);
        s.crossbar(d-.021f,d+.021f,.66f,1.08f,orange);
        s.crossbar(d-.023f,d+.023f,1.27f,.24f,fresh);
    }
}
} // namespace

void alpineRoadside(const Roadside& s,int id) {
    for (int j=0;j<2;++j) {
        const float sign=j?1.f:-1.f;
        const Bank& p=hills.data[j][id];
        const Bank& q=hills.data[j][wrap(id+1)];
        const Edge a(s.a,sign,p),b(s.b,sign,q);
        const bool near=s.a.mid.z<50 && !trimEffects;
        ground(a,b,p,q,near);
        const bool rail=j?(id>=69 && id<88)||(id>=120 && id<134)||(id>=203 && id<222):
                          (id>=13 && id<20)||(id>=181 && id<188);
        bool lodge=j?(id==6 || id==175 || id==245):(id==10 || id==77 || id==199 || id==231);
        // Clumps alternate with open lake views. Keep the inside of hairpins
        // low so the next stretch of road and turn markers stay readable.
        const int group=(id+5*j)%13;
        bool tree=(group==2 || group==4 || group==6 || (p.seed>>28)==1) &&
                  (p.high>-1.3f || group==4) && track[id].bend*sign<.064f;
        V foot=(a.foot+b.foot)*.5f;
        if ((tree || lodge) && visible(foot,lodge?6.f:2.8f)) {
            V up=s.a.up;
            V side=(s.a.across-up*dot3(s.a.across,up))*(1.f/halfRoad);
            V along=cross(up,side);
            V shadow=a.snowline+(a.foot-a.snowline)*.18f;
            if (lodge) {
                facet(shadow,b.foot,a.foot,ice);
                chalet(foot,up,side*sign,along,foot.z<74);
            } else {
                float h=3.6f+.25f*((p.seed>>5)&15);
                if (foot.z<65) {
                    facet(shadow,foot+(b.foot-foot)*.76f,foot+(a.foot-foot)*.63f,blue);
                    if (near) facet(foot+(shadow-foot)*.55f,foot+(b.foot-foot)*.45f,
                                    foot+(a.foot-foot)*.21f,ice);
                }
                fir(foot,up,side,along,h,near);
            }
        }
        markers(s,id,sign,rail,s.a.mid.z>2 && s.a.mid.z<56);
    }
}
} // namespace rush
