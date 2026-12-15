// g++ -std=c++17 -O2 tools/preview.cpp src/*.cpp -o build/preview.exe
// build/preview.exe build/preview.gif
#include "../src/race.h"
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
constexpr int scale = 3, delayCs = 6;
alignas(16) uint16_t frame[width * height];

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

void word(std::ostream& out, unsigned value) {
    out.put(char(value & 255)).put(char(value >> 8));
}

void dimensions(std::ostream& out) {
    word(out, width * scale);
    word(out, height * scale);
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
    for (int y = 0; y < height * scale; ++y) {
        const auto row = frame + (y / scale) * width;
        for (int x = 0; x < width * scale; ++x) {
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
    for (uint16_t c : frame)
        if (!uses[c]++) colors.push_back(c);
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
    gameDraw();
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
    if (argc != 2) {
        std::fprintf(stderr, "Usage: preview.exe <target.gif>\n");
        return 2;
    }
    try {
        std::ofstream out;
        out.exceptions(std::ios::badbit | std::ios::failbit);
        out.open(argv[1], std::ios::binary);
        out.write("GIF89a", 6);
        dimensions(out);
        out.put(0x70).put(0).put(0);
        out.write("\x21\xff\x0bNETSCAPE2.0\x03\x01\0\0\0", 19);

        gameBegin(frame);
        for (int i = 0; i < 25; ++i) {
            capture(out);
            gameTick(60, 0);
        }
        gameTick(0, KeyStart);
        // Shorten the starting countdown from three seconds to 0.6.
        for (int i = 0; i < 10; ++i) {
            capture(out);
            for (int j = 0; j < 3; ++j) gameTick(100, KeyGas);
        }
        // The opening run crosses the first bridge and the tunnel. Cut once
        // after the exit to the second bridge, simulating all unseen inputs.
        constexpr int tunnelExit = 191, secondBridge = 245;
        for (int i = 0; i < secondBridge + 24; ++i) {
            if (i < tunnelExit || i >= secondBridge) capture(out);
            for (int j = 0; j < 2; ++j) gameTick(30, drive());
        }
        out.put(';');
        out.close();
    } catch (const std::exception& e) {
        std::fprintf(stderr, "Preview failed: %s\n", e.what());
        return 1;
    }
    return 0;
}
