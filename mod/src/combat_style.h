#pragma once
#include <atomic>
#include <cstdint>

// Read once during loadConfig, before installing any combat hooks. Never swap
// policy while contact histories, pending damage or a parry are in flight.
namespace combat_style {
inline bool useClassic = false;
// This only covers a failed defensive motion following actual health loss.
inline bool failedDefenseProtection = true;
inline bool classic() { return useClassic; }

// The simulation writes this once per distinct sword sample. Defense hooks
// may run elsewhere. Only publish the decision, never share mutable traces.
// Clock is QPC ms for both producer and readers, independent of game speed.
inline std::atomic<std::uint64_t> oscillationAt{0};
inline bool oscillating(std::uint64_t sample) {
    const auto stamp=oscillationAt.load(std::memory_order_relaxed);
    return stamp && sample>=stamp && sample-stamp<=75;
}

// The storage stays sized for Realism. Limit submissions, including
// the deferred queue, to the same budgets as the public 0.4 builds.
inline int hitLimit(int full) { return classic() ? 4 : full; }
inline int requestLimit(int full) { return classic() ? 8 : full; }
inline unsigned retryLimit(unsigned full) { return classic() ? 8u : full; }

inline bool parseClassic(const wchar_t* value) {
    if (!value) return false;
    while (*value == L' ' || *value == L'\t') ++value;
    for (wchar_t c : L"classic") {
        if (!c) break;
        if (*value != c && *value != c - L'a' + L'A') return false;
        ++value;
    }
    while (*value == L' ' || *value == L'\t') ++value;
    return !*value || *value == L';' || *value == L'#';
}
}
