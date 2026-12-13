#pragma once
#include <cmath>
#include <cstdint>

namespace aer_pair_reprojection {
// Both synchronized producers supply a real image for each eye. AER and
// same-frame native differ in how they render it, not in how we filter it.
struct PairPolicy { bool synchronized = false, complete = false; };
template<class Eye>
inline PairPolicy policy(bool pairedMode, bool afw, bool frameGeneration, const Eye (&eye)[2],
                         uint32_t epoch, uint32_t nativeFlag, uint32_t flatOrTheatre) {
    if (!pairedMode || afw || frameGeneration) return {};
    const auto& a=eye[0]; const auto& b=eye[1];
    return {true, a.valid && b.valid && a.epoch==epoch && b.epoch==epoch &&
                  a.frame==b.frame && a.localOrigin==b.localOrigin &&
                  !((a.flags^b.flags)&nativeFlag) && !((a.flags|b.flags)&flatOrTheatre)};
}

struct Motion {
    double delta[3]{};
    double mm = 0, degrees = 0;
    bool available = false, repeat = false, warp = false;
};

template<class Pose> Motion measure(const Pose& source, const Pose& destination, bool repeat) {
    Motion m;
    m.available = true;
    m.repeat = repeat;
    double sum = 0;
    for (int i = 0; i < 3; ++i) {
        m.delta[i] = double(destination.p[i]) - source.p[i];
        sum += m.delta[i] * m.delta[i];
    }
    m.mm = 1000 * std::sqrt(sum);
    // atan2 remains accurate near the very small repeat threshold for float
    // OpenXR quaternions. q and -q describe the same view.
    double dot = 0;
    for (int i = 0; i < 4; ++i) dot += double(destination.q[i]) * source.q[i];
    const double sign = dot < 0 ? -1 : 1;
    double diff = 0, add = 0;
    for (int i = 0; i < 4; ++i) {
        const double a = source.q[i], b = sign * destination.q[i];
        diff += (a-b)*(a-b);
        add += (a+b)*(a+b);
    }
    m.degrees = 229.1831180523293 * std::atan2(std::sqrt(diff),std::sqrt(add));
    return m;
}

inline bool fullImage(const int32_t rect[4], unsigned width, unsigned height) {
    return (!rect[0] && !rect[1] && !rect[2] && !rect[3]) ||
           (!rect[0] && !rect[1] && unsigned(rect[2]) == width && unsigned(rect[3]) == height);
}

// Applies to synchronized pairs and independent AFW fallback alike. A cropped
// native image can be submitted directly with its OpenXR imageRect. Both late
// passes share one depth scratch allocation in the same command list. Resizing
// it between eyes would release resources referenced by the first recorded draw.
template<class Eye>
inline bool compatible(const int32_t rect[4], unsigned width, unsigned height,
                       const Eye (&eye)[2], const Motion (&motion)[2]) {
    return fullImage(rect,width,height) &&
        (!motion[0].available || !motion[1].available ||
         (eye[0].dW==eye[1].dW && eye[0].dH==eye[1].dH));
}

inline void select(Motion (&eye)[2], bool synchronized, bool matchingFullPair, double mm, double degrees) {
    if (!synchronized) return;
    bool use = false;
    if (matchingFullPair && eye[0].available && eye[1].available) {
        // Yaw also moves the eyes in opposite directions about the head. Use
        // the center's actual translation; each draw still uses its own pose.
        double sum = 0;
        for (int i = 0; i < 3; ++i) {
            const double center = .5 * (eye[0].delta[i] + eye[1].delta[i]);
            sum += center * center;
        }
        const bool repeated = eye[0].repeat && eye[1].repeat;
        const double turn = .5 * (eye[0].degrees + eye[1].degrees);
        use = 1000 * std::sqrt(sum) > (repeated ? .05 : mm) ||
              turn > (repeated ? .005 : degrees);
    }
    eye[0].warp = eye[1].warp = use;
}
}
