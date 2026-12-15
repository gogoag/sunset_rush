#pragma once
#include "race.h"

namespace rush {
struct ViewRow {
    float x, y, z, rightX, rightZ;
};
struct ViewPose {
    float x, y, z, dx, dz;
};

// One contiguous batch. Split a track wrap into two calls.
void transformRows(ViewRow* out, const TrackPoint* points, int n, const ViewPose& pose);
bool transformSelfTest();
} // namespace rush
