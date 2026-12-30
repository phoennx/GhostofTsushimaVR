#pragma once
#include "attack.h"
#include "blade_contact_pose.h"

// A contact query can precede a blow by over a second. Only measured
// movement at the intercept earns a parry. See playbook INPUT-010, HAND-004.
namespace adult_parry {
using Time=uint64_t;
constexpr Time freshMs=65, deliveryMs=85;
inline bool recent(Time now,Time when,Time age) {
    return when && now>=when && now-when<=age;
}

struct Motion {
    blade_contact::Stamp stamp{};
    Time observed=0, since=0, hand=0, blade=0, line=0, chain=0;
    Time edge=0, qualified=0, burst=0;
    // The wind-up and lead timer use game uptime. Speed and freshness
    // still use the sampled XR interval and the producer's QPC clock.
    Time handBeganTick=0,previousPose=0;
    int64_t handBeganSample=0;
    // A fresh chord may still contain most of an earlier stroke. Keep
    // the last speed-qualified grip interval separately from that chord.
    Time drive=0,driveTick=0;
    bool aligned=false,shortTip=false,shortLine=false;
    // A grip can intercept steel before the normal 40 ms filter opens.
    // This never sets drive, hand or blade and cannot upgrade a grade.
    bool earlyGrip=false;
    bool driven(int64_t sample,Time now)const{
        return stamp.valid() && stamp.sample==sample && recent(now,observed,freshMs) &&
               recent(now,drive,freshMs);
    }
    bool currentHand(Time tick,Time lead,Time now,Time contactAge)const{
        return aligned && hand==observed && burst==observed && recent(tick,handBeganTick,lead) &&
               recent(now,observed,freshMs) && previousPose && now>=previousPose &&
               contactAge<=now-previousPose+1;
    }
    bool supports(int64_t sample,Time now,Time contactAge,bool requireLine)const{
        // XR identifies the pose. All ages below use the producer's QPC clock.
        return stamp.valid() && stamp.sample==sample && recent(now,observed,freshMs) &&
               contactAge<=freshMs && edge && now>=edge && contactAge<=now-edge+1 &&
               recent(now,hand,freshMs) &&
               recent(now,requireLine?line:blade,freshMs);
    }
    Time gradeAge(Time now,Time contactAge,Time strokeAge)const{
        // An overlapping weapon gives a new sample every frame. It cannot
        // reset the perfect window of an already moving stroke.
        const Time age=qualified && now>=qualified ? now-qualified:0;
        const Time moving=age<strokeAge?age:strokeAge;
        return moving>contactAge?moving:contactAge;
    }
    // A parrying wrist can accelerate and stop before the long tip-speed
    // filter reaches threshold. Require the same hand speed as a regular
    // parry and a measured burst of tip travel in the same 40 ms interval.
    // Only an ordinary, physically intercepted blow can use this evidence.
    bool quickCrossing(int64_t sample,Time now,Time contactAge)const{
        return stamp.valid() && stamp.sample==sample && recent(now,observed,freshMs) &&
               recent(now,burst,freshMs) && contactAge<=freshMs &&
               burst<=now && now-burst<=contactAge+40 && contactAge<=now-burst+40;
    }
};

struct Trace {
    struct Point {int64_t time;atk::V3 hand,tip,room;bool tracked;};
    Point points[24]{};
    int count=0;
    Motion motion{};

