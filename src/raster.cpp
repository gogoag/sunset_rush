#include "raster.h"
#include <stddef.h>
#include <string.h>

#ifdef __XTENSA__
#include "sdkconfig.h"
#endif

namespace {
constexpr int width = 240, height = 135;
constexpr int unit = 1 << 16;

// ABI shared with raster_s3.S, one command per trapezoid.
struct DrawRows {
    int32_t left, right, leftStep, rightStep;
    uint16_t color;
};
static_assert(offsetof(DrawRows, color) == 16, "DrawRows ABI");

#if defined(__XTENSA__) && CONFIG_IDF_TARGET_ESP32S3
extern "C" void rush_draw_rows(uint16_t* row, int count, const DrawRows* cmd);
bool useAsm = true;
#endif

inline void drawRows(uint16_t* row, int count, const DrawRows& cmd) {
#if defined(__XTENSA__) && CONFIG_IDF_TARGET_ESP32S3
    if (useAsm) {
        rush_draw_rows(row, count, &cmd);
        return;
    }
#endif
    int left = cmd.left, right = cmd.right;
    for (; count > 0; --count) {
        const int x0 = left < 0 ? 0 : left >> 16;
        const int x1 = right > width * unit ? width : right >> 16;
        for (int x = x0; x < x1; ++x) row[x] = cmd.color;
        row += width;
        left += cmd.leftStep;
        right += cmd.rightStep;
    }
}

struct Vertex {
    int x, y;
};

inline void order(Vertex& a, Vertex& b) {
    if (a.y > b.y) {
        const Vertex tmp = a;
        a = b;
        b = tmp;
    }
}

inline int step(Vertex a, Vertex b) {
    // Always walk edges top to bottom so shared edges round identically.
    return (b.x - a.x) * unit / (b.y - a.y);
}

inline int sample(Vertex v, int dx, int y) {
    // Sample at y + 0.5, with a bias so an arithmetic shift gives ceil(x - 0.5).
    return v.x * unit + (y - v.y) * dx + dx / 2 + unit / 2 - 1;
}

inline void half(uint16_t* fb, Vertex top, int slope, Vertex a, Vertex b,
                 bool longLeft, uint16_t color) {
    const int y0 = a.y < 0 ? 0 : a.y;
    const int y1 = b.y > height ? height : b.y;
    if (y0 >= y1) return; // flat edge or vertically clipped half
    const int other = step(a, b);
    const int x = sample(top, slope, y0);
    const int xOther = sample(a, other, y0);
    const DrawRows cmd = longLeft ? DrawRows{x, xOther, slope, other, color}
                                  : DrawRows{xOther, x, other, slope, color};
    drawRows(fb + y0 * width, y1 - y0, cmd);
}
} // namespace

void rasterTri(uint16_t* fb, int x0, int y0, int x1, int y1, int x2, int y2, uint16_t color) {
    if ((x0 <= 0 && x1 <= 0 && x2 <= 0) || (x0 >= width && x1 >= width && x2 >= width))
        return;
    Vertex a{x0, y0}, b{x1, y1}, c{x2, y2};
    order(a, b);
    order(b, c);
    order(a, b);
    if (a.y >= height || c.y <= 0 || a.y == c.y) return;
    const int area = (b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y);
    if (!area) return;
    const int slope = step(a, c);
    half(fb, a, slope, a, b, area > 0, color);
    half(fb, a, slope, b, c, area > 0, color);
}

void rasterSpan(uint16_t* fb, int y, int x0, int x1, uint16_t color) {
    if (static_cast<unsigned>(y) >= height || x1 <= x0) return;
    drawRows(fb + y * width, 1, {x0 * unit, x1 * unit, 0, 0, color});
}

namespace {
uint32_t testFrame(uint16_t* fb) {
    memset(fb, 0, width * height * sizeof(*fb));
    // Test the screen edges, both windings, changing edge slopes and clipping.
    rasterTri(fb, 230, -12, -65, 67, 163, 170, 0xe146);
    rasterTri(fb, 255, 134, 78, 134, 36, 7, 0x79dd);
    rasterTri(fb, 199, 9, 140, 71, 311, 99, 0x3c52);
    rasterSpan(fb, 0, -80, 320, 0x00ff);
    rasterSpan(fb, 134, 239, 241, 0xff00);
    // Every alignment for short, exact vector, and vector + tail cases.
    for (int i = 0; i < 8; ++i) {
        for (int n = 1; n <= 24; ++n) {
            const int x = 32 * ((n - 1) % 6) + i;
            const int y = 40 + i * 4 + (n - 1) / 6;
            rasterSpan(fb, y, x, x + n, static_cast<uint16_t>(0x1000 * i + n));
        }
    }
    uint32_t hash = 2166136261u;
    for (int i = 0; i < width * height; ++i) hash = (hash ^ fb[i]) * 16777619u;
    return hash;
}
} // namespace

bool rasterSelfTest(uint16_t* fb) {
    if (!fb) return false;
#if defined(__XTENSA__) && CONFIG_IDF_TARGET_ESP32S3
    useAsm = false;
    const uint32_t expected = testFrame(fb);
    useAsm = true;
    useAsm = testFrame(fb) == expected;
    return useAsm;
#else
    // Portable builds also verify that a diagonal split leaves no gaps.
    testFrame(fb);
    rasterTri(fb, 0, 0, width, height, width, 0, 0xabcd);
    rasterTri(fb, 0, 0, 0, height, width, height, 0xabcd);
    for (int i = 0; i < width * height; ++i)
        if (fb[i] != 0xabcd) return false;
    return true;
#endif
}
