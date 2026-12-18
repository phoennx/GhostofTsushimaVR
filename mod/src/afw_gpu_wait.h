#pragma once
#include <cstdint>

// Bounded cross-process GPU synchronization policy for AFW spatial frames.
// The game DLL always queues q->Signal(fence, v) on its D3D12 command queue
// BEFORE publishing S->slot[e][b] with sl.fence = v. Admitting at most one
// in-flight AFW spatial frame (sl.fence == completed + 1) and synchronizing it
// via queue->Wait(gameFence, waitFence) before ExecuteCommandLists removes
// host CPU stalls and the GPU idle bubble between game render and Resolve 3,
// while bounding GPU queue depth to a single frame and leaving flat, theatre,
// and native stereo paths strictly on completed fences.
namespace afw_gpu_wait {

inline uint64_t fenceLimit(uint64_t completed, bool enabled) {
    if (!enabled || completed >= UINT64_MAX - 1u) return completed;
    return completed + 1u;
}

inline bool allowSlot(uint64_t slotFence, uint64_t completed, bool enabled, bool spatialAfw) {
    if (!slotFence) return false;
    if (slotFence <= completed) return true;
    return enabled && spatialAfw && completed < UINT64_MAX - 1u && slotFence <= completed + 1u;
}

inline uint64_t requiredFence(uint64_t completed, uint64_t slotFence, bool enabled) {
    if (!enabled || !slotFence || completed >= UINT64_MAX - 1u) return 0u;
    if (slotFence > completed && slotFence <= completed + 1u) return slotFence;
    return 0u;
}

inline uint64_t merge(uint64_t current, uint64_t candidate) {
    return candidate > current ? candidate : current;
}

inline bool shouldQueueWait(uint64_t waitFence, uint64_t nowCompleted) {
    return waitFence != 0u && nowCompleted != UINT64_MAX && waitFence > nowCompleted;
}

struct Stats {
    uint64_t admitted = 0;
    uint64_t gpuWaits = 0;
    uint64_t alreadyDone = 0;
};

} // namespace afw_gpu_wait
