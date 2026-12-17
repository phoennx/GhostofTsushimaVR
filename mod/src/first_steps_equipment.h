#pragma once
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <initializer_list>
#include "sword.h"
#include "scabbard_pickup.h"
#include "attack.h"
#include "heavy_thrust.h"
#include "support_grip.h"
#include "bowprop.h"
#include "bow.h"
#include "fbik.h"
#include "throw.h"
#include "flame.h"
#include "melee.h"

namespace first_steps {
struct Point {float x=0,y=0,z=0;};
struct Rotation {float x=0,y=0,z=0,w=1;};
inline Point subtract(Point a,Point b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
inline Point add(Point a,Point b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
inline Point mul(Point p,float s){return {p.x*s,p.y*s,p.z*s};}
inline float dot(Point a,Point b){return a.x*b.x+a.y*b.y+a.z*b.z;}
inline Point cross(Point a,Point b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
inline float distance(Point a,Point b){const Point d=subtract(a,b);return std::sqrt(dot(d,d));}
inline Point unit(Point d,Point fallback={0,0,-1}){const float length=std::sqrt(dot(d,d));return length>.00001f?mul(d,1/length):fallback;}
inline Point rotate(Rotation q,Point p){Point v{q.x,q.y,q.z};return add(p,mul(cross(v,add(cross(v,p),mul(p,q.w))),2));}
inline Rotation multiply(Rotation a,Rotation b){
    return {a.w*b.x+a.x*b.w+a.y*b.z-a.z*b.y,a.w*b.y-a.x*b.z+a.y*b.w+a.z*b.x,
            a.w*b.z+a.x*b.y-a.y*b.x+a.z*b.w,a.w*b.w-a.x*b.x-a.y*b.y-a.z*b.z};
}
inline void copy(float (&out)[3],Point p){out[0]=p.x;out[1]=p.y;out[2]=p.z;}
inline Point point(const float (&in)[3]){return {in[0],in[1],in[2]};}
struct Hand {
    Point p;float stickX=0,stickY=0;
    bool valid=false,primary=false,upper=false,grip=false,trigger=false,stickClick=false;
    Rotation rotation{},aimRotation{};bool aimValid=false;float squeeze=-1;
    bool activeGrip=true;
    bool canGrip()const{return valid&&activeGrip;}
    Rotation aim()const{return aimValid?aimRotation:rotation;}
    float pressure()const{return squeeze>=0?squeeze:(grip?1.f:0.f);}
};
struct Sample {Hand h[2];bool wheel=false,hud=false,leftNavExercise=false,rightNavExercise=false;Point head{};};
struct Motor {float amp=0;int ms=0;};
// Same held-event policy as vrin::pulseHeld: a quieter event queues only its
// unexpired tail. Replaying the leading event would restart the OpenXR device.
struct MotorEnvelope {
    float activeAmp=0,waitingAmp=0;std::uint64_t activeUntil=0,waitingUntil=0;
    Motor step(std::uint64_t now,Motor next){
        if(next.ms>0){
            const auto end=now+next.ms;
            if(now<activeUntil&&next.amp<activeAmp){
                if(end>activeUntil&&(!waitingUntil||end>waitingUntil||next.amp>waitingAmp)){waitingAmp=next.amp;waitingUntil=end;}
            }else{activeAmp=next.amp;activeUntil=end;waitingUntil=0;return next;}
        }
        if(now>=activeUntil){
            if(now<waitingUntil){
                activeAmp=waitingAmp;activeUntil=waitingUntil;waitingUntil=0;
                return {activeAmp,int(activeUntil-now)};
            }
            activeAmp=0;activeUntil=waitingUntil=0;
        }
        return {};
    }
};
enum class Item {None,Katana,Bow,Arrow,Kunai,Bomb};
struct Flight {Item item=Item::None;Point from{},velocity{};std::uint64_t time=0;};

struct Equipment {
    sword::Cfg katana; bow::Cfg bowConfig; thr::Cfg throwing;flm::Cfg flame;
    Equipment(){katana.guardCm=16.5f;katana.rightCm=9.f;katana.leftAx=12.f;katana.tipLenCm=33.f;
        bowConfig.grabM=bowConfig.arrowGrabM=.32f;strikeConfig.minSpeed=1.8f;strikeConfig.minTravelCm=14.f;}
    sword::Sys blade; bow::Sys archery; thr::Sys pouch;flm::Sys oil;bool lit=false;
    float worldScale=1,nativeUnits=100,eyeOffset=0,eyeForward=3,eyeLeft=-3,eyeUp=0,standoffOutCm=25;
    Point localMouth{},localAxis{0,0,-1};
    // The native grip matrix has rows forward (-Z), left (-X), and up (+Y) in OpenXR.
    static Point fromGripFrame(Point p){return {-p.y,p.z,-p.x};}
    float drawnRotation[9]={1,0,0,0,1,0,0,0,1};bool capturedSword=false;
    float bladePitch=0,bladeSign=0;bool bladeForward=true;Point railAtGrab{0,0,1};
    Point bowForward{0,0,-1},bowUp{0,1,0};
    bowprop::Ax bowAttachment{{0,1,0},{1,0,0},{},1,true};
    bowprop::A bowGripTurn{{1,0,0,0,1,0,0,0,1},{}};
    bow::AimFilter bowAim;
    float bowWeight=.03f,steadyS=.14f,steadySlow=6,steadyFast=45;
    bool steadyBow=true;
    thr::Grip kunaiGrip{3,-2,0,10,-50,10},bombGrip{-1,-2,-2,0,0,0};
    float arrowUp=0,arrowBack=.01f,swingRumble=.35f,heavyRumble=.7f;int heavySwingMs=220;
    atk::ChargeHaptics chargeHaptics;
    atk::Cfg strikeConfig;atk::Intent strike;heavy_thrust::Detector thrust;
    bool supportHeld=false,supportHover=false;float supportWeight=0,steering=.5f;Point supportLine{};float supportDistance=0;
    unsigned supportGapMs=300;support_grip::Grace supportGrace;
    void resetStrikes(){strike={};thrust.reset();chargeHaptics={};supportHeld=supportHover=false;supportWeight=0;supportLine={};supportDistance=0;supportGrace={};}

    bool flameOnRail=false;Point flamePoint{};
    void bowAxes(const bowprop::Ax& axes,float x,float y,float z){
        bowAttachment=axes;
        auto& rot=bowGripTurn.R;float f[3],u[3];bowprop::rotXYZ(x,y,z,rot);
        for(int i=0;i<3;++i)bowGripTurn.t[i]=axes.grip[i]-bowprop::dot(rot+3*i,axes.grip);
        bowprop::visLocal(axes,rot,f);bowprop::visLocalDir(axes,axes.limb,rot,u);
        bowForward=unit(point(f));bowUp=unit(point(u),{0,1,0});
    }
    Point swordBasis(Point axis)const{
        Point v{drawnRotation[0]*axis.x+drawnRotation[1]*axis.y+drawnRotation[2]*axis.z,
                drawnRotation[3]*axis.x+drawnRotation[4]*axis.y+drawnRotation[5]*axis.z,
                drawnRotation[6]*axis.x+drawnRotation[7]*axis.y+drawnRotation[8]*axis.z};
        return unit(fromGripFrame(v));
    }
    void thrownPose(const Hand& hand,int side,bool back,Point& p,Point& axis,Point& across)const{
        const Point f=rotate(hand.rotation,{0,0,-1}),l=rotate(hand.rotation,{-1,0,0}),u=rotate(hand.rotation,{0,1,0});
        const float g[16]={f.x,f.y,f.z,0,l.x,l.y,l.z,0,u.x,u.y,u.z,0,hand.p.x,hand.p.y,hand.p.z,1};
        float m[16];thr::gripPlace(g,back?bombGrip:kunaiGrip,side==0,.01f,m);
        p={m[12],m[13],m[14]};axis=back?Point{m[8],m[9],m[10]}:Point{m[0],m[1],m[2]};
        across=back?Point{m[0],m[1],m[2]}:Point{m[4],m[5],m[6]};
    }
    Motor motor[2]{}; Flight flight{};std::uint64_t previousTime=0,clockBase=0;
    // Neutral adult skeleton, inverse binds 123 (head), 591 (sheath) and 592
    // (hilt). The title screen has no live character animation. Express the
    // same joint rail in OpenXR right/up/back coordinates around the eyes.
    static Point fromJoint(Point p){
        return {-.93819559f*p.x+.05307212f*p.y-.34201264f*p.z,
                 .13682380f*p.x-.85080624f*p.y-.50735432f*p.z,
                -.31791279f*p.x-.52279305f*p.y+.79096085f*p.z};
    }
    struct CarriedSheath {
        scabbard_pickup::DoubleTap trigger;
        bool carried=false;
        Point guardInGrip{},axisInGrip{},sideInGrip{},guard{},axis{},side{};
    } sheath;
    Point rail()const{return sheath.carried?sheath.axis:unit(fromJoint(localAxis));}
    Point sheathSide()const{return sheath.carried?sheath.side:Point{1,0,0};}
    Point guard()const{
        if(sheath.carried)return sheath.guard;
        const Point neutral{-12.220018f+eyeLeft,-66.401877f-eyeUp,2.835738f+eyeForward};
        return add(add(mul(add(neutral,fromJoint(localMouth)),worldScale/nativeUnits),{0,-eyeOffset,0}),
                   mul(rail(),metres(katana.guardCm)));
    }
    Point alongRail(float metres)const{return add(guard(),mul(rail(),metres));}
    // Game divides both tracking position and its rail travel by tracking
    // units per centimetre. A configured 40 cm draw stays 40 physical cm.
    static float metres(float cm){return cm*.01f;}
    void reset(){sheath={};blade={};archery={};bowAim={};pouch={};oil={};lit=false;flameOnRail=false;resetStrikes();flight={};previousTime=clockBase=0;motor[0]=motor[1]={};}
    void pulse(int h,float amp,int ms){if(unsigned(h)<2&&ms>0&&(amp>motor[h].amp||(amp==motor[h].amp&&ms>motor[h].ms)))motor[h]={amp,ms};}
    void grab(int h,int ms){pulse(h,1.f,std::max(120,ms));}
    void charge(std::uint64_t now,unsigned event,int phase,std::uint64_t began,int duration){
        const auto p=chargeHaptics.step(now,event,phase,began,duration,heavyRumble);
        for(int h=0;h<2;++h)if(p.mask&(1<<h))pulse(h,p.amplitude,p.ms);
    }
    float interval(std::uint64_t now){
        const float dt=previousTime&&now>=previousTime?float(now-previousTime)*.001f:0;
        previousTime=now;if(!clockBase)clockBase=now;
        return std::min(dt,.1f);
    }
    // Navigation, practice prerequisites and missing tracking can bypass an
    // item's step. Still consume squeezes so none are replayed on resumption.
    void skipGrabs(const Sample& s){
        for(int h=0;h<2;++h){
            const auto& hand=s.h[h];
            const bool ok=hand.canGrip();
            const float g=hand.pressure();
            grab_zone::sample(blade.gripWas[h],ok,g,katana.gripOn,katana.gripOff,true);
            grab_zone::sample(archery.gripWas[h],ok,g,bowConfig.gripOn,bowConfig.gripOff);
            grab_zone::sample(pouch.h[h].gripWas,ok,g,throwing.gripOn,throwing.gripOff);
        }
        blade.sampleSupport(s.h[0].canGrip(),s.h[0].pressure());
        grab_zone::sample(oil.gripWas,s.h[0].canGrip(),s.h[0].pressure(),flame.gripOn,flame.gripOff);
    }
    Point hiltPickup()const{
        const float eye[3]{},f[3]={0,0,-1};
        float p[3];katana.hiltZone.centerM(eye,f,p);return point(p);
    }
    void swordTick(const Sample &s,float dt,bool inhibit=false){
        sword::In in{};sword::Out out{};
        copy(in.mouth,alongRail(-metres(katana.guardCm)));copy(in.axis,rail());
        in.dt=dt;in.unitsPerCm=metres(1);in.noDraw=inhibit;in.carrySheath=sheath.carried;
        if(katana.hiltZone.enabled() && !sheath.carried)
            in.roomHiltCm=100.f*distance(s.h[1].p,hiltPickup());
        for(int h=0;h<2;h++){in.valid[h]=s.h[h].canGrip();in.grip[h]=s.h[h].pressure();copy(in.hand[h],s.h[h].p);}
        const bool alreadyOn=blade.onHilt;blade.step(in,katana,out);
        if(blade.onHilt&&!alreadyOn){
            const auto q=s.h[1].rotation;railAtGrab=rotate({-q.x,-q.y,-q.z,q.w},rail());
        }
        for(int h=0;h<2;h++)if(out.pulseHand[h]){
            if((h==1&&blade.onHilt)||(h==0&&blade.onSheath))grab(h,out.pulseMs[h]);
            else pulse(h,out.pulseAmp[h],out.pulseMs[h]);
        }
    }
    void carrySheathTick(const Sample& s,float dt,std::uint64_t now){
        const auto& left=s.h[0];
        if(sheath.carried&&left.canGrip()&&left.pressure()<katana.gripOff){
            sheath={};
            blade.reset();
        }
        if(sheath.carried&&!left.canGrip()){blade.pauseGeometry();return;}
        if(sheath.carried){
            sheath.guard=add(left.p,rotate(left.rotation,sheath.guardInGrip));
            sheath.axis=rotate(left.rotation,sheath.axisInGrip);
            sheath.side=rotate(left.rotation,sheath.sideInGrip);
        }
        swordTick(s,dt,!sheath.carried);
        if(sheath.carried)return;
        if(!sheath.trigger.step(blade.onSheath&&left.canGrip(),left.trigger,now))return;
        const Rotation inverse{-left.rotation.x,-left.rotation.y,-left.rotation.z,left.rotation.w};
        sheath.guard=guard();sheath.axis=rail();sheath.side=sheathSide();
        sheath.guardInGrip=rotate(inverse,subtract(sheath.guard,left.p));
        sheath.axisInGrip=rotate(inverse,sheath.axis);sheath.sideInGrip=rotate(inverse,sheath.side);
        sheath.carried=true;
        pulse(0,.45f,35);
    }
    Point unsteeredHandle(const Hand& right)const{
        if(capturedSword)return rotate(right.rotation,swordBasis(localAxis));
        if(!bladeForward)return rotate(right.rotation,railAtGrab);
        const float angle=bladePitch*.01745329252f;
        const float sign=bladeSign<0?-1.f:1.f;
        return rotate(right.rotation,{0,-std::sin(angle)*sign,std::cos(angle)*sign});
    }
    fbik::Rot supportRotation(Point handle)const{
        if(supportWeight<=0||supportDistance<=.04f||steering<=0)return {{1,0,0,0,1,0,0,0,1}};
        // Adult twoSteer soft-limits the turn and blends it over the 150 ms grab.
        const float angle=std::acos(std::clamp(dot(handle,supportLine),-1.f,1.f));
        const float limit=angle<=.96f?angle:.96f+.61f*(1.f-std::exp(-((angle-.96f)/.61f)));
        const float fade=std::clamp((supportDistance-.04f)/.02f,0.f,1.f)*(.5f-.5f*std::cos(supportWeight*3.14159265f));
        float a[3],b[3];copy(a,handle);copy(b,supportLine);
        return fbik::scaled(fbik::arc(a,b),(angle>.0001f?limit/angle:1.f)*fade*steering);
    }
    Point steer(Point vector,const Hand& right)const{
        if(supportWeight<=0)return vector;
        float v[3],out[3];copy(v,vector);fbik::rotv(supportRotation(unsteeredHandle(right)),v,out);
        return point(out);
    }
    Point heldHandle(const Hand& right)const{return steer(unsteeredHandle(right),right);}
    Point heldSide(const Hand& right)const{
        return steer(rotate(right.rotation,capturedSword?swordBasis({1,0,0}):Point{1,0,0}),right);
    }
    int strikeTick(const Sample& s,float dt,std::uint64_t now){
        const auto &left=s.h[0],&right=s.h[1];
        blade.sampleSupport(left.canGrip(),left.pressure());
        if(!right.canGrip()||(katana.releaseHome&&right.pressure()<katana.gripOff)){resetStrikes();return -1;}
        const Point unsteered=unsteeredHandle(right),between=subtract(left.p,right.p);
        const float along=dot(between,unsteered),side=distance(between,mul(unsteered,along));
        const bool inHilt=left.canGrip()&&side<.12f&&along>.04f&&along<.30f;
        if(inHilt&&!supportHover&&!supportHeld)pulse(0,.12f,10);
        supportHover=inHilt;
        if(!supportHeld&&inHilt&&blade.supportPressed){supportHeld=true;supportGrace={};pulse(0,.5f,25);}
        else if(supportHeld){
            support_grip::Sample sample{};sample.squeezeActive=left.canGrip();sample.squeeze=left.pressure();
            sample.leftTracked=left.canGrip();sample.rightTracked=true;sample.separationCm=100.f*distance(left.p,right.p);
            const auto why=support_grip::reason(sample,true,false,false,left.canGrip(),true,true,true);
            if(supportGrace.update(why,now,supportGapMs).end!=support_grip::Reason::None)supportHeld=false;
        }
        supportWeight=std::clamp(supportWeight+(supportHeld?dt:-dt)/.15f,0.f,1.f);
        supportDistance=left.valid?distance(left.p,right.p):0.f;supportLine=unit(between,unsteered);
        const bool two=supportWeight>.5f;
        if(two&&!left.valid){strike.n=0;strike.motionAt=0;thrust.reset();return -1;}
        // These are the two distinct inputs used in swd::blade: body-relative
        // controller tip for a stroke, actual visible blade direction for a thrust.
        float lp[3],rp[3],q[]={right.rotation.x,right.rotation.y,right.rotation.z,right.rotation.w},head[3]{};
        copy(lp,left.p);copy(rp,right.p);
        const atk::V3 grips[]={atk::relativeGrip(lp,head),atk::relativeGrip(rp,head)};
        const auto tip=atk::relativeTip(rp,q,head,katana.tipLenCm);
        const auto forward=mul(heldHandle(right),-1.f);
        const atk::V3 axis{forward.x,-forward.z,forward.y};
        const auto stab=thrust.step(now,grips[1],axis,true,strike.charge==2);
        const auto event=strike.step(now,tip,grips,two,right.trigger?1.f:0.f,strikeConfig,true,stab.thrust);
        charge(now,event,strike.charge,strike.chargeAt,strikeConfig.chargeMs);
        if(!(event&atk::E_SWING))return -1;
        const int kind=strike.strikeKind();
        if(kind>0){pulse(0,1,heavySwingMs);pulse(1,1,heavySwingMs);}else pulse(1,swingRumble,30);
        return kind;
    }
    Point heldGuard(const Hand& right)const{return subtract(right.p,mul(heldHandle(right),metres(sword::Sys::rightT(katana)-katana.guardCm)));}
    static Point markerTop(){return {0,.17f,-.48f};}
    static Point markerBottom(){return {0,-.33f,-.48f};}
    float crossingDegrees=20,holdContact=.20f;
    bool crossesMarker(const Hand &r)const{
        if(!r.valid||r.pressure()<=.3f)return false;
        const Point guard=heldGuard(r),axis=heldHandle(r),tip=subtract(guard,mul(axis,metres(katana.bladeCm)));
        if(std::fabs(axis.y)>std::cos(crossingDegrees*.01745329252f))return false;
        auto v=[](Point p){return melee::v3(p.x,p.y,p.z);};float a,b;
        return melee::segSeg(v(guard),v(tip),v(markerTop()),v(markerBottom()),a,b)<=holdContact*holdContact;
    }
    bool flameTick(const Sample& s,std::uint64_t now){
        const auto &l=s.h[0],&r=s.h[1];
        flameOnRail=false;
        if(!l.canGrip()||!r.canGrip()){oil.cancel();return false;}
        flm::In in{};in.handOk=true;in.drawnInRight=blade.state==sword::S_DRAWN;
        in.available=true;in.lit=lit;in.grip=l.pressure();in.t=now;
        const auto guard=heldGuard(r);copy(in.hand,mul(l.p,100));copy(in.guard,mul(guard,100));
        copy(in.tip,mul(subtract(guard,mul(heldHandle(r),metres(katana.bladeCm))),100));
        flm::Out out{};oil.step(in,flame,out);
        flameOnRail=out.onRail;if(flameOnRail)flamePoint=mul(point(out.railPos),.01f);
        pulse(0,out.pulseL,out.ignite?60:20);pulse(1,out.pulseR,40);
        if(out.ignite)lit=true;
        return out.ignite;
    }
    void bowInput(const Sample &s,float dt,bow::In &in)const{
        in.headQ[3]=1;in.allowed=in.haveBow=true;in.arrows=1;in.dt=dt;
        for(int h=0;h<2;h++){in.valid[h]=s.h[h].canGrip();in.grip[h]=s.h[h].pressure();copy(in.hand[h],s.h[h].p);}
        in.fwdOk=in.upOk=s.h[0].valid;
        copy(in.bowFwd,rotate(s.h[0].aim(),bowForward));copy(in.bowUp,rotate(s.h[0].aim(),bowUp));
    }
    Point shoulder(int h)const{bow::In in{};in.headQ[3]=1;float xyz[3];bow::shoulder(in,bowConfig,h,xyz);return point(xyz);}
    Point stringRest(const Hand& hand)const{return subtract(hand.p,mul(rotate(hand.aim(),bowForward),bowConfig.braceM));}
    Point arrowTail(const Hand& hand)const{return add(hand.p,rotate(hand.aim(),{0,arrowUp,arrowBack}));}
    bool heldBowModel(const Hand& left,bowprop::A& pose)const{
        float f[3],u[3],p[3];
        copy(f,rotate(left.aim(),{0,0,-1}));copy(u,rotate(left.aim(),{0,1,0}));copy(p,left.p);
        auto axes=bowAttachment;axes.s=.01f*worldScale;
        if(!bowprop::aimPose(axes,f,u,p,pose))return false;
        pose=bowprop::mul(pose,bowGripTurn);
        if(archery.arrow==bow::A_NOCKED&&bowAim.ready){
            float current[3];copy(current,rotate(left.aim(),bowForward));
            const auto turn=fbik::arc(current,bowAim.direction);
            bowprop::A pivot{};
            for(int i=0;i<9;++i)pivot.R[i]=turn.m[i];
            for(int i=0;i<3;++i)pivot.t[i]=p[i]-bowprop::dot(turn.m+3*i,p);
            pose=bowprop::mul(pivot,pose);
        }
        return true;
    }
    bool bowTick(const Sample &s,float dt,std::uint64_t now){
        // A reported tracking loss is neither an opened grip nor a fired arrow.
        if(!s.h[0].canGrip()||(archery.arrow!=bow::A_NONE&&!s.h[1].canGrip())){skipGrabs(s);return false;}
        bow::In in{};bowInput(s,dt,in);bow::Out out{};const bool held=archery.bowSt==bow::B_HELD;archery.step(in,bowConfig,out);
        if(out.pulseHand>=0){
            if(!held&&archery.bowSt==bow::B_HELD)grab(out.pulseHand,out.pulseMs);else pulse(out.pulseHand,out.pulseAmp,out.pulseMs);
            if(out.pulseBoth)pulse(1-out.pulseHand,out.pulseAmp,out.pulseMs);
        }
        if(out.fired){
            const Point aim=bowAim.ready?point(bowAim.direction):point(in.bowFwd);
            flight={Item::Arrow,add(s.head,s.h[0].p),mul(aim,9.f),now};
        }
        if(archery.bowSt==bow::B_HELD){
            float line[3];bow::aimLine(archery.arrow,in.hand[0],in.hand[1],in.bowFwd,.05f,line);
            bowAim.step(line,dt,bowWeight,steadyBow&&archery.arrow==bow::A_NOCKED,steadyS,steadySlow,steadyFast);
        }else bowAim.ready=false;
        return out.fired;
    }
    Point pouchLocation(bool back)const{
        thr::In in{};in.headQ[3]=1;float p[3];if(back)thr::pouchPoint(in,throwing,p);else thr::hipPoint(in,throwing,p);return point(p);
    }
    bool throwTick(const Sample &s,std::uint64_t now,bool back){
        thr::In in{};in.headQ[3]=1;in.allowed=true;
        in.t=float(now-clockBase)*.001f;
        in.kunai=back?0:1;in.quickKind=thr::QK_KUNAI;in.quickCount=in.kunai;
        in.gadgetKind=back?1:0;in.gadgetCount=back?1:0;
        if(back){in.gadgetList[0]=1;in.gadgetN=1;}
        for(int h=0;h<2;h++){
            if(pouch.h[h].held!=thr::NONE&&!s.h[h].canGrip()){
                // The release estimator must not bridge a missing pose.
                pouch.h[h].n=0;pouch.h[h].peakIdx=-1;skipGrabs(s);return false;
            }
            const auto &hand=s.h[h];in.valid[h]=hand.canGrip();in.handFree[h]=true;in.grip[h]=hand.pressure();
            copy(in.hand[h],hand.p);in.handQ[h][0]=hand.rotation.x;in.handQ[h][1]=hand.rotation.y;
            in.handQ[h][2]=hand.rotation.z;in.handQ[h][3]=hand.rotation.w;
        }
        const bool previousHeld[2]={pouch.h[0].held!=thr::NONE,pouch.h[1].held!=thr::NONE};
        thr::Out out{};pouch.step(in,throwing,nullptr,0,out);
        for(int h=0;h<2;h++)if(out.pulse[h]){
            if(!previousHeld[h]&&pouch.h[h].held!=thr::NONE)grab(h,out.pulseMs[h]);
            else pulse(h,out.pulseAmp[h],out.pulseMs[h]);
        }
        if(out.threw)flight={out.kind==thr::KUNAI?Item::Kunai:Item::Bomb,add(s.head,point(out.from)),mul(point(out.dir),out.speed),now};
        return out.threw;
    }
};
}
