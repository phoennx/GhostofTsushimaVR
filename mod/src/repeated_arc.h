#pragma once
#include "attack.h"

// Observe real controller-space travel, independent of the fitted blade,
// opponent movement, the gesture cooldown, contact IDs and rendered eyes.
// A single fast reversal is a legitimate return cut. A sequence of compact
// arcs that keeps retracing the same line is not a series of fresh attacks.
namespace strike_motion {
struct RepeatedArc {
    using Time = std::int64_t;
    static constexpr Time ms = 1000000;
    struct Pose { atk::V3 point{}, hand{}; Time at=0; };
    Pose base{}, peak{}, moving{};
    // Keep the two displacements independent. Translation opposed to wrist
    // rotation can cancel at one virtual lever length while the steel still moves.
    struct Delta { atk::V3 axis{},grip{}; };
    static Delta diff(const Pose &a,const Pose &b){return {atk::sub(a.point,b.point),atk::sub(a.hand,b.hand)};}
    static float dot(Delta a, Delta b){return atk::dot(a.axis,b.axis)+atk::dot(a.grip,b.grip);}
    static float len(Delta d){return sqrtf(dot(d,d));}
    Delta previous{};
    Time gapAt=0, sparseAt=0, last=0, lastTurn=0, priorTurn=0, firstTouch=0;
    std::uint64_t tick=0;
    unsigned reversals=0;
    bool repeating=false,impulse=false;
    bool suppress(std::uint64_t now)const {
        return repeating && now>=tick && now-tick<=60;
    }
    // Contact uses stricter evidence than a step or a telegraph. With
    // no prior cut in this sequence, a preparation through air followed
    // by a slash and a return can look like two abrupt reversals.
    // Allow a first touch on the exact crest to belong to the next cut.
    // From the fourth compact leg onward the repeated motion is clear.
    bool refuseContact(std::uint64_t now){
        const bool deny=suppress(now) && (reversals>2 || (firstTouch && firstTouch<priorTurn));
        if(!deny && !firstTouch)firstTouch=last;
        return deny;
    }
    void start(const Pose& p) {
        base=peak=moving=p;
        gapAt=sparseAt=0;previous={};lastTurn=priorTurn=firstTouch=0;reversals=0;repeating=false;impulse=false;
    }
    void push(std::uint64_t now,Time sample,atk::V3 tip,atk::V3 grip) {
        const auto sword=atk::sub(tip,grip);
        const float length=atk::len(sword);
        if(sample<=0 || !std::isfinite(length+grip.x+grip.y+grip.z) || length<1.f){
            *this={};return;
        }
        // Normalize the measuring lever so calibration cannot change the rule.
        const Pose p{atk::mul(sword,32.f/length),grip,sample};
        const bool reset=!last || now<tick || now-tick>90 || sample<last || sample-last>90*ms;
        if(!reset && sample==last)return;
        const bool adjacent=sample-last<=35*ms;
        const Time interval=sample-last;
        last=sample;tick=now;
        if(reset || sample-moving.at>=160*ms){start(p);return;}
        if(interval>30*ms)sparseAt=sample;
        if(interval>60*ms)gapAt=sample;
        // A skipped tracking packet can cut off one of the two extremes.
        // Require a compact observed chord even at this lower confidence.
        // Keep the stricter test through the next short reversal. A real
        // break in tracking or rest still starts a new history above.
        const float spanLimit=gapAt && sample-gapAt<=210*ms ? 26.f :
                              sparseAt && sample-sparseAt<=240*ms ? 38.5f : 46.f;
        if(len(diff(p,moving))>=1.5f) moving=p;
        const auto away=diff(p,base);
        const auto leg=diff(peak,base);
        const float span=len(leg),d=len(away);
        // A jump from rest and back in one tracking packet cannot supply
        // both legs of a repeat. A skipped crest is not an isolated spike.
        if(impulse && adjacent && d<=.8f){start(p);return;}
        impulse=false;
        // Time the first leg from departure. Keep the spatial anchor so
        // many small steps can still add up to a real displacement.
        const bool quiet=!reversals && span<=.8f;
        if(quiet && d<=.8f)base.at=sample;
        const float travel=atk::len(atk::sub(grip,base.hand));
        // A larger follow-through, a committed push or a cut in another
        // plane escapes immediately, without waiting for a fixed timer.
        const float past=dot(previous,previous);
        const float along=dot(previous,away);
        const bool newPlane=past>0.f && (d*d-13.f*13.f)*past>along*along;
        if(reversals && (travel>=16.f || d>=spanLimit || newPlane ||
          (d>=15.f && along>-.40f*sqrtf(past)*d))){
            reversals=0;lastTurn=priorTurn=firstTouch=0;repeating=false;
        }
        const auto back=diff(p,peak);
        const float retreat=len(back);
        // Confirm the extreme by a few cm of actual return travel. A single
        // packet at a low tick rate can pass the previous starting point.
        if(span>=3.5f && retreat>=3.f && dot(back,leg)<-.55f*retreat*span){
            const float hand=atk::len(atk::sub(peak.hand,base.hand));
            // A slow wind-up must not make the return cut a third stroke.
            // Allow a little extra sampling jitter for an established beat.
            const Time maxLeg=(repeating ? 235 : 215)*ms;
            const bool compact=hand<16.f && span<spanLimit && peak.at>base.at &&
                peak.at-base.at<=maxLeg;
            const bool next=compact && lastTurn && peak.at>lastTurn &&
                peak.at-lastTurn<=maxLeg && dot(previous,leg)<-.6f*len(previous)*span;
            reversals=next ? (reversals<4 ? reversals+1 : 4) : unsigned(compact);
            if(!next && firstTouch && firstTouch<base.at)firstTouch=0;
            repeating=reversals>=2;
            priorTurn=lastTurn;previous=leg;lastTurn=compact ? peak.at : 0;
            base=peak;peak=p;
        }else if(d>=span || (!reversals && sample-peak.at>=205*ms)){
            impulse=adjacent && quiet && d>=3.5f;
            if(sample-peak.at>=205*ms)base=peak;
            peak=p;
        }
    }
};
}
