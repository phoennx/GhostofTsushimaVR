#pragma once
#include "repeated_arc.h"

// Recognition of a stroke is not permission to apply it. The gesture detector
// can restart on each reversal (including several times within one sweep).
// Use the LOCAL controller trace for geometry and distinct passes for cadence.
// No enemy, contact, framerate, stick, collision or world-transform inputs.
namespace strike_motion {
struct SwordRhythm {
    struct Pose : RepeatedArc::Pose { atk::V3 room{}; };
    using Time=RepeatedArc::Time;
    using Tick=std::uint64_t;
    static constexpr Time ms=RepeatedArc::ms;
    static constexpr int capacity=12;
    struct Leg { Pose a{}, b{}; float span=0,hand=0; };
    struct Starts {
        Tick times[capacity]{},lastId=0;
        int count=0;
        void push(Tick now,Tick id) {
            if(!id || lastId==id)return;
            if(count && (now<times[0] || now-times[0]>310))count=0;
            if(count && now-times[0]<24)return; // duplicate recognitions, not another stroke
            if(count<capacity)++count;
            for(int i=count-1;i>0;--i)times[i]=times[i-1];
            times[0]=now;lastId=id;
        }
        int recent(Tick now,Tick span)const {
            int n=0;
            while(n<count && now>=times[n] && now-times[n]<=span)++n;
            return n;
        }
        bool sustained(Tick now)const {
            // Cadence is supporting evidence only. A fast one-two and a
            // slow wind-up followed by a cut and return are never enough.
            return count>=8 && now>=times[0] && now-times[0]<=260 &&
                   now-times[7]<=1360 && times[0]-times[7]>=370;
        }
    } starts{};
    Leg legs[capacity]{};
    Pose base{},peak{},moving{},prev{};
    int count=0;
    Tick tick=0,lastRefused=0;
    void refuse(Tick id){if(id)lastRefused=id;}
    bool rejected(Tick id)const{return id && id==lastRefused;}
    unsigned reason=0; // 1 compact, 2 repeated returning arcs, 3 sustained
    bool stopped=false;
    static float span(const Pose& a,const Pose& b) {
        return RepeatedArc::len(RepeatedArc::diff(a,b));
    }
    static float hand(const Pose& a,const Pose& b) {
        return atk::len(atk::sub(a.hand,b.hand));
    }
    void begin(const Pose& p,Tick now) {
        count=0;starts={};base=peak=moving=prev=p;reason=0;tick=now;stopped=false;
    }
    void finish(const Pose& p) {
        const auto leg=RepeatedArc::diff(peak,base);
        // A duck or a head shake with a stationary hand can retrace a
        // large head-relative chord. Require actual controller movement
        // or wrist rotation over that same interval in the room as well.
        const auto room=atk::sub(peak.room,base.room);
        const float actual=atk::dot(leg.axis,leg.axis)+atk::dot(room,room);
        if(peak.at<=base.at || peak.at-base.at>260*ms || actual<3.f*3.f) {
            count=0;
        } else {
            if(count<capacity)++count;
            for(int i=count-1;i>0;--i)legs[i]=legs[i-1];
            legs[0]={base,peak,RepeatedArc::len(leg),hand(base,peak)};
        }
        base=peak;peak=p;
    }
    // Oscillation survives a curving wrist path, changing plane, minor
    // changes of pace and moving the entire pattern across an opponent.
    // An ordinary direction change or single bad pose cannot qualify.
    unsigned repeated(Tick now,Time sample)const {
        int n=0,returns=0,compact=0,largeDrive=0;
        float travelled=0,arms=0;
        for(;n<count && n<8;++n) {
            const auto& l=legs[n];
            if(sample-l.a.at>1380*ms || l.b.at-l.a.at>250*ms)break;
            if(n>0) {
                const auto& last=legs[n-1];
                const auto v=RepeatedArc::diff(l.b,l.a),w=RepeatedArc::diff(last.b,last.a);
                if(RepeatedArc::dot(v,w)<-.32f*l.span*last.span)++returns;
            }
            travelled+=l.span;arms+=l.hand;
            if(l.span<=46.f && l.hand<17.f)++compact;
            if(l.hand>=31.f)++largeDrive;
            if(n==3 && compact>=3 && !largeDrive && returns>=2 &&
               sample-l.a.at<=810*ms && travelled<166.f &&
               span(legs[0].b,l.a)<.43f*travelled && hand(legs[0].b,l.a)<20.f)return 2;
        }
        if(n<4 || returns<2 || largeDrive>=3)return 0;
        if(hand(legs[0].b,legs[n-1].a)>16.f+.31f*arms)return 0;
        // If the stroke tracker merged or skipped several passes (notably
        // with asynchronous tracking), the EXTREMA must independently prove
        // the same rapid oscillation. Do not count a slash-return combo.
        const bool physical=n>=7 && returns>=5 &&
            legs[0].b.at-legs[n-1].a.at<=n*185*ms &&
            span(legs[0].b,legs[n-1].a)<travelled*.35f;
        return physical || starts.sustained(now) ? 3 : 0;
    }
    bool departure(const Pose& p)const {
        // A repeat also ends by age, 265 ms after its last turn. The pass it
        // refused can still be moving, and needs this same proof to be a cut.
        if((!reason && !lastRefused) || count<2)return false;
        const float d=span(p,base),h=hand(p,base);
        if(h<12.f && d<13.f)return false;
        // The new cut must leave the volume of the recent sweeps. Use
        // real hand travel as an independent escape for a committed thrust.
        float arm=0.f,range=0.f,nearest=1000.f,nearestHand=1000.f;
        for(int i=0;i<count && i<5;++i) {
            const auto& l=legs[i];
            arm=fmaxf(arm,l.hand);range=fmaxf(range,l.span);
            nearest=fminf(nearest,span(p,l.a));
            nearestHand=fminf(nearestHand,hand(p,l.a));
        }
        if(h>fmaxf(15.f,arm+5.f) && nearestHand>=12.f)return true;
        if(d>range+7.f && nearest>11.f)return true;
        const auto forward=RepeatedArc::diff(p,base);
        const auto prior=RepeatedArc::diff(legs[0].b,legs[0].a);
        return d>=16.f && nearest>=16.f && RepeatedArc::dot(forward,prior)>-.31f*d*legs[0].span;
    }
    bool active(Tick now)const {
        return reason && tick && now>=tick && now-tick<=75;
    }
    bool update(Tick now,Time sample,atk::V3 tip,atk::V3 grip,Tick newPass,
                const RepeatedArc& shortArcs,const atk::V3& room) {
        const auto sword=atk::sub(tip,grip);
        const float length=atk::len(sword);
        if(sample<=0 || !std::isfinite(length+grip.x+grip.y+grip.z+room.x+room.y+room.z) || length<1.f) {
            *this={};return false;
        }
        const Pose p{{atk::mul(sword,32.f/length),grip,sample},room};
        if(!tick || now<tick || now-tick>90 || sample<prev.at || sample-prev.at>90*ms) {
            lastRefused=0;begin(p,now);return false;
        }
        if(prev.at==sample)return active(now);
        tick=now;
        // A turnaround may finish near its starting position. Do not
        // mistake its outward and inward travel for a stationary guard.
        const float deltaMs=float(sample-prev.at)*1.e-6f;
        if(span(p,moving)>1.75f || span(p,prev)>.032f*deltaMs)moving=p;
        if(sample-moving.at>=65*ms) {
            // Returning to a real guard immediately restores blocking.
            begin(p,now);stopped=true;return false;
        }
        if(stopped && span(p,base)<1.75f){prev=p;return false;}
        stopped=false;
        if(departure(p)){
            lastRefused=0;
            // After the repeat has expired, end only the refusal. Keep the
            // recent turns so resumed sweeps are recognized just as soon.
            if(reason){begin(p,now);return false;}
        }
        if(newPass)starts.push(now,newPass);
        const auto leg=RepeatedArc::diff(peak,base),back=RepeatedArc::diff(p,peak);
        const float maximum=RepeatedArc::len(leg),retreat=RepeatedArc::len(back);
        const bool reversal=maximum>=3.5f && retreat>=2.8f &&
            RepeatedArc::dot(leg,back)<-.39f*maximum*retreat;
        if(reversal) {
            finish(p);
        } else if(span(p,base)>maximum || sample-peak.at>225*ms) {
            if(sample-peak.at>225*ms){count=0;base=prev;}
            peak=p;
        }
        prev=p;
        if(count>=3 && shortArcs.suppress(now) && shortArcs.reversals>=3)reason=1;
        else if(!reason && count>=4 && (reversal || newPass))reason=repeated(now,sample);
        if(reason && (!count || sample-base.at>265*ms))reason=0;
        return active(now);
    }
};
}
