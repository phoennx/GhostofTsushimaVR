#pragma once
#include <cstdint>

// AFW-only timing policy, adapted from phoennx's GoTVR PR #3. Never advance the
// cadence by waiting for the next render a frame before it would normally arrive.
namespace afw_late_pick {
struct Context {
    uint32_t generation, epoch, origin;
    bool fixedEye;
    bool same(const Context& b) const {
        return generation==b.generation && epoch==b.epoch && origin==b.origin && fixedEye==b.fixedEye;
    }
};
struct History {
    Context context{};
    uint32_t ticket=0,age=0;
    uint64_t pickedUs=0;
    void note(Context c,uint32_t t,uint32_t frame,uint64_t now) {
        context=c;ticket=t;age=frame-t;pickedUs=now;
    }
    uint32_t due(Context c,uint32_t frame,uint64_t now) const {
        if (!ticket || !age || age>4 || !context.same(c) || now-pickedUs>=50000) return 0;
        const uint32_t next=ticket+1,delta=frame-next;
        return delta>=age && delta<0x80000000u ? next : 0;
    }
};
// 3 ms at 90 Hz, 2.25 ms at 120 Hz. Also back off if the runtime has
// already consumed most of the slack. A short wait is not a GPU deadline.
inline uint32_t budget(uint32_t configured,int64_t periodNs,uint64_t waitUs) {
    if (!configured || periodNs<2000000 || periodNs>100000000) return 0;
    uint32_t us=uint32_t((periodNs*27+50000)/100000);
    if (us>configured) us=configured;
    if (us>waitUs/2) us=uint32_t(waitUs/2);
    return us>=250 ? us : 0;
}
struct Scan {
    bool ready=false;
    uint64_t pending=0;
    void consider(Context expected,Context candidate,uint32_t due,uint32_t ticket,
                  uint64_t fence,uint64_t completed,bool eligible) {
        if (!eligible || !expected.same(candidate) || !ticket || !fence || !due ||
            ticket-due>=0x80000000u || completed==UINT64_MAX) return;
        if (fence<=completed) ready=true;
        else if (!pending || fence<pending) pending=fence;
    }
};
}
