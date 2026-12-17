#pragma once
#include <cmath>
#include <cstdint>

namespace support_grip {
// Both controllers come from the same OpenXR input packet, in tracking-space metres.
// The squeeze action can report a real release even if the pose is temporarily lost.
struct Sample {
    bool squeezeActive=false, leftTracked=false, rightTracked=false;
    float squeeze=0.f, separationCm=0.f;
};
inline bool tracked(bool available, uint32_t flags, const float p[3]) {
    return available && (flags&5u)==5u && std::isfinite(p[0]) && std::isfinite(p[1]) && std::isfinite(p[2]);
}
inline Sample read(bool available, uint32_t leftFlags, float leftSqueeze, const float left[3],
                   uint32_t rightFlags, const float right[3]) {
    Sample s;
    s.squeezeActive=available && (leftFlags&16u) && std::isfinite(leftSqueeze);
    s.squeeze=leftSqueeze;
    s.leftTracked=tracked(available,leftFlags,left);
    s.rightTracked=tracked(available,rightFlags,right);
    if(s.leftTracked && s.rightTracked) {
        const float x=left[0]-right[0], y=left[1]-right[1], z=left[2]-right[2];
        s.separationCm=100.f*std::sqrt(x*x+y*y+z*z);
        if(!std::isfinite(s.separationCm)) s.rightTracked=false;
    }
    return s;
}
// A bridged grip preserves ownership, not permission to steer from a bad pose.
inline bool usable(const Sample& s) {
    return s.squeezeActive && s.leftTracked && s.rightTracked &&
        s.separationCm>=0.f && s.separationCm<=90.f;
}
// Keep the last bounded steering direction in the owning controller's frame.
// Never replay a world position. Follow the owner's translation/rotation now,
// easing out the support contribution only during a gap and back on recovery.
struct Steering {
    float local[3]{};
    bool have=false, recovering=false;
    float elapsed=0;
    void step(const float* owner, bool good, float dt, float* target) {
        float axes[3][3];
        for(int i=0;i<3;++i) {
            const float* row=owner+4*i;
            float len=std::sqrt(row[0]*row[0]+row[1]*row[1]+row[2]*row[2]);
            if(!(len>1e-6f && std::isfinite(len))) { *this={};return; }
            for(int j=0;j<3;++j) axes[i][j]=row[j]/len;
        }
        if(!good){recovering=true;elapsed=0;}
        const float delta=std::isfinite(dt) && dt>0 ? std::fmin(dt,.04f) : 0.f;
        if(have && recovering) {
            if(good) elapsed+=delta;
            float w=good ? std::fmin(1.f,elapsed/.080f) : 1.f-std::exp(-delta/.070f);
            float v[3],n=0;
            for(int j=0;j<3;++j) {
                const float prev=local[0]*axes[0][j]+local[1]*axes[1][j]+local[2]*axes[2][j];
                v[j]=prev+(target[j]-prev)*w;n+=v[j]*v[j];
            }
            if(n>1e-8f && std::isfinite(n))for(int j=0;j<3;++j)target[j]=v[j]/std::sqrt(n);
            if(w>=1.f) recovering=false;
        }
        for(int i=0;i<3;++i)local[i]=axes[i][0]*target[0]+axes[i][1]*target[1]+axes[i][2]*target[2];
        have=true;
    }
};
enum class Reason { None, Released, Stowed, Sheath, OtherItem, Far, NoAction, LeftPose, RightPose, Blade, Rail, Pull };
inline Reason reason(const Sample &s, bool drawn, bool sheath, bool otherItem,
                     bool leftReady, bool rightReady, bool bladeReady, bool railReady) {
    if(!drawn) return Reason::Stowed;
    if(sheath) return Reason::Sheath;
    if(otherItem) return Reason::OtherItem;
    if(s.squeezeActive && s.squeeze<.35f) return Reason::Released;
    if(!s.squeezeActive) return Reason::NoAction;
    if(!s.leftTracked || !leftReady) return Reason::LeftPose;
    if(!s.rightTracked || !rightReady) return Reason::RightPose;
    if(!bladeReady) return Reason::Blade;
    if(!railReady) return Reason::Rail;
    if(s.separationCm>90.f) return Reason::Far;
    return Reason::None;
}
// The raw controller distance for an adult pull-off is independent of
// the 90 cm steering validity limit and the training grip rules.
inline Reason adultReason(const Sample &s, bool drawn, bool sheath, bool otherItem,
                          bool leftReady, bool rightReady, bool bladeReady, bool railReady) {
    const auto state=reason(s,drawn,sheath,otherItem,leftReady,rightReady,bladeReady,railReady);
    if((state==Reason::None || state==Reason::Far) && s.separationCm>45.f) return Reason::Pull;
    return state;
}
// The support controller can leave the hilt without opening the grip, but
// separation alone cannot tell which hand moved. These positions are from
// one unfiltered LOCAL packet, before avatar scale, IK and view turning.
struct PairMotion {
    float hand[2][3]{},localLeft[3]{};
    uint32_t origin=0;
    bool valid=false;
    void capture(const float *head,const float *left,const float *right,
                 uint32_t space,bool matched) {
        valid=matched;
        origin=space;
        for(int k=0;k<3;k++)localLeft[k]=100.f*left[k];
        for(int h=0;h<2;h++)for(int k=0;k<3;k++) {
            hand[h][k]=100.f*((h?right:left)[k]-head[k]);
            if(!std::isfinite(hand[h][k])) valid=false;
        }
    }
};
enum class PullPath { Close, Left, Primary, Action, Discontinuity, NoEvidence };
inline const char* pullPath(PullPath p) {
    switch(p) {
        case PullPath::Close:return "close";
        case PullPath::Left:return "left moved away";
        case PullPath::Primary:return "right or shared motion";
        case PullPath::Action:return "swing, contact or defense";
        case PullPath::Discontinuity:return "tracking discontinuity";
        default:return "no fresh outward left motion";
    }
}
struct PullIntent {
    PairMotion anchor{},last{};
    int64_t sample=0;
    uint64_t at=0,lastMove=0,quietSince=0;
    bool needOnset=false;
    float fromCm=0,baseCm=0,prevCm=0,leftCm=0,rightCm=0,outCm=0,localCm=0;
    unsigned steps=0;
    PullPath path=PullPath::Close;
    bool separated=false,newDecision=false;
    static float distance(const float *a,const float *b) {
        const float x=a[0]-b[0],y=a[1]-b[1],z=a[2]-b[2];
        return std::sqrt(x*x+y*y+z*z);
    }
    static bool recent(uint64_t now,uint64_t stamp) {
        return stamp && stamp<=now && now-stamp<=250;
    }
    Reason classify(Reason why,const PairMotion& p,float span,uint64_t now,
                 int64_t id,uint64_t swing,uint64_t defense,uint64_t touch) {
        newDecision=false;
        // Direct squeeze release and normal ownership / tracking-loss paths
        // always take precedence, including when the pose ID is repeated.
        if(why!=Reason::Pull && why!=Reason::None) { *this={};return why; }
        if(!p.valid || id<=0 || !std::isfinite(span)) { *this={};return Reason::None; }
        const bool busy=recent(now,swing)||recent(now,defense)||recent(now,touch);
        const bool restart=!last.valid || id<sample || p.origin!=last.origin || now<at ||
                           now-at>90 || id-sample>100000000;
        if(!restart && id==sample && !busy)
            return path==PullPath::Left && why==Reason::Pull ? Reason::Pull : Reason::None;
        const float dt=restart?0.f:float(id-sample)*.000001f;
        const float dx=distance(p.hand[0],last.hand[0]),dy=distance(p.hand[1],last.hand[1]);
        const bool jump=restart || dx>2.f+.4f*dt || dy>2.f+.4f*dt;
        const auto old=path;
        const bool onset=why==Reason::Pull && !separated;
        separated=why==Reason::Pull;
        baseCm=restart?span:fromCm;
        prevCm=restart?span:distance(last.hand[0],last.hand[1]);
        leftCm=restart?0.f:distance(p.hand[0],anchor.hand[0]);
        rightCm=restart?0.f:distance(p.hand[1],anchor.hand[1]);
        localCm=restart?0.f:distance(p.localLeft,anchor.localLeft);
        outCm=0.f;
        if(!restart && span>.01f)for(int j=0;j<3;++j)
            outCm+=(p.hand[0][j]-anchor.hand[0][j])*(p.hand[0][j]-p.hand[1][j])/span;
        if(id!=sample || restart) { at=now;sample=id;last=p; }
        auto reset=[&](PullPath next) {
            anchor=p;fromCm=span;path=next;steps=0;lastMove=now;
            newDecision=separated && (onset || next!=old);
            return Reason::None;
        };
        // A right-hand reach, brief bad prediction or actual action must not
        // turn into an automatic release later, simply by waiting out a timer.
        // Start measuring a fresh left movement from the new stable position.
        const bool extending=span>prevCm+.008f*dt;
        if(busy || jump) {
            if(jump || !needOnset || extending) quietSince=now;
            needOnset=busy || !restart || span>32.f;
            return reset(busy ? PullPath::Action : PullPath::Discontinuity);
        }
        // The tail of a swing can still be moving after the last receipt.
        // Require a return to a close grip or a pause in separation before
        // a later left movement is a new pull. Never delay an open grip.
        if(needOnset && span>32.f) {
            if(now-quietSince<60) {
                if(extending) quietSince=now;
                return reset(path);
            }
        }
        needOnset=false;
        const bool advancing=dx>.004f*dt && span>prevCm+.003f*dt;
        if((span<=32.f && !advancing) || span<=fromCm || (!separated && path==PullPath::Left))
            return reset(PullPath::Close);
        if(rightCm>4.f && rightCm>.65f*leftCm) return reset(PullPath::Primary);
        if(old!=PullPath::Left && now-lastMove>120) return reset(PullPath::NoEvidence);
        if(advancing) { ++steps;lastMove=now; }
        if(!separated) return Reason::None;
        // A lean with the right hand following the headset can make a
        // stationary support hand appear to move in head-relative space.
        if(steps<2 || localCm<1.f || span-fromCm<8.f || outCm<8.f || outCm<.60f*(span-fromCm)) {
            if(old==PullPath::Left)return reset(PullPath::NoEvidence);
            if(path==PullPath::Close) path=PullPath::NoEvidence;
            newDecision=onset;
            return Reason::None;
        }
        newDecision=path!=PullPath::Left;
        path=PullPath::Left;
        return Reason::Pull;
    }
};
struct Decision {
    Reason end=Reason::None, recovered=Reason::None;
    uint64_t durationMs=0;
};
struct Grace {
    Reason pending=Reason::None;
    uint64_t since=0;
    // Adult hold only. A sustained reach can detach while still squeezing.
    // The old 90 cm + 500 ms test made this impossible at ordinary reach.
    // Bridge a real swing across the threshold once, measured from the first
    // separation, never from the latest swing. A release always takes priority.
    uint64_t lastPullAt=0;
    int64_t lastSample=0;
    bool swingAtPull=false,pullReleased=false;
    Decision held(Reason current,uint64_t now,unsigned allowance,uint64_t swingAt,int64_t sample) {
        if(current==Reason::Pull) {
            // The pose timestamp identifies repeats. Use the game clock for
            // elapsed time and swing recognition, never the tracker epoch.
            if(pending==Reason::Pull && sample>0 && sample==lastSample) return {};
            if(pending!=Reason::Pull || now<lastPullAt || now-lastPullAt>90 ||
               (sample>0 && sample<lastSample)) {
                pending=Reason::Pull;
                since=now;
                swingAtPull=false;
            }
            lastSample=sample;
            lastPullAt=now;
            if(swingAt && swingAt<=now &&
               (swingAt<=since ? since-swingAt<=250 : swingAt-since<=100))
                swingAtPull=true;
            const auto decision=update(current,now,swingAtPull ? 420u : 110u);
            pullReleased=decision.end==Reason::Pull;
            return decision;
        }
        if(pending==Reason::Pull && current!=Reason::None) pending=Reason::None;
        return update(current,now,allowance);
    }
    Decision update(Reason current,uint64_t now,unsigned allowance) {
        Decision d;
        if(current==Reason::Released || current==Reason::Stowed || current==Reason::Sheath || current==Reason::OtherItem) {
            pending=Reason::None; d.end=current; return d;
        }
        if(current==Reason::None) {
            if(pending!=Reason::None && now>=since) { d.recovered=pending; d.durationMs=now-since; }
            pending=Reason::None; return d;
        }
        if(pending==Reason::None || now<since) { pending=current; since=now; }
        d.durationMs=now-since;
        if(d.durationMs>=allowance) { d.end=current; pending=Reason::None; }
        return d;
    }
};
inline const char *description(Reason r) {
    switch(r) {
        case Reason::Released:return "you let go (left grip under 0.35)";
        case Reason::Stowed:return "the katana was no longer free in your hand";
        case Reason::Sheath:return "the left hand took the sheath";
        case Reason::OtherItem:return "the left hand took a throwable";
        case Reason::Far:return "the hands were over 90 cm apart";
        case Reason::Pull:return "the left controller moved away past 45 cm";
        case Reason::NoAction:return "the left squeeze action was unavailable";
        case Reason::LeftPose:return "the left controller was not tracked";
        case Reason::RightPose:return "the right controller was not tracked";
        case Reason::Blade:return "the blade could not be placed";
        case Reason::Rail:return "the support attachment was unavailable";
        default:return "";
    }
}
} // namespace support_grip
