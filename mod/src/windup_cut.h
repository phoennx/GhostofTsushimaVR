#pragma once
#include <cstdint>
#include <cmath>

// An opening belongs to a specific incoming action, not a timer on Jin.
// The hit window is sampled at physical contact, before either combat
// style can defer a stroke to arbitrate defense.
namespace windup_cut {
using Tick = std::uint64_t;
struct Stamp {
    const void *actor = nullptr;
    Tick scene=0, occurrence=0, start=0, touch=0;
    std::uint32_t generation=0, reach=0;
    bool striking=false;
    bool matches(const void *who, Tick epoch, std::uint32_t gen, Tick when) const {
        return actor && actor==who && generation && generation==gen && scene==epoch &&
               occurrence && start && touch==when && when>=start && reach;
    }
    // Natural reaction is possible at the start, fading linearly to none
    // halfway to impact. Starting the actual strike also ends interruption.
    float chance() const {
        if(striking || !reach || touch<start || touch-start>=reach)return 0.f;
        const auto elapsed=touch-start;
        return 2*elapsed>=reach ? 0.f : float(reach-2*elapsed)/float(reach);
    }
    bool allowReaction() const {
        // One reproducible roll per action. Re-querying, another eye or a
        // later delivery of the same touch must not generate extra rolls.
        Tick x=(start ^ (scene<<32)) + (occurrence+generation)*0x9e3779b97f4a7c15ULL;
        x=(x^(x>>30))*0xbf58476d1ce4e5b9ULL;
        x=(x^(x>>27))*0x94d049bb133111ebULL;
        return float((x^(x>>31))>>40)*(1.f/16777216.f)<chance();
    }
};

// Read and written only on the native delivery thread, including assist.
// Reserving a stroke or hearing a guard sound never spends the opening.
struct Receipt {
    const void *actor=nullptr;
    Tick scene=0, occurrence=0;
    std::uint32_t generation=0;
    bool spent(const Stamp &s)const {
        return s.actor && s.occurrence && actor==s.actor && scene==s.scene &&
            generation==s.generation && occurrence>=s.occurrence;
    }
    bool landed(const Stamp &s,float before,float after) {
        if(!s.actor || !s.occurrence || spent(s) || !std::isfinite(before) || !std::isfinite(after) ||
           !(before>0.f && after<before))return false;
        actor=s.actor;scene=s.scene;generation=s.generation;occurrence=s.occurrence;
        return true;
    }
};
struct Delivery {
    static inline thread_local Stamp current{};
    Stamp saved;
    explicit Delivery(const Stamp &s):saved(current){current=s;}
    ~Delivery(){current=saved;}
    Delivery(const Delivery&)=delete;
};
}
