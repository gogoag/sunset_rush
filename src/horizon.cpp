#include "horizon.h"
#include "draw.h"
#include <math.h>

namespace rush {
namespace {
int nearest(float v) { return int(v + (v < 0 ? -0.5f : 0.5f)); }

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

void sunset(const Sky& s, int sunX) {
    for (int y=0; y<s.y+9 && y<height; ++y)
        span(y,0,width,palette.sky[y<s.y ? y*32/s.y : 32]);
    s.layer(81,8,17,[&](int x,int w,unsigned seed) {
        const int y = (s.y*(14+int(seed%41)))/100 + (s.waterline(x)-s.y)/2;
        const int a = x + int((seed>>8)%19);
        const int b = a + w/3 + int((seed>>12)%15);
        span(y,a,b,rgb(0xff8da4));
        if (seed&1) span(y-1,a+9,b-5,rgb(0xff8da4));
        if (seed&2) span(y+2,a+18,b+15,rgb(0xffb08b));
    });
    const int r = nearest(19*s.zoom);
    const int cy = s.waterline(sunX)-r-3;
    for (int i=-r; i<=r; ++i) {
        // Slits widen towards the base of the disc.
        if (i==2 || i==6 || i==10 || i==11 || i==15 || i==16) continue;
        const int w = nearest(sqrtf(float(r*r-i*i)));
        span(cy+i,sunX-w,sunX+w+1,palette.sun[(r+i)*6/r]);
    }
}

void ocean(const Sky& s, int sunX) {
    P a=s.point(0,0), b=s.point(width,0);
    for (int i=0; i<=18; ++i) {
        // The bands spread out in the foreground.
        const int d = i==18 ? height : i+1+(i*i)/6;
        const P c=s.point(width,-d), e=s.point(0,-d);
        quad(a,b,c,e,palette.sea[i]);
        a=e; b=c;
    }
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
} // namespace

void horizon(int skyY, float dx, float dz, float roll, float lens) {
    const Sky s{skyY,1.0f+atan2f(dx,dz)*0.15915494f,roll,lens/128};
    const int sunX=120+nearest((45-52*dx+8*dz)*s.zoom);
    sunset(s,sunX);
    ocean(s,sunX);
    mountains(s);
    coast(s);
}
} // namespace rush
