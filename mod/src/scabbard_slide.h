#pragma once
#include "contact_motion.h"

// Adult katana carried inside a hand-held scabbard. All lengths are metres,
// time is seconds, positions are world-space, +Z up. The caller owns the
// sword state transitions and the single final pose writer.
namespace scabbard_slide {
using contact_constraints::V;
using contact_constraints::add;
using contact_constraints::sub;
using contact_constraints::mul;
using contact_constraints::dot;
using contact_constraints::length;
using contact_constraints::finite;
using contact_geometry::cross;
using contact_geometry::normal;

struct Pose {
    V guard{}, out{0,0,1}, side{1,0,0}; // out = tip to pommel, side = authored roll
};
struct Contact { float fraction=1; V normal{},point{}; bool staticWorld=false; };

inline bool validPose(const Pose& p) {
    return finite(p.guard) && finite(p.out) && finite(p.side) &&
        std::fabs(dot(p.out,p.out)-1)<.005f && std::fabs(dot(p.side,p.side)-1)<.005f &&
        std::fabs(dot(p.out,p.side))<.005f;
}
// Ignore the pickup offset. Arming uses continuous, plausible poses: requiring
// a perfectly still hand stopped some players from ever releasing the blade.
struct PickupRest {
    bool armed=false,have=false;
    float continuous=0;
    V last{},axis{},side{};
    bool ready(V relative,const Pose& requested,float dt){
        if(!(dt>0&&dt<=.1f)||!finite(relative)||!validPose(requested)){*this={};return false;}
        if(armed)return true;
        const bool continuousPose=have && length(sub(relative,last))<.018f+3.f*dt &&
            dot(axis,requested.out)>std::cos(.05f+8.f*dt) && dot(side,requested.side)>std::cos(.05f+8.f*dt);
        continuous=continuousPose?continuous+dt:0.f;
        have=true;last=relative;axis=requested.out;side=requested.side;
        return armed=continuous>=.12f;
    }
};

// World vertical expressed in the physical grip basis, R(q)^T * (0,1,0).
// This identifies how much a rotation about the wrist could lift the tracker.
inline V gripUp(const float* q){
    const float x=q[0],y=q[1],z=q[2],w=q[3],norm=x*x+y*y+z*z+w*w;
    if(!(norm>.98f && norm<1.02f))return {};
    return {2.f*(x*y+w*z)/norm,1.f-2.f*(x*x+z*z)/norm,2.f*(y*z-w*x)/norm};
}
// A vertical impulse must reverse in both room and head-relative space.
struct Flick {
    struct Sample {uint64_t ns{}; V relative{},physical{},up{};};
    // Keep a 480 ms out-and-back plus its movement baseline at 240 Hz.
    static constexpr unsigned capacity=144;
    Sample samples[capacity]{};
    unsigned head=0,count=0;
    uint64_t lastFlick=0;
    float stroke=0,recoil=0;
    const Sample& prior(unsigned offset)const{return samples[(head+capacity-1-offset)%capacity];}
    static V aboveChord(V start,V point,V end,float fraction){
        return sub(sub(point,start),mul(sub(end,start),fraction));
    }
    bool quietBefore(unsigned offset)const{
        const auto &start=prior(offset);
        for(unsigned k=offset+1;k<count;++k){
            const auto &old=prior(k);
            // Keep the same vertical rest requirement, but allow the hand to
            // travel a little horizontally while the player starts the bump.
            const V relativeMotion=sub(start.relative,old.relative),roomMotion=sub(start.physical,old.physical);
            if(std::fabs(relativeMotion.y)>.023f || std::fabs(roomMotion.y)>.028f ||
               length(relativeMotion)>.036f || length(roomMotion)>.042f)return false;
            if(start.ns-old.ns>=80000000)return true;
        }
        return false;
    }
    // Account for casual drift by comparing the rising edge against the
    // preceding motion, rather than requiring either endpoint to be at rest.
    bool impulsiveStart(unsigned offset,const Sample& peak,float rise,float sign)const{
        const auto& start=prior(offset);
        for(unsigned k=offset+1;k<count;++k){
            const auto& old=prior(k);
            const float dt=float(start.ns-old.ns)*1.e-9f;
            if(dt<.048f)continue;
            if(length(sub(start.relative,old.relative))>.004f+.76f*dt ||
               length(sub(start.physical,old.physical))>.004f+.86f*dt)return false;
            const float previous=(start.relative.y-old.relative.y)/dt;
            const float previousRoom=(start.physical.y-old.physical.y)/dt;
            const float current=(peak.relative.y-start.relative.y)/rise;
            const float currentRoom=(peak.physical.y-start.physical.y)/rise;
            return sign*(current-previous)>=.38f && sign*(currentRoom-previousRoom)>=.34f;
        }
        return false;
    }
    bool easingReturn(unsigned peakIndex,const Sample& now)const{
        for(unsigned k=0;k<peakIndex;++k){
            const auto& old=prior(k);
            const float dt=float(now.ns-old.ns)*1.e-9f;
            if(dt<.017f)continue;
            return length(sub(now.relative,old.relative))<.003f+.60f*dt &&
                   length(sub(now.physical,old.physical))<.003f+.68f*dt &&
                   std::fabs(now.relative.y-old.relative.y)<.002f+.23f*dt &&
                   std::fabs(now.physical.y-old.physical.y)<.002f+.30f*dt;
        }
        return false;
    }
    // A long delay is only valid when there was a pause at the extreme.
    // Never pair two unrelated halves of a stride.
    bool oneTurn(unsigned startIndex,const Sample& peak,float sign,float back)const{
        for(unsigned i=0;i<startIndex;++i){
            const auto& sample=prior(i);
            if(back>.21f && sample.ns>peak.ns && sample.ns-peak.ns<=85000000 &&
               (length(sub(sample.relative,peak.relative))>.023f || std::fabs(sample.relative.y-peak.relative.y)>.012f || std::fabs(sample.physical.y-peak.physical.y)>.016f))return false;
            if(sign*(sample.relative.y-peak.relative.y)>.010f ||
               sign*(sample.physical.y-peak.physical.y)>.020f)return false;
        }
        return true;
    }
    bool pulse(unsigned peakIndex,unsigned startIndex,const Sample& now,float rise,float back){
        const auto& start=prior(startIndex);const auto& peak=prior(peakIndex);
        const float first=peak.relative.y-start.relative.y,last=peak.relative.y-now.relative.y;
        const float sign=std::copysign(1.f,first);
        if(first*sign<.016f || (peak.physical.y-start.physical.y)*sign<.016f ||
           last*sign<.0115f || (peak.physical.y-now.physical.y)*sign<.0115f)return false;
        // Remove continuous travel through both ends of the bump. The height
        // above this line and 2*height/(rise*back) measure its size and acceleration.
        const float t=rise/(rise+back);
        const V p=aboveChord(start.relative,peak.relative,now.relative,t);
        const V room=aboveChord(start.physical,peak.physical,now.physical,t);
        const float height=std::min(sign*p.y,sign*room.y/.88f);
        // Bound all wrist-only rotation around a pivot up to 12 cm from the grip.
        const float arc=.12f*length(aboveChord(start.up,peak.up,now.up,t));
        const float interval=.5f*rise*back;
        const bool direct=rise<=.092f && back<=.105f && back+rise<=.17f && height>=.036f &&
            p.y*p.y>=.62f*dot(p,p) && room.y*room.y>=.62f*dot(room,room) &&
            sign*p.y>=arc+.018f && sign*room.y>=arc+.016f && height>=20.f*interval;
        const bool sharp=direct && height>=48.f*interval && height>=.040f;
        if(!sharp){
            const V arriving=sub(peak.relative,start.relative),returning=sub(peak.relative,now.relative);
            const V outRoom=sub(peak.physical,start.physical),backRoom=sub(peak.physical,now.physical);
            const float travel=dot(arriving,arriving),returned=dot(returning,returning);
            // A down-and-forward stroke can travel farther horizontally than
            // vertically. Both physical and head-relative motion must turn back.
            const bool diagonal=travel>=.065f*.065f && dot(arriving,returning)>.12f*travel &&
                dot(outRoom,backRoom)>.10f*dot(outRoom,outRoom);
            const bool deliberate=last*sign>=.016f && last*sign<=first*sign+.012f &&
                dot(arriving,returning)<=travel+.016f*length(arriving) &&
                height>=.022f && std::fabs(first)>=.036f && sign*outRoom.y>=.032f &&
                travel<.27f*.27f && returned<.25f*.25f &&
                (diagonal || (p.y*p.y>=.30f*dot(p,p) && room.y*room.y>=.25f*dot(room,room))) &&
                sign*p.y>=arc+.010f && sign*room.y>=arc+.009f &&
                last*sign>=.13f*std::min(back,.15f) && first*sign>=.42f*rise &&
                dot(arriving,returning)>0.f && easingReturn(peakIndex,now) && impulsiveStart(startIndex,peak,rise,sign) && oneTurn(startIndex,peak,sign,back);
            if(!deliberate) {
                if(!direct)return false;
                const auto& previous=prior(0);
                const float settledStep=.0025f+.65f*float(now.ns-previous.ns)*1.e-9f;
                if(length(sub(now.relative,start.relative))>.042f || length(sub(now.physical,start.physical))>.050f ||
                   length(sub(now.relative,previous.relative))>settledStep || length(sub(now.physical,previous.physical))>settledStep ||
                   !quietBefore(startIndex))return false;
            }
        }
        // One corrupt prediction can have a rise and return. Require a second
        // physical packet to corroborate displacement away from the same line.
        for(unsigned k=0;k<startIndex;++k){
            if(k==peakIndex)continue;
            const auto& mid=prior(k);
            const float fraction=float(mid.ns-start.ns)/float(now.ns-start.ns);
            if(aboveChord(start.relative,mid.relative,now.relative,fraction).y*sign>.25f*std::fabs(p.y) &&
               aboveChord(start.physical,mid.physical,now.physical,fraction).y*sign>.25f*std::fabs(room.y)){
                stroke=first;recoil=last;return true;
            }
        }
        return false;
    }
    // A 30 Hz game consuming 36 Hz input periodically observes two input
    // periods in a single tick. Accept only a measured 2:1 interval when
    // previous packets establish that cadence and the game did not stall.
    static bool doubleInterval(uint64_t gap,uint64_t a,uint64_t b){
        for(auto period:{a,b})
            if(period<25000000 || period>33500000 || gap+1000000<period*2 || gap>period*2+1000000)return false;
        return true;
    }
    bool step(uint64_t ns,V relative,V up,V physical,bool verifiedDoublePacket=false){
        if(!ns||!finite(relative)||!finite(physical)||!finite(up)||std::fabs(dot(up,up)-1.f)>.015f){*this={};return false;}
        const Sample now{ns,relative,physical,up};
        if(count){
            const auto& prev=prior(0);
            if(ns==prev.ns)return false;
            if(ns<prev.ns){*this={};return false;}
            const float dt=float(ns-prev.ns)*1e-9f;
            if((dt>.050f && !(verifiedDoublePacket && ns-prev.ns<=67000000))||length(sub(relative,prev.relative))>.025f+6.f*dt||
               length(sub(physical,prev.physical))>.025f+6.f*dt||dot(up,prev.up)<std::cos(.05f+18.f*dt))*this={};
        }
        bool flick=false;
        if(!lastFlick || ns-lastFlick>350000000){
            const bool returningSlow=easingReturn(count,now);
            for(unsigned i=0;i<count&&!flick;++i){
                const auto& peak=prior(i);
                const float back=float(ns-peak.ns)*1e-9f;
                if(back>(returningSlow?.36f:.105f))break;
                if(back<.014f)continue;
                for(unsigned j=i+1;j<count&&!flick;++j){
                    const auto& start=prior(j);
                    const float rise=float(peak.ns-start.ns)*1e-9f;
                    if(rise>.13f||back+rise>.48f||start.ns<=lastFlick)break;
                    if(rise>=.024f)flick=pulse(i,j,now,rise,back);
                }
            }
        }
        samples[head]=now;head=(head+1)%capacity;count=std::min(count+1,capacity);
        if(flick)lastFlick=ns;
        return flick;
    }
};
inline V rotate(V p,V omega,float dt) {
    const float speed=length(omega);
    if(speed<.0001f)return p;
    const V axis=mul(omega,1.f/speed);
    const float a=speed*dt,c=std::cos(a);
    return add(add(mul(p,c),mul(cross(axis,p),std::sin(a))),mul(axis,dot(axis,p)*(1-c)));
}
inline V angularStep(const Pose& a,const Pose& b,float dt,float angle,float cosine) {
    if(angle<.0001f)return {};
    const V wideA=cross(a.side,a.out),wideB=cross(b.side,b.out);
    const V sum=add(add(cross(a.side,b.side),cross(a.out,b.out)),cross(wideA,wideB));
    return mul(sum,angle/(2.f*std::sqrt(std::max(1.e-9f,1.f-cosine*cosine))*dt));
}

struct State {
    bool loose=false;
    bool touchedFloor=false,acceptedFlick=false;
    float extension=0; // actual blade emerging from the mouth, not hand-travel gain
    Pose blade{};
private:
    Pose railLast{},beforeFlight{};
    V lastMotion{},relativeSpeed{},worldSpeed{},angleSpeed{},flightSpeed{},spin{},handLast{};
    bool haveRail=false,haveSpeed=false,haveHand=false;
    float slideSpeed=0,upsideDownTime=0,grabTime=0,unshownTime=0;
    bool presented=false;
    // Keep enough steel exposed for the right hand to acquire the actual hilt.
    static constexpr float grabSeconds=1.05f;
    static constexpr V gravity{0,0,-9.81f};

