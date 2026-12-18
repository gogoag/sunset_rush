#include "view.h"
#include "reflections.h"
#include "orbit.h"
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
    logo(43,6,"SUNSET",4,false);
    logo(87,36,"RUSH",4,true);
    for(int k=0;k<3;++k) {
        int x=62+5*k;
        slashBox(x,42+k*6,25-5*k,4,k==0?snow:k==1?gold:pink);
    }
    slashBox(11,117,85,15,ink);
    slashBox(15,119,18,11,aqua);
    text(21,121,"C",ink);text(39,121,"GARAGE",snow);
    slashBox(117,117,112,15,ink);
    slashBox(122,119,42,11,gold);
    text(128,121,"ENTER",ink);text(171,121,"RACE",snow);
    if ((race.clock/450)&1) tri({209,120},{209,130},{216,125},gold);
}
void map(bool preview=false) {
    static P dots[count];
    static int cached=-1;
    const int index=settings.course+(preview?courses:0);
    if (cached!=index) {
        float x0=0,z0=0,x1=0,z1=0;
        for (auto& v:track) {
            x0=fminf(x0,v.x); x1=fmaxf(x1,v.x);
            z0=fminf(z0,v.z); z1=fmaxf(z1,v.z);
        }
        const bool horizontal=settings.course==orbitCourse;
        const float w=horizontal?z1-z0:x1-x0,h=horizontal?x1-x0:z1-z0;
        float k=preview?fminf(64/w,32/h):fminf(40/w,28/h);
        for (int i=0;i<count;++i) {
            float x=track[i].x-(x1+x0)/2,z=track[i].z-(z1+z0)/2;
            dots[i]={(preview?189:215)+int((horizontal?z:x)*k),
                     (preview?24:112)-int((horizontal?-x:z)*k)};
        }
        cached=index;
    }
    for(int i=0;i<count;i+=2) {
        P a=dots[i], b=dots[wrap(i+2)];
        box(a.x-1,a.y-1,3,3,ink);
        line(a,b,ink);
    }
    for(int i=0;i<count;i+=2) line(dots[i],dots[wrap(i+2)],preview?aqua:snow);
    if(settings.course==orbitCourse) {
        for (const auto& pad:orbitPads) {
            P p=dots[pad.start+1];
            box(p.x-1,p.y-1,3,3,rgb(0x0a769e));
            dot(p.x,p.y,aqua);
        }
    }
    if(preview) {
        P p=dots[0]; box(p.x-2,p.y-2,5,5,pink); dot(p.x,p.y,snow);
        return;
    }
    for (auto& ai:race.ai) {
        P p=dots[wrap(int(ai.dist/segment))];
        box(p.x-1,p.y-1,3,3,gold);
    }
    P me=dots[wrap(int(race.dist/segment))];
    box(me.x-3,me.y-3,7,7,ink); box(me.x-2,me.y-2,5,5,pink);
    dot(me.x,me.y,0xffff);
}

