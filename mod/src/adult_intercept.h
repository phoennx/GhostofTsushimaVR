#pragma once
#include "blade_contact_pose.h"

// One adult Jin guard, one incoming swing. The native game asks repeatedly,
// sometimes all the way from the wind-up to the blow. An early overlap is
// evidence at its own time only. Waiting in a good guard needs no hand speed.
namespace adult_intercept {
using namespace melee;
using blade_contact::Steel;
// Incoming adult steel only. This is not offensive reach, sweep spacing,
// a longer blade, or extra history for a previous collision.
constexpr float guardMarginCm=2.f;
struct Witness {
    bool valid=false, weaponKnown=false, crossed=false, glanced=false, held=false, continuous=false;
    // A held follow-through can sustain a block but never create or upgrade
    // a parry. Keep the current separation distinct from the crossing.
    bool following=false, central=false, measured=false, closing=false, edgeGuard=false;
    uint64_t preciseFollowAt=0;
    float distanceCm=-1,gapCm=-1,preciseFollowCm=-1;
    uint64_t ageMs=0,chain=0;
    int64_t sample=0,previousSample=0;
    Steel player{},previousPlayer{},opposing{};
    float hiltLength=0;
    bool nearGuard=false,hilt=false,outer=false;
    // Eligible only at damage time. This cannot start a crossing, feed a
    // motion grade, suppress an outgoing attack or follow a withdrawn blade.
    bool junction=false;
    uint64_t acrossAt=0,approachAt=0;
    int64_t withdrawalSample=0;
    float hiltGapCm=-1;
    // Only the damaging callback formats these diagnostics. Coordinates
    // are relative to Jin and the attacker, never an XR/world recording.
    float aheadCm=0,sideCm=0,heightCm=0,absoluteCos=1;
    // Filled only on the returned query, never used to grade contact.
    int driveAge=-1,tipAge=-1,weaponRole=-2;
    const char *queryReason=nullptr; // static text on the returned copy only
    bool pairedPose=false,activeGrip=false,afterDrive=false;
    // A large change in the world hilt can break a sweep even while
    // tracking the same draw. These identify an already measured contact.
    uint64_t draw=0;
    uint32_t instance=0,generation=0;
    // Geometry alone never supplies a defensive outcome. redirect is set
    // only on the returned witness after the paired motion passed timing.
    Steel previousOpposing{};
    V3 previousHero{},previousAttacker{};
    bool pairedWeapon=false,redirect=false,measuredGrip=false;
    int redirectRole=-1;
    float redirectGapCm=-1,redirectSpeed=0;
    uint64_t redirectAt=0,redirectAgeMs=0;
    bool directMargin() const {return nearGuard && gapCm<=10.f+guardMarginCm;}
    bool stopsBlow() const {return held || nearGuard;}
};
struct Swing {
    uintptr_t actor=0;
    uint64_t attack=0,first=0,occurrence=0;
    uint32_t generation=0;
    const void *component=nullptr;
    uint32_t instance=0;
    bool delayed=false; // a damage callback after the native queries stopped
    bool same(const Swing& other)const{
        return actor && attack && first && actor==other.actor && attack==other.attack &&
               first==other.first && occurrence==other.occurrence && generation==other.generation &&
               component==other.component && instance==other.instance;
    }
};
// The ordinary block decision happens before the game's HP receiver.
// Carry only this HitProc's targeted, live guard posture through the native
// call. A nested hit has its own scope. Neither a proposal nor a miss
// without HP loss suppresses any attack.
struct MissedGuard {
    static inline thread_local MissedGuard *active=nullptr;
    MissedGuard *parent;
    Swing swing{};
    uint64_t at=0,scene=0,draw=0,chain=0;
    uint32_t world=0;
    MissedGuard():parent(active){active=this;}
    ~MissedGuard(){active=parent;}
    MissedGuard(const MissedGuard&)=delete;
    MissedGuard& operator=(const MissedGuard&)=delete;
    void observe(const Swing& s,const Witness& w,uint64_t now,uint64_t epoch,uint32_t map){
        if(!s.same(s) || s.delayed || !s.component || !s.instance || !s.generation ||
           !s.occurrence || !w.valid || !w.continuous || !w.weaponKnown || w.weaponRole==-1 ||
           !w.draw || !w.chain || w.instance!=s.instance || w.generation!=s.generation ||
           w.glanced || w.stopsBlow() || w.junction || w.preciseFollowAt ||
           !(w.absoluteCos>=0.f && (w.absoluteCos<=.8f ||
             (w.absoluteCos<=.906308f && w.hiltGapCm>=0.f && w.hiltGapCm<=45.f)) && w.heightCm>=80.f && w.heightCm<=205.f &&
             w.aheadCm>=10.f && w.aheadCm<=105.f && fabsf(w.sideCm)<=40.f))return;
        // The tracked blade was across the attack lane before impact.
        // Pointing the tip into the target or swinging down at the feet
        // does not establish a defensive hold.
        const auto blade=sub(w.player.tip,w.player.guard);
        const auto prior=sub(w.previousPlayer.tip,w.previousPlayer.guard);
        if(!(dot(prior,blade)>0.f && blade.z>=-.35f*len(blade)))return;
        swing=s;at=now;scene=epoch;world=map;draw=w.draw;chain=w.chain;
    }
};
// A hilt step past 40 cm starts a new chain. At a 48 Hz game tick on a 72 Hz
// headset one tick spans 14 or 28 ms, so a fast parry crosses that limit on
// the long ones only: the .289 log has 41 to 56 cm raw controller steps in
// 27.8 ms. Allow what a hand can cover, by sample time, never by poll time.
constexpr float handStepCm=40.f;
constexpr int64_t handLinkNs=45000000;
inline float handReachCm(int64_t ns){
    if(ns<=0 || ns>handLinkNs)return handStepCm;
    return fminf(75.f,fmaxf(handStepCm,float(ns)*2.2e-6f)); // 22 m/s
}
struct Frame {
    blade_contact::Stamp stamp{};
    Steel blade{};
    uint64_t readAt=0, trackedAt=0, chain=0;
    float hilt=0; // guard to pommel, world units
    uint64_t draw=0;
    // The chain this one continues, if only a plausible hand step ended it.
    // Zero after lost tracking, a turn, a recenter or a teleport.
    uint64_t linked=0;
};
struct Observation {
    Swing swing{};
    Frame hand{};
    V3 hero{},attacker{};
    Steel enemy{};
    bool known=false;
    uint64_t at=0;
    int gripRole=-2; // -2 no role needed, -1 unpublished, 0 observed unknown, 1 single, 2 pole, 3 mounted main sword
    uint64_t queryTick=0;
    uintptr_t second=0;
    Steel alternate{};
};
struct Rules {
    float units, gapCm, crossDeg;
    uint64_t graceMs;
    uint64_t followMs=0;
    uint64_t leadMs=0;
    bool watchArrival=true;
};
inline V3 mix(V3 a,V3 b,float t){return add(a,mul(sub(b,a),t));}
inline Steel mix(const Steel& a,const Steel& b,float t){
    return {mix(a.guard,b.guard,t),mix(a.tip,b.tip,t)};
}
inline float travel(const Steel& a,const Steel& b){
    return fmaxf(len(sub(a.guard,b.guard)),len(sub(a.tip,b.tip)));
}
inline bool transverse(const Steel& a,const Steel& b,float angle) {
    const V3 x=sub(a.tip,a.guard),y=sub(b.tip,b.guard);
    const float scale=len(x)*len(y);
    return scale>0 && fabsf(dot(x,y))<=scale*cosf(angle*.01745329252f);
}

// Physical defense only. The separate steel segment in Witness::player
// remains the entire input to line estimates and offensive reach.
inline Steel guardSpan(const Steel& steel,float hilt){
    if(!(hilt>0))return steel;
    const V3 back=sub(steel.guard,steel.tip);
    const float length=len(back);
    return length>0?Steel{add(steel.guard,mul(back,hilt/length)),steel.tip}:steel;
}
// A linear tip chord shortens a turning blade. Preserve the measured
// length along the interpolated axis. Opposite axes never form a sweep.
inline Steel between(const Steel& a,const Steel& b,float t){
    const auto chord=mix(a,b,t);
    const auto axis=sub(chord.tip,chord.guard);
    const float n=len(axis);
    if(!(n>0))return chord;
    const float start=len(sub(a.tip,a.guard));
    const float length=start+(len(sub(b.tip,b.guard))-start)*t;
    return {chord.guard,add(chord.guard,mul(axis,length/n))};
}

// Only steel between the attacker and Jin can stop a blow. For a missing
// weapon pose require the middle of the katana across the current chest
// line. A known weapon passing to one side always has the final say.
constexpr float outstretchedCm=95.f;
struct PhysicalContact {
    float enemyPart=0;
    bool hilt=false,outer=false;
    float pommelPart=-1;
};
inline bool touches(const Steel& blade,const Steel& weapon,V3 hero,V3 attacker,
                    const Rules& r,bool proxy,V3& point,bool& slide,float& distanceCm,float margin=0.f,
                    float hilt=0,PhysicalContact *direct=nullptr) {
    const float cm=.01f*r.units;
    const float radius=cm*(fminf(r.gapCm,proxy?7.f:20.f)+margin);
    float s=0,t=0;
    const auto span=guardSpan(blade,hilt);
    const float d2=segSeg(span.guard,span.tip,weapon.guard,weapon.tip,s,t);
    if(!(d2<=radius*radius))return false;
    if(!transverse(blade,weapon,proxy?fmaxf(35.f,r.crossDeg):r.crossDeg)){
        slide=!proxy;return false;
    }
    // Keep the cap length proportional to the actual blade. The old
    // guard-to-steel joint is now an interior point on a physical grip.
    // A spear point itself may strike anywhere across the player's steel.
    if(proxy){
        if(s<.14f || s>.86f)return false;
    }else if(d2>9.f*cm*cm){
        const float length=len(sub(blade.tip,blade.guard));
        const float cap=hilt>0?.04f*length/(length+hilt):.04f;
        if(s<cap || s>1.f-cap){
            if(direct && hilt>0 && s<cap)direct->pommelPart=t;
            return false;
        }
    }
    const V3 p=mix(span.guard,span.tip,s);
    V3 line=sub(attacker,hero);line.z=0;
    const float length=len(line),along=dot(sub(p,hero),line);
    if(!(length>10.f*cm && along>0 && along<length*length))return false;
    const V3 local=sub(p,hero);
    // Crossings out beside the combatants, below their feet or high above
    // their heads are incidental, even when the two segments touch.
    const float side=fabsf(local.x*line.y-local.y*line.x);
    // A guard beside an outstretched arm may sit almost level
    // with Jin. Keep the original front limit across his body.
    const bool level=along<10.f*cm*length;
    if(level && side<=32.f*cm*length)return false;
    const bool outer=level || side>65.f*cm*length;
    // Up to a further torso half-width for an extended guard, only
    // within 5 cm and with independent inward motion proved by Across.
    if((outer && (!direct || side>outstretchedCm*cm*length || d2>25.f*cm*cm)) ||
       local.z<10.f*cm || local.z>235.f*cm)return false;
    // A joint-derived weapon can be offset from the visible steel. Apply
    // the player's larger hold tolerance only in the way of an incoming
    // strike. An outstretched blade beside the body still needs real contact.
    if(d2>(10.f+margin)*(10.f+margin)*cm*cm && (fabsf(local.x*line.y-local.y*line.x)>32.f*cm*length ||
       local.z<48.f*cm || local.z>205.f*cm))return false;
    if(direct)*direct={t,hilt>0 && dot(sub(p,blade.guard),sub(blade.tip,blade.guard))<0,outer};
    point=local;distanceCm=sqrtf(d2)/cm;return true;
}
// Keep the same 3 cm cap when checking an old guard point. The wider
// lateral hold must not follow the player past the end of the grip.
inline bool spansPoint(const Steel& span,V3 point,float cm,bool grip){
    const auto offset=sub(point,span.guard);
    if(grip && dot(offset,sub(span.tip,span.guard))<0)return dot(offset,offset)<=9.f*cm*cm;
    float s,t;
    return segSeg(span.guard,span.tip,point,point,s,t)<=144.f*cm*cm;
}
// Defending a *place* after a real crossing. Never reconstruct a contact by
// comparing unrelated samples or simply waiting at the side of the attacker.
inline bool covered(const Steel& blade,V3 point,V3 hero,V3 enemy,float cm,float degrees,bool grip=false) {
    V3 axis=sub(enemy,hero);axis.z=0;
    const float span=len(axis);
    if(!(span>10.f*cm && point.z>=48.f*cm && point.z<=205.f*cm))return false;
    const float ahead=dot(point,axis);
    if(ahead<10.f*cm*span || ahead>=span*span ||
       fabsf(point.x*axis.y-point.y*axis.x)>32.f*cm*span)return false;
    const V3 target=add(hero,point);
    return transverse(blade,{hero,enemy},degrees) && spansPoint(blade,target,cm,grip);
}
// A descending blade can be nearest to the pommel while also reaching
// the hand above it. Check the inboard grip itself. Only a measured
// incoming sword closing in world and body space can qualify. This is a
// damage-time block only, never a crossing, parry or retained contact.
inline bool arrivingAtGrip(const Observation& prev,const Observation& o,
                           const Rules& r,float radius) {
    if(o.gripRole!=3 || prev.gripRole!=3 || o.second || prev.second ||
       prev.swing.delayed || o.at<=prev.at || o.at-prev.at>65)return false;
    const auto &b=o.hand.blade;
    const float cm=.01f*r.units,ms=float(o.at-prev.at);
    const float inset=.04f*len(sub(b.tip,b.guard));
    if(o.hand.hilt<=inset || travel(prev.enemy,o.enemy)>cm*3.5f*ms ||
       !transverse(b,o.enemy,r.crossDeg))return false;
    const auto grip=guardSpan(b,o.hand.hilt-inset);
    const auto delta=sub(o.hero,prev.hero);
    const Steel old{add(prev.hand.blade.guard,delta),add(prev.hand.blade.tip,delta)};
    if(travel(old,b)>cm*(1.f+.16f*ms))return false;
    float u,v;
    const float d=sqrtf(segSeg(grip.guard,b.guard,o.enemy.guard,o.enemy.tip,u,v));
    if(!(u<.001f && v>0.f && v<1.f && d<=radius*cm &&
         covered(grip,sub(grip.guard,o.hero),o.hero,o.attacker,cm,r.crossDeg,true)))return false;
    // Compare against the same guarded segment, so advancing into a
    // still sword or moving both actors together cannot qualify.
    const auto gap=[&](V3 move){
        float a,beta;
        return sqrtf(segSeg(grip.guard,b.guard,add(prev.enemy.guard,move),
                            add(prev.enemy.tip,move),a,beta));
    };
    return fminf(gap({}),gap(delta))>=d+.25f*ms*cm;
}
// A damage query can arrive one animation sample before the weapon pose.
// Recover a block only when the weapon itself is closing quickly on steel
// that is already held in front of the body. Advancing the player into a
// static weapon, projecting a controller, or extrapolating a turn is unsafe.
inline bool closingOnGuard(const Observation& prev,const Observation& o,const Rules& r,
                           float gapCm) {
    if(!r.leadMs || gapCm<=r.gapCm || gapCm>r.gapCm+10.f ||
       o.at<=prev.at || o.at-prev.at>65)return false;
    const auto& b=o.hand.blade;
    const float cm=r.units*.01f,dt=float(o.at-prev.at);
    const V3 delta=sub(o.hero,prev.hero);
    const Steel prior{add(prev.hand.blade.guard,delta),add(prev.hand.blade.tip,delta)};
    if(travel(prior,b)>cm*(1.f+.16f*dt))return false;
    const auto& e=o.enemy;
    if(!transverse(b,e,r.crossDeg))return false;
    float u=0,v=0;
    const float before=sqrtf(segSeg(b.guard,b.tip,prev.enemy.guard,prev.enemy.tip,u,v))/cm;
    // Require the weapon itself to close AND the gap relative to Jin
    // to shrink. Shared translation cannot create a projected contact.
    const Steel relative{add(prev.enemy.guard,delta),add(prev.enemy.tip,delta)};
    const float priorGap=sqrtf(segSeg(b.guard,b.tip,relative.guard,relative.tip,u,v))/cm;
    if(fminf(before,priorGap)-gapCm<.25f*dt)return false;
    const float speed=fmaxf(travel(prev.enemy,e),travel(relative,e))/cm;
    if(!(speed>.01f && speed<=dt*3.5f))return false;
    const float t=1.f+fminf(float(r.leadMs)/dt,14.f/speed);
    const auto projected=mix(relative,e,t);
    bool slide=false;V3 point{};float gap=0;
    return touches(b,projected,o.hero,o.attacker,r,false,point,slide,gap) &&
        covered(b,point,o.hero,o.attacker,cm,r.crossDeg);
}

// Side cuts need not advance along the attacker-to-hero axis. Only a
// measured crossing of a weapon moving toward Jin can establish this
// hold. Follow the same material point on that weapon in both world and
// player-relative coordinates. A player step alone cannot establish it.
struct Across {
    uint64_t at=0;
    V3 local{},world{},relative{},toward{},weaponAxis{},forward{},attackerAt{};
    float part=0,furthest=0,furthestLocal=0,closest=0,closestLocal=0;
    float gap=0;bool hilt=false;
    bool protectedBy(const Steel& blade,V3 hero,V3 attacker,float cm,float degrees)const{
        V3 axis=sub(attacker,hero);axis.z=0;
        const float span=len(axis),ahead=dot(local,axis);
        const float side=fabsf(local.x*axis.y-local.y*axis.x);
        if(!(span>10*cm && ahead>0 && ahead<span*span && side<=outstretchedCm*cm*span &&
             (ahead>=10*cm*span || side>32*cm*span)))return false;
        const auto p=add(hero,local);
        return transverse(blade,{{},weaponAxis},degrees) && spansPoint(blade,p,cm,hilt);
    }
    // Only motion shared by both bodies can translate an absolute
    // retreat test. One actor stepping never supplies the correction.
    static float sharedDepth(V3 player,V3 attacker,V3 axis){
        const float a=dot(player,axis),b=dot(attacker,axis);
        return a*b>0?(a>0?fminf(a,b):fmaxf(a,b)):0.f;
    }
    bool start(const Observation& prev,const Observation& o,const Steel& weapon,
               V3 hero,V3 attacker,V3 point,float u,uint64_t when,float cm,bool outer){
        if(o.at<=prev.at || o.at-prev.at>65 || o.swing.delayed ||
           prev.gripRole!=o.gripRole || o.gripRole==-1)return false;
        const auto a=mix(prev.enemy.guard,prev.enemy.tip,u);
        const auto b=mix(o.enemy.guard,o.enemy.tip,u);
        const auto move=sub(b,a),relativeMove=sub(move,sub(o.hero,prev.hero));
        V3 axis=sub(attacker,hero);axis.z=0;
        const float span=len(axis);
        if(!(span>10*cm))return false;
        axis=mul(axis,1.f/span);
        const V3 origin=sub(a,prev.hero);
        V3 inward=sub(mul(axis,dot(origin,axis)),origin);
        inward.z+=fminf(155*cm,fmaxf(75*cm,origin.z));
        const float side=len(inward),dt=float(o.at-prev.at);
        if(!(side>10*cm && len(move)<=3.5f*cm*dt))return false;
        inward=mul(inward,1.f/side);
        const float minimum=.25f*cm*dt;
        if(!(dot(move,inward)>=minimum && dot(relativeMove,inward)>=minimum)){
            // With arms forward a curved cut can close mainly in depth
            // at contact. Require the weapon to be turning inward, with
            // enough speed at this exact point, and closing on the torso
            // in both frames. A translating shaft beside Jin cannot qualify.
            const V3 oldAxis=sub(prev.enemy.tip,prev.enemy.guard);
            const V3 newAxis=sub(o.enemy.tip,o.enemy.guard);
            const float oldLength=len(oldAxis),newLength=len(newAxis);
            if(!(oldLength>0 && newLength>0 && dot(move,inward)>0 &&
                 dot(relativeMove,inward)>0))return false;
            const V3 rotation=mul(sub(mul(newAxis,oldLength/newLength),oldAxis),u);
            const V3 chest=sub(mul(inward,side),mul(axis,dot(origin,axis)));
            const float range=len(chest);
            if(!(len(rotation)>=minimum && dot(rotation,inward)>0 && dot(rotation,axis)<0 &&
                 dot(move,chest)>=minimum*range && dot(relativeMove,chest)>=minimum*range))return false;
        }
        // A weapon swinging out and away cannot bank a side hold.
        const float common=sharedDepth(sub(o.hero,prev.hero),sub(o.attacker,prev.attacker),axis);
        const auto absolute=sub(move,mul(axis,common));
        if(dot(absolute,axis)>5*cm || dot(relativeMove,axis)>5*cm)return false;
        if(outer){
            // A glancing brush can move laterally inward while moving
            // farther from Jin. Test its direction even on short ticks.
            const V3 body=sub({0,0,fminf(155*cm,fmaxf(75*cm,point.z))},point);
            if(dot(absolute,body)<=0 || dot(relativeMove,body)<=0)return false;
        }
        at=when;local=point;part=u;toward=inward;forward=axis;attackerAt=attacker;
        world=mix(weapon.guard,weapon.tip,u);relative=sub(world,hero);
        weaponAxis=sub(weapon.tip,weapon.guard);
        return true;
    }
    bool follow(const Observation& o,const Steel& blade,const Rules& r){
        const float cm=.01f*r.units;
        if(!at)return false;
        const auto p=mix(o.enemy.guard,o.enemy.tip,part);
        const float worldMove=dot(sub(p,world),toward);
        const float localMove=dot(sub(sub(p,o.hero),relative),toward);
        const auto heroAt=sub(world,relative);
        const float depth=dot(sub(p,world),forward)-
            sharedDepth(sub(o.hero,heroAt),sub(o.attacker,attackerAt),forward);
        const float localDepth=dot(sub(sub(p,o.hero),relative),forward);
        // A cut that left the vertical combat band while still outside
        // the same shoulder cannot keep an old flank guard alive.
        const auto lateral=[&](V3 v){return v.x*forward.y-v.y*forward.x;};
        const float side=lateral(sub(p,o.hero));
        const bool outside=side*lateral(relative)>0 && fabsf(side)>32*cm &&
            (fminf(o.enemy.guard.z,o.enemy.tip.z)>o.hero.z+235*cm ||
             fmaxf(o.enemy.guard.z,o.enemy.tip.z)<o.hero.z+10*cm);
        if(outside || o.at<at || o.at-at>r.followMs || worldMove<furthest-5*cm ||
           depth>closest+5*cm || localDepth>closestLocal+5*cm ||
           localMove<furthestLocal-5*cm || !protectedBy(blade,o.hero,o.attacker,cm,r.crossDeg)){
            *this={};return false;
        }
        closest=fminf(closest,depth);closestLocal=fminf(closestLocal,localDepth);
        furthest=fmaxf(furthest,worldMove);furthestLocal=fmaxf(furthestLocal,localMove);
        return worldMove>2*cm && localMove>2*cm;
    }
};

// A weapon nearly parallel to the katana can still be beaten aside.
// Test the motion of the *same* steel point across the other weapon,
// separate from the blade orientation required to hold a static guard.
// Both weapons must have been measured on this same incoming swing.
inline void redirectContact(const Observation& prev,const Observation& o,
                            const Rules& r,int steps,Witness& w){
    const float cm=.01f*r.units,dt=float(o.at-prev.at);
    const float handMs=float(o.hand.stamp.sample-prev.hand.stamp.sample)*1.e-6f;
    const auto& start=prev.hand.blade;
    const auto& end=o.hand.blade;
    const auto move=sub(o.hero,prev.hero);
    if(!(dt>0 && dt<=65 && handMs>0 && handMs<=65 &&
         travel(o.enemy,prev.enemy)<=3.5f*cm*dt))return;
    const float gap=fminf(r.gapCm,10.f)*cm;
    const float minimumAngle=fmaxf(8.f,.4f*r.crossDeg);
    // Sweep over the real sample interval, never predict contact. The
    // existing strict pass has at most 5 cm of combined travel per step.
    for(int i=steps;i>0;--i){
        const float t=float(i)/steps;
        const auto b=between(start,end,t),e=between(prev.enemy,o.enemy,t);
        if(!transverse(b,e,minimumAngle))continue;
        float u=0,v=0;
        const float d2=segSeg(b.guard,b.tip,e.guard,e.tip,u,v);
        if(!(d2<=gap*gap && u>=.04f && u<=.96f))continue;
        const auto hero=mix(prev.hero,o.hero,t),enemy=mix(prev.attacker,o.attacker,t);
        const auto hand=mix(b.guard,b.tip,u),local=sub(hand,hero);
        V3 axis=sub(enemy,hero);axis.z=0;
        const float span=len(axis),ahead=dot(local,axis);
        if(!(span>10*cm && ahead>=10*cm*span && ahead<span*span &&
             fabsf(local.x*axis.y-local.y*axis.x)<=42*cm*span &&
             local.z>=48*cm && local.z<=205*cm))continue;
        // An attacking point must close on Jin in world and body space.
        // A run into static equipment and a passing or departing cut fail.
        const auto source=mix(prev.enemy.guard,prev.enemy.tip,v);
        const auto incoming=sub(mix(o.enemy.guard,o.enemy.tip,v),source);
        V3 inward=sub(prev.hero,source);
        inward.z+=fminf(155*cm,fmaxf(75*cm,-inward.z));
        const float toward=len(inward);
        if(!(toward>cm && dot(incoming,inward)>=.045f*cm*dt*toward &&
             dot(sub(incoming,move),inward)>=.045f*cm*dt*toward))continue;
        // Freeze the opposing axis at contact. Closing caused by the
        // opponent alone cannot turn a hold, push or withdrawal into a parry.
        const auto shaft=sub(e.tip,e.guard);
        const float length=len(shaft);
        if(!(length>cm))continue;
        const auto unit=mul(shaft,1.f/length);
        const auto radial=[&](V3 p){
            return sub(p,mul(unit,dot(p,unit)));
        };
        const auto from=mix(start.guard,start.tip,u);
        const auto off=radial(sub(hand,e.guard));
        // Both fighters following the same motion also cross a frozen
        // axis. Require the two actual points to converge during this
        // sub-interval, independently of who advanced along the shaft.
        const auto initialGap=radial(sub(from,source));
        if(!(len(initialGap)-len(off)>=.05f*cm*handMs*t))continue;
        const auto across=[&](V3 initial){
            const auto delta=sub(hand,initial);
            const auto cross=radial(delta);
            if(!(len(cross)>=.5f*len(delta)))return 0.f;
            return (len(sub(off,cross))-len(off))*10.f/(cm*handMs*t);
        };
        const float speed=fminf(across(from),across(add(from,mul(move,t))));
        if(!(speed>0 && speed>w.redirectSpeed))continue;
        w.redirectSpeed=speed;
        w.redirectGapCm=sqrtf(d2)/cm;
        w.redirectAt=o.at-uint64_t(dt*(1-t)+.5f);
        w.redirectRole=o.gripRole;
    }
}

struct Track {
    Observation last{};
    Witness result{};
    bool retried=false;
    Witness secondary{}; // repeated poll of exactly the same hand sample only
    // A second native poll can already see this tick's enemy animation
    // before Jin publishes this tick's blade. Keep the prior synchronized
    // sample for that tick only. No contact, motion or grade is carried.
    struct RetryPair {
        Steel enemy{};
        V3 hero{},attacker{};
        uint64_t at=0;
    } priorPair{};
    uint64_t crossedAt=0;
    V3 point{};
    float contactCm=0;
    // Anchor the contacted end of the enemy's weapon in Jin's frame. A
    // retreat, withdrawal or a new attack must cancel follow-through.
    float contactPart=0,contactAhead=0;
    V3 contactWorld{};
    bool frontContact=false,onHilt=false,onOuter=false;
    Across across{};
    uint64_t coveredTick=0,releaseTick=0;
    V3 sharedStep{};
    // Preserve a precise central contact independently of later sampled
    // contacts on the way out. Only consulted on an actual damage record.
    struct Anchor {
        V3 point{},world{};
        float part=0,ahead=0;
        uint64_t at=0;
        float cm=0;
        V3 furthest{};
    } central{};

