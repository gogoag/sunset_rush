// Offline art for SOLAR ORBIT. No external images, game RAM or startup generation.
// g++ -std=c++17 -O2 tools/make_sky.cpp -o build/make_sky.exe
// build/make_sky.exe src/orbit_assets.cpp
#include "../src/orbit.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>
#include <fstream>
#include <stdexcept>
using namespace rush::orbitAtlas;
namespace {
constexpr double tau=6.283185307179586;
struct C {
    double r,g,b;
    C operator+(C c) const {return {r+c.r,g+c.g,b+c.b};}
    C operator-(C c) const {return {r-c.r,g-c.g,b-c.b};}
    C operator*(double k) const {return {r*k,g*k,b*k};}
};
double clamp(double x) {return std::min(1.,std::max(0.,x));}
double sq(double x) {return x*x;}
double smooth(double x) {x=clamp(x);return x*x*(3-2*x);}
C lerp(C a,C b,double t) {return a+(b-a)*clamp(t);}
double hash(int x,int y,int seed=0) {
    unsigned n=unsigned(x)*0x19773581u+unsigned(y)*0x7aa6e49bu+unsigned(seed)*0xb50d93a1u;
    n=(n^(n>>16))*0x7feb352du;
    n=(n^(n>>15))*0x846ca68bu;
    return (n^(n>>16))/4294967296.;
}
double noise(double x,double y,int seed) {
    const int i=int(floor(x)), j=int(floor(y));
    const double a=smooth(x-i),b=smooth(y-j);
    return ((1-a)*hash(i,j,seed)+a*hash(i+1,j,seed))*(1-b)
            +((1-a)*hash(i,j+1,seed)+a*hash(i+1,j+1,seed))*b;
}
double cloud(double x,double y,int seed) {
    double value=0;
    for(double amp=.50;amp>.015;amp*=.52) {
        value+=amp*noise(x,y,seed++);
        double u=x*1.57-y*1.30;
        y=x*1.30+y*1.57;
        x=u;
    }
    return value;
}
double wrap(double x) {return x-w*floor(x/w+.5);}
C nebula(double x,double y) {
    const double a=x*tau/w;
    const double u=(441+202*cos(a))/39, v=(532+202*sin(a)+y)/36;
    const double n=cloud(u,v,34),m=cloud(v+.22*u,u-y*.023,87);
    double ridge=y-86-35*sin(3*a-.4)-28*cos(2*a+.6)+39*(n-.52);
    double lane=exp(-sq(ridge/29))*.86+exp(-sq(ridge/75))*.38;
    // Neutral black between isolated wisps of dust. Keep the colour of
    // the atmosphere and the corona localized to the limb of each body.
    C dusk=lerp({20,22,27},{31,25,30},.5+.5*sin(3*a-.1));
    C c={.7,.6,1.2};
    c=c+dusk*(lane*sq(clamp((m-.22)*1.5))*(.12+.56*n));
    c=c+C{30,32,40}*(lane*sq(clamp(3*(n-.58)))*.22);
    if(c.g<3.9) c={0,0,0};
    double r=hash(int(x),int(y),42);
    if(r<.00145+lane*.0039) {
        double flicker=hash(int(x),int(y),43);
        C star=lerp({126,190,255},{255,225,191},hash(int(x),int(y),55));
        c=c+star*(.11+.63*pow(flicker,5));
    }
    return c;
}
C moon(C background,double x,double y,double r,double angle,double phase) {
    const double d=hypot(x,y);
    if(d>r+6) return background;
    const double x0=x/r,y0=y/r;
    const double n=cloud(x*.18,y*.18,23);
    const double z=sqrt(clamp(1-x0*x0-y0*y0));
    double f=x0*cos(angle)+y0*sin(angle)-z*phase+(n-.55)*.22;
    C c=lerp({4,4,8},{199,175,149},(.23+1.4*n)*smooth(f*1.32+.06));
    c=c+C{58,68,92}*exp(-fabs(r-d)*1.25)*clamp(f+.67);
    return lerp(background,c,r+.5-d);
}

C gasGiant(C space,double x,double y) {
    // Inclined rings cross in front on one side and disappear behind the other.
    double u=x*.959-y*.283, v=x*.283+y*.959;
    double d=hypot(u,v);
    constexpr double r=58;
    if(d>151) return space;
    const double q=hypot(u,v*4.35);
    const double z=sqrt(clamp(1-sq(d/r)));
    const double f=clamp(-.77*u/r-.35*v/r-.58*z);
    C c=space+C{37,21,53}*(exp(-fabs(d-r)*.11)*(.12+.7*f));
    if (d<=r+.5) {
        const double t=v+z*8+.8*noise(u*.055,v*.12,8)+.7*sin(u*.08);
        const double a=noise(t*.085,0,11),b=noise(.12*t,.018*u,83);
        const double band=.75*a+.25*b+.21*noise(.72*t,.007*u,52);
        C tint=lerp({125,57,99},{255,171,112},1.34*band-.2);
        tint=lerp(tint,{255,232,177},smooth((band-.74)*3.6));
        const double shadow=smooth((v+14-z*8)/3)*smooth((7+z*8-v)/3);
        C body=lerp({6,5,11},tint,(.012+.83*sqrt(f))*(1-.46*shadow));
        body=body+C{23,19,47}*sq(1-z)+C{111,85,59}*(pow(1-z,4)*f);
        c=lerp(c,body,r+.5-d);
    }
    if(q>68 && q<147 && (d>r || v>=0)) {
        double band=.24+.53*noise(q*.45,.3,321)+.20*noise(q*1.3,.8,97);
        if(q>72 && q<86) band*=.56;
        if(q>111 && q<116) band*=.10;
        if(q>134) band*=.37;
        if(q>138 && q<143) band*=.16;
        if(u>20 && u<112 && v<17 && v>-8) band*=.28;
        c=lerp(c,lerp({168,147,195},{255,209,161},.5-u/240),band*.74);
    }
    return c;
}

C earth(C sky,double x,double y) {
    constexpr double r=earthRadius;
    double d=hypot(x,y),alt=d-r;
    if(alt>42) return sky;
    const double lx=solarX-earthX, ly=solarY-earthY;
    const double side=(x*lx+y*ly)/(r*hypot(lx,ly));
    const double day=clamp(side*1.16);
    const double haze=exp(-std::max(alt,0.)*.19);
    sky=sky+C{12,59,124}*(haze*(.015+.80*day));
    sky=sky+C{14,34,96}*(exp(-std::max(alt,0.)*.085)*day);
    if(alt>0) return sky+C{86,134,127}*(exp(-alt*.89)*day);
    // View a relief of clouds, fractured continents and city lights on
    // the spherical surface. Texture compression increases towards the limb.
    const double z=sqrt(clamp(1-sq(d/r)));
    const double u=(atan2(x,-y)*r)/37, v=(asin(z)*r)/38;
    const double mass=cloud(u*.72,v*.75,6);
    const double land=smooth((mass-.51)*26);
    const double swirl=cloud(u*2,v*.73,185);
    const double n=cloud(u*1.35+swirl,v*1.41,15);
    const double vapour=smooth((n*.67+.33*swirl-.458)*6);
    // The star is behind the globe. Its dot product with the spherical
    // normal produces a curved terminator and two tapered crescent tips.
    const double incidence=.51*side-.86*z;
    const double direct=smooth((incidence+.038)*3.65);
    C water=lerp({2,3,8},{18,65,129},direct);
    C continent=lerp({4,6,11},{29,82,110},direct);
    C c=lerp(water,continent,land);
    c=lerp(c,lerp({7,10,18},{171,203,225},direct),vapour*.77);
    const double air=clamp(.05+day*smooth((incidence+.15)*5));
    c=lerp(c,{41,126,222},.45*exp(alt*.058)*air);
    c=lerp(c,{126,209,255},.92*exp(alt*.25)*air);
    c=lerp(c,{211,253,255},exp(alt*.77)*air);
    c=c+C{64,53,40}*(sq(day)*exp(alt*.4));
    return c;
}

// Precompute angular filaments separately from the sky. The small white
// photosphere can be eclipsed without losing the surrounding corona.
int coronaSample(int x,int y) {
    double d=hypot(x,y);
    double t=std::max(0.,d-radius);
    double a=atan2(y,x);
    double rays=.42*noise(cos(a)*17,sin(a)*17,70)+.58*noise(cos(a)*51,sin(a)*51,31);
    double shaft=pow(fabs(cos(a*5+.57)),54)*.48+pow(fabs(cos(a*3-.8)),88)*.43;
    double halo=exp(-t*.071)*(.40+.43*rays+.67*shaft)+exp(-t*.26)*.51;
    double taper=smooth((coronaRadius-d)/15);
    return int(255*clamp(halo*taper)+.5);
}

// The moving sun is rendered at runtime so the globe can eclipse it.
C pixel(int x,int y) {
    C c=nebula(x,y);
    c=moon(c,wrap(x-789),y-103,32,-.54,.99);
    c=gasGiant(c,wrap(x-573)*.77,(y-133)*.77);
    c=earth(c,wrap(x-earthX),y-earthY);
    return c;
}

int quant(double x,int n) {return int(clamp(x/255.)*n+.5);}
int pack(C c) {
    int v=quant(c.r,31)*2048+quant(c.g,63)*32+quant(c.b,31);
    return v;
}
C unpack(int n) {return {double(n>>11)*255/31, double((n>>5)&63)*255/63, double(n&31)*255/31};}
double delta(C x,C y) {
    C v=x-y;
    return sq(v.r)+1.36*sq(v.g)+.84*sq(v.b);
}
std::vector<int> canvas(w*h);
std::array<int,65536> index{},hist{};
std::array<C,256> palette;
void paint() {
    for (int y=0;y<h;++y) for(int x=0;x<w;++x) canvas[y*w+x]=pack(pixel(x,y));
    for(int k=0;k<43;++k) {
        int x=int(hash(k,0,50)*w),y=int(hash(k,0,52)*h);
        if (unpack(canvas[y*w+x]).b>98 || hypot(wrap(x-earthX),y-earthY)<earthRadius+1 ||
            hypot(wrap(x-573),y-133)<76 || hypot(wrap(x-789),y-103)<33) continue;
        for(int i=-3;i<=3;++i) for(int j=-3;j<=3;++j) {
            const int row=y+j;
            if(row<0 || row>=h) continue;
            int& v=canvas[row*w+((x+i)&(w-1))];
            double strength=exp(-hypot(i,j)*(i && j?1.9:1.18));
            v=pack(unpack(v)+C{207,213,255}*(strength*(k%4?.72:1.3)));
        }
    }
    for (int v:canvas) ++hist[v];
    std::vector<int> used;
    for (int v=0;v<65536;++v) if(hist[v]) used.push_back(v);
    // Frequency-weighted farthest point seeds, then Lloyd refinement.
    std::vector<double> err(65536,1.e10);
    int next=0;
    for (C& c:palette) {
        c=unpack(next);
        double worst=-1;
        for(int v:used) {
            err[v]=std::min(err[v],delta(unpack(v),c));
            double score=err[v]*sqrt(hist[v]);
            if(score>worst) {next=v;worst=score;}
        }
    }
    for(int step=0;step<10;++step) {
        C sum[256]{}; double weight[256]{};
        for(int v:used) {
            C c=unpack(v);
            double best=1.e30;
            for(int i=0;i<256;++i) {
                double d=delta(c,palette[i]);
                if (d<best) {index[v]=i;best=d;}
            }
            int j=index[v];
            double wt=pow(hist[v],.79);
            weight[j]+=wt;
            sum[j]=sum[j]+c*wt;
        }
        if(step<9) for(int i=0;i<256;++i) if(weight[i]>0) palette[i]=sum[i]*(1/weight[i]);
    }
}
}
int main(int argc,char** argv) {
    if(argc!=2) return 2;
    paint();
    std::ofstream f;
    f.exceptions(std::ios::badbit|std::ios::failbit);
    f.open(argv[1],std::ios::binary);
    f<<"// Generated by tools/make_sky.cpp. 16x16 tiles, 8-bit indices.\n"
       "#include \"orbit.h\"\n"
       "namespace rush { namespace orbitAtlas {\nconst Color colors[]={\n";
    char buffer[64];
    for(int i=0;i<256;++i) {
        int v=pack(palette[i]);
        unsigned n=((v&0xf800u)<<8)|((v&0x7e0u)<<5)|((v&31u)<<3);
        std::snprintf(buffer,sizeof buffer,"rgb(0x%06x),",n);
        f<<buffer;
        if(i%8==7) f<<"\n";
    }
    f<<"};\nalignas(32) const char atlas[]=\n";
    for(int y=0;y<h;y+=16) for(int x=0;x<w;x+=16) {
        f<<'"';
        for(int j=0;j<16;++j) for(int i=0;i<16;++i) {
            std::snprintf(buffer,sizeof buffer,"\\x%02x",unsigned(index[canvas[(y+j)*w+x+i]]));
            f<<buffer;
        }
        f<<"\"\n";
    }
    f<<";\nstatic_assert(sizeof(atlas)==w*h+1);\nconst char corona[]=\n";
    for(int y=-coronaRadius;y<=coronaRadius;++y) {
        f<<'"';
        for(int x=-coronaRadius;x<=coronaRadius;++x) {
            std::snprintf(buffer,sizeof buffer,"\\x%02x",unsigned(coronaSample(x,y)));
            f<<buffer;
        }
        f<<"\"\n";
    }
    f<<";\nstatic_assert(sizeof(corona)==coronaSize*coronaSize+1);\n}}\n";
    f.close();
    std::printf("Generated %dx%d orbital sky, 256 RGB565 colors.\n",w,h);
}
