#pragma once
#include "scabbard_scene_link.h"
#include "scabbard_pair.h"

namespace scabbard_contact_game {
using namespace scabbard_contact;
struct Held {
    avatar_rig::Owner owner{};
    Pose shown{};
    float exposed=0;
    bool onRail=false;
    uint64_t lastAttempt=0;
    bool haveSweep=false,recovering=false;
    Pose lastRequest{};
    V playerRoot{};bool rootKnown=false,playerBlocked=false,worldBlocked=false;
    V lastSampleRoot{};bool continuousRoot=false;
    bool releasing=false;
    V anchor{};float turnDegrees=0;bool turnKnown=false;
};
// The two grips share explicit stick rotation about the eye anchor. The
// animated actor can turn independently, so do not infer this from his pose.
struct CarryTurn {
    V pivot{};float c=1,s=0;
    CarryTurn(V p,float a):pivot(p),c(std::cos(a)),s(std::sin(a)){}
    V axis(V a)const{return {c*a.x-s*a.y,s*a.x+c*a.y,a.z};}
    V point(V p)const{return add(pivot,axis(sub(p,pivot)));}
    Pose pose(const Pose& p)const{return {point(p.guard),axis(p.out),axis(p.side)};}
};
inline float turnDelta(float next,float prior){
    return std::remainder(next-prior,360.f)*.01745329252f;
}
// Only the sword input tick calls these functions. The scene link handles the
// different thread on which the VRIK pose and native world snapshot are made.
inline Held held;
// The input worker alone owns this pointer. A pose publisher holding the link
// mutex for one tick need not interrupt a sweep through already measured space.
inline scabbard_scene_link::Snapshot lastHeldScene;
struct CasingSound {
    uint64_t serial=0,time=0;
    Pose previous{};
    contact_feedback::BatchGate impacts;
    void sample(uint64_t id,uint64_t now,const Pose& target,const Pose& atHit,const Hit& hit,bool casing,
                contact_feedback::ImpactSound& out){
        out={};
        if(id!=serial||now<=time||now-time>100000000ull){impacts.reset();time=0;}
        contact_feedback::Contact c{};
        const bool contact=casing&&hit.touching&&unit(hit.normal)&&hit.surface;
        if(time&&contact){
            const auto shift=sub(target.guard,previous.guard);
            const Path delta(previous,target);
            // Measure this material point in the tracked wrist's frame. Residual
            // penetration pressure on an unmoving hand has zero impact speed.
            const V localArm=sub(hit.point,atHit.guard);
            const Path toOld(atHit,previous),toNew(atHit,target);
            const V movement=add(shift,sub(contact_runtime::BladeTurn::rotate(toNew.rotation,localArm),
                                            contact_runtime::BladeTurn::rotate(toOld.rotation,localArm)));
            if(length(shift)>continuousTravel(now-time)+.02f||delta.angle>1.57f)impacts.reset();
            c.surface=hit.surface;c.velocity=mul(movement,1e9f/float(now-time));
            c.normal=hit.normal;c.position=hit.point;c.surfaceVelocity=hit.surfaceVelocity;
            c.handImpact=hit.kind==Kind::Player&&scabbard_pair::handPad(id,hit.surface);
            c.sound=c.handImpact?contact_material::Kind::Wood:hit.sound;
            c.motionKnown=hit.motionKnown;c.awaitingSecondSample=hit.awaitingSecondSample;
        }
        impacts.stepAt(now,id,true,true,&c,c.surface?1:0,1,&out);
        out.scabbard=out.surface!=0 && !out.hand;
        serial=id;time=now;previous=target;
    }
};
inline CasingSound casingSound;
inline void resetHeld(){held={};lastHeldScene={};casingSound={};}
inline bool enabled(){return contact_control::enabled.load(std::memory_order_relaxed)&&
                             contact_control::weapons.load(std::memory_order_relaxed);}
inline bool request(const avatar_rig::Owner& owner,uint64_t now,const Path& path,float blade,float hilt,
                    float extension,scabbard_scene_link::Snapshot& snapshot,bool loose=false){
    // Reserve the full arc of the casing/steel, including the radius and
    // the curved tip; endpoint-only bounds miss sideways rotations. Bounds
    // use physics metres, exactly as the existing palm and sword coverage.
    // Match the moving hands' 85 cm acquisition margin. Captures may be
    // reused across 35 cm of requested travel before the worker is renewed.
    const float r=std::max(blade*1.08f,hilt+extension)+(loose?.14f:.85f);
    V lo{},hi{};
    for(unsigned i=0;i<3;++i){
        lo[i]=std::min(path.from.guard[i],path.to.guard[i])-r;
        hi[i]=std::max(path.from.guard[i],path.to.guard[i])+r;
    }
    return scabbard_scene_link::link.demand(owner,now,lo,hi,snapshot,loose);
}
// Project onto the exact intersection of two contact half-spaces. Successive
// clips against nearby finger pads can leave a spurious sideways component
// even when no further hand motion is possible. It switches sign next frame.
inline V cornerSlide(V v,V n0,V n1){
    const float d0=dot(v,n0),d1=dot(v,n1);
    if(d0>=0 && d1>=0)return v;
    if(d0<0){
        const auto one=sub(v,mul(n0,d0));
        if(dot(one,n1)>=-1.e-6f)return one;
    }
    if(d1<0){
        const auto one=sub(v,mul(n1,d1));
        if(dot(one,n0)>=-1.e-6f)return one;
    }
    const auto edge=contact_geometry::cross(n0,n1);
    const float n=dot(edge,edge);
    return n>1.e-9f ? mul(edge,dot(v,edge)/n) : V{};
}
// A collider can move clear between two valid measurements. Only damp the
// correction that accumulated against it. A general pose low-pass here would
// trail the player during locomotion and make a second grip drag the rail.
// These are requested poses only: every admitted motion still has to sweep.
inline bool releasePressure(Pose& goal,const Pose& priorGrip,const Pose& priorShown,
                            V rootMotion,float dt){
    bool easing=false;
    const float alpha=1.f-std::exp(-dt/.045f);
    const auto remaining=[&](float gap,float base,float limit){
        return std::max(0.f,gap-std::min(limit*dt,base*dt+gap*alpha));
    };
    const V error=sub(priorGrip.guard,priorShown.guard);
    const float gap=length(error);
    if(gap>.001f){
        const V axis=mul(error,1.f/gap);
        // The old error is local to the carried grip. Motion parallel to
        // the old surface and retreat past it are both admitted immediately.
        const float ahead=dot(sub(sub(goal.guard,priorShown.guard),rootMotion),axis);
        const float keep=remaining(std::clamp(ahead,0.f,gap),.20f,3.f);
        if(keep>.0005f){goal.guard=sub(goal.guard,mul(axis,keep));easing=true;}
    }
    const Path oldTurn(priorShown,priorGrip);
    if(oldTurn.angle>.003f){
        // Keep the old correction about its own axis. A fresh roll around a
        // different axis should never inherit a frozen tip's entire delay.
        const float next=Path(priorShown,goal).angle,fresh=Path(priorGrip,goal).angle;
        const float overlap=(oldTurn.angle*oldTurn.angle+next*next-fresh*fresh)/(2*oldTurn.angle);
        const float keep=remaining(std::clamp(overlap,0.f,oldTurn.angle),.45f,8.f);
        if(keep>.001f){
            const auto undo=fbik::scaled(Path(priorGrip,priorShown).rotation,keep/oldTurn.angle);
            goal.out=contact_runtime::BladeTurn::rotate(undo,goal.out);
            goal.side=contact_runtime::BladeTurn::rotate(undo,goal.side);
            easing=true;
        }
    }
    return easing;
}
inline bool resolveHeld(const avatar_rig::Owner& owner,bool drawingHand,bool onRail,const Pose& nativeSeat,
                        const Pose& requested,float blade,float hilt,float exposed,Pose& resolved,
                        float* admittedExposedM=nullptr,uint64_t serial=0,contact_feedback::ImpactSound* impact=nullptr,
                        uint64_t now=contact_control::nowNs(),const V *playerRoot=nullptr,bool exposureOnly=false,
                        float turnDegrees=0,const V *anchor=nullptr){
    if(impact)*impact={};
    const auto publish=[&](const Pose& p,float travel){
        resolved=p;if(admittedExposedM)*admittedExposedM=travel;
    };
    if(!owner.valid()||owner.joints!=655||!scabbard_slide::validPose(nativeSeat)||
       !scabbard_slide::validPose(requested)||!std::isfinite(blade)||blade<.22f||blade>1.3f||
       !std::isfinite(hilt)||hilt<.05f||hilt>.6f||!std::isfinite(exposed)){
        resetHeld();publish(nativeSeat,0);return false;
    }
    exposed=onRail?std::clamp(exposed,0.f,blade):0.f;
    if(!enabled()){
        // Warm the native scene while carrying the occupied sheath. On exit
        // the independently moving blade already has somewhere real to land.
        scabbard_scene_link::Snapshot unused;
        if(onRail)request(owner,now,Path(nativeSeat,requested),blade,hilt,exposed,unused);
        resetHeld();publish(requested,exposed);return true;
    }
    if(!held.owner.matches(owner)){
        resetHeld();held={owner,nativeSeat,exposed,onRail};
        if(playerRoot&&finite(*playerRoot)){held.playerRoot=*playerRoot;held.rootKnown=true;}
    }
    const float previous=held.onRail&&onRail?held.exposed:exposed;
    publish(held.shown,previous);
    // A gap holds the last *world* contact. On recovery, advance over a
    // bounded, swept part of the missing travel instead of jumping straight
    // from that contact to a hand that kept moving during the gap.
    const bool sampleGap=held.haveSweep && (now<held.lastAttempt||now-held.lastAttempt>100000000ull);
    const float stepSeconds=held.lastAttempt && now>held.lastAttempt
        ? std::min(.025f,float(now-held.lastAttempt)*1e-9f):0.f;
    const bool haveRoot=playerRoot&&finite(*playerRoot);
    if(exposureOnly&&held.turnKnown){turnDegrees=held.turnDegrees;anchor=&held.anchor;}
    const bool haveTurn=haveRoot&&anchor&&finite(*anchor)&&std::isfinite(turnDegrees);
    // Even when physics misses a publication, locomotion still samples Jin.
    // A cut, a missing input interval or a single large step breaks that chain.
    const bool continuous=held.haveSweep&&held.continuousRoot&&haveRoot&&
        now>=held.lastAttempt&&now-held.lastAttempt<=100000000ull&&
        length(sub(*playerRoot,held.lastSampleRoot))<=.025f+12.f*float(now-held.lastAttempt)*1e-9f;
    if(haveRoot)held.lastSampleRoot=*playerRoot;
    held.continuousRoot=continuous;
    held.lastAttempt=now;
    const bool catchingUp=!exposureOnly&&(held.recovering||sampleGap);
    const Pose lastRequest=held.lastRequest;
    held.lastRequest=requested;
    held.recovering=held.haveSweep; // keep recovery armed across any refusal below
    Pose recoveryBase=held.shown;
    // The scene sweep still starts at the last accepted WORLD pose. Only
    // independent hand motion needs easing after a gap. Easing walking speed
    // leaves the whole hand behind Jin even when his hand never moved locally.
    if(catchingUp && continuous && held.rootKnown && !held.worldBlocked)
        recoveryBase.guard=add(recoveryBase.guard,sub(*playerRoot,held.playerRoot));
    const Path toTarget(recoveryBase,requested);
    float fraction=1.f;
    if(catchingUp){
        const float reach=std::max(blade*1.08f,hilt+std::max(previous,exposed));
        const float lag=length(sub(requested.guard,recoveryBase.guard))+toTarget.angle*reach;
        if(lag>.025f){
            const float motion=length(sub(requested.guard,lastRequest.guard))+Path(lastRequest,requested).angle*reach;
            const float recover=lag*(1.f-std::exp(-stepSeconds/.045f))+stepSeconds;
            fraction=std::min(1.f,std::min(motion+recover,8.f*stepSeconds)/lag);
        }
    }
    Pose goal=toTarget.at(fraction);
    const Pose originalGoal=goal;
    scabbard_scene_link::Snapshot snap;
    if(!request(owner,now,Path(held.shown,goal),blade,hilt,std::max(previous,exposed),snap)){
        if(!lastHeldScene.currentBody(now)||now<lastHeldScene.scene->time)return false;
        snap=lastHeldScene;snap.request.time=now;
        // No waiting on a new scene, guessed free volume or relaxed checks:
        // query tests the whole sweep, validAtCommit checks its revision.
    }
    // The preparation worker can publish during the multi-panel cast.
    // A single retry reuses the same input and time, before committing any
    // pose or sound. Do not equate a worker revision with a stalled hand.
    for(unsigned pass=0;pass<2;++pass){
    if(!contact_control::service.valid(snap.world,snap.request)&&!scabbard_scene_link::refreshWorld(snap)){
        if(!pass)continue;
        return false;
    }
    lastHeldScene=snap;
    auto obstacles=(serial&&snap.serial==serial&&snap.withSteel&&(snap.freeHand?!drawingHand:!onRail))?snap.withSteel:snap.scene;
    const auto shape=onRail?Shape::Seated:Shape::Case;const unsigned masks=1u|(drawingHand?2u:0u);
    contact_scene::SweptBounds tested;
    Pose next=held.shown;float extension=previous;
    const bool rooted=playerRoot&&finite(*playerRoot)&&held.rootKnown&&snap.havePlayerRoot&&
        length(sub(*playerRoot,snap.playerRoot))<.8f&&
        (continuous||length(sub(held.playerRoot,snap.playerRoot))<.8f);
    const V firstShift=rooted?sub(held.playerRoot,snap.playerRoot):V{};
    const V lastShift=rooted?sub(*playerRoot,snap.playerRoot):V{};
    V fromShift=firstShift;
    Pose priorRequest=lastRequest;
    goal=originalGoal;
    if(rooted&&haveTurn&&obstacles==snap.withSteel&&snap.freeHand){
        // A copied skin can be one or more input ticks behind. Only rotate
        // the independent palm suffix. The world and the rest of the body
        // stay in their actual measured frames.
        const float lag=turnDelta(turnDegrees,snap.turnDegrees);
        if(std::fabs(lag)>.00001f&&std::fabs(lag)<=1.58f){
            const CarryTurn turn(sub(sub(*anchor,lastShift),obstacles->origin),lag);
            auto paired=std::make_shared<contact_scene::Scene>(*obstacles);
            for(size_t i=snap.scene->surfaces.size();i<paired->surfaces.size();++i){
                auto& old=paired->surfaces[i];
                if(!old||!scabbard_pair::handPad(serial,old->id)||old->form!=contact_scene::Form::Capsule)continue;
                auto pad=std::make_shared<contact_scene::Surface>(*old);
                pad->a=turn.point(pad->a);pad->b=turn.point(pad->b);
                old=std::move(pad);
            }
            obstacles=std::move(paired);
        }
        // Sweep the shared part of this turn separately. Only the other
        // grip is co-rotating. A wall, torso or arm still vetoes transport.
        const float delta=turnDelta(turnDegrees,held.turnDegrees);
        if(continuous&&held.turnKnown&&!held.worldBlocked&&!catchingUp&&
           std::fabs(delta)>.00001f&&std::fabs(delta)<=1.58f){
            const V keepShift[]={firstShift,firstShift};
            const int n=int(std::ceil(std::fabs(delta)/.06f));
            Pose cursor=held.shown;
            bool clear=true;
            for(int i=1;i<=n;++i){
                const CarryTurn turn(held.anchor,delta*i/n);
                const auto step=turn.pose(held.shown);Hit block{};
                if(!sweep(*snap.scene,Path(cursor,step),shape,blade,hilt,extension,extension,masks,
                          now,tested,block,false,nullptr,keepShift)||block.touching){clear=false;break;}
                cursor=step;
            }
            if(clear){next=cursor;priorRequest=CarryTurn(held.anchor,delta).pose(lastRequest);}
        }
    }
    const bool release=!exposureOnly&&held.haveSweep&&!catchingUp&&(held.playerBlocked||held.worldBlocked||held.releasing)
        && releasePressure(goal,priorRequest,next,
            continuous&&held.rootKnown&&!held.worldBlocked?sub(*playerRoot,held.playerRoot):V{},stepSeconds);
    const V freshGrip=sub(sub(requested.guard,priorRequest.guard),sub(lastShift,firstShift));
    float freshFraction=1.f;
    bool sawWorld=false,sawPlayer=false;
    auto advance=[&](const Pose& target,float targetExtension,Hit& stop,bool* casing=nullptr){
        const Path path(next,target);
        const V shifts[]={fromShift,lastShift};
        if(!sweep(*obstacles,path,shape,blade,hilt,extension,targetExtension,masks,now,tested,stop,false,casing,rooted?shifts:nullptr))return false;
        float t=1;
        if(stop.touching){
            sawWorld|=stop.kind!=Kind::Player;sawPlayer|=stop.kind==Kind::Player;
            const float reach=std::max(blade*1.08f,hilt+std::max(extension,targetExtension));
            const float travel=length(sub(target.guard,next.guard))+path.angle*reach+std::fabs(targetExtension-extension);
            t=std::clamp(stop.fraction-.001f/std::max(.001f,travel),0.f,1.f);
        }
        freshFraction*=1.f-t;
        next=path.at(t);extension+=(targetExtension-extension)*t;fromShift=add(fromShift,mul(sub(lastShift,fromShift),t));return true;
    };
    Hit stop{};bool struckCasing=false;
    if(!advance(goal,exposed,stop,&struckCasing))return false;
    const Pose atHit=next;
    if(stop.touching&&unit(stop.normal)){
        // Recover the tangential part of the tracked motion. For rotations,
        // compare the actual point that struck the wall at the requested
        // orientation, so the far end can pivot while the contact stays put.
        const Path turn(next,goal);
        const V arm=sub(stop.point,next.guard);
        const V moved=add(goal.guard,contact_runtime::BladeTurn::rotate(turn.rotation,arm));
        const V surfaceTravel=rooted&&stop.kind==Kind::Player?sub(lastShift,fromShift):V{};
        // Stored pressure is not another swipe across the next fingertip.
        // Re-project only new tangential tracking when a palm stays pressed.
        const bool palm=serial&&stop.kind==Kind::Player&&scabbard_pair::handPad(serial,stop.surface);
        const bool pressing=palm&&held.playerBlocked&&!catchingUp&&!exposureOnly;
        const auto fresh=mul(freshGrip,freshFraction);
        const auto tangent=sub(fresh,mul(stop.normal,std::min(0.f,dot(fresh,stop.normal))));
        const float closing=std::min(0.f,dot(sub(sub(moved,stop.point),surfaceTravel),stop.normal));
        Pose glide=goal;glide.guard=sub(glide.guard,mul(stop.normal,closing));
        if(pressing)glide.guard=add(add(next.guard,surfaceTravel),tangent);
        if(turn.angle>.0001f&&closing<-.0001f){
            // A wrist turn can meet a fingertip near the mouth, an arm,
            // or scenery at the far tip. In every case shorten the turn
            // before moving the grip sideways. Keep the user's translation
            // along the surface and sweep the complete alternative pose.
            const float shift=dot(sub(sub(goal.guard,next.guard),surfaceTravel),stop.normal);
            const float rotation=closing-shift;
            const float tilt=length(sub(next.out,goal.out));
            // Rolling the oval casing needs a few tenths of a millimetre
            // of clearance at the palm. Cancelling that rotation completely
            // locked roll until the fingers separated, then paid it at once.
            const bool axial=tilt<.25f*turn.angle;
            if(axial&&palm){
                V pressure=sub(goal.guard,add(next.guard,surfaceTravel));
                float depth=length(pressure);
                if(depth>.001f && dot(pressure,stop.normal)<-.65f*depth){
                    pressure=mul(pressure,1.f/depth);
                    const float rollClearance=std::min(.015f,.025f*turn.angle+.00025f);
                    glide.guard=sub(add(add(next.guard,surfaceTravel),pressing?tangent:V{}),mul(pressure,rollClearance));
                }
            }else if(rotation<-.0001f){
                glide=turn.at(std::clamp(shift/(-rotation),0.f,1.f));
                glide.guard=sub(goal.guard,mul(stop.normal,std::min(shift,0.f)));
            }
        }
        Hit second{};
        if(!advance(glide,extension,second))return false;
        // An acute corner can veto a compound roll while leaving a pure
        // translation along the original face free.
        if(second.touching){
            const bool playerCorner=stop.kind==Kind::Player && second.kind==Kind::Player;
            const bool mixed=(stop.kind==Kind::Player)!=(second.kind==Kind::Player);
            V cornerTravel=playerCorner&&rooted?sub(lastShift,fromShift):V{};
            if(continuous&&rooted&&mixed&&!catchingUp&&unit(second.normal)){
                // Move with the arm along the stationary wall. In this
                // frame each of the two planes has zero normal velocity.
                const V player=stop.kind==Kind::Player?stop.normal:second.normal;
                const V wall=stop.kind==Kind::Player?second.normal:stop.normal;
                const V tangent=sub(player,mul(wall,dot(player,wall)));
                const float d=dot(tangent,tangent);
                if(d>.01f)cornerTravel=mul(tangent,dot(sub(lastShift,fromShift),player)/d);
            }
            V slide=sub(sub(goal.guard,next.guard),cornerTravel);
            if(pressing)slide=mul(freshGrip,freshFraction);
            const Plane planes[]={{stop.normal,0},{second.normal,0}};
            if((playerCorner||mixed) && unit(second.normal))slide=cornerSlide(slide,stop.normal,second.normal);
            if(unit(second.normal)&&(playerCorner||mixed||project(slide,planes,2))&&length(mixed?add(slide,cornerTravel):slide)>.0001f){
                glide=next;glide.guard=add(add(next.guard,slide),cornerTravel);
                if(!advance(glide,extension,second))return false;
            }
        }
    }
    // A stopped local roll or a second player contact can leave part of
    // the carrier's walk unconsumed. This is not an independent hand move.
    // Finish that translation against real world geometry before advancing
    // the stored player root, even if the local cone admitted zero motion.
    if(rooted && sawPlayer && !sawWorld){
        const auto remainder=sub(lastShift,fromShift);
        if(length(remainder)>.00001f){
            Pose carried=next;carried.guard=add(next.guard,remainder);
            Hit wall{};
            const Path transport(next,carried);
            if(!sweep(*obstacles,transport,shape,blade,hilt,extension,extension,masks,now,tested,wall,
                      false,nullptr,nullptr,true))return false;
            if(wall.touching){
                sawWorld=true;
                next=transport.at(std::max(0.f,wall.fraction-.001f/length(remainder)));
            }else next=carried;
        }
    }
    if(!contact_control::service.validAtCommit(snap.world,snap.request,tested)){
        if(!pass && contact_control::service.replacedSinceHeldContact(snap.world,snap.request))continue;
        return false;
    }
    if(impact&&serial)casingSound.sample(serial,now,requested,atHit,stop,struckCasing,*impact);
    // A bounded step can hit a wall and still slide a long way toward the grip.
    // Stay in recovery while that step actually advances. A stationary push
    // into the face has no admissible travel and must return to normal tracking.
    bool moreRecovery=fraction<1.f;
    if(moreRecovery && stop.touching){
        const float reach=std::max(blade*1.08f,hilt+std::max(previous,exposed));
        const float advanced=length(sub(next.guard,held.shown.guard))+Path(held.shown,next).angle*reach;
        moreRecovery=advanced>.001f;
    }
    held={owner,next,extension,onRail,now,true,moreRecovery,requested,
          haveRoot?*playerRoot:V{},haveRoot,sawPlayer&&!sawWorld,sawWorld,
          haveRoot?*playerRoot:V{},haveRoot,release&&!sawWorld&&!sawPlayer,
          haveTurn?*anchor:V{},turnDegrees,haveTurn};
    publish(next,extension);return true;
    }
    return false;
}
// Checking newly exposed steel is a second query at the same wrist pose.
// Keep its admitted extension, but never let it erase a wall contact, mark
// the hand free or replace the motion clock of the primary carry solve.
inline bool resolveExposure(const avatar_rig::Owner& owner,bool drawingHand,const Pose& native,
                            const Pose& rail,float blade,float hilt,float& exposed,const V* root,uint64_t serial){
    const Held before=held;Pose same;
    // Preserve the pickup identity for free-palm geometry. The active drawing
    // hand is already exempt. Never emit a second impact or ease the wrist
    // again while testing only a change of extension.
    const bool ok=resolveHeld(owner,drawingHand,true,native,rail,blade,hilt,exposed,same,&exposed,
                              serial,nullptr,contact_control::nowNs(),root,true);
    if(before.owner.matches(owner) && held.owner.matches(owner)){
        held=before;
        if(ok)held.exposed=exposed;
    }
    return ok;
}
inline bool sweepLoose(const avatar_rig::Owner& owner,const Pose& from,const Pose& to,float blade,float hilt,
                       scabbard_slide::Contact& hit){
    hit={};
    if(!scabbard_slide::validPose(from)||!scabbard_slide::validPose(to)||
       !std::isfinite(blade)||blade<.22f||blade>1.3f||!std::isfinite(hilt)||hilt<.05f||hilt>.6f)return false;
    const uint64_t now=contact_control::nowNs();const Path path(from,to);
    scabbard_scene_link::Snapshot snap;
    if(!request(owner,now,path,blade,hilt,0,snap,true))return false;
    if(!contact_control::service.valid(snap.world,snap.request)&&!scabbard_scene_link::refreshWorld(snap))return false;
    contact_scene::SweptBounds tested;Hit stop{};
    if(!sweep(*snap.scene,path,Shape::Loose,blade,hilt,0,0,0,now,tested,stop))return false;
    if(held.owner.matches(owner)&&!held.onRail&&enabled()){
        // Loose steel normally queries static scenery. The casing in the
        // other hand is the one dynamic object it must also encounter.
        contact_scene::Scene casingScene;
        casingScene.epoch=snap.scene->epoch;casingScene.time=snap.scene->time;casingScene.complete=true;
        casingScene.origin=snap.scene->origin;casingScene.minimum=snap.scene->minimum;casingScene.maximum=snap.scene->maximum;
        scabbard_pair::addCasing(casingScene,held.shown,blade,1,now);
        Hit other{};
        if(!sweep(casingScene,path,Shape::Loose,blade,hilt,0,0,0,now,tested,other,true))return false;
        if(other.touching&&(!stop.touching||other.fraction<stop.fraction))stop=other;
    }
    if(!contact_control::service.validAtCommit(snap.world,snap.request,tested))return false;
    if(stop.touching){
        if(!unit(stop.normal)||!finite(stop.point))return false;
        hit={std::min(stop.fraction,std::nextafter(1.f,0.f)),stop.normal,stop.point,stop.kind==contact_constraints::Kind::World};
    }
    return true;
}
}
