#pragma once
#include <cmath>
// A native texture keeps its camera even after its display record describes a
// reconstructed view. Pose and projection must come from the same record.
namespace afw_source_view {
template <class Camera, class Record>
inline void set(Camera &camera, const Record &record, bool imageOwn) {
    camera.pose = imageOwn ? record.imgPose : record.pose;
    const auto *fov = imageOwn ? record.imgFov : record.fov;
    for (int i = 0; i < 4; ++i) camera.fov[i] = fov[i];
}
inline bool validOffset(float x, float y) {
    return std::fabs(x)<=0.75f && std::fabs(y)<=0.75f;
}
// The hero coverage bit belongs to the raw depth pixel. The game's row-vector
// projection adds P20/P23 and P21/P23 to NDC. Reinstate that shift only on
// twin A, after building a fresh asymmetric projection. Never shift twin B.
inline bool maskProjection(float *p, const float (&ndc)[2], unsigned width, unsigned height) {
    if (!width || !height || !(std::fabs(std::fabs(p[11])-1.f)<1e-3f) ||
        !validOffset(ndc[0]*width*.5f,-ndc[1]*height*.5f)) return false;
    p[8]+=ndc[0]*p[11];
    p[9]+=ndc[1]*p[11];
    return true;
}
// Source pixels are sampled through the stable color camera. Depth,
// visibility, motion and ownership bits share the raster grid instead.
template<class Record> inline bool phase(const Record &r, float (&uv)[2]) {
    uv[0]=uv[1]=0.0f;
    if (!r.guideJitterValid || !r.dW || !r.dH || r.dFrame!=r.imgFrame ||
        !validOffset(r.guideJitter[0],r.guideJitter[1])) return false;
    uv[0]=r.guideJitter[0]/float(r.dW);
    uv[1]=r.guideJitter[1]/float(r.dH);
    return true;
}
// A copied eye retains the game grid. If both native images share the
// complete render union, sample the missing eye on that exact grid too.
// This avoids alternating two different reconstruction filters in the same
// eye at each display tick. Never adopt a stale, narrow or invalid frustum.
inline bool matchedGrid(const float *a, const float *b, const float *left, const float *right) {
    for (int i=0; i<4; ++i) {
        const float sign=(i==0 || i==3) ? -1.0f : 1.0f;
        const float u=sign*a[i], l=sign*left[i], r=sign*right[i];
        if (!(a[i]==b[i] && u<1.5707f && l>0 && r>0 && u>=l && u>=r)) return false;
    }
    return true;
}
template<class Record> inline void restoreNative(Record& r) {
    set(r,r,true);r.frame=r.imgFrame;r.flags=r.imgFlags;
}
}