void garage() {
    constexpr Color deep=rgb(0x100e2b), panel=rgb(0x2a204a), muted=rgb(0xb7b7ff);
    constexpr const char* labels[]={"TRACK","DETAIL","PAINT","STATS"};
    constexpr const char* quality[]={"LITE","HIGH","RAY FX","SHADER"};
    static_assert(sizeof(quality)/sizeof(*quality)==qualityCount);
    constexpr const char* names[]={"EMBER","LAGOON","MANGO","ORCHID","LIME","FROST"};
    constexpr Color colors[]={pink,aqua,gold,rgb(0xe370ff),rgb(0xa8ff38),snow};
    const char* values[]={courseName(settings.course),quality[settings.quality],
                          names[settings.paint],settings.telemetry?"ON":"OFF"};
    box(4,4,133,107,deep);
    box(4,4,133,2,pink);
    text(11,10,"GARAGE",snow,2,true);
    for(int i=0;i<3;++i) slashBox(103+i*9,10,8,13,i==0?pink:i==1?gold:aqua);
    for(int i=0;i<4;++i) {
        int y=29+i*16;
        bool hot=i==selection;
        Color fg=hot?deep:snow;
        box(7,y,127,14,hot?aqua:panel);
        text(10,y+4,labels[i],hot?deep:muted);
        if(hot) {
            tri({49,y+3},{49,y+11},{45,y+7},deep);
            tri({128,y+3},{128,y+11},{132,y+7},deep);
        }
        text(53,y+4,values[i],fg);
        if(i==2) {
            slashBox(102,y+2,21,10,deep);
            slashBox(104,y+3,17,8,colors[settings.paint]);
        }
    }
    text(11,98,"W/S ROW",muted);
    text(67,98,"A/D SELECT",gold);
    box(144,4,92,53,deep);
    box(144,4,92,2,aqua);
    map(true);
    text(150,46,"BEST",gold);
    char time[12];
    if (race.best) clockText(time,race.best);
    text(181,46,race.best?time:"--:--.--",snow);
    box(0,117,240,18,deep);
    text(8,123,"C BACK",muted);
    text(64,123,"3 LAPS",aqua);
    slashBox(116,119,120,14,gold);
    text(128,123,canResume()?"ENTER  RESUME":"ENTER  NEW RACE",deep);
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
    if(settings.course==orbitCourse && race.mode==Mode::Racing &&
       race.lastPad<0 && race.elapsed<2750) {
        slashBox(-4,90,75,12,ink);
        text(4,92,"CYAN PADS",aqua);
    }
    if(race.padMs>0) {
        slashBox(-4,89,75,14,ink);
        text(5,91,"PAD BOOST",aqua);
        box(4,100,60,2,rgb(0x305376));
        box(4,100,(race.padMs*60+padDuration-1)/padDuration,2,aqua);
    }
    if (race.mode==Mode::Racing) {
        // Cars at the rear quarter leave the chase camera before their
        // front wheels have cleared us. Mark that side until it is free.
        for (const auto& ai:race.ai) {
            float gap=ai.dist-race.dist;
            gap-=roundf(gap/length)*length;
            float side=ai.side-race.side;
            if(gap>1.2f || gap< -4.5f || fabsf(side)>.73f || fabsf(side)<.31f) continue;
            int x=side<0?3:236, dir=side<0?1:-1;
            tri({x,77},{x+dir*8,69},{x+dir*8,85},ink);
            tri({x+dir*2,77},{x+dir*7,72},{x+dir*7,82},fabsf(side)<.40f?pink:gold);
        }
    }
    if (settings.telemetry) {
        slashBox(94,0,86,13,ink);
        unsigned tenth=((meanDrawUs+50)/100)%1000;
        snprintf(buf,sizeof buf,"%02dFPS %2u.%uMS",displayFps%100,tenth/10,tenth%10);
        text(100,3,buf,trimEffects?gold:aqua);
        slashBox(196,13,48,11,ink);
        snprintf(buf,sizeof buf,"%03d R",raySamples);
        text(204,15,buf,aqua);
    }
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
    center(109,"C GARAGE  ENTER RETRY",snow);
}
}
#if !defined(ARDUINO) && !defined(RUSH_DESKTOP)
void previewCaption(const char* label,Color color){center(3,label,color,2);}
#endif
void overlay() {
    if (race.mode==Mode::Title) {title();return;}
    if (race.mode==Mode::Garage) {garage();return;}
    if (race.mode==Mode::Results) {results();return;}
    hud();
    if (race.mode==Mode::Paused) {
        slashBox(43,15,154,105,ink);
        center(22,"PAUSED",gold,2);
        center(44,"W GAS   S BRAKE",snow);
        center(56,"A D   STEER",snow);
        center(68,"SPACE   BOOST",aqua);
        center(80,"R RESET   M MUTE",snow);
        center(91,"C GARAGE",aqua);
        center(103,"P OR ENTER TO RESUME",gold);
    } else if (race.mode==Mode::Staging) {
        char num[2]={char('3'-race.timer/1000),0};
        slashBox(101,22,38,36,ink);
        center(26,num,gold,4);
        slashBox(17,69,206,13,ink);
        center(72,"W GAS  A/D TURN  S BRAKE  P PAUSE",snow);
    } else if (race.hit) banner("IMPACT",pink);
    else if (fabsf(race.side)>1.0f) banner("OFF ROAD",gold);
    else if (race.elapsed<900) banner("GO",aqua);
    else if (race.message) banner(race.lap==laps?"FINAL LAP":"LAP 2",gold);
    else if (race.padMs) return;
    else if (race.boost) banner("BOOST",aqua);
    else if (race.elapsed<3800 && settings.course!=orbitCourse) banner("SPACE TO BOOST",snow);
}
}
