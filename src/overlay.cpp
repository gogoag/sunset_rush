#include "draw.h"
#include <stdio.h>
#include <math.h>

namespace rush {
namespace {
// Five columns per glyph, low bit at the top.
constexpr uint8_t font[][5]={
    {62,81,73,69,62},{0,66,127,64,0},{98,81,73,73,70},{34,65,73,73,54},{24,20,18,127,16},
    {39,69,69,69,57},{60,74,73,73,48},{1,113,9,5,3},{54,73,73,73,54},{6,73,73,41,30},
    {126,9,9,9,126},{127,73,73,73,54},{62,65,65,65,34},{127,65,65,34,28},{127,73,73,73,65},
    {127,9,9,9,1},{62,65,73,73,122},{127,8,8,8,127},{65,65,127,65,65},{32,64,65,63,1},
    {127,8,20,34,65},{127,64,64,64,64},{127,2,12,2,127},{127,4,8,16,127},{62,65,65,65,62},
    {127,9,9,9,6},{62,65,81,33,94},{127,9,25,41,70},{38,73,73,73,50},{1,1,127,1,1},
    {63,64,64,64,63},{31,32,64,32,31},{127,32,24,32,127},{99,20,8,20,99},{7,8,112,8,7},
    {97,81,73,69,67},{64,32,24,4,2},{0,0,96,0,0},{0,0,54,0,0},{8,8,8,8,8},
    {8,8,62,8,8},{0,0,0,0,0}
};
int indexOf(char ch) {
    if (ch>='0' && ch<='9') return ch-'0';
    if (ch>='A' && ch<='Z') return ch-'A'+10;
    return ch=='/'?36:ch=='.'?37:ch==':'?38:ch=='-'?39:ch=='+'?40:41;
}

void text(int x,int y,const char* s,Color color,int scale=1,bool italic=false) {
    for (;*s;++s,x+=6*scale) {
        const auto& g=font[indexOf(*s)];
        for (int j=0;j<7*scale;++j) {
            int shift=italic?(7*scale-1-j)/4:0;
            for(int i=0;i<5;++i) if ((g[i]>>(j/scale))&1) {
                if (scale==1) dot(x+i,y+j,color);
                else span(y+j,x+i*scale+shift,x+(i+1)*scale+shift,color);
            }
        }
    }
}
void clockText(char* buf,uint32_t ms) {
    snprintf(buf,12,"%02u:%02u.%02u",unsigned((ms/60000)%100),unsigned(ms/1000%60),unsigned(ms/10%100));
}
void slashBox(int x,int y,int w,int h,Color c) {
    int d=h/4;
    quad({x+d,y},{x+w,y},{x+w-d,y+h},{x,y+h},c);
}
void center(int y,const char* s,Color c,int zoom=1) {
    int n=0;
    while(s[n]) ++n;
    text(120-(6*n-1)*zoom/2,y,s,c,zoom);
}
void banner(const char* s,Color fg) {
    int n=0; while(s[n]) ++n;
    int w=n*6+20;
    slashBox(120-w/2,25,w,13,ink);
    center(28,s,fg);
}

// Slanted, outlined block capitals. Horizontal runs include the bevel and keyline.
void logo(int x,int y,const char* s,int scale,bool warm) {
    for(int pass=0;pass<3;++pass) {
        for (int i=0;s[i];++i) {
            const auto& g=font[indexOf(s[i])];
            for (int r=0;r<7*scale;++r) {
                int shift=(7*scale-r)/3;
                for (int u=0;u<5;++u) if (g[u]&(1<<(r/scale))) {
                    int l=x+(6*i+u)*scale+shift;
                    if (!pass) box(l-2,y+r,scale+5,6,ink);
                    if (pass==1) box(l-1,y+r-1,scale+4,3,ink);
                    if (pass==2) {
                        Color tone=warm?(r<scale*2?rgb(0xffef91):r<scale*4?gold:r<scale*6?rgb(0xff9348):pink)
                                       :(r<scale*4?snow:r<scale*6?rgb(0x82f0ff):rgb(0x35a5ef));
                        span(y+r,l,l+scale+1,tone);
                    }
                }
            }
        }
    }
}
void title() {
    logo(27,6,"SUNSET",4,false);
    logo(71,36,"RUSH",4,true);
    for(int k=0;k<3;++k) {
        int x=46+5*k;
        slashBox(x,42+k*6,25-5*k,4,k==0?snow:k==1?gold:pink);
    }
    slashBox(63,116,114,16,ink);
    if ((race.clock/500)&1) {
        tri({73,120},{73,128},{78,124},gold);
        tri({167,120},{167,128},{162,124},gold);
    }
    center(121,"ENTER TO RACE",snow);
}
void map() {
    static P dots[count];
    static bool ready=false;
    if (!ready) {
        float x0=0,z0=0,x1=0,z1=0;
        for (auto& v:track) {
            x0=fminf(x0,v.x); x1=fmaxf(x1,v.x);
            z0=fminf(z0,v.z); z1=fmaxf(z1,v.z);
        }
        float k=fminf(40/(x1-x0),28/(z1-z0));
        for (int i=0;i<count;++i)
            dots[i]={215+int((track[i].x-(x1+x0)/2)*k),112-int((track[i].z-(z1+z0)/2)*k)};
        ready=true;
    }
    for(int i=0;i<count;i+=2) {
        P a=dots[i], b=dots[wrap(i+2)];
        box(a.x-1,a.y-1,3,3,ink);
        line(a,b,ink);
    }
    for(int i=0;i<count;i+=2) line(dots[i],dots[wrap(i+2)],snow);
    for (auto& ai:race.ai) {
        P p=dots[wrap(int(ai.dist/segment))];
        box(p.x-1,p.y-1,3,3,gold);
    }
    P me=dots[wrap(int(race.dist/segment))];
    box(me.x-3,me.y-3,7,7,ink); box(me.x-2,me.y-2,5,5,pink);
    dot(me.x,me.y,0xffff);
}
void hud() {
    char buf[16];
    slashBox(-5,0,53,20,ink);
    snprintf(buf,sizeof buf,"%d/%d",race.rank,1+rivals);
    text(4,3,buf,gold,2,true);
    slashBox(44,0,49,13,ink);
    snprintf(buf,sizeof buf,"LAP %d/%d",race.lap,laps);
    text(48,3,buf,snow);
    slashBox(182,0,64,13,ink);
    clockText(buf,race.elapsed);
    text(189,3,buf,snow);
    slashBox(-7,103,80,32,ink);
    snprintf(buf,sizeof buf,"%03d",int(race.speed*3.6f+0.5f));
    text(4,107,buf,snow,2,true);
    text(42,114,"KM/H",gold);
    for(int i=0;i<12;++i) {
        slashBox(4+i*5,125,5,6,i<race.charge*12?(race.boost?0xffff:aqua):rgb(0x483865));
    }
    map();
    if (race.muted) text(5,23,"MUTE",ink);
}
void results() {
    char msg[24],time[12];
    slashBox(29,8,182,118,ink);
    slashBox(50,8,153,4,pink);
    snprintf(msg,sizeof msg,"FINISH %d/%d",race.rank,1+rivals);
    center(18,msg,gold,2);
    for (int i=0;i<laps;++i) {
        snprintf(msg,sizeof msg,"LAP %d",i+1);
        text(60,40+i*11,msg,rgb(0xb39cd7));
        clockText(time,race.lapTime[i]);
        text(133,40+i*11,time,snow);
    }
    box(59,73,121,1,rgb(0x524576));
    text(60,79,"TOTAL",gold); clockText(time,race.elapsed); text(133,79,time,gold);
    text(60,91,race.record?"NEW BEST":"BEST",aqua);
    clockText(time,race.best); text(133,91,time,aqua);
    center(109,"ENTER TO RETRY",snow);
}
}
void overlay() {
    if (race.mode==Mode::Title) {title();return;}
    if (race.mode==Mode::Results) {results();return;}
    hud();
    if (race.mode==Mode::Paused) {
        slashBox(43,15,154,105,ink);
        center(22,"PAUSED",gold,2);
        center(44,"W GAS   S BRAKE",snow);
        center(56,"A D   STEER",snow);
        center(68,"SPACE   BOOST",aqua);
        center(80,"R RESET   M MUTE",snow);
        center(101,"P TO RESUME",gold);
    } else if (race.mode==Mode::Staging) {
        char num[2]={char('3'-race.timer/1000),0};
        slashBox(101,22,38,36,ink);
        center(26,num,gold,4);
        slashBox(40,69,160,13,ink);
        center(72,"W GAS  A D STEER  S BRAKE",snow);
    } else if (race.hit) banner("IMPACT",pink);
    else if (fabsf(race.side)>1.0f) banner("OFF ROAD",gold);
    else if (race.elapsed<900) banner("GO",aqua);
    else if (race.message) banner(race.lap==laps?"FINAL LAP":"LAP 2",gold);
    else if (race.boost) banner("BOOST",aqua);
    else if (race.elapsed<3800) banner("SPACE TO BOOST",snow);
}
}
