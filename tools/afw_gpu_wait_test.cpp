#include "../mod/src/afw_gpu_wait.h"
#include <cassert>
#include <cstdio>

int main() {
    using namespace afw_gpu_wait;

    // fenceLimit: disabled or overflow-guarded stays at completed.
    assert(fenceLimit(100, false) == 100);
    assert(fenceLimit(100, true) == 101);
    assert(fenceLimit(0, true) == 1);
    assert(fenceLimit(UINT64_MAX, true) == UINT64_MAX);
    assert(fenceLimit(UINT64_MAX - 1, true) == UINT64_MAX - 1);
    assert(fenceLimit(UINT64_MAX - 2, true) == UINT64_MAX - 1);

    // allowSlot: zero fence never admitted.
    assert(!allowSlot(0, 100, true, true));
    assert(!allowSlot(0, 0, true, true));

    // Completed fences always admitted regardless of mode.
    assert(allowSlot(100, 100, false, false));
    assert(allowSlot(99, 100, false, false));
    assert(allowSlot(100, 100, true, false));

    // One in-flight frame admitted ONLY when enabled AND spatial AFW.
    assert(allowSlot(101, 100, true, true));
    assert(!allowSlot(101, 100, false, true));
    assert(!allowSlot(101, 100, true, false));
    assert(!allowSlot(101, 100, false, false));

    // Never stack 2+ in-flight game frames.
    assert(!allowSlot(102, 100, true, true));
    assert(!allowSlot(200, 100, true, true));

    // Device-removed sentinel (UINT64_MAX) never admits future fences.
    assert(!allowSlot(UINT64_MAX, UINT64_MAX - 1, true, true));

    // requiredFence: returns fence only for admitted in-flight frame.
    assert(requiredFence(100, 0, true) == 0);
    assert(requiredFence(100, 100, true) == 0);
    assert(requiredFence(100, 99, true) == 0);
    assert(requiredFence(100, 101, false) == 0);
    assert(requiredFence(100, 101, true) == 101);
    assert(requiredFence(100, 102, true) == 0);
    assert(requiredFence(UINT64_MAX, UINT64_MAX, true) == 0);

    // merge keeps highest required fence.
    assert(merge(0, 101) == 101);
    assert(merge(101, 0) == 101);
    assert(merge(101, 102) == 102);
    assert(merge(102, 101) == 102);

    // shouldQueueWait skips redundant GPU wait if game already finished or device removed.
    assert(shouldQueueWait(101, 100));
    assert(!shouldQueueWait(101, 101));
    assert(!shouldQueueWait(101, 102));
    assert(!shouldQueueWait(0, 100));
    assert(!shouldQueueWait(101, UINT64_MAX));

    std::printf("PASS afw_gpu_wait_test\n");
    return 0;
}