    static float centerOffset(float bladeLength) { return -.16f*bladeLength; }
    Pose moving(float dt,float bladeLength)const {
        Pose p=blade;
        const float offset=centerOffset(bladeLength);
        const V center=add(blade.guard,mul(blade.out,offset));
        p.out=rotate(blade.out,spin,dt);
        p.side=rotate(blade.side,spin,dt);
        normal(p.out,p.out);
        normal(sub(p.side,mul(p.out,dot(p.side,p.out))),p.side);
        p.guard=sub(add(center,mul(flightSpeed,dt)),mul(p.out,offset));
        return p;
    }
    // Rigid contact impulse at the material point, including the long blade's
    // rotational inertia. Tangential impulse is friction-limited, so the blade
    // may slide while the point touching the ground is supported.
    void collide(const Contact& hit,float lengthBlade,float hiltLength) {
        const V n=hit.normal;
        const V arm=sub(hit.point,add(blade.guard,mul(blade.out,centerOffset(lengthBlade))));
        const float lever2=(lengthBlade+hiltLength)*(lengthBlade+hiltLength)/12.f;
        auto angularResponse=[&](V impulse){
            const V torque=cross(arm,impulse);
            // Anonymous contact volumes describe an axial rod. Avoid estimating
            // roll torque from a rounded edge by treating axial twist as free.
            return mul(sub(torque,mul(blade.out,dot(torque,blade.out))),1.f/lever2);
        };
        auto impulse=[&](V direction,float relativeSpeed,float limit) {
            const V dw=angularResponse(direction);
            const float mass=1.f+dot(cross(dw,arm),direction);
            if(mass<.99f)return 0.f;
            const float value=std::min(limit,relativeSpeed/mass);
            flightSpeed=add(flightSpeed,mul(direction,value));
            spin=add(spin,mul(dw,value));
            return value;
        };
        V surfaceSpeed=add(flightSpeed,cross(spin,arm));
        const float closing=-dot(surfaceSpeed,n);
        if(closing<=0)return;
        const float push=impulse(n,closing*(closing>1.f?1.08f:1.f),closing*1.08f);
        surfaceSpeed=add(flightSpeed,cross(spin,arm));
        const V tangent=sub(surfaceSpeed,mul(n,dot(surfaceSpeed,n)));
        const float slip=length(tangent);
        if(slip>.0001f)impulse(mul(tangent,-1.f/slip),slip,.45f*push);
    }
public:
    void pauseCatch(){haveHand=false;}
    void pauseRail() {
        haveRail=false;haveSpeed=false;relativeSpeed={};worldSpeed={};angleSpeed={};slideSpeed=0;upsideDownTime=0;
    }
    void seed(float extracted) {
        *this={};
        extension=std::isfinite(extracted)?std::max(0.f,extracted):0.f;
    }
    bool presenting()const{return presented;}
    bool returningHilt()const{return presented && grabTime<=0.f;}
    bool canSampleAgain()const{return !presented || grabTime<=.18f;}
    static float presentationDepth(float bladeLength){return std::min(.115f,bladeLength*.24f);}
    void limitTo(float admitted){
        // A collision can temporarily limit exposure without cancelling the
        // recognized gesture, its grab window, or the current motion samples.
        loose=false;touchedFloor=false;
        extension=std::max(0.f,admitted);slideSpeed=0;
    }
    // motionOrigin is the carried guard seat with shared player translation
    // removed, expressed along the world axes. Walking must not shake out a sword.
    static bool mouthDown(V out){return out.z<-.94f;} // within 20 degrees of straight down
    bool railStep(const Pose& rail,V motionOrigin,float dt,float bladeLength,float hiltLength,bool flick=false,
                  bool visible=true,bool grabbable=true,bool userInverted=true) {
        acceptedFlick=false;
        if(loose)return false;
        if(!validPose(rail)||!finite(motionOrigin)||!(dt>0 && dt<=.1f)||
           !(bladeLength>.1f && bladeLength<2 && hiltLength>.04f && hiltLength<.6f)) {
            pauseRail();return false;
        }
        extension=std::clamp(extension,0.f,bladeLength);
        auto show=[&] { blade=rail;blade.guard=add(rail.guard,mul(rail.out,extension)); };
        show();
        if(!haveRail){railLast=rail;lastMotion=motionOrigin;haveRail=true;return false;}
        const V rawRelative=mul(sub(motionOrigin,lastMotion),1.f/dt);
        const V rawWorld=mul(sub(rail.guard,railLast.guard),1.f/dt);
        const float cosine=std::clamp((dot(rail.out,railLast.out)+dot(rail.side,railLast.side)+
            dot(cross(rail.side,rail.out),cross(railLast.side,railLast.out))-1.f)*.5f,-1.f,1.f);
        const float angle=std::acos(cosine);
        if(length(rawRelative)>12.f || length(rawWorld)>25.f || angle>30.f*dt+.05f) {
            pauseRail();return false; // tracking discontinuity cannot throw a sword
        }
        const V rawAngular=angularStep(railLast,rail,dt,angle,cosine);
        lastMotion=motionOrigin;railLast=rail;
        if(!haveSpeed){relativeSpeed=rawRelative;worldSpeed=rawWorld;angleSpeed=rawAngular;haveSpeed=true;return false;}
        const float alpha=-std::expm1(-dt/.024f);
        const V oldSpeed=relativeSpeed;
        relativeSpeed=add(relativeSpeed,mul(sub(rawRelative,relativeSpeed),alpha));
        worldSpeed=add(worldSpeed,mul(sub(rawWorld,worldSpeed),alpha));
        angleSpeed=add(angleSpeed,mul(sub(rawAngular,angleSpeed),alpha));
        const float g=dot(gravity,rail.out);
        const float acceleration=g-dot(sub(relativeSpeed,oldSpeed),rail.out)/dt;
        const float friction=1.35f+.16f*length(sub(gravity,mul(rail.out,g)));
        // Inversion releases the seated collar even under steady gravity.
        // A short dwell ignores transient tilts while picking up the sheath.
        if(userInverted && mouthDown(rail.out))upsideDownTime+=dt;
        else upsideDownTime=0;
        const bool inverted=upsideDownTime>=.40f;
        if(flick && (!presented || returningHilt()) && extension<bladeLength*.9f){
            presented=acceptedFlick=true;grabTime=grabSeconds;unshownTime=0;
        }
        if(presented){
            const float target=presentationDepth(bladeLength);
            if(grabTime>0){
                // Start the player's grab window only after the occupied steel
                // is placed at a usable extension on the native hand joint.
                const bool reachable=grabbable && extension>=target*.9f;
                if(reachable && !visible){
                    // With full clearance and a tracked hand, abandon a native
                    // blade that still cannot be shown after five seconds.
                    unshownTime+=dt;if(unshownTime>=5.f)grabTime=0;
                }else{
                    unshownTime=0;
                    if(reachable && visible)grabTime=std::max(0.f,grabTime-dt);
                }
                extension+=std::clamp(target-extension,0.f,1.15f*dt);
                slideSpeed=0;show();return false;
            }
            if(!inverted){
                extension=std::max(0.f,extension-.34f*dt);
                if(extension<=0)presented=false;
                slideSpeed=0;show();return false;
            }
            presented=false;
        }
        if(extension<=.0001f && slideSpeed<=0 && !inverted){extension=slideSpeed=0;show();return false;}
        const float freeSpeed=slideSpeed+acceleration*dt;
        const float next=std::copysign(std::max(0.f,std::fabs(freeSpeed)-friction*dt),freeSpeed);
        extension+=(slideSpeed+next)*(.5f*dt);slideSpeed=next;
        if(extension<=0){extension=slideSpeed=0;}
        if(extension<bladeLength){show();return false;}
        extension=bladeLength;show();
        const V arm=mul(rail.out,extension+centerOffset(bladeLength));
        flightSpeed=add(add(worldSpeed,cross(angleSpeed,arm)),mul(rail.out,slideSpeed));
        spin=angleSpeed;beforeFlight=blade;loose=true;
        pauseRail();return true;
    }
    // sweep returns false for unavailable geometry; true/fraction=1 is known
    // clear. On an unknown frame retain the last verified pose, never advance
    // under gravity through an unloaded floor. Time after a pause is not owed.
    template<class Sweep> void advance(float dt,float bladeLength,float hiltLength,Sweep&& sweep) {
        if(!loose)return;
        beforeFlight=blade;
        if(!(dt>0 && dt<=.1f && bladeLength>.1f && bladeLength<2 && hiltLength>.04f && hiltLength<.6f)){
            pauseCatch();return;
        }
        const int steps=std::clamp(static_cast<int>(std::ceil(dt*90.f)),1,9);
        const float step=dt/steps;
        for(int i=0;i<steps;++i){
            const V preGravity=flightSpeed;
            flightSpeed=add(flightSpeed,mul(gravity,step));
            float remaining=step;
            for(int bounce=0;bounce<2;++bounce){
                const Pose next=moving(remaining,bladeLength);
                Contact hit;
                if(!sweep(blade,next,bladeLength,hiltLength,hit) || !std::isfinite(hit.fraction) ||
                   hit.fraction<0 || hit.fraction>1 || (hit.fraction<1 &&
                   (!finite(hit.point)||!normal(hit.normal,hit.normal)))) {
                    if(!bounce)flightSpeed=preGravity;
                    return;
                }
                if(hit.fraction>=1){blade=next;break;}
                blade=moving(remaining*hit.fraction,bladeLength);
                if(hit.staticWorld && hit.normal.z>=.7071f){
                    const V center=add(blade.guard,mul(blade.out,centerOffset(bladeLength)));
                    const V velocity=add(flightSpeed,cross(spin,sub(hit.point,center)));
                    if(velocity.z<-.001f && dot(velocity,hit.normal)<-.001f)touchedFloor=true;
                }
                collide(hit,bladeLength,hiltLength);
                remaining*=1.f-hit.fraction;
                if(remaining<=.0001f)break;
            }
        }
    }
    // A fresh squeeze can meet a moving hilt between frames. A fist already
    // closed long before the sword passed it does not snatch a distant sword.
    bool catchHilt(V hand,bool valid,bool held,bool pressed,float dt,float hiltLength,float radius) {
        if(!loose)return false;
        if(!valid||!finite(hand)||!(dt>0&&dt<=.1f&&hiltLength>.04f&&hiltLength<.6f&&radius>0&&radius<=.3f)){
            pauseCatch();return false;
        }
        // Production clamps a stalled tick to 100 ms. The real squeeze
        // can have expired much earlier; a new squeeze may still catch here.
        if(dt>=.1f)pauseCatch();
        // Sweep only the interval ending in this press. Never grant a new
        // catch on a later held sample, even one frame after a near miss.
        const V pommel=add(blade.guard,mul(blade.out,hiltLength));
        const V nearest=contact_geometry::closestSegment(hand,blade.guard,pommel);
        bool touches=length(sub(hand,nearest))<=radius;
        if(held && pressed && !touches && haveHand && length(sub(hand,handLast))<=.03f+12.f*dt) {
            const V oldPommel=add(beforeFlight.guard,mul(beforeFlight.out,hiltLength));
            contact_geometry::Touch where;
            touches=contact_motion::articulatedCapsule(handLast,hand,radius,beforeFlight.guard,oldPommel,
                blade.guard,pommel,0.f,where)==contact_geometry::Status::Hit;
        }
        haveHand=true;handLast=hand;
        if(!held || !pressed || !touches)return false;
        seed(0);return true;
    }
};
}

