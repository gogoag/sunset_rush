// g++ -std=c++17 -O2 tools/preview.cpp src/*.cpp -o build/preview.exe
// build/preview.exe build/preview.gif [build/compare.gif [build/optics.gif [build/shadows.gif [build/space.gif [build/flare.gif]]]]]
#include "../src/race.h"
#include "../src/view.h"
#include "../src/orbit.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <exception>
#include <unordered_map>
#include <vector>

namespace {
using namespace rush;
constexpr int scale = 2, delayCs = 6;
alignas(16) uint16_t frame[width * height];
int gifWidth=width,gifHeight=height;
const uint16_t* source=frame;
constexpr int gap=3, header=20, sheetW=width*2+gap, sheetH=header+height*3+gap*2;
uint16_t sheet[sheetW*sheetH];

// Both views are drawn before the next simulation tick, with the same input.
void compareScene(int row) {
    for (int i=0;i<2;++i) {
        scene({true,i!=0});
        int dest=(header+row*(height+gap))*sheetW+i*(width+gap);
        for(int y=0;y<height;++y)
            std::copy_n(frame+y*width,width,sheet+dest+y*sheetW);
    }
}

// A simultaneous drive on both courses. The third strip enlarges the
// tailpipes of the same harbor frame with nearest-neighbour sampling.
constexpr int strip=112, zoomRows=45, compositeH=(strip+gap)*2+zoomRows*2;
constexpr int filmStart=18, filmFrames=61, filmSize=compositeH*width;
void expose(uint16_t* target,int course) {
    scene();
    std::copy_n(frame,width*strip,target+course*(strip+gap)*width);
    if(course==1) {
        auto* detail=target+(strip+gap)*2*width;
        for(int y=0;y<zoomRows*2;++y) for(int x=0;x<width;++x)
            detail[y*width+x]=frame[(height-zoomRows+y/2)*width+width/4+x/2];
    }
}

// Follow the next bend and pass the nearest opponent using normal key inputs.
uint16_t drive() {
    float lane = 0, nearest = 14;
    for (const auto& car : race.ai) {
        const float gap = std::remainder(car.dist - race.dist, length);
        if (gap >= 1 && gap < nearest) {
            nearest = gap;
            lane = car.side > 0 ? -0.29f : 0.29f;
        }
    }
    const float bend = track[wrap(int(race.dist / segment) + 1)].bend;
    const float aim = lane + 0.0003f * bend * race.speed * race.speed;
    const float error = aim - race.side - 0.12f * race.steering;
    uint16_t keys = KeyGas;
    if (error > 0.025f) keys |= KeyRight;
    if (error < -0.025f) keys |= KeyLeft;
    if (race.elapsed >= 3000 && (race.boost || race.charge > 0.7f)) keys |= KeyBoost;
    return keys;
}

// Take a racing line through all eight pads using throttle and steering.
// Stay outside on the first bank until the silver car is clear.
uint16_t driveOrbit() {
    float lane=0;
    for(const auto& pad:orbitPads) {
        float gap=pad.start*segment-race.dist;
        if(gap<68 && gap>-7) lane=pad.lane;
    }
    if(race.dist>160 && race.dist<308) lane=-.69f;
    float t=race.dist/segment;
    float bend=track[wrap(int(t)+1)].bend;
    float drift=bend*race.speed*race.speed*.0034f*(.78f-.56f*orbitTilt(t).s);
    float error=lane+drift*.075f-race.side-.09f*race.steering;
    return KeyGas|(error>.026f?KeyRight:error<-.026f?KeyLeft:0);
}

void word(std::ostream& out, unsigned value) {
    out.put(char(value & 255)).put(char(value >> 8));
}

void dimensions(std::ostream& out) {
    word(out, gifWidth * scale);
    word(out, gifHeight * scale);
}

// GIF LZW, with 8-bit palette indices, 9-12 bit codes and LSB-first packing.
void compress(std::ostream& out, const std::array<int16_t, 65536>& index) {
    constexpr int clear = 256, end = 257;
    int next = end + 1, bits = 9, used = 0;
    unsigned buffer = 0;
    std::vector<char> data;
    std::unordered_map<int, int> dictionary;
    dictionary.reserve(4096);
    auto emit = [&](unsigned code) {
        buffer |= code << used;
        used += bits;
        while (used >= 8) {
            data.push_back(char(buffer & 255));
            buffer >>= 8;
            used -= 8;
        }
        // The decoder adds its entry one code later than the encoder.
        if (next == (1 << bits) && bits < 12) ++bits;
    };
    emit(clear);
    int prefix = -1;
    for (int y = 0; y < gifHeight * scale; ++y) {
        const auto row = source + (y / scale) * gifWidth;
        for (int x = 0; x < gifWidth * scale; ++x) {
            const int pixel = index[row[x / scale]];
            if (prefix >= 0) {
                const int key = (prefix << 8) | pixel;
                auto found = dictionary.find(key);
                if (found != dictionary.end()) {
                    prefix = found->second;
                    continue;
                }
                emit(prefix);
                if (next == 4096) {
                    emit(clear);
                    dictionary.clear();
                    next = end + 1;
                    bits = 9;
                } else {
                    dictionary.emplace(key, next++);
                }
            }
            prefix = pixel;
        }
    }
    emit(prefix);
    emit(end);
    if (used) data.push_back(char(buffer));
    out.put(8);
    for (size_t i = 0; i < data.size(); i += 255) {
        const size_t n = std::min<size_t>(255, data.size() - i);
        out.put(char(n)).write(data.data() + i, n);
    }
    out.put(0);
}

int colorDistance(uint16_t a, uint16_t b) {
    // Compare channels at the same bit depth, with extra weight on green.
    int r = 2 * ((a >> 11) - (b >> 11));
    int g = ((a >> 5) & 63) - ((b >> 5) & 63);
    int bDiff = 2 * ((a & 31) - (b & 31));
    return 2 * r * r + 4 * g * g + bDiff * bDiff;
}

using Palette = std::array<uint16_t, 256>;
Palette makePalette(std::array<int16_t, 65536>& index) {
    Palette palette{};
    std::vector<unsigned> uses(65536);
    std::vector<uint16_t> colors;
    for (int i=0;i<gifHeight*gifWidth;++i) {
        const uint16_t c=source[i];
        if (!uses[c]++) colors.push_back(c);
    }
    if (colors.size() <= palette.size()) {
        for (size_t i = 0; i < colors.size(); ++i) {
            palette[i] = colors[i];
            index[colors[i]] = int16_t(i);
        }
        return palette;
    }

    // Preserve the 240 most common colors. Use the remaining slots for
    // distinctive accents that would be poorly represented by those colors.
    std::sort(colors.begin(), colors.end(), [&](uint16_t a, uint16_t b) {
        return uses[a] != uses[b] ? uses[a] > uses[b] : a < b;
    });
    constexpr size_t keep = 240;
    std::vector<int> nearest(colors.size(), 1 << 30);
    size_t selected = 0;
    for (size_t i = 0; i < palette.size(); ++i) {
        uint16_t chosen = colors[i < keep ? i : selected];
        palette[i] = chosen;
        index[chosen] = int16_t(i);
        unsigned worst = 0;
        for (size_t j = keep; j < colors.size(); ++j) {
            const uint16_t c = colors[j];
            const int d = colorDistance(chosen, c);
            if (d < nearest[j]) {
                nearest[j] = d;
                index[c] = int16_t(i);
            }
            const unsigned error = uses[c] * nearest[j];
            if (error > worst) {
                worst = error;
                selected = j;
            }
        }
    }
    return palette;
}

void capture(std::ostream& out) {
    if (source==frame) gameDraw();
    std::array<int16_t, 65536> index;
    const Palette palette = makePalette(index);
    out.write("\x21\xf9\x04\x04", 4);
    word(out, delayCs);
    out.put(0).put(0).put(',');
    word(out, 0);
    word(out, 0);
    dimensions(out);
    out.put(char(0x87)); // Local 256-entry RGB table.
    for (uint16_t c : palette) {
        out.put(char(((c >> 11) * 255 + 15) / 31));
        out.put(char((((c >> 5) & 63) * 255 + 31) / 63));
        out.put(char(((c & 31) * 255 + 15) / 31));
    }
    compress(out, index);
}
} // namespace

