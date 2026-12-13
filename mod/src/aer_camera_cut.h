#pragma once

#include <cstdint>
#include "aer_jitter.h"

namespace aer_camera_cut {

// AFW advances the simulation every tick. A cut can start on either eye.
// Only its immediate opposite may need a fresh local fog/shadow pass.
// Do not replay the camera cut on the game camera or any other consumer.
struct AfwPrime {
    aer_jitter::ViewSample first{};
    bool observe(bool alternating,bool cut,const aer_jitter::ViewSample& sample) {
        auto expected=first;
        ++expected.frame;
        expected.eye=1-first.eye;
        const bool prime=alternating && !cut && expected.matches(sample);
        first=alternating && cut ? sample : aer_jitter::ViewSample{};
        return prime;
    }
};

// A cut has no valid previous-eye reprojection. Keep the current render's
// identity separately so each temporal pass can still save its fresh result.
struct CutBank {
    aer_jitter::ViewSample left{};
    bool keepLeft(const aer_jitter::ViewSample& current) const {
        auto right=left;
        ++right.frame;
        right.eye=1;
        return left.eye==0 && right.matches(current);
    }
    void record(const aer_jitter::ViewSample& stamp) {
        left=stamp.eye==0 ? stamp : aer_jitter::ViewSample{};
    }
};

// The simulated render and the following frozen render share one shot. The
// native renderer clears its camera cut at the end of the first render.
struct Pair {
    std::uintptr_t camera = 0;
    std::uint32_t leftFrame = 0, epoch = 0;
    int word = 0;

    int missing(bool alternate, bool frozen, int phase, std::uintptr_t current,
                std::uint32_t frame, std::uint32_t renderEpoch, int nativeWord) {
        if (alternate && current && phase == 0 && !frozen) {
            camera = current;
            leftFrame = frame;
            epoch = renderEpoch;
            word = nativeWord;
            return 0;
        }
        const bool matching = alternate && frozen && phase == 1 && current &&
            current == camera && frame == leftFrame + 1u && renderEpoch == epoch;
        const int carry = matching && !nativeWord ? word : 0;
        *this = {};
        return carry;
    }
};

}
