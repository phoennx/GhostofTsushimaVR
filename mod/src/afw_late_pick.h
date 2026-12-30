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
    uint64_t pickedUs=0,fence=0;
    void note(Context c,uint32_t t,uint32_t frame,uint64_t now,uint64_t sourceFence=0) {
        context=c;ticket=t;age=frame-t;pickedUs=now;fence=sourceFence;
    }
    // A completed flat/theatre image supersedes this world even when it
    // has no pose ticket. Flat images have no captured LOCAL origin either.
    // Older menu slots in the triple buffer must never cancel a later wait.
    bool leftWorld(Context c,uint64_t f,uint64_t completed,bool flat,bool theatre) const {
        return (flat || theatre) && fence && f>fence && f<=completed && completed!=UINT64_MAX &&
               c.generation==context.generation && c.epoch==context.epoch && c.fixedEye==context.fixedEye &&
               (flat || c.origin==context.origin);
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
// Schedule one early alarm based only on Windows timer latency. A fence may
// still arrive all the way to the original deadline. On a precise timer the
// wait remains entirely event driven. Otherwise, yield and sample briefly
// after the alarm, bounded by both 450 us and 1/4 of the remaining budget.
struct TimerWake {
    Context context{};
    int64_t period=0;
    uint32_t meanUs=0;
    uint32_t reserve(Context c,int64_t ns,uint64_t remainingUs) {
        if (!context.same(c) || ns!=period) {context=c;period=ns;meanUs=0;}
        if (remainingUs<1200 || c.fixedEye || meanUs<=40) return 0;
        const uint32_t us=meanUs>=225 ? 450 : 2*meanUs;
        return us>remainingUs/4 ? uint32_t(remainingUs/4) : us;
    }
    void note(uint64_t target,uint64_t woke) {
        // Ignore early returns and scheduler stalls. Learn the overrun
        // relative to the actual alarm, not to the unadjusted deadline.
        if (woke<target || woke-target>1000) return;
        const uint32_t late=uint32_t(woke-target);
        meanUs=(7*meanUs+(late>500 ? 500 : late)+4)/8;
    }
};
// With no published fence, re-scan at most 250 us after each alarm. Reserve
// time once at the end of the entire wait, never once per polling step.
inline uint32_t alarmDelay(uint32_t remainingUs,uint32_t reserve,bool pending) {
    if (remainingUs<=reserve) return 0;
    const uint32_t step=remainingUs-reserve;
    return !pending && step>250 ? 250 : step;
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
