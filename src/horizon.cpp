#include "optics.h"
#include "view.h"
#include "settings.h"
#include "surface.h"
#include <math.h>

namespace rush {
namespace {

constexpr Color tint(unsigned a, unsigned b, int t, int n) {
    auto channel = [=](int shift) {
        return (((a >> shift) & 255) * (n-t) + ((b >> shift) & 255) * t) / n;
    };
    return rgb(channel(16) << 16 | channel(8) << 8 | channel(0));
}

struct Palette {
    Color sky[33]{}, sun[13]{}, sea[19]{};
    constexpr Palette() {
        for (int i=0; i<=32; ++i)
            sky[i] = i<11 ? tint(0x423092,0xb044aa,i,11) :
                     i<20 ? tint(0xb044aa,0xff658a,i-11,9) :
                            tint(0xff658a,0xffc574,i-20,12);
        for (int i=0; i<=12; ++i)
            sun[i] = tint(0xfffee4,0xffa035,i,12);
        for (int i=0; i<=18; ++i)
            sea[i] = i<7 ? tint(0x5bdfda,0x228bbf,i,7) :
                           tint(0x228bbf,0x283b80,i-7,11);
    }
};
constexpr Palette palette;

struct Backdrop {
    Color sky[33]{}, water[19]{};
    constexpr Backdrop(unsigned high,unsigned mid,unsigned low,
                       unsigned shore,unsigned shallows,unsigned deep) {
        for (int i=0; i<=32; ++i)
            sky[i]=i<13?tint(high,mid,i,13):tint(mid,low,i-13,19);
        for (int i=0; i<=18; ++i)
            water[i]=i<6?tint(shore,shallows,i,6):tint(shallows,deep,i-6,12);
    }
};
constexpr Backdrop night(0x0b1033,0x433593,0xff78aa,0x654ab8,0x1a2961,0x101537);
constexpr Backdrop day(0x1870bd,0x70c7f2,0xdbfdff,0xd5fafa,0x59cecf,0x337aa9);

unsigned hash(unsigned x) {
    x = (x ^ 0xa38bf129u) * 0x7feb352du;
    return x ^ (x >> 15);
}

struct Sky {
    int y;
    float turn, roll, zoom;
    int waterline(int x) const { return y + nearest((x-120)*roll); }
    P point(int x, int high) const { return {x, waterline(x)-nearest(high*zoom)}; }

