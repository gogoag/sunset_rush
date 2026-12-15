#include "view.h"
namespace rush {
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
} // namespace rush
