#pragma once
#include "afw_frame.h"
#include "afw_late_pick.h"
#include "afw_ticket_pair.h"

namespace afw_pacing {
using afw_late_pick::Context;

// The last frame's integer ticket age can oscillate by one. Waiting for
// an image predicted for the NEXT refresh adds a deadline-sized hitch
// even if the eye is not yet rendered. Skip only the optional wait. An
// image already complete still wins the normal newest-source selection.
inline bool futureWait(const afw_ticket_pair::History& history,Context context,
                       uint32_t due,uint32_t current,int64_t display,int64_t period){
    const uint32_t age=current-due;
    if(!due || !current || context.fixedEye || !age || age>4 ||
       period<2000000 || period>100000000 || display<=0)return false;
    const auto& slot=history.pairs[due&127];
    const auto& stamp=slot.current.time;
    if(slot.current.ticket!=due || slot.current.origin!=context.origin ||
       slot.early.ticket==due || stamp.generation!=context.generation ||
       stamp.epoch!=context.epoch || stamp.display<=0 || stamp.display>=display ||
       stamp.target<=display)return false;
    const double elapsed=double(display-stamp.display);
    const double advance=double(stamp.target-display);
    // Reject discontinuities after a stall or cadence change. Leave a
    // margin on the midpoint for ordinary timestamp jitter.
    return std::abs(elapsed-double(age)*period)<=.25*period &&
           advance>.60*period && advance<1.25*period;
}

// Correct the prediction for future game ticks only. Never change an already
// rendered image's pose or the runtime display time of an existing frame.
struct Lead {
    Context context{};
    uint32_t lastTicket{},lastAge{};
    double ageChanges{};
    uint64_t measured{},same{},unmatched{},discontinuous{};
    double absErrorNs{};
    bool update(Context c,uint32_t ticket,uint32_t current,const afw_ticket_pair::Time* stamp,
                int64_t display,int64_t period,double limit,double& lead,double& error) {
        if(!ticket || !stamp || stamp->generation!=c.generation || stamp->epoch!=c.epoch) {
            ++unmatched;return false;
        }
        const bool continuous=context.same(c) && lastTicket;
        if(continuous && ticket==lastTicket){++same;return false;}
        if(continuous && uint32_t(ticket-lastTicket)>=0x80000000u){++discontinuous;return false;}
        const uint32_t age=current-ticket;
        const double elapsed=double(display)-double(stamp->display);
        // After an xrEndFrame stall the next reported time can advance by
        // several refreshes while poseFrame advances by one. Don't teach the
        // predictor that a missed slot belongs to every future game render.
        if(period<2000000 || period>100000000 || age>8 || stamp->target<stamp->display ||
           display<stamp->display || std::abs(elapsed-double(age)*period)>.75*period) {
            ++discontinuous;return false;
        }
        error=double(display)-double(stamp->target);
        ++measured;absErrorNs+=std::abs(error);
        // Filter the measured pipeline duration directly. Integrating the
        // error of a prediction issued several ticks earlier feeds back an
        // outdated correction and can oscillate between adjacent ages.
        // Follow sustained changes promptly. If the queue keeps switching
        // between adjacent ages, smooth those changes rather than imposing
        // them on the tracking clock. The change rate is a 16-sample EMA.
        if(!continuous || uint32_t(ticket-lastTicket)>8)ageChanges=0;
        else ageChanges+=(double(age!=lastAge)-ageChanges)/16.;
        context=c;lastTicket=ticket;lastAge=age;
        const double noisy=std::fmax(0.,std::fmin(1.,(ageChanges-.1)*10.));
        const double gain=.20-.18*noisy;
        const double desired=std::fmin(elapsed,limit);
        const double step=.125*double(period);
        lead+=std::fmax(-step,std::fmin(step,(desired-lead)*gain));
        lead=std::fmax(0.,std::fmin(limit,lead));
        return true;
    }
    void resetWindow(){measured=same=unmatched=discontinuous=0;absErrorNs=0;}
};

// The R3 shader samples one position in each 16x16 output block. CNT[22]
// is also counted in class 4: these pixels use the held eye's color even
// though a matching fresh hand was found. The remainder really was unseen.
struct HandSamples {
    uint64_t freshColor,matchedOwn,unseen,sampled;
    HandSamples(uint64_t fresh,uint64_t held,uint64_t matched,uint64_t total)
        :freshColor(fresh),matchedOwn(matched<held?matched:held),unseen(held-matchedOwn),sampled(total){}
    uint64_t supported() const {return freshColor+matchedOwn;}
    double percent(uint64_t n)const{return sampled?100.*n/sampled:0.;}
};

// Aggregated wall times for successful AFW projections. A string of 8–25 ms
// runtime submissions can cost more fresh frames than the >=45 ms outliers.
// Fence state is observed only at return. It cannot date GPU completion.
struct SubmitWindow {
    uint64_t samples{},beginUs{},endUs{},peakBeginUs{},slow{},over{},slowUs{},slowCached{};
    uint64_t shortHitches{},shortUs{},observed{},ready{},advanced{},tinyWait{},turbo{};
    static bool late(uint64_t us,int64_t periodNs) {
        return periodNs>=2000000 && periodNs<=100000000 && us>=(uint64_t(periodNs)+1999)/2000;
    }
    void note(int64_t periodNs,uint64_t wait,uint64_t begin,uint64_t end,bool cached,bool early,
              uint64_t completed,uint64_t required,bool hasNewGameImage) {
        if(periodNs<2000000 || periodNs>100000000)return;
        ++samples;beginUs+=begin;endUs+=end;
        if(begin>peakBeginUs)peakBeginUs=begin;
        if(early)++turbo;
        if(!late(end,periodNs))return;
        ++slow;slowUs+=end;
        if(end>=(uint64_t(periodNs)+999)/1000)++over;
        if(cached)++slowCached;
        if(end<45000){++shortHitches;shortUs+=end;}
        if(!early && wait<(uint64_t(periodNs)+7999)/8000)++tinyWait;
        if(required && completed!=UINT64_MAX){++observed;if(completed>=required)++ready;}
        if(hasNewGameImage)++advanced;
    }
};

// A re-render from unchanged A pixels is a repeat even if a changed B, pose
// or other input legitimately invalidated the reconstruction cache.
struct Delivery {
    Context context{};
    uint64_t fence{},cut{};
    uint32_t frame{};
    bool cutKnown{};
    uint64_t fresh{},repeats{},rebuilt{},renderGaps{};
    void interrupt(){fence=0;}
    void note(Context c,uint64_t source,uint32_t tag,uint32_t flags,uint64_t serial,bool cached) {
        if(!source){interrupt();return;}
        const uint32_t render=afw_frame::actual(tag,flags);
        const bool known=(flags&GV_SLOT_CUT_VALID)!=0;
        const bool continuous=fence && context.same(c);
        if(continuous && fence==source) {
            ++repeats;
            if(!cached)++rebuilt;
        } else {
            ++fresh;
            const uint32_t delta=render-frame;
            if(continuous && known && cutKnown && cut==serial && delta>1 && delta<1000)
                renderGaps+=delta-1;
        }
        context=c;fence=source;frame=render;cut=serial;cutKnown=known;
    }
    void resetWindow(){fresh=repeats=rebuilt=renderGaps=0;}
};
}