    // Each layer closes on a whole number of cells. Only the visible slice
    // is generated, even as atan2 wraps from +pi to -pi.
    template<class Draw>
    void layer(int step, int cells, int offset, Draw draw) const {
        const float phase = turn * (step*cells) + offset;
        const int w = nearest(step*zoom);
        for (int cell=int((phase-160)/step); cell*step<phase+160; ++cell) {
            const int x = 120 + nearest((cell*step-phase)*zoom);
            draw(x,w,hash(cell%cells));
        }
    }
};

void upper(const Sky& s, const Color* colors) {
    const int end=s.y+nearest(120*fabsf(s.roll))+2;
    for (int y=0; y<end && y<height; ++y)
        span(y,0,width,colors[y<s.y ? y*32/s.y : 32]);
}

SunDisc sunset(const Sky& s, int sunX,int cy) {
    upper(s,palette.sky);
    s.layer(81,8,17,[&](int x,int w,unsigned seed) {
        const int y = (s.y*(14+int(seed%41)))/100 + (s.waterline(x)-s.y)/2;
        const int a = x + int((seed>>8)%19);
        const int b = a + w/3 + int((seed>>12)%15);
        span(y,a,b,rgb(0xff8da4));
        if (seed&1) span(y-1,a+9,b-5,rgb(0xff8da4));
        if (seed&2) span(y+2,a+18,b+15,rgb(0xffb08b));
    });
    const int r = nearest(19*s.zoom);
    if (settings.quality==Shader && !trimEffects) {
        lightHalo({sunX,cy},42,rgb(0xffb040),19);
        lightHalo({sunX,cy-3},28,rgb(0xffed9a),10,true);
    }
    for (int i=-r; i<=r; ++i) {
        // Slits widen towards the base of the disc.
        if (SunDisc::slit(i)) continue;
        const int w = nearest(sqrtf(float(r*r-i*i)));
        span(cy+i,sunX-w,sunX+w+1,palette.sun[(r+i)*6/r]);
    }
    return {{sunX,cy},r,palette.sun};
}

void water(const Sky& s, const Color* colors) {
    P a=s.point(0,0), b=s.point(width,0);
    for (int i=0; i<=18; ++i) {
        // The bands spread out in the foreground.
        const int d = i==18 ? height*2 : i+1+(i*i)/6;
        const P c=s.point(width,-d), e=s.point(0,-d);
        quad(a,b,c,e,colors[i]);
        a=e; b=c;
    }
}

void ocean(const Sky& s, int sunX) {
    water(s,palette.sea);
    for (int i=0; i<28; ++i) {
        const unsigned seed=hash(i+51);
        const int d=2+i+i*i/15;
        const int x=int((seed+nearest(1536*s.turn))&255)-10;
        const int w=3+i/2+int((seed>>10)%8);
        span(s.waterline(x)+d,x,x+w,i<16 ? rgb(0x88f9ec) : rgb(0x417aba));
        // Break up the sunset's reflection as the waves grow closer.
        const int mid=sunX+int((seed>>8)%(w+1))-w/2;
        const int y=s.waterline(mid)+d;
        const int a=mid-w/2, b=mid+w/2+1;
        const Color lit=i<9 ? rgb(0xffe89e) : i<17 ? rgb(0xff9c86) : rgb(0xb76da6);
        if ((seed&3)==0 || i<10) span(y,a,b,lit);
        else {
            span(y,a,mid-1,lit);
            span(y+1,mid+3,b+int((seed>>6)%5),lit);
        }
    }
}

void mountains(const Sky& s) {
    s.layer(72,11,6,[&](int x,int w,unsigned seed) {
        const int h=15+int(seed%17);
        const int tip=x+w*(32+int((seed>>5)%35))/100;
        const P left=s.point(x,-1), right=s.point(x+w+1,-1);
        const P peak=s.point(tip,h), ridge=s.point(tip-w/8,0);
        const P shoulder=s.point(tip+w/9,h-7);
        const P east=s.point(x+4*w/5,h/2+int((seed>>11)%8));
        tri(left,peak,ridge,rgb(0xc6568c));
        tri(peak,shoulder,ridge,rgb(0x8a4388));
        quad(ridge,shoulder,east,right,rgb(0xac4d8c));
        if (seed&2)
            tri(peak,s.point(tip-w/6,h/2),s.point(tip-w/12,h/2+2),rgb(0xf77c8f));
        tri(left,s.point(x+w/6,h/2+int((seed>>9)%6)),s.point(tip,h/3),rgb(0xd7608e));
    });
    s.layer(62,16,25,[&](int x,int w,unsigned seed) {
        const P a=s.point(x,0), b=s.point(x+w+1,0);
        const P peak=s.point(x+w/3,6+int(seed%11)), foot=s.point(x+w/2,0);
        const P hill=s.point(x+3*w/4,6+int((seed>>6)%6));
        tri(a,peak,foot,rgb(0x824182));
        tri(peak,hill,foot,rgb(0x693979));
        tri(hill,b,foot,rgb(0x793d7f));
    });
}

void coast(const Sky& s) {
    constexpr Color shade=rgb(0x3a2c67), light=rgb(0x79467f);
    s.layer(128,9,86,[&](int x,int w,unsigned seed) {
        const int n=5+int(seed%5);
        const int step=w/15;
        for (int i=0; i<n; ++i) {
            const unsigned v=hash(seed+i);
            const int l=x+step*i, b=s.waterline(l)+1, size=step-int(v%3);
            const bool tower=i==n/2 && (seed&1);
            const int top=b-nearest(s.zoom*(tower ? 18+int(v%5) : 5+int((v>>5)%10)));
            box(l,top,size,b-top,shade);
            box(l,top,2,b-top,light);
            if (tower) {
                box(l+1,top-3,size-2,3,shade);
                if (seed&4) {
                    box(l+size/2,top-7,1,5,shade);
                    dot(l+size/2,top-7,rgb(0xffb08b));
                }
            }
            for (int y=top+2; y<b-2; y+=4)
                if ((v>>((y-top)/4))&1) span(y,l+2,l+size-1,rgb(0xff9c86));
        }
        quad(s.point(x-6,1),s.point(x+n*step+5,1),
             s.point(x+n*step+9,-2),s.point(x-10,-2),shade);
    });
    s.layer(124,11,11,[&](int x,int w,unsigned seed) {
        const P l=s.point(x,-3), r=s.point(x+3*w/4,-3);
        const P peak=s.point(x+w/4,4+int(seed%7)), foot=s.point(x+w/3,-3);
        const P mid=s.point(x+w/2,2);
        tri(l,peak,foot,rgb(0x56326d));
        quad(peak,mid,r,foot,rgb(0x332856));
        line(l,r,rgb(0x655794));
    });
}

void moonlight(const Sky& s, int x) {
    upper(s,night.sky);
    s.layer(6,104,0,[&](int a,int,unsigned v) {
        int y=s.waterline(a)-18-int(v%52);
        dot(a,y,v&1?rgb(0xb1c3ff):rgb(0x8272d5));
        if (!(v&14)) {
            span(y,a-1,a+2,rgb(0x98c3ff));
            dot(a,y+1,rgb(0x98c3ff)); dot(a,y-1,rgb(0x98c3ff));
            dot(a,y,snow);
        }
    });
    // A stepped halo around a cool moon. Its altitude follows the road pitch.
    const int r=nearest(10*s.zoom), y=s.waterline(x)-nearest(29*s.zoom);
    if(settings.quality==Shader && !trimEffects)
        lightHalo({x,y},29,rgb(0x82bbff),20);
    for (int j=-r-2;j<=r+2;++j) {
        int w=nearest(sqrtf(float((r+2)*(r+2)-j*j)));
        span(y+j,x-w,x+w+1,rgb(0xa77bde));
        if (j< -r || j>r) continue;
        w=nearest(sqrtf(float(r*r-j*j)));
        span(y+j,x-w,x+w+1,j>r/3?rgb(0xffcce3):rgb(0xfff4ea));
    }
    span(y-3,x+1,x+6,rgb(0xffd9e7));
    span(y-2,x+3,x+7,rgb(0xffd9e7));
    span(y,x-6,x-2,rgb(0xffd9e7));
    span(y+5,x-19,x-3,rgb(0xd991cb));
    span(y+7,x-10,x+15,rgb(0xd991cb));
}

void harbor(const Sky& s) {
    water(s,night.water);
    constexpr Color deep=rgb(0x11133c), wall=rgb(0x292366), violet=rgb(0x503888);
    constexpr Color ice=rgb(0x4df8ff), rose=rgb(0xff4eae);
    // Far bank and the primary skyline scroll at different angular speeds.
    s.layer(7,102,23,[&](int x,int w,unsigned v) {
        int h=nearest((9+int(v%13))*s.zoom);
        int top=s.waterline(x)-h;
        box(x,top,w+1,h,v&2?violet:rgb(0x734692));
        if (v&4) box(x+2,top-3,w-3,4,violet);
        if (v&8) span(top+2,x+1,x+w-2,rgb(0xcd77af));
    });
    s.layer(13,70,41,[&](int x,int w,unsigned v) {
        const int n=6+int(v%6);
        const int h=nearest((8+int((v>>10)%16)+(v%5==1?8:0))*s.zoom);
        const int y=s.waterline(x),top=y-h;
        const Color lit=v&64?ice:rose;
        const Color dim=v&64?rgb(0x3b7fc1):rgb(0xac3f9f);
        box(x,top,n,h,deep);
        box(x,top,3,h,wall);
        if (v&8) {
            box(x+1,top-3,n-2,3,deep);
            box(x+3,top-7,1,5,deep);
            dot(x+3,top-7,rose);
        }
        span(top,x+1,x+n-1,lit);
        if (v&16) {
            box(x+n-2,top+2,1,h-3,dim);
            for (int j=3; j<h-2; j+=3)
                span(top+j,x+2,x+n-3,(v>>(j&15))&1?dim:lit);
        } else {
            for (int j=2; j<h-2; j+=3)
                for (int k=2; k<n-1; k+=3)
                    if ((v>>((j+k*3)&15))&1) dot(x+k,top+j,lit);
        }
        // Step down the reflected facade in short strips. Nearer waves
        // spread the slivers of light further apart and break them up.
        for (int j=0; j<9; ++j) {
            int d=3+j+j*j/3;
            int a=x+int((v>>(2*j))&7)-3;
            span(y+d,a,a+n-j/2,j<3?dim:wall);
            if (j<6 && (v&(1u<<j))) span(y+d,a+2,a+5,j<3?lit:dim);
        }
        box(x,y-5,w+1,6,deep);
        span(y-3,x+1,x+w-2,dim);
    });
    // A pair of ringed observation decks and a lit mast.
    s.layer(210,5,62,[&](int x,int,unsigned) {
        const int b=s.waterline(x);
        int top=b-nearest(34*s.zoom);
        tri({x-5,b},{x,top-2},{x+6,b},deep);
        line({x-4,b},{x,top},violet);
        box(x,top-10,1,11,deep); dot(x,top-10,rose);
        box(x-4,top,9,4,deep); span(top+1,x-5,x+6,ice);
        box(x-6,top+8,13,5,deep); span(top+9,x-7,x+8,rose);
        span(top+10,x-4,x+5,rgb(0xffb1ee));
    });
}

void alpine(const Sky& s) {
    upper(s,day.sky);
    water(s,day.water);
    constexpr Color white=rgb(0xf9ffff), ice=rgb(0xb2ddf9);
    constexpr Color slate=rgb(0x527ab7), stone=rgb(0x3867a5);
    s.layer(70,9,44,[&](int x,int w,unsigned v) {
        int y=s.waterline(x)-nearest((23+int(v%27))*s.zoom);
        int l=x+w/4, r=x+3*w/4;
        span(y+2,x,r+5,ice);
        span(y+1,x+3,r+10,white); span(y+3,l,r+17,ice);
        for (int j=0;j<5;++j) {
            int h=2+int((v>>(3*j))&3);
            int a=x+8+j*7;
            box(a,y-h+1,12,h,white);
            span(y-h,a+3,a+10,white);
        }
    });
    // Two staggered ranges. Snow on the sunlit slopes drops much lower
    // than the bright cornices on the steep eastern faces.
    s.layer(52,14,4,[&](int x,int w,unsigned v) {
        P top=s.point(x+w/2,15+int(v%13)), foot=s.point(x+w/4,0);
        tri(s.point(x-w/3,0),top,foot,rgb(0xcfedff));
        tri(top,s.point(x+w+w/4,0),foot,rgb(0x84b6e2));
    });
    s.layer(72,11,13,[&](int x,int w,unsigned v) {
        const int h=23+int(v%19), mx=x+w*(38+int((v>>7)%23))/100;
        const int lean=int((v>>11)%29)-14;
        auto p=[&](int a,int b){return s.point(mx+(a+lean*b/100)*w/100,b*h/100);};
        const P peak=p(0,100), base=p(-12,0), ridge=p(10,0);
        const P left=p(-73,0), saddle=p(-25,60), ledge=p(-35,63+int((v>>1)%22));
        const P right=p(69,0), tip=p(31,58+int((v>>4)%28)), notch=p(22,56);
        tri(left,ledge,base,slate); tri(ledge,saddle,base,stone);
        tri(saddle,peak,base,rgb(0x80afe0)); tri(peak,ridge,base,slate);
        tri(peak,notch,ridge,stone); tri(notch,tip,ridge,slate);
        tri(tip,right,ridge,stone);
        tri(ledge,p(-51,39),p(-39,53),white);
        tri(ledge,saddle,p(-39,53),ice);
        if (v&2) {
            const P spur=p(-19,84);
            tri(spur,saddle,p(-10,78),white);
            tri(spur,p(-24,60),p(-22,44),ice);
        }
        tri(peak,saddle,p(-21,51),white);
        tri(peak,p(-19,60),p(-20,41),white);
        tri(peak,p(-12,62),p(-7,41),white);
        tri(peak,p(-7,41),p(-3,72),white);
        tri(peak,p(-6,51),p(2,70),ice);
        tri(peak,p(3,69),p(17,66),ice);
        tri(peak,p(12,71),p(13,48),rgb(0x77a5df));
        tri(tip,notch,p(21,36),ice);
        tri(tip,p(21,36),p(36,51),rgb(0x89bce6));
        tri(tip,p(31,58),p(44,41),ice);
    });
    s.layer(46,21,6,[&](int x,int w,unsigned v) {
        P l=s.point(x-w/3,-1),r=s.point(x+w+w/3,-1);
        P a=s.point(x+w/3,6+int(v%10)),b=s.point(x+w/2,0);
        tri(l,a,b,rgb(0x4286b1));tri(a,r,b,rgb(0x2a5d91));
        int y=s.waterline(x)+int((v>>6)%24)+3;
        span(y,x,x+w/3,ice); span(y+5,x+w/2,x+3*w/4,rgb(0x4392ac));
    });
    constexpr Color pine=rgb(0x164064);
    s.layer(6,198,48,[&](int x,int w,unsigned v) {
        const int h=3+int(v%7), y=s.waterline(x);
        int top=x+int((v>>3)%4)-2;
        tri({top-4,y},{top,y-h},{top+4,y},pine);
        if (h>5) {
            tri({top-3,y-3},{top,y-h-4},{top+3,y-3},pine);
            line({top,y-h-3},{top-2,y-4},rgb(0x77b5d0));
        }
        box(x-2,y-1,w+1,2,pine);
    });
}
} // namespace

SunDisc horizon(int skyY, float dx, float dz, float roll, float lens,V sun) {
    const Sky s{skyY,1.0f+atan2f(dx,dz)*0.15915494f,roll,lens/128};
    if (settings.course==1) {
        moonlight(s,170+nearest((25*dx+14*dz)*s.zoom));
        harbor(s);
    } else if (settings.course==2) {
        alpine(s);
    } else {
        const int sunX=sun.z>0 ? 120+nearest(lens*sun.x/sun.z)
                               : 120+nearest((45-52*dx+8*dz)*s.zoom);
        const int cy=sun.z>0 ? view.cy+nearest(lens*sun.y/sun.z)
                             : s.waterline(sunX)-nearest(19*s.zoom)-3;
        const SunDisc disc=sunset(s,sunX,cy);
        ocean(s,sunX);
        mountains(s);
        coast(s);
        return disc;
    }
    return {};
}
} // namespace rush