    // Exact elapsed XR windows even if a sample straddles the start.
    // LOCAL hand and tip are already relative to the matching head in cm.
    Motion record(const blade_contact::Stamp &s,atk::V3 hand,atk::V3 tip,Time qpc,Time tick,
                  float moveSpeed,float stillSpeed,float tipSpeed,float netCm,Time chain,
                  const float *grip=nullptr,Time linked=0) {
        if(!chain ||!s.valid() || !std::isfinite(atk::len(hand)+atk::len(tip))){
            count=0;return motion={};
        }
        if(count && chain==motion.chain && s.sameSpace(motion.stamp) && s.sample==motion.stamp.sample &&
           s.tick>=motion.stamp.tick && s.tick-motion.stamp.tick<=1){
            // A repeated host pose cannot extend a movement's lifetime or
            // become a fresh starting point after a tracking outage.
            motion.stamp=s;
            return motion;
        }
        // One fast but plausible hand step starts a new contact chain. It is
        // the parry itself, so it must not also erase the measured movement.
        const bool joined=linked && linked==motion.chain && chain!=motion.chain &&
            s.sample>motion.stamp.sample && s.sample-motion.stamp.sample<=45000000;
        if(count && ((chain!=motion.chain && !joined) || !s.sameSpace(motion.stamp) ||!recent(qpc,motion.observed,100) ||
                     s.sample<motion.stamp.sample || s.sample-motion.stamp.sample>100000000 ||
                     s.tick<motion.stamp.tick || s.tick-motion.stamp.tick>1))count=0;
        if(!count){motion={};motion.since=tick;}
        motion.chain=chain;
        const Time previous=motion.observed;
        motion.stamp=s;motion.observed=qpc;motion.previousPose=previous;
        motion.aligned=motion.shortTip=motion.shortLine=motion.earlyGrip=false;
        if(count==24){
            for(int i=1;i<count;++i)points[i-1]=points[i];
            --count;
        }
        const float zero[3]{};
        const auto room=grip?atk::relativeGrip(grip,zero):atk::V3{};
        const Point current{s.sample,hand,tip,room,grip && std::isfinite(atk::len(room))};
        points[count++]=current;
        if(count<2)return motion;
        const auto &last=points[count-2];
        const float latestMs=float(s.sample-last.time)*1.e-6f;
        const auto handStep=atk::sub(hand,last.hand),roomStep=atk::sub(room,last.room);
        const bool paired=last.tracked && current.tracked;
        const float stepCm=paired ? fminf(atk::len(handStep),atk::len(roomStep)):atk::len(handStep);
        if(stepCm*10.f<=stillSpeed*latestMs)return motion;
        // An onset between sparse samples can dilute the 40 ms chord.
        // Keep its full hand requirement. A shorter chord is corroboration
        // only if there is at least a full burst of actual tip displacement.
        // Velocities are m/s, distances are cm. A full 40 ms chord is
        // 4 times the numerical speed, and a 30 ms chord is 3 times it.
        bool fast30=false,driving=false,gripBurst=false;
        Time lag=0;
        float path=0,span=0;
        atk::V3 origin=tip;
        for(int i=count-2;i>=0 && span<80.f;--i){
            const auto &a=points[i],&b=points[i+1];
            const float age=float(s.sample-a.time)*1.e-6f;
            const float dt=float(b.time-a.time)*1.e-6f;
            if(span<22.f && age>=22.f && paired && a.tracked && b.tracked &&
               stepCm*10.f>=moveSpeed*latestMs){
                // Approximately four centimetres of actual hand travel at
                // the default threshold, in both room and head coordinates.
                const float basis=fminf(age,35.f);
                const auto chord=[&](auto p,auto x,auto y){
                    return atk::sub(p,atk::add(y,atk::mul(atk::sub(x,y),(basis-span)/dt)));
                };
                const auto h=chord(hand,a.hand,b.hand),r=chord(room,a.room,b.room),v=chord(tip,a.tip,b.tip);
                gripBurst=fminf(atk::len(h),atk::len(r))>=2.4f*moveSpeed &&
                    atk::len(v)>=1.4f*tipSpeed && atk::dot(h,r)>0 && atk::dot(h,v)>0 &&
                    atk::dot(r,roomStep)>0 && atk::dot(h,handStep)>0 &&
                    atk::dot(v,atk::sub(tip,last.tip))>0;
            }
            if(span<30.f && age>=30.f && paired && a.tracked && b.tracked){
                const float u=(30.f-span)/dt;
                const auto chord=[&](auto p,auto x,auto y){
                    return atk::sub(p,atk::add(y,atk::mul(atk::sub(x,y),u)));
                };
                const auto h=chord(hand,a.hand,b.hand),r=chord(room,a.room,b.room),v=chord(tip,a.tip,b.tip);
                fast30=atk::len(v)>=3.f*tipSpeed && atk::len(h)>=3.f*moveSpeed &&
                       atk::len(r)>=3.f*moveSpeed && atk::dot(h,r)>0.f &&
                       atk::dot(h,handStep)>0.f && atk::dot(v,atk::sub(tip,last.tip))>0.f;
            }
            if(span<40.f && (age>=40.f || i==0)){
                const float ms=fminf(age,40.f);
                const auto start=atk::add(b.hand,atk::mul(atk::sub(a.hand,b.hand),(ms-span)/dt));
                const bool hasGrip=current.tracked && last.tracked && a.tracked && b.tracked;
                const auto old=atk::add(b.room,atk::mul(atk::sub(a.room,b.room),(ms-span)/dt));
                const auto travel=atk::sub(room,old),relative=atk::sub(hand,start);
                if(atk::len(relative)*10.f>=moveSpeed*ms &&
                   (!hasGrip || atk::len(travel)*10.f>=moveSpeed*ms)){
                    if(!recent(qpc,motion.hand,freshMs)){
                        motion.handBeganTick=tick;
                        motion.handBeganSample=s.sample;
                    }
                    motion.hand=qpc;
                    // Reacquisition starts with a partial interval. Keep
                    // a real fast cut immediately eligible, but a 2 cm
                    // correction in one sample is not a full hand motion.
                    const float chordCm=paired ? fminf(atk::len(travel),atk::len(relative)):atk::len(relative);
                    if(chordCm+.0001f>=4.f*moveSpeed && stepCm*10.f>=moveSpeed*latestMs &&
                       atk::dot(relative,handStep)>0.f &&
                       (!paired || (hasGrip && atk::dot(travel,roomStep)>0.f &&
                        atk::dot(relative,travel)>0.f && atk::dot(handStep,roomStep)>0.f))){
                        driving=true;
                        // Bracket deceleration inside a sparse pose interval.
                        // A 40 ms chord ending with a tiny tremor must not
                        // move the end of the previous stroke to this pose.
                        float rest=0.f;
                        if(count>=3){
                            const auto& prior=points[count-3];
                            const float pastMs=float(last.time-prior.time)*1.e-6f;
                            float past=atk::len(atk::sub(last.hand,prior.hand));
                            if(paired && prior.tracked)past=fminf(past,atk::len(atk::sub(last.room,prior.room)));
                            if(past>0.f)rest=fmaxf(0.f,latestMs-stepCm*pastMs/past);
                        }
                        lag=Time(rest+.5f);
                    }
                    const auto oldTip=atk::add(b.tip,atk::mul(atk::sub(a.tip,b.tip),(ms-span)/dt));
                    // Allow one micrometre for float rounding at the exact speed threshold.
            if(ms>=30.f && (atk::len(atk::sub(tip,oldTip))+.0001f)*10.f>=tipSpeed*ms)
                        motion.burst=qpc;
                    // Use the SAME 40 ms chord for a late raw-input poll.
                    // Head translation alone, a settled guard or the tail
                    // of a previous stroke must never supply this onset.
                    if(ms>=40.f && hasGrip){
                        motion.aligned=atk::dot(travel,relative)>0.f &&
                            atk::dot(travel,roomStep)>0.f &&
                            atk::dot(relative,handStep)>0.f &&
                            atk::dot(atk::sub(tip,oldTip),atk::sub(tip,last.tip))>0.f;
                    }
                }
            }
            const float ms=fminf(age,80.f);
            origin=atk::add(b.tip,atk::mul(atk::sub(a.tip,b.tip),(ms-span)/dt));
            path+=atk::len(atk::sub(origin,b.tip));
            span=ms;
        }
        motion.earlyGrip=gripBurst && span>=40.f;
        if(driving && motion.aligned && span>=40.f){
            const float net=atk::len(atk::sub(tip,origin));
            motion.shortTip=motion.burst==qpc || (fast30 && net>=4.f*tipSpeed);
            motion.shortLine=motion.shortTip && net>=netCm;
        }
        if(path*10.f>=tipSpeed*span && recent(qpc,motion.hand,freshMs)){
            if(!recent(qpc,motion.blade,freshMs)){
                motion.edge=previous;
                motion.qualified=0;
            }
            // A partial window immediately after reacquiring the controller
            // can establish a crossing. Start grading once the full speed
            // window is available, as it is throughout normal tracking.
            if(!motion.qualified && span>=80.f)motion.qualified=qpc;
            motion.blade=qpc;
            if(atk::len(atk::sub(tip,origin))>=netCm)motion.line=qpc;
        }
        // A slow reposition followed by wrist rotation alone cannot
        // combine two separate movements into a parry. Keep real
        // deceleration only after the hand and tip qualified together.
        if(driving && (motion.shortTip || motion.burst==qpc || motion.blade==qpc)){
            motion.drive=qpc>lag?qpc-lag:0;
            motion.driveTick=tick>lag?tick-lag:0;
        }
        return motion;
    }
};

// The weapon estimate can miss spear strikes. Use the current blow corridor
// only for a blade moving across it. Compare the same point on the player's
// steel at both ends, including a crossing between samples. A thrust along
// the corridor or a blade already moving away cannot spend an old overlap.
// Use visible steel only. A hilt extension plus the legacy line tolerance
// can otherwise cover a miss of more than half a metre beside the attack.
inline bool approaching(blade_contact::Steel from,blade_contact::Steel to,
                        int64_t elapsedNs,melee::V3 a,melee::V3 b,float units,
                        float toleranceCm,float crossDeg,float closingSpeed,bool timedLine=false,bool interior=false){
    using namespace melee;
    if(elapsedNs<=0 || elapsedNs>100000000 || !from.valid(units) || !to.valid(units) ||
       !(toleranceCm>0.f) || !blade_contact::sane(a) || !blade_contact::sane(b))return false;
    const float cm=units*.01f,radius=fminf(timedLine?23.f:18.f,toleranceCm)*cm;
    const auto line=sub(b,a);
    const float length=len(line);
    if(!(length>cm))return false;
    const auto direction=mul(line,1.f/length);
    const float maximumCos=cosf(crossDeg*.01745329252f);
    const auto dg=sub(to.guard,from.guard),dt=sub(to.tip,from.tip);
    const float travel=fmaxf(len(dg),len(dt));
    if(!std::isfinite(travel) || !(radius>0.f))return false;
    const int steps=int(fminf(16.f,fmaxf(1.f,ceilf(travel/(radius*.5f)))));
    const float minimum=closingSpeed*units*float(elapsedNs)*1.e-9f;
    for(int i=steps;i>0;--i){
        const float f=float(i)/steps;
        const auto g=add(from.guard,mul(dg,f)),t=add(from.tip,mul(dt,f));
        float s,u;
        const float d2=segSeg(g,t,a,b,s,u);
        if(!(d2<=radius*radius && u>0.f && u<1.f))continue;
        if((s<=0.f || s>=1.f) && d2>36.f*cm*cm)continue;
        const auto axis=sub(t,g);
        if(!(fabsf(dot(axis,direction))<maximumCos*len(axis)))continue;
        const auto before=sub(add(from.guard,mul(sub(from.tip,from.guard),s)),a);
        const auto after=sub(add(g,mul(sub(t,g),s)),a);
        const auto transverse=[&](V3 v){return len(sub(v,mul(direction,dot(v,direction))));};
        if(!interior){
            if(transverse(before)-transverse(after)>minimum*f)return true;
        }else{
            // Equal distances on opposite sides of the line are a real
            // crossing. Test the same visible point at closest approach,
            // clipping both finite segments. Never extend the timing window.
            const auto velocity=sub(after,before);
            const auto v=sub(velocity,mul(direction,dot(velocity,direction)));
            const float vv=dot(v,v);
            if(!(vv>0.f))continue;
            // A fast motion that is still approaching the center can
            // qualify normally on the next sample. Do not pre-empt its
            // perfect grade with a provisional ordinary answer.
            const float r=-dot(before,v)/vv;
            if(!(r>0.f && r<=1.0001f))continue;
            const float hit=fminf(r,1.f);
            const auto closest=add(before,mul(velocity,hit));
            const float along=dot(closest,direction);
            const auto atAxis=add(sub(from.tip,from.guard),mul(sub(dt,dg),f*hit));
            if(along>0.f && along<length && fabsf(dot(atAxis,direction))<maximumCos*len(atAxis) &&
               transverse(before)-transverse(closest)>minimum*f*hit)return true;
        }
    }
    return false;
}
} // namespace adult_parry