    // Provisional body contact can precede even the first measured blow of
    // a move. A seeded duration is not a reason to ignore an incoming blade.
    // This only permits a wait for evidence. It never changes a guard grade.
    bool incomingFast=false;
    bool rapidApproach(const Swing& swing,const Frame& hand,uint64_t at)const {
        return incomingFast && swing.component && swing.instance && swing.generation &&
            last.swing.same(swing) && !last.swing.delayed && at>=last.at &&
            at-last.at<=50 && at>=hand.trackedAt && at-hand.trackedAt<=60 &&
            hand.stamp.valid() && hand.stamp.sameSpace(last.hand.stamp) &&
            hand.stamp.tick-last.hand.stamp.tick<=1 && hand.chain==last.hand.chain;
    }

    bool trackingGuard()const { return frontContact || central.at || across.at; }
    void clearContact() { frontContact=false;central={};across={};coveredTick=releaseTick=0; }

    // The game can stop polling a guard well before resolving its damage.
    // A later query can only use the original point if every intervening
    // simulation sample kept the sword across that point relative to Jin.
    // Never resample or extrapolate the enemy's weapon during a gap.
    void trackGuard(const Frame& p,V3 hero,float units,float degrees,uint64_t followMs) {
        if(!trackingGuard())return;
        const auto& prev=last.hand;
        if(!coveredTick || p.stamp.tick!=coveredTick+1 ||
           p.chain!=prev.chain || p.hilt!=prev.hilt || !p.stamp.sameSpace(prev.stamp) ||
           p.readAt<p.trackedAt || p.readAt-p.trackedAt>60 || !blade_contact::sane(hero)){
            clearContact();return;
        }
        const auto physical=guardSpan(p.blade,p.hilt);
        // A native query can precede hand publication by one simulation
        // tick. A shared strafe can then put the old pommel in the new
        // root frame. Require the same physical hilt and incoming point
        // to meet again on this tick before correcting that anchor.
        if(across.at && across.hilt && p.stamp.tick==last.queryTick && p.stamp.tick==prev.stamp.tick+1 &&
           p.readAt>=last.at && p.readAt-last.at<=60 && dot(sharedStep,sharedStep)>0){
            const float cm=.01f*units;
            const auto place=add(across.local,sharedStep);
            const auto pointNow=mix(last.enemy.guard,last.enemy.tip,across.part);
            float s=0,t=0;
            if(!spansPoint(physical,add(hero,across.local),cm,true) &&
               len(sub(hero,last.hero))<=.5f*cm &&
               len(sub(sub(p.blade.guard,prev.blade.guard),sharedStep))<=.5f*cm &&
               len(sub(sub(p.blade.tip,prev.blade.tip),sharedStep))<=.5f*cm &&
               len(sub(add(hero,place),pointNow))<=3.f*cm &&
               segSeg(physical.guard,p.blade.guard,pointNow,pointNow,s,t)<=9.f*cm*cm &&
               transverse(p.blade,last.enemy,degrees))across.local=place;
        }
        if(across.at && (p.readAt<across.at || p.readAt-across.at>followMs ||
           !across.protectedBy(physical,hero,add(hero,sub(last.attacker,last.hero)),.01f*units,degrees)))across={};
        const auto protects=[&](V3 local,uint64_t at){
            return at && p.readAt>=at && p.readAt-at<=followMs &&
                covered(physical,local,hero,add(hero,sub(last.attacker,last.hero)),.01f*units,degrees,p.hilt>0);
        };
        if(frontContact && !protects(point,crossedAt))frontContact=false;
        if(central.at && !protects(central.point,central.at))central={};
        coveredTick=trackingGuard()?p.stamp.tick:0;
        if(!coveredTick)releaseTick=p.stamp.tick;
    }
    Witness current(uint64_t now,const Rules& r)const {
        Witness w=result;
        if(!w.valid || now<last.at || now-last.hand.trackedAt>100)return {};
        w.ageMs=crossedAt?now-crossedAt:0;
        w.crossed=crossedAt && w.ageMs<=r.graceMs;
        w.following=w.following && crossedAt && w.ageMs<=r.followMs;
        if(w.preciseFollowAt && (now<w.preciseFollowAt || now-w.preciseFollowAt>r.followMs))
            w.preciseFollowAt=0;
        if(w.acrossAt && (now<w.acrossAt || now-w.acrossAt>r.followMs))w.acrossAt=0;
        if(!crossedAt && w.acrossAt)w.ageMs=now-w.acrossAt;
        w.closing=w.closing && now-last.at<=r.leadMs;
        w.edgeGuard=w.edgeGuard && now-last.at<=r.graceMs;
        w.nearGuard=w.nearGuard && now-last.at<=r.graceMs;
        w.junction=w.junction && now-last.at<=r.graceMs && now-last.hand.trackedAt<=60;
        if(w.weaponKnown)w.held=(w.held && w.crossed) || w.following || w.closing || w.edgeGuard || w.acrossAt;
        return w;
    }
    // The attack ID belongs to the main item even when the animation
    // drives the other arm. Only substitute the secondary steel if that
    // same mounted weapon is sweeping into Jin AND the actual guard.
    // A stationary second sword, a body moving into it, or a grip swap
    // cannot produce this witness. Never join one sword to the other.
    Witness paired(const Observation& o,const Rules& r)const{
        if(!o.second || o.second!=last.second || o.gripRole!=3 || last.gripRole!=3 ||
           o.swing.delayed || last.swing.delayed || !o.swing.same(last.swing) ||
           !o.known || !last.known || o.at<=last.at || o.at-last.at>65 ||
           !o.hand.stamp.sameSpace(last.hand.stamp) ||
           o.hand.stamp.tick<=last.hand.stamp.tick ||
           o.hand.stamp.sample<=last.hand.stamp.sample ||
           o.hand.stamp.sample-last.hand.stamp.sample>65000000)return {};
        const bool link=o.hand.chain!=last.hand.chain;
        if(link && (!o.hand.linked || o.hand.linked!=last.hand.chain ||
           o.hand.draw!=last.hand.draw || o.hand.stamp.tick!=last.hand.stamp.tick+1 ||
           dot(sub(o.hand.blade.tip,o.hand.blade.guard),
               sub(last.hand.blade.tip,last.hand.blade.guard))<=0))return {};
        const float cm=.01f*r.units,dt=float(o.at-last.at);
        const auto& x=last.alternate;
        const auto& y=o.alternate;
        const auto span=guardSpan(o.hand.blade,o.hand.hilt);
        const auto axis=sub(y.tip,y.guard),before=sub(x.tip,x.guard);
        if(!(dot(axis,before)>0 && fabsf(len(axis)-len(before))<5*cm &&
             len(sub(y.guard,x.guard))<=40*cm && travel(x,y)<=3.5f*cm*dt &&
             len(sub(o.hero,last.hero))<=35*cm && len(sub(o.attacker,last.attacker))<=40*cm))return {};
        float s,t;
        const float gap=sqrtf(segSeg(span.guard,span.tip,y.guard,y.tip,s,t));
        if(!(gap<=cm*fminf(r.gapCm,10.f)))return {};
        const auto point=mix(y.guard,y.tip,t),start=mix(x.guard,x.tip,t);
        const auto toward=sub(sub(o.hero,point),V3{0,0,-120*cm});
        const auto world=sub(point,start);
        const float needed=.18f*dt*cm;
        const auto inward=[&](V3 delta){
            return dot(delta,toward)>needed*len(toward);
        };
        if(!inward(world) || !inward(sub(world,sub(o.hero,last.hero))) ||
           !inward(sub(world,sub(o.attacker,last.attacker))))return {};
        const float previous=sqrtf(segSeg(span.guard,span.tip,x.guard,x.tip,s,t));
        if(!(previous>gap+.10f*dt*cm))return {};
        auto prior=last,current=o;
        prior.enemy=x;current.enemy=y;
        prior.gripRole=current.gripRole=4;
        Track check{};
        // A plausible fast hand can span a chain reset. Measure clearance
        // against this same second sword, never the main sword's history.
        // observe applies the shared time, travel and tracking checks.
        if(link)check.observe(prior,r);
        else check.last=prior;
        const auto other=check.observe(current,r);
        if(link && !other.continuous)return {};
        return other.held && other.measured && other.crossed && !other.glanced ? other:Witness{};
    }
    Witness observe(const Observation& o,const Rules& r,bool retry=false){
        const auto& p=o.hand;
        const auto& b=p.blade;
        const auto& prev=last.hand;
        const float cm=.01f*r.units;
        if(!p.stamp.valid() || !b.valid(r.units) || !o.swing.same(o.swing) ||
           !blade_contact::sane(o.hero) || !blade_contact::sane(o.attacker) ||
           o.at<p.readAt || o.at-p.trackedAt>100)return {};
        // One fast hand step may still be swept against this same blow, from
        // a pose measured clear of the weapon only. A guard already on the
        // weapon and pulled off it, or a dodge, stays two separate chains.
        const bool clear=result.valid && result.weaponKnown && !result.glanced && !result.junction &&
            result.gapCm>10.f+guardMarginCm &&
            (result.hiltGapCm<0.f || result.hiltGapCm>10.f+guardMarginCm) &&
            (!crossedAt || last.at<crossedAt || last.at-crossedAt>r.graceMs);
        const bool bridged=p.linked && p.linked==prev.chain && p.chain!=prev.chain && clear &&
            !o.swing.delayed && !last.swing.delayed && o.known && last.known &&
            p.stamp.sample>prev.stamp.sample && len(sub(o.hero,last.hero))<=25.f*cm;
        const bool same=last.swing.same(o.swing) && (prev.chain==p.chain || bridged) && prev.hilt==p.hilt &&
                        prev.stamp.sameSpace(p.stamp);
        const bool repeat=same && prev.stamp.matches(p.stamp);
        if(repeat && (!retry || !last.known || !o.known ||
           travel(o.enemy,last.enemy)<.25f*cm))return current(o.at,r);
        retried=repeat;
        const bool adjacent=same && (p.stamp.tick>prev.stamp.tick || repeat) &&
            o.at>=last.at && o.at-last.at<=100 && p.stamp.sample>=prev.stamp.sample &&
            p.stamp.sample-prev.stamp.sample<=100000000 &&
            len(sub(o.hero,last.hero))<=50.f*cm && len(sub(o.attacker,last.attacker))<=80.f*cm &&
            len(sub(prev.blade.guard,b.guard))<=cm*(bridged?
                handReachCm(p.stamp.sample-prev.stamp.sample):handStepCm);
        Witness w{};
        if(o.known && !o.swing.delayed && o.gripRole!=-1){
            w.draw=p.draw;w.instance=o.swing.instance;w.generation=o.swing.generation;
        }
        w.valid=true;w.player=b;w.sample=p.stamp.sample;w.weaponKnown=o.known;w.chain=p.chain;
        w.weaponRole=o.gripRole;
        if(repeat){
            w.continuous=result.continuous;w.previousSample=result.previousSample;
            w.previousPlayer=result.previousPlayer;
        } else if(adjacent && p.stamp.sample>prev.stamp.sample){
            w.continuous=true;w.previousSample=prev.stamp.sample;w.previousPlayer=prev.blade;
        }
        const V3 oldDir=sub(last.enemy.tip,last.enemy.guard),dir=sub(o.enemy.tip,o.enemy.guard);
        // A hand layout change or a guessed weapon axis flipping sign is not
        // a sweep. Compare both blades at the SAME instant along the motion.
        const bool sameWeapon=o.known && last.known && dot(dir,oldDir)>0 &&
            fabsf(len(dir)-len(oldDir))<20.f*cm;
        const auto travelWorld=sub(o.enemy.guard,last.enemy.guard);
        const bool matched=sameWeapon && len(travelWorld)<=80.f*cm;
        // Never interpolate through a known withdrawal and return when
        // the game skipped all the queries between those two poses.
        const bool released=prev.stamp.tick<releaseTick && releaseTick<p.stamp.tick;
        const bool sweep=adjacent && matched && last.gripRole==o.gripRole &&
            dot(sub(prev.blade.tip,prev.blade.guard),sub(b.tip,b.guard))>0;
        const bool guardSweep=sweep && !released;
        // measured remains set after the crossing expires. Only a live
        // contact can protect delivery when the weapons separate again.
        const bool recentContact=result.measured && crossedAt && last.at>=crossedAt &&
                                 last.at-crossedAt<=r.graceMs;
        const auto playerMove=sub(o.hero,last.hero),attackerMove=sub(o.attacker,last.attacker);
        const bool kept=same && sameWeapon && coveredTick==p.stamp.tick &&
            len(playerMove)<=50.f*cm && len(attackerMove)<=80.f*cm;
        const bool tracked=kept && matched;
        // Both fighters may travel together while the game stops polling.
        // Keep only an existing side block held on every tick. The weapon
        // must stay within the jump limit in both actors' frames. Never
        // interpolate this gap or supply new contact or timing evidence.
        const bool shared=kept && !matched && across.at && p.stamp.tick>prev.stamp.tick+1 &&
            o.at>last.at && o.at-last.at>100 && o.at-last.at<=r.followMs &&
            len(sub(travelWorld,playerMove))<=80.f*cm &&
            len(sub(travelWorld,attackerMove))<=80.f*cm;
        sharedStep={};
        const auto spanNow=guardSpan(b,p.hilt);
        if((!tracked && !shared) || last.gripRole!=o.gripRole || o.gripRole==-1)across={};
        const bool carried=tracked && frontContact && crossedAt &&
            o.at>=crossedAt && o.at-crossedAt<=r.followMs &&
            covered(spanNow,point,o.hero,o.attacker,cm,r.crossDeg,p.hilt>0);
        if(!tracked)central={};
        if(central.at){
            V3 axis=sub(o.attacker,o.hero);axis.z=0;
            const auto now=mix(o.enemy.guard,o.enemy.tip,central.part);
            const float ahead=dot(sub(now,o.hero),axis)/len(axis);
            // Accumulate a retreat from the furthest observed point.
            // A slow withdrawal spans many more polls at 144 Hz than 30.
            const float retreat=dot(sub(now,central.furthest),axis)/len(axis);
            if(retreat<0.f)central.furthest=now;
            if(retreat>5.f*cm || o.at<central.at || o.at-central.at>r.followMs ||
               !covered(spanNow,central.point,o.hero,o.attacker,cm,r.crossDeg,p.hilt>0) ||
               ahead>central.ahead+5.f*cm)central={};
            else if(ahead<central.ahead-2.f*cm &&
                    dot(sub(central.world,now),axis)>2.f*cm*len(axis))
                {w.preciseFollowAt=central.at;w.preciseFollowCm=central.cm;}
        }
        if(o.swing.delayed && !carried && !w.preciseFollowAt && !across.follow(o,spanNow,r))return {};
        if(!guardSweep && !carried){crossedAt=0;frontContact=false;}
        float currentU=0,bladeOnlyGap=-1;
        if(o.known){
            w.opposing=o.enemy;w.hiltLength=p.hilt;
            float playerU=0,enemyU=0;
            w.gapCm=sqrtf(segSeg(b.guard,b.tip,o.enemy.guard,o.enemy.tip,playerU,enemyU))/cm;
            currentU=playerU;
            bladeOnlyGap=w.gapCm;
            if(p.hilt>0){
                float s,t;
                w.hiltGapCm=sqrtf(segSeg(spanNow.guard,b.guard,o.enemy.guard,o.enemy.tip,s,t))/cm;
            }
            const auto a=sub(b.tip,b.guard);
            const float scale=len(a)*len(dir);
            V3 line=sub(o.attacker,o.hero);line.z=0;
            const float length=len(line);
            if(scale>0 && length>0){
                const auto local=sub(mix(b.guard,b.tip,currentU),o.hero);
                w.absoluteCos=fminf(1.f,fabsf(dot(a,dir))/scale);
                w.aheadCm=dot(local,line)/(length*cm);
                w.sideCm=(local.y*line.x-local.x*line.y)/(length*cm);
                w.heightCm=local.z/cm;
            }
            const float distance=guardSweep?travel(b,prev.blade)+travel(o.enemy,last.enemy):0;
            const float strictGap=fminf(r.gapCm,10.f);
            const int steps=(int)fminf(64.f,fmaxf(1.f,ceilf(distance/(cm*fmaxf(1.f,.5f*strictGap)))));
            // A late glance must not erase an earlier transverse contact
            // in the same sample. Only the strict pass can recover one.
            bool found=false;
            for(int pass=0;pass<2 && !found && !w.glanced;++pass){
              if(pass && (r.gapCm<=strictGap ||
                 (crossedAt && contactCm<=strictGap && o.at-crossedAt<=r.graceMs)))break;
              Rules radius=r;
              if(!pass)radius.gapCm=strictGap;
              float checkCap=0;
              for(int i=steps;i>=0;--i){
                if(!i && !(checkCap>0))break;
                const float t=i?float(i)/steps:checkCap;
                const bool end=i==steps;
                // A joined step proves direct steel only, never a wide hold.
                if(pass && bridged && !end)break;
                const Steel player=end?b:between(prev.blade,b,t),weapon=end?o.enemy:between(last.enemy,o.enemy,t);
                const V3 hero=end?o.hero:mix(last.hero,o.hero,t),attacker=end?o.attacker:mix(last.attacker,o.attacker,t);
                const uint64_t at=o.at-(end?0:uint64_t((o.at-last.at)*(1.f-t)+.5f));
                // The calibrated grip is eligible at direct range only,
                // never at the broad hold radius or on a guessed axis.
                V3 local{};float gap=0;
                bool slide=false;
                const bool direct=!pass && !o.swing.delayed && o.gripRole!=-1;
                PhysicalContact contact{};
                const bool hit=touches(player,weapon,hero,attacker,radius,false,local,slide,gap,
                                       0,direct?p.hilt:0,direct?&contact:nullptr);
                if(!hit){
                    // At most one extra check when the strict sweep misses
                    // the small end cap. Estimate the time of closest approach
                    // in the weapon's moving frame. Both full poses are then
                    // re-evaluated there with the unchanged radius and gates.
                    if(i && guardSweep && contact.pommelPart>=0 && !checkCap){
                        const float start=float(i-1)/steps,u=contact.pommelPart;
                        const auto before=between(last.enemy,o.enemy,start);
                        const auto delta=sub(mix(weapon.guard,weapon.tip,u),mix(before.guard,before.tip,u));
                        const auto from=guardSpan(between(prev.blade,b,start),p.hilt).guard;
                        const auto to=guardSpan(player,p.hilt).guard;
                        float v,q;
                        segSeg(add(from,delta),to,weapon.guard,weapon.tip,v,q);
                        if(v>0 && v<1)checkCap=start+v/steps;
                    }
                    w.glanced|=slide;
                    if(pass && slide)break;
                    continue;
                }
                if(direct)enemyU=contact.enemyPart;
                else if(!end)segSeg(player.guard,player.tip,weapon.guard,weapon.tip,playerU,enemyU);
                Across candidate{};
                if(direct && guardSweep && r.followMs)
                    candidate.start(last,o,weapon,hero,attacker,local,enemyU,at,cm,contact.outer);
                if(contact.outer && !candidate.at)continue;
                if(!across.at && candidate.at){
                    across=candidate;across.gap=gap;across.hilt=contact.hilt;
                    if(contact.hilt && last.queryTick==p.stamp.tick && o.queryTick==p.stamp.tick+1 &&
                       len(playerMove)<=10.f*cm && len(sub(playerMove,attackerMove))<=.5f*cm)
                        sharedStep=playerMove;
                    coveredTick=p.stamp.tick;
                }
                point=local;contactCm=gap;crossedAt=at;onHilt=contact.hilt;onOuter=contact.outer;
                w.glanced=false;found=true;
                frontContact=r.followMs && covered(guardSpan(player,p.hilt),point,hero,attacker,cm,r.crossDeg);
                if(frontContact){
                    coveredTick=p.stamp.tick;
                    contactPart=enemyU;
                    V3 axis=sub(attacker,hero);axis.z=0;
                    contactWorld=mix(weapon.guard,weapon.tip,enemyU);
                    contactAhead=dot(sub(contactWorld,hero),axis)/len(axis);
                }
                break;
              }
            }
            if(w.glanced){crossedAt=0;frontContact=false;across={};}
            if(across.follow(o,spanNow,r)){
                w.acrossAt=across.at;
                if(!crossedAt){w.distanceCm=across.gap;w.hilt=across.hilt;}
            }
            w.outer=crossedAt && onOuter && o.at-crossedAt<=r.graceMs;
            if(crossedAt && onHilt && o.at-crossedAt<=r.graceMs){
                w.hilt=true;
                w.gapCm=fminf(bladeOnlyGap,w.hiltGapCm);
            }
            // Leaving a held contact can be fast enough to start a stroke.
            // Keep the XR sample at which separation began, only while the
            // opposing steel stays put and both weapons stay on the same side.
            if(sweep && !repeat && !o.swing.delayed && result.measured &&
               (result.held || result.withdrawalSample) && w.hilt==result.hilt &&
               o.gripRole!=-1 && last.gripRole==o.gripRole && o.at-last.at<=r.graceMs &&
               w.gapCm>=result.gapCm && (result.withdrawalSample || w.gapCm>result.gapCm+.25f) &&
               travel(o.enemy,last.enemy)<.25f*cm){
                const auto oldSteel=w.hilt?guardSpan(prev.blade,prev.hilt):prev.blade;
                const auto newSteel=w.hilt?spanNow:b;
                float u=0,v=0;
                segSeg(oldSteel.guard,oldSteel.tip,last.enemy.guard,last.enemy.tip,u,v);
                const auto delta=[&](const Steel& sword,const Steel& enemy){
                    return sub(mix(sword.guard,sword.tip,u),mix(enemy.guard,enemy.tip,v));
                };
                if(dot(delta(oldSteel,last.enemy),delta(newSteel,o.enemy))>=0.f)
                    w.withdrawalSample=result.withdrawalSample?result.withdrawalSample:prev.stamp.sample;
            }
            // A short time allowance catches a fast weapon between ticks.
            // Withdraw the player's blade and that allowance ends at once.
            if(crossedAt){
                const V3 contact=add(o.hero,point);
                w.distanceCm=contactCm;
                w.held=spansPoint(spanNow,contact,cm,p.hilt>0);
                // A fast moving intercept may have passed the contact by
                // this sample. Preserve the true sweep time for parrying,
                // but do not let withdrawal bank a future stationary block.
                w.measured=contactCm<=10.f;
                if(frontContact){
                    frontContact=w.held && o.at-crossedAt<=r.followMs &&
                        covered(spanNow,point,o.hero,o.attacker,cm,r.crossDeg,p.hilt>0);
                    if(frontContact){
                        V3 axis=sub(o.attacker,o.hero);axis.z=0;
                        const V3 current=mix(o.enemy.guard,o.enemy.tip,contactPart);
                        const V3 end=sub(current,o.hero);
                        const float ahead=dot(end,axis)/len(axis);
                        // Require real progress toward the body to extend
                        // guard beyond the short swept-contact interval.
                        if(ahead>contactAhead+5.f*cm)frontContact=false;
                        w.following=frontContact && ahead<contactAhead-2.f*cm &&
                            dot(sub(contactWorld,current),axis)>2.f*cm*len(axis);
                    }
                }
                w.central=frontContact;
                if(frontContact && contactCm<=5.f && w.gapCm<=5.f)
                    central={point,contactWorld,contactPart,contactAhead,crossedAt,contactCm,contactWorld};
            }
            // The distal part can keep sliding across the blade. Do not
            // replace a precise anchor with that incidental lateral reading.
            // A true glancing contact cancels it rather than banking a block.
            if(w.glanced){w.preciseFollowAt=0;w.preciseFollowCm=-1;central={};}

            w.closing=guardSweep && !repeat && !w.glanced && !w.following &&
                (!crossedAt || o.at-crossedAt>r.graceMs) &&
                closingOnGuard(last,o,r,bladeOnlyGap);
            // Give only the current inboard steel a little lateral clearance.
            // Leave the sweep, crossing time, follow-through and precise guard
            // untouched. Never apply it to a delayed query or a guessed axis.
            const float direct=fminf(10.f,r.gapCm);
            if(!w.hilt && !w.glanced && !o.swing.delayed && o.gripRole!=-1 &&
               currentU>=.04f && currentU<=.96f &&
               ((w.gapCm>direct && w.gapCm<=direct+guardMarginCm) ||
                (w.gapCm>r.gapCm && w.gapCm<=r.gapCm+guardMarginCm))){
                V3 p0{};bool slide=false;float gap=0;
                w.nearGuard=touches(b,o.enemy,o.hero,o.attacker,r,false,p0,slide,gap,guardMarginCm);
                if(w.nearGuard && !crossedAt)w.distanceCm=gap;
            }
            // The wide blade test cuts off its first 4% to reject endpoint
            // grazes. With a measured grip that endpoint is the sword guard,
            // not free space. Require the junction AND an interior point on
            // the physical span to cover the strike in front of Jin. Never
            // extend the wide radius down the grip or beyond the pommel.
            if(currentU<.04f && p.hilt>0 && !w.glanced && !o.swing.delayed &&
               o.gripRole>=0 && o.at-p.trackedAt<=60 && !w.hilt &&
               bladeOnlyGap<=r.gapCm && w.hiltGapCm>=0 && w.hiltGapCm<=r.gapCm &&
               covered(spanNow,sub(b.guard,o.hero),o.hero,o.attacker,cm,r.crossDeg,true)){
                V3 local{};bool slide=false;float d=0;
                w.junction=touches(b,o.enemy,o.hero,o.attacker,r,false,local,slide,d,0,p.hilt) &&
                    covered(spanNow,local,o.hero,o.attacker,cm,r.crossDeg,true);
            }
            // Extend the existing 2 cm lateral clearance to the interior
            // of a tracked grip across the torso. Keep the pommel cap,
            // never grade a parry or carry the extra clearance forward.
            if(r.watchArrival && !w.junction && !w.hilt && !w.glanced && !w.held &&
               !o.swing.delayed && o.gripRole>=0 && p.hilt>0 && o.at>=p.trackedAt &&
               o.at-p.trackedAt<=60 && w.hiltGapCm<=direct+guardMarginCm &&
               (w.hiltGapCm>direct || (o.gripRole==3 && guardSweep && w.hiltGapCm>3.f))){
                Rules narrow=r;narrow.gapCm=direct;
                V3 local{};bool slide=false;float d=0;
                PhysicalContact hit{};
                const bool reaches=touches(b,o.enemy,o.hero,o.attacker,narrow,false,local,slide,d,
                                           guardMarginCm,p.hilt,&hit);
                w.junction=w.hiltGapCm>direct && reaches && hit.hilt && !hit.outer &&
                    covered(spanNow,local,o.hero,o.attacker,cm,r.crossDeg,true);
                if(!reaches && guardSweep && hit.pommelPart>=0.f)
                    w.junction=arrivingAtGrip(last,o,r,direct+guardMarginCm);
            }
            // The last 3 cm at either end are visible steel too. Keep the
            // stricter 3 cm parry margin there, but an inboard point across
            // the torso can stop a close transverse blow. Neither a hilt
            // extension nor an outstretched tip beside Jin can supply it.
            // This frame only. No new crossing, grade, or follow-through.
            if(!w.hilt && !w.glanced && !w.closing && (!w.held || o.at-crossedAt>r.graceMs) &&
               !w.following && w.gapCm<=fminf(r.gapCm,9.f) &&
               currentU>0.f && currentU<1.f && (currentU<.04f || currentU>.96f) &&
               transverse(b,o.enemy,r.crossDeg)){
                const auto local=sub(mix(b.guard,b.tip,currentU),o.hero);
                if(covered(b,local,o.hero,o.attacker,cm,r.crossDeg)){
                    w.edgeGuard=true;
                    if(!crossedAt)w.distanceCm=w.gapCm;
                }
            }
        } else {
            const Steel line{add(o.attacker,{0,0,130.f*cm}),add(o.hero,{0,0,120.f*cm})};
            w.held=touches(b,line,o.hero,o.attacker,r,true,point,w.glanced,w.distanceCm);
        }
        // Remember a measured miss on the same attack only if the opponent
        // actually closed on the guard in both world and player space.
        if(r.watchArrival && guardSweep && !o.swing.delayed && !last.swing.delayed && o.gripRole!=-1 &&
           !w.glanced && o.at>=last.at && o.at-last.at<=65){
            w.approachAt=result.approachAt;
            const float dt=float(o.at-last.at);
            const auto gap=[](const Witness& a){return a.hiltGapCm<0?a.gapCm:fminf(a.gapCm,a.hiltGapCm);};
            // The wide guard allowance can stop a blow on the blade, but
            // the hilt only participates inside the direct contact radius.
            // After a clear blade miss, check both against actual steel.
            // Slight drift inside the wide allowance is not contact if the
            // previous weapon still misses the entire current sword.
            const float wide=r.gapCm+guardMarginCm;
            const bool reached=w.measured && w.held && crossedAt>last.at &&
                               result.gapCm>wide && !result.held && !result.nearGuard;
            const float clear=reached?fminf(10.f,r.gapCm)+guardMarginCm:wide;
            if(!repeat && dt>0 && prev.trackedAt && p.trackedAt>prev.trackedAt &&
               gap(result)>clear && gap(w)<gap(result) &&
               len(sub(sub(b.guard,prev.blade.guard),playerMove))<=cm*(1.f+.16f*dt) &&
               !recentContact && !result.glanced && !result.following &&
               travel(o.enemy,last.enemy)<=cm*3.5f*dt && transverse(b,o.enemy,r.crossDeg)){
                float u,v;
                const Steel rel{add(last.enemy.guard,playerMove),add(last.enemy.tip,playerMove)};
                const auto before=[&](const Steel& target){
                    return sqrtf(segSeg(spanNow.guard,spanNow.tip,target.guard,target.tip,u,v))/cm;
                };
                const float world=before(last.enemy);
                const float misses=dot(playerMove,playerMove)>0.f?fminf(world,before(rel)):world;
                if(misses>clear && misses-gap(w)>=.25f*dt)
                    w.approachAt=prev.trackedAt;
            }
        }
        if(r.watchArrival && guardSweep && !o.swing.delayed && !last.swing.delayed && o.gripRole!=-1){
            if(repeat && last.queryTick==p.stamp.tick && o.queryTick==last.queryTick+1)
                priorPair={last.enemy,last.hero,last.attacker,last.at};
            if(!repeat && w.continuous && p.trackedAt>prev.trackedAt){
                const auto pair=[&](const Observation& from){
                    if(o.at<=from.at || o.at-from.at>65 ||
                       travel(o.enemy,from.enemy)>cm*3.5f*(o.at-from.at))return;
                    w.pairedWeapon=true;
                    w.previousOpposing=from.enemy;
                    w.previousHero=from.hero;w.previousAttacker=from.attacker;
                    if(w.glanced && !w.withdrawalSample){
                        const float d=travel(b,prev.blade)+travel(o.enemy,from.enemy);
                        const int n=int(fminf(64.f,fmaxf(1.f,ceilf(d/(cm*5.f)))));
                        redirectContact(from,o,r,n,w);
                    }
                };
                if(priorPair.at && o.queryTick==last.queryTick && p.stamp.tick==o.queryTick &&
                   p.stamp.tick==prev.stamp.tick+1 && travel(o.enemy,last.enemy)<.25f*cm &&
                   len(sub(o.hero,last.hero))<.25f*cm && len(sub(o.attacker,last.attacker))<.25f*cm){
                    auto synced=last;
                    synced.enemy=priorPair.enemy;
                    synced.hero=priorPair.hero;synced.attacker=priorPair.attacker;
                    synced.at=priorPair.at;
                    pair(synced);
                } else pair(last);
            }
        }
        if(!repeat || !guardSweep || o.swing.delayed || last.swing.delayed)priorPair={};
        incomingFast=false;
        // The earlier outgoing-intent check remains blade-only.
        if(sweep && !repeat && !o.swing.delayed && !last.swing.delayed && !w.glanced && w.continuous &&
           last.gripRole==o.gripRole && o.gripRole!=-1 && o.at>last.at && o.at-last.at<=65 &&
           bladeOnlyGap>0.f && bladeOnlyGap<=66.f && transverse(b,o.enemy,r.crossDeg)){
            // Compare both enemy poses to the SAME current player blade.
            // A player running into or swinging at static steel contributes zero.
            float u=0,v=0;
            const float before=sqrtf(segSeg(b.guard,b.tip,last.enemy.guard,last.enemy.tip,u,v))/cm;
            const float dt=float(o.at-last.at),closed=before-bladeOnlyGap;
            V3 axis=sub(o.attacker,o.hero);axis.z=0;
            const auto local=sub(mix(b.guard,b.tip,currentU),o.hero);
            const float span=len(axis);
            incomingFast=span>10.f*cm && span<=250.f*cm &&
                         dot(axis,local)>0.f && fabsf(local.x*axis.y-local.y*axis.x)<=65.f*cm*span &&
                         closed>=.25f*dt && closed*95.f>=(bladeOnlyGap-r.gapCm)*dt &&
                         travel(o.enemy,last.enemy)<=cm*3.5f*dt;
        }
        releaseTick=0;result=w;last=o;
        return current(o.at,r);
    }
};
// A fast blade can meet the weapon between two samples and already be well
// past it in the one that shows the crossing. This is the closest approach of
// both measured weapons inside that one pair, never the gap of a later sample.
inline bool passedThrough(const Witness& w,float units,float nearCm,uint64_t freshMs){
    if(!w.valid || !w.weaponKnown || !w.continuous || !w.pairedWeapon || !w.crossed || !w.measured ||
       w.hilt || w.glanced || w.withdrawalSample || w.ageMs>freshMs)return false;
    const float limit=nearCm*.01f*units;
    for(int i=0;i<=32;++i){
        const float t=float(i)/32.f;
        const auto blade=between(w.previousPlayer,w.player,t);
        const auto weapon=between(w.previousOpposing,w.opposing,t);
        float u=0,v=0;
        if(segSeg(blade.guard,blade.tip,weapon.guard,weapon.tip,u,v)<=limit*limit && u>=.04f && u<=.96f)return true;
    }
    return false;
}
} // namespace adult_intercept
