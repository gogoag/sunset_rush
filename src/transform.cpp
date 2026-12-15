#include "transform.h"
#include <stddef.h>
#include <math.h>

#ifdef __XTENSA__
#include "sdkconfig.h"
#endif

namespace rush {
namespace {
#if defined(__XTENSA__) && CONFIG_IDF_TARGET_ESP32S3
static_assert(sizeof(TrackPoint) == 24 && offsetof(TrackPoint, dx) == 12 &&
              offsetof(TrackPoint, dz) == 16, "TrackPoint ABI");
static_assert(sizeof(ViewRow) == 20 && offsetof(ViewRow, rightX) == 12 &&
              offsetof(ViewRow, rightZ) == 16, "ViewRow ABI");
static_assert(sizeof(ViewPose) == 20 && offsetof(ViewPose, dx) == 12 &&
              offsetof(ViewPose, dz) == 16, "ViewPose ABI");
extern "C" void rush_transform_rows(ViewRow*, const TrackPoint*, int, const ViewPose*, const float*);
bool useAsm = true;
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
    if (useAsm) {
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
    useAsm = true;
#endif
    transformRows(actual, points, 4, pose);
    bool ok = closeRow(actual[0], {-2.2f, 3, 9.6f, 0.8f * halfRoad, 0.6f * halfRoad});
    for (int i = 0; i < 4; ++i) ok &= closeRow(actual[i], reference(points[i], pose));
#if defined(__XTENSA__) && CONFIG_IDF_TARGET_ESP32S3
    useAsm = ok;
#endif
    return ok;
}
} // namespace rush