int main(int argc, char** argv) {
    if (argc<2 || argc>7) {
        std::fprintf(stderr, "Usage: preview.exe <target.gif> [comparison.gif [optics.gif [shadows.gif [space.gif [flare.gif]]]]]\n");
        return 2;
    }
    try {
        std::ofstream out,orbit;
        std::vector<uint16_t> film(argc>=4?filmSize*filmFrames:0,ink);
        auto openLoop=[](std::ofstream& gif,const char* path){
            gif.exceptions(std::ios::badbit | std::ios::failbit);
            gif.open(path, std::ios::binary);
            gif.write("GIF89a", 6);
            dimensions(gif);
            gif.put(0x70).put(0).put(0);
            gif.write("\x21\xff\x0bNETSCAPE2.0\x03\x01\0\0\0", 19);
        };
        openLoop(out,argv[1]);
        if(argc>=6) openLoop(orbit,argv[5]);

        gameBegin(frame);
        std::fill_n(sheet,sheetW*sheetH,ink);
        auto caption=[](bool flare,bool on) {
            for(int y=0;y<header;++y) span(y,0,width,ink);
            const char* label=flare?(on?"FLARE ON":"FLARE OFF"):(on?"SHADOWS ON":"SHADOWS OFF");
            previewCaption(label,on?aqua:gold);
        };
        if (argc>=3) {
            for(int i=0;i<2;++i) {
                caption(false,i!=0);
                for(int y=0;y<header;++y)
                    std::copy_n(frame+y*width,width,sheet+y*sheetW+i*(width+gap));
            }
        }
        auto tap=[](uint16_t key){gameTick(0,0);gameTick(0,key);gameTick(0,0);};
        auto hold=[&](int frames){
            for (int i=0;i<frames;++i) {capture(out);gameTick(60,0);}
        };
        hold(22);
        for (int course=0;course<courses;++course) {
            if (course) {
                tap(KeyPause);
                tap(KeyGarage);
                tap(KeyRight);
                hold(13);
                tap(KeyBrake);tap(KeyBrake);
                if (course==1) tap(KeyLeft);
                else if (course==orbitCourse) {tap(KeyLeft);tap(KeyLeft);}
                else {tap(KeyRight);tap(KeyRight);tap(KeyRight);}
                hold(9);
            }
            tap(KeyStart);
            // Keep the run continuous in simulation, cutting the countdown
            // and stretches of road between the selected shots in the GIF.
            for (int i=0;i<30;++i) gameTick(100,KeyGas);
            if(course==orbitCourse) {
                int hits=0,pads=0,frames=0;
                for(;race.dist<length && frames<500;++frames) {
                    if(argc>=6) capture(orbit);
                    if((frames>=38 && frames<102) || (frames>=174 && frames<216) ||
                       (frames>=254 && frames<279)) capture(out);
                    for(int j=0;j<2;++j) {
                        const int previous=race.lastPad,contact=race.hit;
                        gameTick(30,driveOrbit());
                        if(race.lastPad!=previous) ++pads;
                        if(!contact && race.hit) ++hits;
                    }
                }
                if(argc>=6) {orbit.put(';');orbit.close();}
                std::printf("Solar Orbit: %d frames, %d pads, %d collisions, lap %u ms.\n",
                            frames,pads,hits,unsigned(race.lapTime[0]));
                if(!race.lapTime[0] || hits || pads!=int(sizeof(orbitPads)/sizeof(*orbitPads))) return 1;
                continue;
            }
            for (int i=0;i<196;++i) {
                bool show=course==0 ? i>=30 && i<86 :
                          course==1 ? (i>=22 && i<89) || (i>=112 && i<131) :
                                      (i>=35 && i<76) || (i>=144 && i<175);
                if (show) capture(out);
                constexpr int sample[]={35,61,65};
                if(argc>=3 && course==0)
                    for(int j=0;j<3;++j) if(i==sample[j]) compareScene(j);
                if(argc>=4 && course<2 && i>=filmStart && i<filmStart+filmFrames)
                    expose(film.data()+(i-filmStart)*filmSize,course);
                for(int j=0;j<2;++j) gameTick(30,drive());
            }
        }
        out.put(';');
        out.close();
        if(argc>=4) {
            gifWidth=width; gifHeight=compositeH;
            openLoop(out,argv[3]);
            for(int i=0;i<filmFrames;++i) {
                source=film.data()+i*filmSize;
                capture(out);
            }
            out.put(';');
            out.close();
        }
        if (argc>=3) {
            source=sheet; gifWidth=sheetW; gifHeight=sheetH;
            out.open(argv[2],std::ios::binary);
            out.write("GIF89a",6);
            dimensions(out);
            out.put(0x70).put(0).put(0);
            capture(out);
            out.put(';');
            out.close();
        }
        // Replay the same controls at half speed. Only the named effect
        // changes between the two views of a single simulation tick.
        auto replay=[&](const char* path,bool flare) {
            gameBegin(frame);
            tap(KeyStart);
            for(int i=0;i<30;++i) gameTick(100,KeyGas);
            gifWidth=width;
            gifHeight=(header+height)*2;
            std::vector<Color> pair(gifWidth*gifHeight,ink);
            source=pair.data();
            for(int j=0;j<2;++j) {
                caption(flare,j!=0);
                std::copy_n(frame,width*header,pair.data()+width*j*(header+height));
            }
            openLoop(out,path);
            const int first=flare?30:44, last=flare?162:140;
            for(int i=0;i<last;++i) {
                if(i>=first) {
                    for(int j=0;j<2;++j) {
                        SceneOptions options;
                        if(flare) options.coastFlare=j!=0;
                        else options.coastShadows=j!=0;
                        scene(options);
                        std::copy_n(frame,width*height,pair.data()+width*(header+j*(header+height)));
                    }
                    capture(out);
                }
                gameTick(30,drive());
            }
            out.put(';');
            out.close();
            source=frame;
        };
        if(argc>=5) replay(argv[4],false);
        if(argc>=7) replay(argv[6],true);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "Preview failed: %s\n", e.what());
        return 1;
    }
    return 0;
}
