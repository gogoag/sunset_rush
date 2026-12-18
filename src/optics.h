#pragma once
#include "view.h"

namespace rush {
struct SunDisc {
    P center;
    int radius;
    const Color* palette;
    // The cutouts near the bottom of the disc let the sky show through.
    static constexpr bool slit(int y) {
        return y==2 || y==6 || y==10 || y==11 || y==15 || y==16;
    }
};
// Roll is the horizon's screen-space slope around x = 120.
SunDisc horizon(int skyY, float dx, float dz, float roll, float lens,V sun={});
// Return the fraction of the striped disc still visible after occlusion.
float sunsetLight(const SunDisc& sun);

enum class LensStyle { Coast, Orbit };
void lensFlare(P source,float exposure,LensStyle style);

// Saturated addition preserves the blue atmosphere under the warm corona.
// The pixel is in framebuffer byte order, the emitted light in native RGB565.
inline Color addLight(Color c,Color light) {
#ifdef ARDUINO_ARCH_ESP32
    c=__builtin_bswap16(c);
#endif
    unsigned r=(c>>11)+(light>>11),g=((c>>5)&63)+((light>>5)&63),b=(c&31)+(light&31);
    c=Color(((r>31?31:r)<<11)|((g>63?63:g)<<5)|(b>31?31:b));
#ifdef ARDUINO_ARCH_ESP32
    c=__builtin_bswap16(c);
#endif
    return c;
}

void rainLens(bool inside);
void exhaustHaze(const Frame& f,bool player);
} // namespace rush
