#include "view.h"
#include <stddef.h>
#include <string.h>

#ifdef __XTENSA__
#include "sdkconfig.h"
#endif

namespace rush {
namespace {
constexpr int fixedOne = 1 << 16;

// ABI shared with renderer_s3.S, one command per trapezoid.
struct DrawRows {
    int32_t left, right, leftStep, rightStep;
    uint16_t color;
};
static_assert(offsetof(DrawRows, color) == 16, "DrawRows ABI");

#if defined(__XTENSA__) && CONFIG_IDF_TARGET_ESP32S3
extern "C" void rush_draw_rows(uint16_t* row, int count, const DrawRows* cmd);
bool useRasterAsm = true;
#endif

inline void drawRows(uint16_t* row, int count, const DrawRows& cmd) {
#if defined(__XTENSA__) && CONFIG_IDF_TARGET_ESP32S3
    if (useRasterAsm) {
        rush_draw_rows(row, count, &cmd);
        return;
    }
#endif
    int left = cmd.left, right = cmd.right;
    for (; count > 0; --count) {
        const int x0 = left < 0 ? 0 : left >> 16;
        const int x1 = right > width * fixedOne ? width : right >> 16;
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
    return (b.x - a.x) * fixedOne / (b.y - a.y);
}

inline int sample(Vertex v, int dx, int y) {
    // Sample at y + 0.5, with a bias so an arithmetic shift gives ceil(x - 0.5).
    return v.x * fixedOne + (y - v.y) * dx + dx / 2 + fixedOne / 2 - 1;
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
    drawRows(fb + y * width, 1, {x0 * fixedOne, x1 * fixedOne, 0, 0, color});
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
    useRasterAsm = false;
    const uint32_t expected = testFrame(fb);
    useRasterAsm = true;
    useRasterAsm = testFrame(fb) == expected;
    return useRasterAsm;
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

Projection view;

// Clip in camera space. Clamping a single vertex to a positive Z instead
// would stretch the nearest guardrails, roof and tyre faces across the screen.
void clipFace(V a,V b,V c,V d,Color color) {
    const V q[4]={a,b,c,d};
    P pts[6];
    int n=0;
    V prev=d;
    for (V p:q) {
        if ((prev.z<nearPlane)!=(p.z<nearPlane)) {
            float t=(nearPlane-prev.z)/(p.z-prev.z);
            V hit=prev+(p-prev)*t;
            hit.z=nearPlane;
            pts[n++]=view.screen(hit);
        }
        if (p.z>=nearPlane) pts[n++]=view.screen(p);
        prev=p;
    }
    for (int i=2;i<n;++i) tri(pts[0],pts[i-1],pts[i],color);
}

// Transform centreline points into a contiguous batch of camera-space rows.
namespace {
#if defined(__XTENSA__) && CONFIG_IDF_TARGET_ESP32S3
static_assert(sizeof(TrackPoint) == 24 && offsetof(TrackPoint, dx) == 12 &&
              offsetof(TrackPoint, dz) == 16, "TrackPoint ABI");
static_assert(sizeof(ViewRow) == 20 && offsetof(ViewRow, rightX) == 12 &&
              offsetof(ViewRow, rightZ) == 16, "ViewRow ABI");
static_assert(sizeof(ViewPose) == 20 && offsetof(ViewPose, dx) == 12 &&
              offsetof(ViewPose, dz) == 16, "ViewPose ABI");
extern "C" void rush_transform_rows(ViewRow*, const TrackPoint*, int, const ViewPose*, const float*);
bool useTransformAsm = true;
#endif

ViewRow reference(const TrackPoint& p, const ViewPose& pose) {
    const float x = p.x - pose.x, z = p.z - pose.z;
    return {x * pose.dz - z * pose.dx, pose.y - p.y, x * pose.dx + z * pose.dz,
            halfRoad * (p.dz * pose.dz + p.dx * pose.dx),
            halfRoad * (p.dz * pose.dx - p.dx * pose.dz)};
}

bool closeRow(const ViewRow& a, const ViewRow& b) {
    constexpr float tol = 0.00005f;
    return fabsf(a.x - b.x) <= tol && fabsf(a.y - b.y) <= tol && fabsf(a.z - b.z) <= tol &&
           fabsf(a.rightX - b.rightX) <= tol && fabsf(a.rightZ - b.rightZ) <= tol;
}
} // namespace

void transformRows(ViewRow* out, const TrackPoint* points, int n, const ViewPose& pose) {
    if (n <= 0) return;
#if defined(__XTENSA__) && CONFIG_IDF_TARGET_ESP32S3
    if (useTransformAsm) {
        rush_transform_rows(out, points, n, &pose, &halfRoad);
        return;
    }
#endif
    for (int i = 0; i < n; ++i) out[i] = reference(points[i], pose);
}

bool transformSelfTest() {
    constexpr TrackPoint points[] = {
        {5, 2, 12, 0, 1, 3},
        {21.5f, -1, 31, -0.8f, 0.6f, 9},
        {-44, 8.5f, -25, 1, 0, -4},
        {1, 5, 3, 0.6f, -0.8f, 0},
    };
    constexpr ViewPose pose{1, 5, 3, 0.6f, 0.8f};
    ViewRow actual[4]{};
#if defined(__XTENSA__) && CONFIG_IDF_TARGET_ESP32S3
    useTransformAsm = true;
#endif
    transformRows(actual, points, 4, pose);
    bool ok = closeRow(actual[0], {-2.2f, 3, 9.6f, 0.8f * halfRoad, 0.6f * halfRoad});
    for (int i = 0; i < 4; ++i) ok &= closeRow(actual[i], reference(points[i], pose));
#if defined(__XTENSA__) && CONFIG_IDF_TARGET_ESP32S3
    useTransformAsm = ok;
#endif
    return ok;
}
} // namespace rush
