#pragma once
#include <stdint.h>

namespace rush {
constexpr int orbitCourse=3, courses=4;
enum Quality : uint8_t { Classic, Gloss, RayFX, Shader, qualityCount };
struct Settings {
    uint8_t course, quality, paint;
    bool telemetry;
    uint32_t best[courses];
};
extern Settings settings;
constexpr const char* courseName(int index) {
    return index==0?"SUNSET COAST":index==1?"NEON HARBOR":
           index==2?"ALPINE PASS":"SOLAR ORBIT";
}
void loadSettings();
void saveSettings();
}
