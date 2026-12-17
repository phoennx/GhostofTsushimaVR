#pragma once
#include "avatar_rig.h"
#include <array>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <vector>

namespace contact_stereo {
inline bool frozenView(bool alternateTickFrozen, int nativePhase) {
    return alternateTickFrozen || nativePhase == 1;
}

struct Tick {
    avatar_rig::Owner actor{};
    uint64_t simulation = 0;
    uint32_t world = 0;
    bool sameWorld(const Tick &other) const {
        return actor.matches(other.actor) && world == other.world;
    }
};

enum class Replay { Unavailable, DifferentPose, Identical, Applied };

// A fresh animation job for the other eye can rebuild the uncorrected wrist.
// Reuse its first eye's target offset before running normal arm IK.
class GripTarget {
    Tick tick{};
    std::array<float,12> basis{};
    std::array<float,3> shift{};
    float seatCm=0.f;
    std::mutex guard;
public:
    bool apply(Tick stamp,const float* node,float* goal,float *seat=nullptr){
        const std::lock_guard<std::mutex> lock(guard);
        if(!stamp.sameWorld(tick)||stamp.simulation!=tick.simulation||!node||!goal)return false;
        for(unsigned k=0;k<basis.size();++k)if(basis[k]!=node[k])return false;
        for(unsigned k=0;k<3;++k)goal[k]+=shift[k];
        if(seat)*seat=seatCm;
        return true;
    }
    void remember(Tick stamp,const float* node,const float* before,const float* after,float seat=0.f){
        const std::lock_guard<std::mutex> lock(guard);
        if(!stamp.actor.valid()||!node||!before||!after){tick={};return;}
        if(stamp.sameWorld(tick)&&stamp.simulation<tick.simulation)return;
        tick=stamp;std::memcpy(basis.data(),node,sizeof(basis));
        for(unsigned k=0;k<3;++k)shift[k]=after[k]-before[k];
        // The station planner can reverse its guide to point toward the
        // pommel. Preserve that signed offset without projecting it again.
        seatCm=seat;
    }
};

// The two eyes can render different head and camera transforms. Only replay the
// model-space joints changed by collision during their shared simulation tick.
class Pair {
    using Matrix = std::array<float,16>;
    struct Joint { int id; Matrix before, after; };
    Tick tick{};
    Matrix transform{};
    std::vector<Joint> joints, next;
    std::mutex guard;

    static bool equals(const float *a, const float *b) {
        if(std::memcmp(a,b,sizeof(Matrix))==0)return true;
        // A sign bit on zero can differ after an axis reflection. The same
        // transform must replay in both eyes. Keep all nonzero differences exact.
        for(size_t i=0;i<16;++i)if(a[i]!=b[i])return false;
        return true;
    }
    // Rebuilding the same IK palette for the frozen view can move a wrist
    // fractionally. Re-solving that eye from the raw grip can choose a wholly
    // different deflection. Permit 0.2 mm of model-space translation only on
    // corrected joints. Keep root, basis, scale and homogeneous terms exact.
public:
    static bool matchesJoint(const float *a, const float *b) {
        if (equals(a,b)) return true;
        for (size_t i=0;i<12;++i) if (a[i]!=b[i]) return false;
        if (a[15]!=b[15]) return false;
        constexpr float radiusCm=.02f;
        const float x=a[12]-b[12], y=a[13]-b[13], z=a[14]-b[14];
        return x*x+y*y+z*z<=radiusCm*radiusCm;
    }
    void clear() {
        const std::lock_guard<std::mutex> lock(guard);
        tick = {};
        joints.clear();
    }

    void remember(Tick stamp, const float *node, const float *before, const float *after,
                  bool moved, bool copied) {
        const std::lock_guard<std::mutex> lock(guard);
        if (!stamp.actor.valid() || !node || !before || !after) {
            tick = {};
            joints.clear();
            return;
        }
        if (stamp.sameWorld(tick) && stamp.simulation < tick.simulation) return;
        const bool carry = stamp.sameWorld(tick) && stamp.simulation - tick.simulation <= 1 &&
                           (copied || stamp.simulation == tick.simulation);
        next.clear();
        if (moved || (carry && !joints.empty())) {
            size_t previous = 0;
            for (int id = 0; id < stamp.actor.joints; ++id) {
                const auto *a = before + size_t(id)*16, *b = after + size_t(id)*16;
                const Joint *old = nullptr;
                if (carry && previous < joints.size() && joints[previous].id == id) old = &joints[previous++];
                if (old && equals(a,old->after.data())) a = old->before.data();
                if (equals(a,b)) continue;
                next.emplace_back();
                auto &entry = next.back();
                entry.id = id;
                std::memcpy(entry.before.data(),a,sizeof(Matrix));
                std::memcpy(entry.after.data(),b,sizeof(Matrix));
            }
        }
        joints.swap(next);
        tick = stamp;
        std::memcpy(transform.data(),node,sizeof(Matrix));
    }

    Replay show(Tick stamp, const float *node, float *palette) {
        const std::lock_guard<std::mutex> lock(guard);
        if (!stamp.sameWorld(tick) || stamp.simulation != tick.simulation || !node || !palette)
            return Replay::Unavailable;
        if (!equals(node,transform.data())) return Replay::DifferentPose;
        bool changed = false;
        for (const auto &joint : joints) {
            const auto *dest = palette + size_t(joint.id)*16;
            if (equals(dest,joint.after.data())) continue;
            if (!matchesJoint(dest,joint.before.data()) && !matchesJoint(dest,joint.after.data()))
                return Replay::DifferentPose;
            changed = true;
        }
        if (!changed) return Replay::Identical;
        for (const auto &joint : joints)
            std::memcpy(palette + size_t(joint.id)*16,joint.after.data(),sizeof(Matrix));
        return Replay::Applied;
    }
};
}
