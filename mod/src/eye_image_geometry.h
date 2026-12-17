#pragma once
#include <cmath>
#include <cstdint>

namespace eye_image {
// Texture sizes, in pixels. Neither view depends on the other view's aspect.
struct Extent {
    std::uint32_t w=0,h=0;
    bool valid() const { return w>=64 && h>=64 && w<=16384 && h<=16384; }
    bool same(Extent b) const { return w==b.w && h==b.h; }
    bool canScaleTo(Extent out) const { return valid() && out.valid() && w<=out.w && h<=out.h; }
};
// The retail renderer aligns both dimensions of a native render target up
// to 8, even when the requested swapchain is an exact custom rectangle.
// Keep smaller DLSS/FSR guides in their true grid. Only trim the positive
// edges of a verified padded native grid. Never fit an unrelated resource.
inline Extent guideRegion(Extent input, Extent output, std::uint64_t computedOutput) {
    if (input.canScaleTo(output)) return input;
    if (!input.valid() || !output.valid() ||
        computedOutput!=((std::uint64_t(output.w)<<32)|output.h)) return {};
    const Extent aligned{(output.w+7u)&~7u,(output.h+7u)&~7u};
    return input.same(aligned) ? output : Extent{};
}
struct Scale {
    Extent input,output;
    bool same(Scale b) const { return input.same(b.input) && output.same(b.output); }
    // Dynamic render resolution can change every frame. Only a change to
    // the destination invalidates the correspondence of output pixels.
    bool newGrid(Scale b) const { return output.valid() && b.output.valid() && !output.same(b.output); }
};
// One VRS texel covers one tile. On a partial last tile use the midpoint
// of the covered part, not a point on (or beyond) the image boundary.
inline float tileCenter(unsigned i,unsigned tile,unsigned extent) {
    const unsigned begin=i*tile;
    const unsigned used=extent-begin < tile ? extent-begin : tile;
    return (float(begin)+0.5f*float(used))/float(extent);
}
inline bool usable(const float f[4]) {
    return f && f[0]>-1.5707963f && f[0]<f[1] && f[1]<1.5707963f &&
        f[3]>-1.5707963f && f[3]<f[2] && f[2]<1.5707963f;
}
inline bool sameFrustum(const float a[4],const float b[4]) {
    for (unsigned i=0;i<4;++i) if (!(std::fabs(a[i]-b[i])<0.0005f)) return false;
    return true;
}
} // namespace eye_image
