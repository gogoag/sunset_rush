#include "roadside.h"
#include "reflections.h"

namespace rush {
namespace {
constexpr float curb=1.18f, quay=1.68f, walk=.16f;
// These also serve as material IDs. Keep them distinct in RGB565 from the
// road mask, particularly where guardrails occlude the pavement on a bend.
constexpr Color steel=rgb(0x171939), night=rgb(0x0c0f2a), blue=rgb(0x39396c);
constexpr Color mist=rgb(0x59558a), amber=rgb(0xffb174), copper=rgb(0xc86a65);

// Trace the line from the eye to a virtual lamp behind the glazing. Both
// rows of streetlights repeat every 20 m. Their differing distances to the
// pane give the rose and cyan glints different amounts of parallax.
void glass(V a,V b,V up,float height,float station,bool end,bool warm,
           const Roadside* apron=nullptr) {
    const V span=b-a;
    const V u=unit(span-up*dot3(span,up));
    const V normal=cross(u,up);
    const float eye=limit(fabsf(dot3(a,normal)),2,48);
    const V rise=up*height;
    const float reach=dot3(span,u);
    const float along=dot3(a,u);
    auto at=[&](float x,float y){return a+span*limit(x,0,1)+rise*y;};
    face(a,b,b+rise,a+rise,warm?rgb(0x774161):rgb(0x245680));
    auto highlight=[&](int i,float center) {
        const float delta=i?.165f:-.095f;
        const Color glow=i?rgb(0x378db0):rgb(0x92468a);
        face(at(center-.12f,0),at(center+.12f,0),
             at(center+delta+.12f,1),at(center+delta-.12f,1),glow);
        if (center>0 && center<1)
            stroke(at(center,.16f),at(center+delta,.98f),i?rgb(0x82e5ee):rgb(0xfc8ec0));
        if (apron && center>0 && center<1 && !trimEffects) {
            // Carry the glass highlight across the wet sidewalk. Its
            // reflection narrows towards the curb and breaks at slab joints.
            auto tile=[&](float side,float t) {
                const V u=apron->a.at(side,walk);
                return u+(apron->b.at(side,walk)-u)*limit(t,0,1);
            };
            V left=tile(-1.89f,center-.15f),right=tile(-1.89f,center+.15f);
            const Color sheen=i?rgb(0x416da0):rgb(0x764580);
            facet(left,right,tile(-1.22f,center-.34f),sheen);
            stroke(tile(-1.84f,center),tile(-1.6f,center-.095f),
                   i?rgb(0x6ab6d8):rgb(0xb15f9a));
        }
    };
    for (int i=0;i<2;++i) {
        const float ratio=limit((i?3.54f:20.15f)/eye,0,2.2f);
        const float range=reach*(1+ratio);
        const float spacing=end?11.f:20.f;
        const float start=station+along*ratio;
        const int first=int(ceilf((start-.25f*range)/spacing));
        const int last=int(floorf((start+1.25f*range)/spacing));
        for (int j=first;j<=last;++j) highlight(i,(j*spacing-start)/range);
    }
    stroke(at(.5f,0),at(.5f,1),steel);
    stroke(at(0,.26f),at(1,.26f),blue);
}

// A terrace of warehouse conversions. One bay is one five-metre section.
// Long walls follow the quay, with a street-facing gable only at the corner.
void storefront(const Roadside& s,int block,int bay,bool close) {
    const bool loft=(block&1)!=0;
    const bool warm=(block%3)!=0;
    const Color sign=warm?amber:rgb(0x65f9fe);
    const Color light=warm?rgb(0xbd6870):rgb(0x36849f);
    const Color masonry=loft?rgb(0x292454):rgb(0x343062);
    const float h=(loft?8.4f:4.6f)+.35f*((block>>1)&3);
    constexpr float x=-1.91f;
    const float station=(8*block+bay)*segment;
    const auto a=[&](float y){return s.a.at(x,y);};
    const auto b=[&](float y){return s.b.at(x,y);};
    auto trim=[&](float y,Color c){stroke(a(y),b(y),c);};
    s.wall(x,walk,h,masonry);
    trim(h,rgb(0x6681c4));
    if (loft) {
        if (close && !trimEffects) {
            glass(a(h-3.96f),b(h-3.96f),s.a.up,2.83f,station,false,false);
            trim(h-4.08f,night);
        } else s.wall(x,h-3.96f,h-1.13f,bay==2?steel:rgb(0x484689));
        if (bay!=2) trim(h-1.14f,light);
    }
    if (bay==3 && !loft) {
        s.wall(x,walk,2.9f,steel);
        if (close) for (int i=0;i<4;++i) trim(.7f+i*.55f,blue);
    } else {
        if (close) glass(a(.58f),b(.58f),s.a.up,2.05f,station,false,warm && bay!=2,&s);
        else s.wall(x,.58f,2.63f,bay==2?rgb(0x335e84):light);
        trim(2.55f,sign);
    }
    stroke(a(walk),a(h),steel);
    // Projecting glass awning with a lit lower lip.
    if (close) {
        s.band(x,-1.71f,night,3.08f);
        stroke(s.a.at(-1.71f,3.08f),s.b.at(-1.71f,3.08f),sign);
        s.crossbar(x-.015f,x+.044f,walk,2.95f,steel);
    } else trim(3.1f,light);
    if (bay!=1) return;

    constexpr float end=-3.22f;
    s.crossbar(end,x,walk,h-walk,steel);
    if (!loft) {
        const V peak=s.a.at(-2.58f,h+1.85f);
        facet(a(h),peak,s.a.at(end,h),masonry);
        stroke(peak,a(h),mist);
        stroke(peak,s.a.at(end,h),mist);
    } else {
        s.crossbar(-2.99f,-2.41f,h,1.33f,steel);
        stroke(s.a.at(-2.65f,h+1.3f),s.a.at(-2.65f,h+2.7f),steel);
        if (close && !trimEffects) {
            glass(s.a.at(-3.11f,h-3.96f),s.a.at(-2.f,h-3.96f),s.a.up,
                  2.83f,-3.11f*halfRoad,true,false);
            for(int i=1;i<4;i+=2) {
                const float pane=-3.11f+i*.278f;
                s.crossbar(pane,pane+.031f,h-3.96f,2.83f,night);
            }
        } else s.crossbar(-3.11f,-2.f,h-3.96f,2.83f,blue);
        stroke(s.a.at(-3.11f,h-1.14f),s.a.at(-2.f,h-1.14f),light);
    }
    if (close) glass(s.a.at(-3.07f,.5f),s.a.at(-2.04f,.5f),s.a.up,
                     2.12f,-3.07f*halfRoad,true,warm);
    else s.crossbar(-3.07f,-2.04f,.5f,2.12f,blue);
    s.crossbar(-3.10f,-2.02f,3.01f,.42f,light);
    stroke(s.a.at(-3.10f,3.41f),s.a.at(-2.02f,3.41f),sign);
    if (close) {
        s.crossbar(-2.39f,-2.35f,.52f,2.08f,night);
        s.crossbar(-2.82f,-2.78f,.52f,2.08f,night);
        // Backlit blade sign above the entrance.
        s.crossbar(-1.97f,-1.78f,3.02f,2.13f,night);
        s.crossbar(-1.948f,-1.805f,3.17f,1.84f,light);
        for(int i=0;i<3;++i) {
            float y=3.54f+i*.53f;
            stroke(s.a.at(-1.92f,y),s.a.at(-1.83f,y),sign);
        }
    }
}

// Colour-blocked freight stacks. Corrugations and the two container door
// handles vanish first in the distance, leaving the steel corner posts.
void cargo(const Roadside& s,int id,bool close) {
    constexpr Color body[]={rgb(0x9a435c),rgb(0x396699),rgb(0x784385)};
    constexpr Color shade[]={rgb(0x572844),rgb(0x243c72),rgb(0x45265b)};
    constexpr Color rim[]={rgb(0xff836e),rgb(0x58bddc),rgb(0xc06bbc)};
    const int levels=(id%4==1 || id%4==2)?2:1;
    for (int k=0;k<levels;++k) {
        const int p=(id/2+k)%3;
        const float x=2.03f+.04f*(id%3),y=walk+2.45f*k;
        const V a=s.a.at(x,y),b=s.b.at(x,y);
        s.wall(x,y,y+2.45f,shade[p]);
        if (close) for(int j=1;j<=5;++j) {
            const V rib=a+(b-a)*(j/6.f);
            stroke(rib+s.a.up*.16f,rib+s.a.up*2.29f,body[p]);
        }
        stroke(a+s.a.up*2.39f,b+s.b.up*2.39f,rim[p]);
        s.crossbar(x,x+.392f,y,2.45f,body[p]);
        stroke(a,a+s.a.up*2.45f,steel);
        stroke(a+s.a.up*2.39f,s.a.at(x+.39f,y+2.39f),rim[p]);
        if (close) {
            stroke(s.a.at(x+.19f,y),s.a.at(x+.19f,y+2.35f),shade[p]);
            stroke(s.a.at(x+.14f,y+.21f),s.a.at(x+.14f,y+2.17f),mist);
            s.crossbar(x+.26f,x+.36f,y+1.54f,.33f,amber);
        }
    }
}

// A gantry with a level jib, independently of the road's banking. Keep the
// span out over the water. The cables stay one pixel wide as it recedes.
void gantry(const RoadEdge& e,bool close) {
    const V root=e.at(2.83f,walk);
    const V across=e.across-e.up*dot3(e.up,e.across);
    auto v=[&](float x,float y){return root+across*x+e.up*y;};
    auto beam=[&](float l,float r,float base,float top,Color c) {
        face(v(l,base),v(r,base),v(r,top),v(l,top),c);
    };
    constexpr Color girder=rgb(0xa34864),edge=rgb(0xff875d);
    for (int i=-1;i<=1;i+=2) {
        float a=i*.43f,b=i*.20f;
        face(v(a-.07f,0),v(a+.07f,0),v(b+.07f,9),v(b-.07f,9),girder);
        stroke(v(a-.07f,0),v(b-.07f,9),copper);
        stroke(v(a,0),v(-b,9),girder);
        stroke(v(b,10),v(0,14.3f),edge);
    }
    stroke(v(0,14.3f),v(-.71f,9.9f),copper);
    stroke(v(0,14.3f),v(2.58f,9.9f),copper);
    stroke(v(0,14.3f),v(1.15f,9.9f),girder);
    beam(-.75f,2.66f,9,9.92f,girder);
    stroke(v(-.75f,9.92f),v(2.66f,9.92f),edge);
    beam(-.76f,-.40f,8.4f,10.55f,steel);
    beam(.17f,.54f,7.1f,9,night);
    beam(.2f,.51f,7.7f,8.7f,amber);
    stroke(v(1.91f,9),v(1.91f,4.45f),steel);
    stroke(v(2.12f,9),v(2.12f,4.45f),steel);
    beam(1.86f,2.17f,4.14f,4.68f,copper);
    if (close) {
        for (int j=0;j<8;++j) {
            float a=.25f*j+.45f;
            stroke(v(a,9.02f),v(a+.22f,9.89f),steel);
        }
    }
}

void waterside(const Roadside& s,float side,int id,bool pier,bool close) {
    const float x=quay*side;
    const Color stripe=side<0?rgb(0x4bacce):rgb(0xbe528e);
    if (!pier && close && !trimEffects) {
        // Reflections on the inlet break up in little horizontal wavelets.
        const V a=s.a.at(side*2.58f,-.98f),b=s.b.at(side*2.58f,-.98f);
        for (int j=0;j<4;++j) {
            const unsigned seed=unsigned(id*4+j)*0x9e3779b9u;
            V q=a+(b-a)*(.25f*j);
            if(q.z<4) continue;
            const P p=view.screen(q);
            const int w=nearest(limit(view.lens/q.z,1,8));
            int l=p.x+int(seed>>28)-7;
            span(p.y,l-w,l+w,j==1?stripe:mist);
        }
    }
    s.wall(x,walk,.57f,steel);
    stroke(s.a.at(x,.99f),s.b.at(x,.99f),stripe);
    stroke(s.a.at(x,.48f),s.a.at(x,1.f),mist);
    if (!close) return;
    stroke(s.a.at(x,.57f),s.b.at(x,.57f),blue);
    if (!pier && (id&1)) {
        const float p=side*2.14f;
        s.crossbar(p-.045f,p+.045f,-1.8f,3.02f,night);
        s.crossbar(p-.046f,p+.046f,.91f,.17f,copper);
    }
}

void wetPaving(const Roadside& s,float side,int id,bool shops) {
    const bool left=side<0;
    const Color tint=shops?rgb(0x52508a):left?rgb(0x2c6282):rgb(0x703e79);
    // The illuminated part of each bay is mirrored along the wet apron,
    // narrowing away from the glass. Break up the lip with pavement joints.
    const float outer=side*(shops?1.88f:1.65f);
    V a=s.a.at(outer,walk),b=s.b.at(outer,walk);
    V c=s.a.at(1.21f*side,walk),d=s.b.at(1.21f*side,walk);
    const bool ahead=(id&3)==3;
    if (ahead) {
        V tmp=a; a=b; b=tmp;
        tmp=c; c=d; d=tmp;
    }
    const V u=(b-a)*(shops?.91f:.48f),v=(d-c)*(shops?.73f:.24f);
    face(a,a+u,c+v,c,tint);
    stroke(a+u*.24f,c+v*.32f,shops?rgb(0x846091):left?rgb(0x5eacbe):rgb(0xb96399));
    stroke(a+u*.36f,c+v*.46f,tint);
}
} // namespace

void harborRoadside(const Roadside& s,int id) {
    const int bay=id&7,cell=id&31;
    const bool shops=bay>=1 && bay<=3;
    const bool yard=(cell>=8 && cell<=21) || (cell>=26 && cell<=28);
    const bool close=s.a.mid.z<(trimEffects?20.f:40.f);
    for(int i=-1;i<=1;i+=2) {
        const float side=float(i),x=curb*side;
        const bool pier=i<0?shops:yard;
        const float edge=(pier?3.35f:quay)*side;
        // Continuous curb and rain-slick paving below both rows of lamps.
        s.band(x,edge,id&2?rgb(0x333358):rgb(0x343760),walk);
        if (close) {
            s.wall(x,0,walk,night);
            if(s.a.mid.z>=2 && ((i<0 && shops) || (id&3)==0 || (id&3)==3))
                wetPaving(s,side,id,i<0 && shops);
            stroke(s.a.at(x,walk),s.b.at(x,walk),i<0?rgb(0x5e93b7):rgb(0x9c5f99));
        }
        if (s.a.mid.z<2) continue;
        if (i<0 && shops) storefront(s,id>>3,bay,close);
        else {
            if (i>0 && yard) {
                if (cell<=11 || cell==20 || cell==21 || cell>=26) cargo(s,id,close);
                if (cell==17) gantry(s.a,close);
            }
            waterside(s,side,id,pier,close);
        }
    }
}

// Glass towers and the tunnel mouth on the waterfront.
namespace {
constexpr Color frame=rgb(0x161839), rim=rgb(0x676eb2);
constexpr Color pinkNeon=rgb(0xff66ba), blueNeon=rgb(0x69f8ff);

// Project a strip of virtual skyline behind a planar mirror. The reflected
// buildings slide across the fixed floor bands as the eye passes the block.
// Work per visible wall and light strip, leaving fills to the span kernel.
void facade(V a,V tangent,V up,float w,int floors,int seed,bool front,bool rose) {
    V b=a+tangent*w;
    if(a.z<nearPlane && b.z<nearPlane) return;
    float h=3.15f*floors;
    V rise=up*h;
    if(a.z>=nearPlane && b.z>=nearPlane) {
        int l=view.screen(a).x,r=view.screen(b).x;
        if((l<-6 && r<-6) || (l>=width+6 && r>=width+6) || abs(l-r)<1) return;
    }
    const Color edge=rose?pinkNeon:blueNeon;
    const Color sky=front?rgb(0x323465):rgb(0x375482);
    const Color tint=front?rgb(0x25254c):rgb(0x293866);
    const Color stripe=front?rgb(0x12152f):rgb(0x191f44);
    const float depth=(a.z+b.z)*.5f;
    const bool close=depth<(trimEffects?43:77);
    auto p=[&](float u,float v){return a+tangent*(u*w)+rise*v;};
    auto panel=[&](float l,float r,float y,float top,Color c){
        face(p(l,y),p(r,y),p(r,top),p(l,top),c);
    };
    auto bar=[&](float l,float r,float v,Color c){stroke(p(l,v),p(r,v),c);};
    panel(0,1,0,1,sky);
    panel(0,1,0,.67f,tint);
    if (close || depth<108.f) {
        // Parallel image plane D metres behind the facade. The ray through
        // a wall coordinate u reaches u+(u+eyeAlong)*D/eyeNormal there.
        const float normal=fabsf(dot3(a,cross(tangent,up)));
        const float ratio=limit(17.f/limit(normal,4,160),.1f,1.55f);
        const float start=dot3(a,tangent)*ratio+seed*3.27f;
        const float span=w*(1+ratio);
        const float inv=1.f/span;
        const int first=int(floorf(start/9));
        const int last=int(floorf((start+span)/9));
        for(int i=first;i<=last;++i) {
            unsigned n=unsigned(i+seed)*2654435761u;
            float base=(i*9-start)*inv;
            auto u=[&](float x){return limit(base+x*inv,0,1);};
            const float top=.48f+(n>>29)*.059f;
            const bool warm=(n>>28)&1;
            Color neon=warm?pinkNeon:blueNeon;
            if(u(7.8f)<=0 || u(.4f)>=1) continue;
            Color ref=warm?rgb(0x673868):rgb(0x245788);
            Color glow=blend565(ref,neon,11);
            panel(u(.4f),u(7.8f),0,top,ref);
            if(close) {
                panel(u(3.7f),u(6.7f),.04f,top,glow);
                bar(u(.4f),u(7.8f),top,glow);
            }
            if(u(5.25f)>0 && u(5.25f)<1)
                stroke(p(u(5.25f),.14f),p(u(5.25f),top),neon);
        }
    }
    if (close) {
        // Sky glare at a shallower virtual depth catches adjacent panes.
        const float start=dot3(a,tangent);
        const float phase=(start*.35f+seed)*.0625f;
        const float glint=(phase-floorf(phase))*1.58f-.47f;
        auto gl=[&](float d,float v){return p(limit(glint+d,0,1),v);};
        face(gl(0,0),gl(.09f,0),gl(.48f,1),gl(.39f,1),
             rose?rgb(0xae66a0):rgb(0x5daac5));
        for(int i=1;i<5;++i) stroke(p(i*.2f,0),p(i*.2f,1),tint);
    }
    // Opaque spandrels and warm interiors stay anchored to the building.
    for(int j=1;j<floors;++j) {
        float y=float(j)/floors;
        if(close) panel(0,1,y-.22f/floors,y,stripe);
        bar(0,1,y,stripe);
        unsigned n=unsigned(seed*17+j*3+front)*0x9e3779b9u;
        if(n&4) {
            float x=(n>>30)*.2f+.024f;
            float v=y+.32f/floors;
            bar(x,x+((n&8)?.34f:.15f),v,(n&16)?rgb(0xffbf86):rgb(0x9daafa));
        }
    }
    stroke(a,a+rise,frame);
    stroke(b,b+rise,frame);
    bar(0,1,.96f,frame);
    bar(0,1,1,front?edge:rim);
    if(close) {
        bar(0,1,.93f,front?rim:edge);
        stroke(p(.028f,.05f),p(.028f,.97f),front?rim:edge);
    }
}
} // namespace

void glassTowers(const Roadside& s,int id) {
    // Stagger the two banks to leave sight lines across the water. Anchor
    // the far corner behind the shops, out of the drivable area.
    const int k=id&31;
    if(k!=0 && k!=8 && k!=13 && k!=20 && k!=26) return;
    const int block=id>>5;
    const bool right=k==13 || k==26 || (k==0 && (block&1));
    const float sign=right?1.f:-1.f;
    const V up=s.a.up;
    const V lateral=unit(s.a.across-up*dot3(s.a.across,up));
    const V along=cross(up,lateral);
    const V foot=s.a.mid+lateral*(sign*(right?24.f:20.6f))-up*1.35f;
    if (foot.z<4 || foot.z>136 || fabsf(foot.x)>foot.z*1.34f+15) return;
    const int seed=(id*7+block*3)%19;
    const int floors=5+(seed%4);
    const bool rose=right!=bool(block&2);
    const float depth=11.f+float(seed%3)*2.f;
    const float w=10.f+(seed&3);
    const V nearCorner=foot-along*depth;
    const V out=lateral*sign;
    if(dot3(foot,out)>0) facade(nearCorner,along,up,depth,floors,seed,false,rose);
    if(dot3(nearCorner,along)>0) facade(nearCorner,out,up,w,floors,seed,true,rose);
    if(seed&1) {
        V top=nearCorner+up*(3.15f*floors);
        V mast=top+out*(w*.72f);
        face(top+out*(w*.25f),mast,mast+up*1.7f,top+out*(w*.25f)+up*1.7f,frame);
        stroke(mast,mast+up*3.8f,rim);
        stroke(mast+up*3.8f,mast+up*4.17f,pinkNeon);
    }
}

void harborPortal(const RoadEdge& e) {
    const V right=unit(e.across-e.up*dot3(e.across,e.up));
    const V origin=e.mid-e.up*1.6f;
    if(e.mid.z<1.f) return;
    for(int d=-1;d<=1;d+=2) {
        const V out=right*float(d);
        facade(origin+out*12.7f,out,e.up,12.f,d<0?6:5,d+7,true,d>0);
    }
    // A continuous glazed skywalk between the two towers.
    auto at=[&](float x,float y){return e.at(x,y);};
    face(at(-2.22f,8.5f),at(2.22f,8.5f),at(2.22f,11),at(-2.22f,11),frame);
    for(int i=-6;i<6;++i) {
        float x=i*.355f;
        face(at(x,8.76f),at(x+.32f,8.76f),at(x+.32f,10.57f),at(x,10.57f),
             i<0?(i&1?rgb(0x4285b1):rgb(0x30547c)):(i&1?rgb(0x854678):rgb(0xb5538d)));
    }
    stroke(at(-2.22f,11),at(0,11),blueNeon);
    stroke(at(0,11),at(2.22f,11),pinkNeon);
}
} // namespace rush
