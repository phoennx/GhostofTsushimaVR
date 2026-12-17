#pragma once
#include <atomic>
#include <chrono>
#include "contact_service.h"
#include "activity_sample.h"

// Optional physical hand/weapon constraints. Both default off; acquisition and
// pose work remain inactive unless a requested feature has a supported adapter.
namespace contact_control {
// Shared by pose requests and native acquisition. GetTickCount64 can put two
// distinct 90/120Hz poses in the same ~16ms bucket; it is only a logging clock.
inline uint64_t nowNs(){
    const auto value=std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
    return value>0?uint64_t(value):0;
}
// The worker reports these peaks with the existing five-second summary.
struct PeakDuration {
    std::atomic<uint64_t> nanoseconds{0};

    uint64_t recordSince(uint64_t start) {
        const uint64_t end = nowNs();
        if (!start || end <= start) return 0;
        const uint64_t elapsed = end - start;
        auto peak = nanoseconds.load(std::memory_order_relaxed);
        while (peak < elapsed && !nanoseconds.compare_exchange_weak(peak, elapsed, std::memory_order_relaxed)) {}
        return elapsed;
    }

    unsigned long long takeMicroseconds() {
        return (nanoseconds.exchange(0, std::memory_order_relaxed) + 999) / 1000;
    }
};
struct PoseDuration:PeakDuration {
    activity_sample::Total total;
    void recordSince(uint64_t start){
        if(const auto ns=PeakDuration::recordSince(start))total.record(ns);
    }
};
static PoseDuration poseDuration;
static PeakDuration copyDuration, workerDuration;
static contact_service::Service service;
static std::atomic<bool> enabled{false},hands{false},weapons{false};
static std::atomic<uint64_t> requests{0},missing{0},solved{0},moved{0},refused{0};
static std::atomic<uint64_t> worldWeapon{0},worldHand{0},partialQueries{0},invalidHands{0},invalidBlade{0},rejectedRig{0};
// Last integration boundary, sampled by the worker (no logging in pose jobs).
static std::atomic<unsigned> stage{0};
}
