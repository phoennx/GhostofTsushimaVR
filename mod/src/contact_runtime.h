#pragma once
#include <limits>
#include "contact_scene.h"
#include "melee.h"
#include "fbik.h"
#include "third_party/cyberpunk-vr/visual_contact.h"
#include <mutex>

// The animation-side boundary consumes an OWNED scene and final, caught-up
// world-space targets. It has no engine pointers, camera writes or native calls.
// The game's adapter supplies a body-tick time in the same monotonic clock as
// scene acquisition. An OpenXR prediction timestamp is NOT that clock.
namespace contact_runtime {
using contact_constraints::V;
using contact_constraints::Point;
using contact_constraints::Part;
using contact_constraints::Kind;
using contact_constraints::State;
using contact_constraints::Result;
using contact_constraints::finite;
using contact_constraints::length;
using contact_constraints::add;
using contact_constraints::sub;
using contact_constraints::mul;
using Scene=contact_scene::Scene;
struct Capsule {
    V a{},b{};float radius=0;
    // Optional fixed maximum length for a rigid, owned item. Sampling from its
    // actual length on every pose makes rounding at an interval boundary change
    // point count/radii and repeatedly reset continuous contact history.
    float lengthBound=0;
    bool gripHardware=false; // hilt/guard only, never the cutting edge
    V halfWidth{}; // rounded flat strip, in world metres after publication
    uint8_t swingForearm=0; // avatar arm mask for just the moving handle
};
// Return the separating vector from a finite torso axis to the flat cutting
// panel, and the point on that axis. The minimum is at an end or an edge
// unless the axis intersects the interior. A centreline crossing has no
// unique outward side and must use the regular constrained solver.
inline bool axisToBladePanel(V start,V end,const Capsule &blade,V &separation,V &onAxis){
    using contact_constraints::dot;
    using contact_geometry::closestTriangle;
    using contact_geometry::cross;
    using contact_scene::closestLinks;
    const V quad[]={sub(blade.a,blade.halfWidth),add(blade.a,blade.halfWidth),
                    add(blade.b,blade.halfWidth),sub(blade.b,blade.halfWidth)};
    const V axis=sub(end,start);
    V normal;
    if(!contact_geometry::normal(cross(sub(quad[1],quad[0]),sub(quad[2],quad[0])),normal))return false;
    const float slope=dot(axis,normal);
    if(std::abs(slope)>.00001f){
        const float t=-dot(sub(start,quad[0]),normal)/slope;
        if(t>=0&&t<=1){
            const V at=add(start,mul(axis,t));
            for(unsigned i:{1u,2u})
                if(length(sub(closestTriangle(at,quad[0],quad[i],quad[i+1]),at))<.00001f)return false;
        }
    }
    float nearest=std::numeric_limits<float>::max();
    const auto observe=[&](V gap,float along){
        const float squared=dot(gap,gap);
        if(squared<nearest){nearest=squared;separation=gap;onAxis=add(start,mul(axis,along));}
    };
    for(float along:{0.f,1.f}){
        const V at=add(start,mul(axis,along));
        for(unsigned i:{1u,2u})observe(sub(closestTriangle(at,quad[0],quad[i],quad[i+1]),at),along);
    }
    for(unsigned edge=0;edge<4;++edge){
        float onBlade,onBody;
        const V gap=closestLinks(quad[edge],quad[(edge+1)%4],start,end,onBlade,onBody);
        observe(gap,onBody);
    }
    return finite(separation)&&finite(onAxis);
}
struct Hand {
    bool valid=false;
    V wrist{},palm{};float radius=.045f;
    uint64_t item=0; // held-item generation, not just its shape/point count
    Capsule weapon[8]{};unsigned weapons=0;
    V elbow{}; bool elbowTracked=false; // proximal reference for entering a scene already in contact
    bool palmTracked=true; // an owned wrist can still carry its blade while finger tracking blends
    contact_constraints::ArmReach reach{};
    bool fixedGrip=false; // current rendered palm attached to the sheathed weapon
    bool forearmPalm=false; // fallback centre follows the elbow when finger tracking is unavailable
    contact_scene::HandShape shape{};
    bool movable() const{return valid&&!fixedGrip;}
};
// Unit normal from the nearest current player capsule to the displayed blade.
// The gripping forearm may legitimately sit inside its own handle.
inline bool restingBodySide(const Hand &hand,const Scene &scene,unsigned gripMask,V &normal,float &gap){
    gap=.004f;bool found=false;
    for(const auto &surface:scene.surfaces){
        if(!surface||surface->kind!=Kind::Player||surface->form!=contact_scene::Form::Capsule||!(surface->parts&2))continue;
        for(unsigned k=0;k<hand.weapons;++k){
            auto piece=hand.weapon[k];
            if(piece.gripHardware&&(surface->attachedHandMask&gripMask))continue;
            piece.a=sub(piece.a,scene.origin);piece.b=sub(piece.b,scene.origin);
            V distance{},onBody{};
            if(length(piece.halfWidth)>0){
                if(!axisToBladePanel(surface->a,surface->b,piece,distance,onBody))continue;
            }else{
                float u,v;distance=contact_scene::closestLinks(piece.a,piece.b,surface->a,surface->b,u,v);
            }
            const float separation=length(distance)-piece.radius-surface->radius;
            if(separation<-.002f||separation>=gap)continue;
            V axis;if(!contact_geometry::normal(distance,axis))continue;
            gap=separation;normal=axis;found=true;
        }
    }
    return found;
}
struct Frame {
    uint64_t epoch=0,tick=0,time=0; // body tick ID and monotonic nanoseconds
    bool hands=false,weapons=false;
    Hand hand[2];
    // The adapter explicitly joins a right-held hilt or a left-held bow/nocked
    // arrow. Both hands and every connected item then belong to one solve.
    // Merely touching a second item is not authorization to join the hands.
    bool support=false;
    unsigned holder=1;
    bool touchHands=false,gripTaken[2]{},sheathedHilt=false;
    Capsule hilt{},sheathedGuard[3]{};
    unsigned sheathedGuardCount=0;
    bool copiedPresentation=false,rawPresentation=false;
    bool playerBlade=false; // only a positively identified held katana or training sword
    bool swinging=false; // measured on the raw pose, reused on every corrected candidate
};
// These are uncorrected sword positions in Jin's frame, in metres. Neither
// root travel/turn, a combat intent, nor a pinned display pose is a stroke.
struct GripStroke {
    uint64_t epoch=0,item=0,time=0;
    V wrist{},tip{};bool support=false,active=false;
    bool update(const Frame &frame,V grip,V end){
        if(!frame.playerBlade||!frame.weapons||frame.holder>1||!frame.epoch||!frame.time||
           !frame.hand[frame.holder].item||!finite(grip)||!finite(end)){*this={};return false;}
        const auto key=frame.hand[frame.holder].item;
        const bool same=epoch==frame.epoch&&key==item&&support==frame.support;
        if(same&&time==frame.time)return active; // copied presentation
        bool next=false;
        if(same&&frame.time>time&&frame.time-time<=60000000ull){
            const float dt=std::max(.004f,float(frame.time-time)*1.e-9f);
            const float travel=length(sub(end,tip)),move=length(sub(grip,wrist));
            // Angular strokes can have a near-stationary wrist. Hysteresis
            // applies to speed only. A stopped hand has no grace timer.
            next=move<=.025f+dt*14.f && travel<=.045f+dt*37.f &&
                (travel>dt*(active?1.65f:2.8f)||move>dt*(active?1.1f:1.85f));
        }
        *this={frame.epoch,key,frame.time,grip,end,frame.support,next};return next;
    }
};
struct Output {
    bool valid[2]{};
    V translation[2]{};
    Result contact[2]{};
    bool repeated=false;
    bool crossedUnresolved=false;
    bool movingBodyOverlap=false;
    // Pose-job trace only. Never used by the physics resolver.
    unsigned gripPath=0,blockedBody=32;
};

// A complete source acquisition replaces the scene; a failed acquisition
// invalidates it instead of presenting a partially populated world as clear.
// Readers never wait for a native query or for BVH construction. The producer
// prepares outside this lock, and the reader's try-lock refuses a busy exchange.
class Exchange {
    std::mutex lock;
    std::shared_ptr<const Scene> current;
    uint64_t epoch=0,time=0;
public:
    bool publish(uint64_t generation,uint64_t sample,std::shared_ptr<const Scene> scene){
        std::lock_guard<std::mutex> guard(lock);
        if(!generation||!sample||generation<epoch||(epoch==generation&&sample<time))return false;
        epoch=generation;time=sample;
        const bool valid=scene&&scene->complete&&!scene->playerOnly&&scene->epoch==epoch&&scene->time==time;
        current=valid?std::move(scene):nullptr;
        return valid;
    }
    std::shared_ptr<const Scene> read(uint64_t generation,uint64_t sample){
        std::unique_lock<std::mutex> guard(lock,std::try_to_lock);
        if(!guard.owns_lock()||generation!=epoch||sample<time||sample-time>100000000ull)return {};
        return current;
    }
    bool confirms(const Scene &prior,const contact_scene::SweptBounds *tested,uint64_t poseTime){
        std::shared_ptr<const Scene> next;
        {
            std::unique_lock<std::mutex> guard(lock,std::try_to_lock);
            if(!guard.owns_lock()||!current||epoch!=prior.epoch||time<prior.time||
               time-prior.time>100000000ull||(time>poseTime&&time-poseTime>100000000ull))return false;
            next=current;
        }
        // Acquisition can provisionally retain a snapshot before the pose has
        // supplied its sweeps. Commit checks their complete volume in both scenes.
        if((tested&&(!tested->coveredBy(prior)||!tested->coveredBy(*next)))||next->origin.x!=prior.origin.x||
           next->origin.y!=prior.origin.y||next->origin.z!=prior.origin.z)return false;
        if(next->changes&&next->previousWorldSample==prior.time){
            if(!next->changes->certifiable)return false;
            // Provisional access has no swept volume yet. Commit must prove
            // its complete volume against both scenes and the changed regions.
            return !tested||next->changes->misses(tested->minimum,tested->maximum);
        }
        if(next->surfaces!=prior.surfaces||next->motion.size()!=prior.motion.size())return false;
        // The cache shares a Surface only for exact owned shape, transform,
        // classification and owner equality. A fresh observation can still
        // change impact speed. Confirm that evidence independently.
        const auto equal=[](V a,V b){return a.x==b.x&&a.y==b.y&&a.z==b.z;};
        for(size_t i=0;i<prior.motion.size();++i){
            const auto &a=prior.motion[i],&b=next->motion[i];
            if(a.known!=b.known||a.awaitingSecondSample!=b.awaitingSecondSample)return false;
            if(a.known&&(!equal(a.origin,b.origin)||!equal(a.atOrigin,b.atOrigin)||
               !equal(a.gradient[0],b.gradient[0])||!equal(a.gradient[1],b.gradient[1])||
               !equal(a.gradient[2],b.gradient[2])))return false;
        }
        return true;
    }
};

struct Group {
    Point points[State::capacity]{};unsigned count=0;
    bool append(V p,float r,Part part){
        if(!finite(p)||!std::isfinite(r)||r<=0||r>.25f||count==State::capacity)return false;
        points[count++]={p,r,part};return true;
    }
    bool capsule(const Capsule &c){
        const unsigned first=count;const bool ok=capsulePoints(c);
        for(unsigned i=first;i<count;++i){
            points[i].gripHardware=c.gripHardware;points[i].swingForearm=c.swingForearm;
        }
        return ok;
    }
    bool capsulePoints(const Capsule &c){
        if(!finite(c.a)||!finite(c.b)||!std::isfinite(c.radius)||c.radius<=0||c.radius>.20f)return false;
        const float distance=length(sub(c.b,c.a));
        if(!std::isfinite(distance)||distance>3.f)return false;
        const float span=c.lengthBound>0?c.lengthBound:distance;
        // Publication and rebuilding the same rotated mesh must agree under
        // the ten-micrometre tolerance used by the measured item adapter.
        if(!std::isfinite(c.lengthBound)||c.lengthBound<0||span>3.f||distance>span+.00001f)return false;
        const float width=length(c.halfWidth);
        if(width>0){
            // Broad spheres enclose short panels. The scene refines an actual
            // candidate against the panel before it can move the wrist.
            const unsigned n=std::max(1u,unsigned(std::ceil(span/.065f)));
            if(!std::isfinite(width)||width>.12f||n>State::capacity-count)return false;
            const V along=mul(sub(c.b,c.a),.5f/n);
            const float bound=span/(2*n)+width+c.radius;
            for(unsigned i=0;i<n;++i){
                if(!append(add(c.a,mul(sub(c.b,c.a),(i+.5f)/n)),bound,Part::Weapon))return false;
                auto &p=points[count-1];p.along=along;p.across=c.halfWidth;p.skin=c.radius;
            }
            return true;
        }
        if(distance<.00001f)return append(c.a,c.radius,Part::Weapon);
        const unsigned intervals=unsigned(std::ceil(span/(2*c.radius)));
        if(intervals+1>State::capacity-count)return false;
        // Cover the WHOLE capsule, including the gaps between samples. At the
        // midpoint of each interval the capsule's outer radius is still covered.
        // Uninflated point samples can let a thin wall pass between blade points.
        const float halfStep=span/(2*intervals);
        const float radius=std::sqrt(c.radius*c.radius+halfStep*halfStep);
        for(unsigned i=0;i<=intervals;++i){
            const V at=add(c.a,mul(sub(c.b,c.a),float(i)/intervals));
            if(!append(at,radius,Part::Weapon))return false;
            Point &station=points[count-1];
            station.capsuleSkin=c.radius;station.along=sub(c.a,at);station.across=sub(c.b,at);
        }
        return true;
    }
    bool append(const Hand &h,bool hands,bool weapons,bool supportPalm=false){
        if(!h.movable()||!finite(h.wrist)||!finite(h.palm)||h.weapons>8)return false;
        if(hands&&h.palmTracked){
            if(!append(h.palm,h.radius,Part::Hand))return false;
            points[count-1].supportPalm=supportPalm;
        }
        if(weapons){
            if(h.weapons&&!h.item)return false;
            for(unsigned i=0;i<h.weapons;++i)if(!capsule(h.weapon[i]))return false;
        }
        return true;
    }
};

inline void translateDrawn(Hand &hand,V delta){
    hand.wrist=add(hand.wrist,delta);hand.palm=add(hand.palm,delta);
    for(unsigned i=0;i<hand.weapons;++i){
        hand.weapon[i].a=add(hand.weapon[i].a,delta);hand.weapon[i].b=add(hand.weapon[i].b,delta);
    }
}
// A palm can slide from the guard onto several blade sections in one contact.
// Keep their common held-item identity separate from rig, hilt and palm IDs.
inline uint64_t heldBladeSurface(uint64_t item){
    constexpr uint64_t tag=uint64_t(3)<<62;
    return tag|(item&~tag);
}
inline uint64_t palmSurface(unsigned side){return (uint64_t(1)<<62)+20+side;}
constexpr uint64_t hiltSurface=(uint64_t(1)<<62)+16; // grip plus three guard strips
inline bool isHiltSurface(uint64_t id){return id>=hiltSurface && id<hiltSurface+4;}
inline bool reachableHiltPalm(void *data,const contact_constraints::Sweep &incoming,const contact_constraints::ArmReach &reach,bool fresh,Result &contact){
    using contact_constraints::Sweep;
    using contact_constraints::Hit;
    const auto hiltHit=std::find_if(contact.contacts,contact.contacts+contact.count,
        [](const contact_feedback::Contact &hit){return isHiltSurface(hit.surface);});
    if(hiltHit==contact.contacts+contact.count)return false;
    auto &context=*static_cast<contact_scene::QueryContext*>(data);
    const Point &p=*incoming.patch;
    // On first acquisition the two hands may already overlap around the hilt.
    // A straight exit from a convex shape is safe when it moves outward along
    // its initial separating normal and finishes clear of the entire scene.
    contact_scene::HandObstacle other[14]{};
    V initialNormals[14]{};
    unsigned overlapCount=0;
    auto entry=context;entry.heldBlade=other;entry.bladeCount=0;
    bool insideHilt=false;
    if(fresh){
        if(context.bladeCount>sizeof(other)/sizeof(other[0]))return false;
        for(unsigned i=0;i<context.bladeCount;++i){
            const auto &shape=context.heldBlade[i];
            contact_scene::Touch touch{};
            const bool hilt=isHiltSurface(shape.id);
            const bool palm=shape.id==palmSurface(0) || shape.id==palmSurface(1);
            bool overlap=false;
            if(palm&&shape.palm&&(shape.palm->count||context.worldHand)){
                const Sweep at{p.position,p.position,p.radius,Part::Hand,incoming.toTime,incoming.toTime,&p,&p};
                Hit hit{};
                contact_scene::sweepHands(shape,at,context.worldHand,context.worldHand,context.time,hit);
                overlap=hit.touching;touch.normal=hit.normal;
            }else if(hilt||palm){
                const auto *pads=context.shapeFor(shape);
                const bool posed=pads&&pads->count;
                for(unsigned j=0;j<(posed?pads->count:1u);++j){
                    const V center=posed?add(p.position,pads->pads[j].offset):p.position;
                    const float radius=posed?pads->pads[j].radius:p.radius;
                    if(contact_scene::roundedPanel(center,center,radius,shape.a,shape.b,shape.halfWidth,shape.radius,touch)==contact_scene::Status::Hit){
                        overlap=true;break;
                    }
                }
            }
            if(overlap){
                initialNormals[overlapCount++]=touch.normal;
                insideHilt|=hilt;
            }else other[entry.bladeCount++]=shape;
        }
    }
    const auto clear=[](contact_scene::QueryContext &ctx,const Sweep &path){
        Hit hit{};return contact_scene::query(&ctx,&path,1,&hit)&&!hit.touching;
    };
    const V shoulder=add(p.position,reach.center);
    const auto accept=[&](V at){
        if(length(sub(at,shoulder))>reach.radius+.00001f)return false;
        Sweep current{at,at,p.radius,Part::Hand,incoming.toTime,incoming.toTime,&p,&p};
        if(!clear(context,current))return false;
        Sweep path=incoming;path.to=at;
        if(!clear(context,path)){
            if(!insideHilt)return false;
            // On initial acquisition only, escape an already intersecting hilt.
            const V exit=sub(at,p.position);
            for(unsigned i=0;i<overlapCount;++i)
                if(contact_geometry::dot(exit,initialNormals[i])<-.00001f)return false;
            // Sweep the remaining path against Jin, the world and every other shape.
            current.from=p.position;
            if(!clear(entry,current))return false;
        }
        contact.translation=sub(at,p.position);return true;
    };
    if(fresh&&insideHilt){
        // On release the authored wrist legitimately started inside the hilt.
        // Find the nearest finite surface from the current material contact,
        // instead of pushing straight out to the limit of the arm's reach.
        for(unsigned seed=0;seed<3;++seed){
            V separated=p.position;
            if(seed==1)separated=add(separated,mul(hiltHit->normal,.004f));
            if(seed==2&&overlapCount)separated=add(separated,mul(initialNormals[0],.005f));
            for(unsigned pass=0;pass<12;++pass){
                const Sweep still{separated,separated,p.radius,Part::Hand,incoming.toTime,incoming.toTime,&p,&p};
                Hit hit{};if(!contact_scene::query(&context,&still,1,&hit))break;
                if(!hit.touching){if(accept(separated))return true;break;}
                if(!isHiltSurface(hit.surface)||!contact_constraints::unit(hit.normal))break;
                const float depth=contact_constraints::dot(hit.normal,sub(hit.point,separated))+p.radius+hit.supportAdjust;
                if(!std::isfinite(depth)||depth>.10f)break;
                separated=add(separated,mul(hit.normal,std::max(0.f,depth)+.00065f));
            }
        }
    }
    if(accept(incoming.from))return true;
    V radial{},tangent{};
    if(!contact_geometry::normal(sub(contact.translation,reach.center),radial))return false;
    if(!contact_geometry::normal(contact_geometry::cross(radial,contact.contacts[0].normal),tangent)){
        if(!contact_geometry::normal(contact_geometry::cross(radial,std::fabs(radial.z)<.7f?V{0,0,1}:V{1,0,0}),tangent))return false;
    }
    const V across=contact_geometry::cross(radial,tangent);
    const V directions[]={tangent,across,mul(tangent,-1),mul(across,-1),
        mul(add(tangent,across),.70710678f),mul(sub(tangent,across),.70710678f),
        mul(sub(across,tangent),.70710678f),mul(add(tangent,across),-.70710678f)};
    const float usable=reach.radius-.0007f;
    if(usable<=0)return false;
    if(accept(add(shoulder,mul(radial,usable))))return true;
    // Check a bounded neighbourhood around the nearest point on the arm's
    // reach sphere. Following a curved pommel or guard edge can go around its
    // finite end even when its infinite tangent plane cannot meet that sphere.
    for(float distance:{.25f,.5f,1.f,2.f}){
        for(V direction:directions){
            V onSphere=add(mul(radial,reach.radius),mul(direction,distance*p.radius));
            if(contact_geometry::normal(onSphere,onSphere) && accept(add(shoulder,mul(onSphere,usable))))return true;
        }
    }
    return false;
}
// When scenery first appears, the elbow and wrist can already be under a
// floor. Find the near face on the actual upper arm from a verified clear
// shoulder. A bent arm whose two segments go around an edge stays free.
inline bool upperArmEntry(const Hand &hand,const contact_scene::QueryContext &context,V &offset){
    if(!hand.elbowTracked||!(hand.reach.radius>0))return false;
    const V shoulder=add(hand.wrist,hand.reach.center);
    contact_scene::QueryContext world=context;
    world.externalOnly=true;world.heldBlade=nullptr;world.bladeCount=0;
    contact_scene::SweptBounds tested;
    if(context.tested){tested=*context.tested;world.tested=&tested;}
    using contact_constraints::Sweep;
    using contact_constraints::Hit;
    const auto sweep=[&](V a,V b){return Sweep{a,b,hand.radius,Part::Hand,context.time,context.time};};
    const Sweep arm[]={sweep(shoulder,shoulder),sweep(shoulder,hand.elbow)};
    Hit hit[2]{};
    if(!contact_scene::query(&world,arm,2,hit)||hit[0].touching||!hit[1].touching||
       hit[1].kind!=Kind::World||!contact_constraints::unit(hit[1].normal))return false;
    const auto &entry=hit[1];
    if(contact_constraints::dot(sub(hand.palm,entry.point),entry.normal)>=hand.radius)return false;
    const auto outside=[&](const Hit &h){return add(h.point,mul(h.normal,hand.radius+.002f));};
    const auto accept=[&](V start,contact_scene::SweptBounds bounds){
        const V delta=sub(start,hand.palm);
        if(!finite(delta)||length(delta)>.75f)return false;
        const auto from=sweep(start,start),path=sweep(start,hand.palm);
        auto all=context,external=world;
        if(context.tested)all.tested=external.tested=&bounds;
        Hit clearance{},crossing{};
        if(!contact_scene::query(&all,&from,1,&clearance)||clearance.touching||
           !contact_scene::query(&external,&path,1,&crossing)||!crossing.touching||crossing.surface!=entry.surface)return false;
        if(context.tested)*context.tested=bounds;
        offset=delta;return true;
    };
    const V nearArm=outside(entry);
    // An upper arm can enter the rounded edge of a ledge, while the hand is
    // directly below its flat top. Prefer that shorter way out when a sweep
    // over the hand confirms the same solid and a face within 45 degrees of horizontal.
    if(shoulder.z>hand.palm.z+hand.radius){
        const V above{hand.palm.x,hand.palm.y,shoulder.z};
        const Sweep down[]={sweep(above,above),sweep(above,hand.palm)};
        Hit floor[2]{};auto floorView=world;auto floorBounds=tested;
        if(context.tested)floorView.tested=&floorBounds;
        if(contact_scene::query(&floorView,down,2,floor)&&!floor[0].touching&&floor[1].touching&&
           floor[1].surface==entry.surface&&floor[1].normal.z>=.7071f){
            const V top=outside(floor[1]);
            if(length(sub(top,hand.palm))<length(sub(nearArm,hand.palm))&&accept(top,floorBounds))return true;
        }
    }
    return accept(nearArm,tested);
}
// Track the rigid arc about the actual wrist. Straight tip-to-tip casts
// cut inside a swing and miss posts or edges between the two endpoint poses.
struct BladeTurn {
    fbik::Rot rotation{};
    float angle=0,reach=0,chordError=.0005f;
    static constexpr unsigned maxSlices=128;
    unsigned slices=1;
    bool measured=false;
    BladeTurn(const Hand &a,const Hand &b){
        if(!a.valid||!b.valid||!a.weapons||a.weapons!=b.weapons||a.weapons>8)return;
        float longest=0;unsigned reference=0;
        for(unsigned i=0;i<a.weapons;++i){
            const auto &old=a.weapon[i],&now=b.weapon[i];
            reach=std::max({reach,length(sub(old.a,a.wrist))+length(old.halfWidth)+old.radius,
                length(sub(old.b,a.wrist))+length(old.halfWidth)+old.radius,
                length(sub(now.a,b.wrist))+length(now.halfWidth)+now.radius,
                length(sub(now.b,b.wrist))+length(now.halfWidth)+now.radius});
            const float span=length(sub(old.b,old.a));
            if(span>longest&&!old.gripHardware){longest=span;reference=i;}
        }
        if(longest<.01f||reach<.01f)return;
        const auto &old=a.weapon[reference],&now=b.weapon[reference];
        const V x=sub(old.b,old.a),y=sub(now.b,now.a);
        rotation=length(old.halfWidth)>.0001f&&length(now.halfWidth)>.0001f?
            fbik::frameTo(&x.x,&old.halfWidth.x,&y.x,&now.halfWidth.x):fbik::arc(&x.x,&y.x);
        const float cosine=std::clamp((rotation.m[0]+rotation.m[4]+rotation.m[8]-1.f)*.5f,-1.f,1.f);
        // The straight cast already covers sub-millimetre curvature.
        chordError=reach*(1.f-std::sqrt((1.f+cosine)*.5f));
        measured=true;
        if(chordError<=.0005f)return;
        angle=std::acos(cosine);
        slices=std::min(maxSlices,unsigned(std::ceil(angle/std::sqrt(.004f/reach))));
    }
    static V rotate(const fbik::Rot &r,V v){V result;fbik::rotv(r,&v.x,&result.x);return result;}
    // A fast rigid turn can go around the chord joining its two endpoints.
    // Check the cutting edge against each measured owner capsule at the
    // corresponding time, including turns that begin at an existing contact.
    bool crossesBody(const Hand &old,const Hand &now,const contact_scene::QueryContext &ctx,
                     uint64_t start,uint64_t end,V *gripShift=nullptr)const{
        if(gripShift)*gripShift={};
        if(slices<2||ctx.staticWorldOnly||ctx.externalOnly||!ctx.scene)return false;
        using namespace contact_geometry;
        const auto &scene=*ctx.scene;
        // Every part and body capsule samples the same rigid wrist turn.
        // Construct each sampled orientation once, only when a possible overlap needs it.
        // The grip correction loop includes the final endpoint.
        fbik::Rot orientations[maxSlices+1];unsigned ready=0;
        const auto orientationAt=[&](unsigned index)->const fbik::Rot&{
            while(ready<=index){
                orientations[ready]=fbik::scaled(rotation,float(ready)/slices);
                ++ready;
            }
            return orientations[index];
        };
        const V startW=sub(old.wrist,scene.origin),endW=sub(now.wrist,scene.origin);
        for(const auto &entry:scene.surfaces){
            if(!entry||entry->kind!=Kind::Player||entry->form!=contact_scene::Form::Capsule||
               !(entry->parts&2)||(entry->attachedHandMask&ctx.posedWeaponArms))continue;
            const auto &body=*entry;
            V bodyA=body.a,bodyB=body.b,moveA{},moveB{};
            float radius=body.radius;
            if(body.bodyHistory&&!ctx.samePosePresentation&&start<end){
                if(start<body.bodyPreviousTime||end>body.bodyTime||body.bodyTime<=body.bodyPreviousTime)continue;
                const double span=double(body.bodyTime-body.bodyPreviousTime);
                const float t0=float(double(start-body.bodyPreviousTime)/span),t1=float(double(end-body.bodyPreviousTime)/span);
                const V da=sub(body.a,body.bodyPreviousA),db=sub(body.b,body.bodyPreviousB);
                bodyA=add(body.bodyPreviousA,mul(da,t0));bodyB=add(body.bodyPreviousB,mul(db,t0));
                moveA=mul(da,t1-t0);moveB=mul(db,t1-t0);
                radius=std::max(radius,body.bodyPreviousRadius);
            }
            bool possible=true;
            for(int axis=0;axis<3;++axis){
                const float low=std::min({bodyA[axis],bodyB[axis],bodyA[axis]+moveA[axis],bodyB[axis]+moveB[axis]});
                const float high=std::max({bodyA[axis],bodyB[axis],bodyA[axis]+moveA[axis],bodyB[axis]+moveB[axis]});
                if(std::max(startW[axis],endW[axis])+reach+radius<low||
                   std::min(startW[axis],endW[axis])-reach-radius>high){possible=false;break;}
            }
            if(!possible)continue;
            for(unsigned k=0;k<old.weapons;++k){
                const auto &a=old.weapon[k],&b=now.weapon[k];
                // The hand gripping its own fitting is handled by the seated-wrist
                // tests. A rotating pommel still sweeps the chest and the other arm.
                if((a.gripHardware||b.gripHardware)&&(body.attachedHandMask&ctx.handMask))continue;
                const auto shapeAt=[&](float t,const fbik::Rot &r){
                    const auto transform=[&](V startV,V endV){return add(rotate(r,startV),mul(sub(endV,rotate(rotation,startV)),t));};
                    const V wrist=add(startW,mul(sub(endW,startW),t));
                    return Capsule{add(wrist,transform(sub(a.a,old.wrist),sub(b.a,now.wrist))),
                                   add(wrist,transform(sub(a.b,old.wrist),sub(b.b,now.wrist))),
                                   std::min(a.radius,b.radius),0,a.gripHardware,transform(a.halfWidth,b.halfWidth)};
                };
                const auto overlaps=[&](float t,const Capsule &tool,float surfaceRadius){
                    Touch found;
                    return roundedPanel(add(bodyA,mul(moveA,t)),add(bodyB,mul(moveB,t)),surfaceRadius,
                                        tool.a,tool.b,tool.halfWidth,0,found)!=Status::Miss;
                };
                const auto spacing=[&](float t,const Capsule &tool){
                    const V p=add(bodyA,mul(moveA,t)),q=add(bodyB,mul(moveB,t));V separation{},axisPoint{};
                    if(length(tool.halfWidth)>0)
                        return axisToBladePanel(p,q,tool,separation,axisPoint)?length(separation):0.f;
                    float u,v;return length(contact_scene::closestLinks(tool.a,tool.b,p,q,u,v));
                };
                const auto first=shapeAt(0,orientationAt(0)),last=shapeAt(1,rotation);
                const float skin=radius+first.radius-.0005f;
                // The endpoint solver handles the contact at either end. The arc
                // between them can still cut through to the far side while the
                // straight chord moves out of the forearm. Allow tangential motion
                // and withdrawal up to the worse endpoint's existing penetration.
                float limit=skin;
                if(overlaps(0,first,skin))limit=std::min(limit,spacing(0,first)-.0005f);
                if(overlaps(1,last,skin))limit=std::min(limit,spacing(1,last)-.0005f);
                if(limit<=0)continue;
                for(unsigned i=1;i<slices;++i){
                    const float t=float(i)/slices;
                    if(!overlaps(t,shapeAt(t,orientationAt(i)),limit))continue;
                    // A short pommel can hit the torso only in the middle of a
                    // fast turn. An endpoint shift d moves each sample by t*d.
                    // Project the candidate onto every separating plane on this
                    // section, then let the caller re-sweep the entire fitted rig.
                    if(gripShift&&a.gripHardware&&b.gripHardware&&!(body.id&31u)&&body.bodyHistory&&
                       body.bodyPreviousTime==start&&body.bodyTime==end&&
                       length(a.halfWidth)<.00001f&&length(b.halfWidth)<.00001f){
                        V shift{};
                        for(unsigned s=i;s<=slices;++s){
                            const float u=float(s)/slices;
                            const auto tool=shapeAt(u,orientationAt(s));
                            float f,g;V n;
                            const V gap=contact_scene::closestLinks(tool.a,tool.b,add(bodyA,mul(moveA,u)),add(bodyB,mul(moveB,u)),f,g);
                            if(!normal(gap,n))return true;
                            const float extra=(limit+.001f-length(gap))/u-dot(n,shift);
                            if(extra>0)shift=add(shift,mul(n,extra));
                        }
                        if(finite(shift)&&length(shift)<=.10f)*gripShift=shift;
                    }
                    return true;
                }
            }
        }
        return false;
    }


    bool clear(const Group &old,const Group &now,const Hand &a,const Hand &b,
               contact_scene::QueryContext context,uint64_t start,uint64_t end,
               contact_constraints::Hit *first=nullptr)const{
        if(slices<=1)return true;
        if(crossesBody(a,b,context,start,end))return false;
        // Articulated body histories have their own two real pose timestamps.
        // Only static scenery participates in these intermediate weapon casts.
        context.staticWorldOnly=true;context.heldBlade=nullptr;context.bladeCount=0;
        // Every subdivided rigid turn bounds material curvature on precisely
        // this interval. A whole-frame chord cannot certify a larger turn.
        context.certifyRoundSection=true;
        context.roundChordError=reach*(1.f-std::cos(angle/(2.f*slices)));
        Point before[State::capacity],after[State::capacity];unsigned count=0;
        for(unsigned n=0;n<old.count;++n)if(old.points[n].part==Part::Weapon)before[count++]=old.points[n];
        contact_constraints::Sweep path[State::capacity];contact_constraints::Hit hits[State::capacity];
        for(unsigned step=1;step<=slices;++step){
            const float t=float(step)/slices;
            const auto r=fbik::scaled(rotation,t);
            const auto turn=[&](V v,V target){return add(rotate(r,v),mul(sub(target,rotate(rotation,v)),t));};
            const V wrist=add(a.wrist,mul(sub(b.wrist,a.wrist),t));unsigned k=0;
            for(unsigned i=0;i<old.count;++i)if(old.points[i].part==Part::Weapon){
                const auto &p=old.points[i],&q=now.points[i];auto &out=after[k];out=q;
                if(step!=slices){
                    out.position=add(wrist,turn(sub(p.position,a.wrist),sub(q.position,b.wrist)));
                    out.along=turn(p.along,q.along);out.across=turn(p.across,q.across);
                }
                path[k]={before[k].position,out.position,out.radius,out.part,start,end,&before[k],&out};++k;
            }
            if(!contact_scene::query(&context,path,count,hits))return false;
            const contact_constraints::Hit *earliest=nullptr;
            for(unsigned n=0;n<count;++n)if(hits[n].touching){
                if(!first)return false;
                if(!earliest||hits[n].fraction<earliest->fraction)earliest=&hits[n];
            }
            if(earliest){
                *first=*earliest;
                first->fraction=(float(step-1)+earliest->fraction)/slices;
                return false;
            }
            std::copy_n(after,count,before);
        }
        return true;
    }
};
// Find the first measured scenery feature between the displayed blade and
// its physical target, even when neither arm could accept the normal solve.
inline bool firstWorldStop(const Frame &before,const Frame &after,const Scene &scene,
                           contact_scene::SweptBounds *tested,contact_constraints::Hit &stop,bool *arcOnly=nullptr){
    if(arcOnly)*arcOnly=false;
    stop={};
    const unsigned holder=after.holder;
    Group a,b;
    if(holder>1||!a.append(before.hand[holder],false,true)||!b.append(after.hand[holder],false,true)||
       !a.count||a.count!=b.count)return false;
    contact_scene::QueryContext ctx{&scene,after.epoch,after.time,false,true};
    ctx.staticWorldOnly=true;ctx.observedSurfacesOnly=true;ctx.tested=tested;ctx.handMask=1u<<holder;
    // A tip catching a post on its arc may never cross it along the endpoint chord.
    const auto &old=before.hand[holder],&now=after.hand[holder];
    const BladeTurn turn(old,now);
    ctx.certifyRoundSection=turn.measured&&turn.slices==1;ctx.roundChordError=turn.chordError;
    const bool arcClear=turn.clear(a,b,old,now,ctx,before.time,after.time,&stop);
    if(!arcClear&&(!arcOnly||!stop.touching))return stop.touching;
    contact_constraints::Sweep paths[State::capacity];contact_constraints::Hit hits[State::capacity];
    for(unsigned i=0;i<a.count;++i)paths[i]={a.points[i].position,b.points[i].position,b.points[i].radius,Part::Weapon,
                                            before.time,after.time,&a.points[i],&b.points[i]};
    if(!contact_scene::query(&ctx,paths,a.count,hits))return stop.touching;
    if(stop.touching){
        *arcOnly=std::none_of(hits,hits+a.count,[](const contact_constraints::Hit &h){return h.touching;});
        return true;
    }
    for(unsigned i=0;i<a.count;++i)if(hits[i].touching&&(!stop.touching||hits[i].fraction<stop.fraction))stop=hits[i];
    return stop.touching;
}
inline bool glanceRotation(const Hand &hand,const Hand &prior,const contact_constraints::Hit &stop,
                           float extra,fbik::Rot &rotation,float azimuth=0){
    const V n=stop.normal;float depth=.0001f;V ray{},oldRay{};float clearance=0;
    for(unsigned i=0;i<hand.weapons;++i){
        const auto &w=hand.weapon[i];if(w.gripHardware)continue;
        const float margin=w.radius+std::fabs(contact_constraints::dot(w.halfWidth,n))+.0015f;
        for(unsigned end=0;end<2;++end){
            const V p=end?w.b:w.a;
            const float overlap=margin-contact_constraints::dot(sub(p,stop.point),n);
            if(overlap>depth){
                depth=overlap;ray=sub(p,hand.wrist);
                oldRay=sub(end?prior.weapon[i].b:prior.weapon[i].a,prior.wrist);
                clearance=contact_constraints::dot(sub(hand.wrist,stop.point),n)-margin;
            }
        }
    }
    const float len=length(ray);V axis;
    if(clearance<=0||len<=.01f||!contact_geometry::normal(ray,axis))return false;
    const float along=contact_constraints::dot(axis,n);
    V tangent=sub(axis,mul(n,along)),oldT=sub(oldRay,mul(n,contact_constraints::dot(oldRay,n)));
    // A pressed blade may already be deflected to the opposite side
    // of the tracking direction. Pivot along its displayed tangent first:
    // crossing from one side to the other through the wall is impossible.
    if((stop.fraction<.08f||length(tangent)<.12f) && length(oldT)>.025f)tangent=oldT;
    if(!contact_geometry::normal(tangent,tangent)){
        const V ref=std::fabs(n.z)<.9f?V{0,0,1}:V{0,1,0};
        tangent=sub(ref,mul(n,contact_constraints::dot(ref,n)));
        if(!contact_geometry::normal(tangent,tangent))return false;
    }
    if(azimuth)tangent=add(mul(tangent,std::cos(azimuth)),mul(contact_geometry::cross(n,tangent),std::sin(azimuth)));
    const float out=std::clamp(-clearance/len+extra,-1.f,1.f);
    const V target=add(mul(n,out),mul(tangent,std::sqrt(std::max(0.f,1.f-out*out))));
    rotation=fbik::arc(&axis.x,&target.x);return true;
}
// A blocked grasp can release only along a clear swept path. Current world
// ownership and the final body pose are checked again by the game adapter.
struct GripPathContact { contact_constraints::Hit hit{}; V materialStep{}; unsigned side=2; Part part=Part::Hand; };
inline bool clearGripPath(const Frame &from,const Frame &to,const Scene &scene,contact_scene::SweptBounds *tested=nullptr,
                          bool resolveObserved=false,bool holderOnly=false,unsigned posedWeaponArms=0,bool samePosePresentation=false,uint64_t queryTime=0,uint64_t releasingWrist=0,
                          contact_constraints::Hit *holdingHandContact=nullptr,GripPathContact *firstContact=nullptr,bool measuredChord=false,uint64_t departingWorld=0,float departureTolerance=0){
    if(!from.epoch||from.epoch!=to.epoch||from.time>=to.time||to.time-from.time>250000000ull||
       from.hands!=to.hands||from.weapons!=to.weapons||(from.support!=to.support&&!holderOnly)||
       !from.playerBlade||!to.playerBlade||from.holder!=to.holder||to.holder>1)return false;
    contact_scene::QueryContext context{&scene,to.epoch,queryTime?queryTime:to.time,to.hands,to.weapons};
    context.tested=tested;context.observedSurfacesOnly=resolveObserved;context.certifyHeldPanel=true;
    context.departingWorld=departingWorld;context.departureTolerance=departureTolerance;
    context.posedWeaponArms=posedWeaponArms;
    context.samePosePresentation=samePosePresentation;
    context.releasingWrist=releasingWrist;
    contact_scene::HandObstacle blade[9]{}; // gripping palm and up to eight item sections
    for(unsigned step=0;step<2;++step){
        const unsigned side=step?1-to.holder:to.holder;
        context.handMask=to.support?3u:1u<<side;
        const auto &old=from.hand[side],&hand=to.hand[side];
        if(old.valid!=hand.valid||old.item!=hand.item||old.weapons!=hand.weapons)return false;
        if(!hand.valid)continue;
        context.setWorldHand(to.hands&&hand.movable()?&hand.shape:nullptr,&old.shape);
        if(step&&to.playerBlade){
            context.handShape=&hand.shape;
            context.priorShape=&old.shape;
        }
        Group a,b;if(!a.append(old,to.hands,to.weapons)||!b.append(hand,to.hands,to.weapons)||a.count!=b.count)return false;
        if(a.count){
            contact_constraints::Sweep paths[State::capacity]{};contact_constraints::Hit hits[State::capacity]{};
            for(unsigned n=0;n<a.count;++n){
                const bool joiningPalm=step&&to.support&&!from.support&&a.points[n].part==Part::Hand;
                if(a.points[n].part!=b.points[n].part||(!joiningPalm&&std::fabs(a.points[n].radius-b.points[n].radius)>1e-5f))return false;
                // An open palm becomes a gripping palm. Sweep from its last
                // displayed position with both posed hand shapes available.
                const float radius=joiningPalm?std::max(a.points[n].radius,b.points[n].radius):b.points[n].radius;
                paths[n]={a.points[n].position,b.points[n].position,radius,b.points[n].part,from.time,to.time,&a.points[n],&b.points[n]};
            }
            context.certifyRoundSection=false;
            if(hand.weapons){
                const BladeTurn motion(old,hand);
                if(!motion.clear(a,b,old,hand,context,from.time,to.time))return false;
                context.certifyRoundSection=motion.slices==1;
                if(measuredChord)context.roundChordError=motion.chordError;
            }
            if(!contact_scene::query(&context,paths,a.count,hits))return false;
            for(unsigned n=0;n<a.count;++n)if(hits[n].touching){
                if(firstContact)*firstContact={hits[n],add(sub(b.points[n].position,a.points[n].position),hits[n].contactOffsetDelta),side,a.points[n].part};
                if(holdingHandContact&&side==to.holder&&a.points[n].part==Part::Hand)
                    *holdingHandContact=hits[n];
                return false;
            }
        }
        if(holderOnly&&!to.support)break;
        if(!step&&!to.support&&to.hands){
            if(to.touchHands&&!to.gripTaken[1-side]&&hand.palmTracked){
                auto &p=blade[context.bladeCount++];
                p.a=p.b=hand.palm;p.id=palmSurface(side);p.radius=hand.radius;
                p.previousA=p.previousB=old.palm;p.previousTime=from.time;p.continuous=old.palmTracked;
                p.sampleTime=to.time;
                p.palm=&hand.shape;p.priorPalm=&old.shape;
            }
            for(unsigned k=0;k<hand.weapons;++k){
                if(hand.weapon[k].gripHardware&&to.gripTaken[1-side])continue;
                auto &s=blade[context.bladeCount++];s.a=hand.weapon[k].a;s.b=hand.weapon[k].b;
                s.id=heldBladeSurface(hand.item);
                s.previousA=old.weapon[k].a;s.previousB=old.weapon[k].b;s.radius=hand.weapon[k].radius;
                s.continuous=true;s.previousTime=from.time;s.halfWidth=hand.weapon[k].halfWidth;s.previousWidth=old.weapon[k].halfWidth;
                s.sampleTime=to.time;
            }
            context.heldBlade=blade;
        }
    }
    return true;
}
// An advancing torso can reach a planted pommel before the end of the tick.
// A caller may verify an earlier turn against resampled shoulders, elbows and
// world surfaces. The usual contact arc keeps its original time sampling.
struct GripTurnTiming {
    float lead=0;
    void *context=nullptr;
    bool (*check)(void*,const Frame&,Frame&,float)=nullptr;
};

// A blade held against a wall rotates about its contacting material while the
// wrist moves around it. Linear wrist interpolation can go THROUGH the wall
// between two clear poses on that same face. Certify an actual contact path
// with the whole curved blade and both gripping hands against every surface.
inline bool clearOnContact(const Frame &from,const Frame &to,const Scene &scene,const contact_constraints::Hit &face,
                           contact_scene::SweptBounds *tested,bool holderOnly=true,const GripTurnTiming *timing=nullptr){
    if(timing&&(!timing->check||!timing->context||!std::isfinite(timing->lead)||timing->lead<0||timing->lead>=1.f))return false;
    if(!face.touching||face.kind!=Kind::World||!contact_constraints::unit(face.normal)||
       !from.epoch||from.epoch!=to.epoch||from.time>=to.time||to.time-from.time>250000000ull||
       from.holder!=to.holder||to.holder>1||
       (from.support!=to.support && (from.support||!to.gripTaken[1-to.holder])))return false;
    const unsigned h=to.holder;
    const auto &begin=from.hand[h],&end=to.hand[h];
    if(!begin.valid||!end.valid||!begin.item||begin.item!=end.item||begin.weapons!=end.weapons||!end.weapons)return false;
    const BladeTurn rotation(begin,end);
    if(rotation.slices<=1&&!timing)return false;
    const auto gap=[&](const Hand &grip){
        float least=1e8f;
        for(unsigned k=0;k<grip.weapons;++k){
            const auto &p=grip.weapon[k];
            const float skin=p.radius+std::fabs(contact_constraints::dot(p.halfWidth,face.normal));
            for(V at:{p.a,p.b})least=std::min(least,contact_constraints::dot(sub(at,face.point),face.normal)-skin);
        }
        return least;
    };
    if(gap(begin)<-.0007f||gap(end)<-.0007f)return false;
    Frame previous=from;
    for(unsigned i=1;i<=rotation.slices;++i){
        const float t=float(i)/rotation.slices;
        const float clock=timing&&i<rotation.slices?t*(1.f-timing->lead+timing->lead*t):t;
        Frame next=to;
        if(i<rotation.slices){
            const auto turn=fbik::scaled(rotation.rotation,t);
            const V pivot=add(begin.wrist,mul(sub(end.wrist,begin.wrist),t));
            const auto vector=[&](V a,V b){return add(BladeTurn::rotate(turn,a),mul(sub(b,BladeTurn::rotate(rotation.rotation,a)),t));};
            const auto point=[&](V a,V b){return add(pivot,vector(sub(a,begin.wrist),sub(b,end.wrist)));};
            for(unsigned side=0;side<2;++side){
                if(side!=h&&!to.support)continue;
                const auto &old=from.hand[side],&finish=to.hand[side];
                auto &out=next.hand[side];
                if(old.shape.count!=finish.shape.count||old.weapons!=finish.weapons)return false;
                out.wrist=point(old.wrist,finish.wrist);out.palm=point(old.palm,finish.palm);
                for(unsigned j=0;j<out.shape.count;++j)out.shape.pads[j].offset=vector(old.shape.pads[j].offset,finish.shape.pads[j].offset);
                for(unsigned j=0;j<out.weapons;++j){
                    const auto &a=old.weapon[j],&b=finish.weapon[j];auto &q=out.weapon[j];
                    q.a=point(a.a,b.a);q.b=point(a.b,b.b);q.halfWidth=vector(a.halfWidth,b.halfWidth);
                }
            }
            // Each interval's curvature is already bounded below half a mm.
            // A material point sliding along a plane may need this clearance on
            // the interior substeps even when both endpoint palms are aligned.
            const float lift=std::max(0.f,.0010f-gap(next.hand[h]));
            if(lift>.12f)return false;
            for(unsigned side=0;side<2;++side)if(side==h||to.support)translateDrawn(next.hand[side],mul(face.normal,lift));
            next.time=timing?from.time+uint64_t(double(to.time-from.time)*clock):
                              from.time+(to.time-from.time)*i/rotation.slices;
        }
        if(timing){
            if(!timing->check(timing->context,previous,next,clock))return false;
        }else if(!clearGripPath(previous,next,scene,tested,true,holderOnly,0,false,to.time))return false;
        previous=next;
    }
    return true;
}


// A tip sphere can ask the wrist to back away along the shaft even when a
// small motion across the blade would clear the actual rounded body. Derive
// the separating planes from the whole blade and the current body capsules.
struct BladeBody {
    const Scene &scene;const Hand &hand;
    static unsigned separation(void *source,contact_constraints::Plane *planes,unsigned capacity){
        const auto &data=*static_cast<const BladeBody*>(source);
        const auto vec=[](V v){return melee::V3{v.x,v.y,v.z};};
        unsigned count=0;
        for(const auto &part:data.scene.surfaces){
            if(!part||part->kind!=Kind::Player||part->form!=contact_scene::Form::Capsule||!(part->parts&2))continue;
            for(unsigned i=0;i<data.hand.weapons;++i){
                const auto &w=data.hand.weapon[i];if(w.gripHardware)continue;
                const V first=sub(w.a,data.scene.origin),last=sub(w.b,data.scene.origin);
                float s,t;const float gap2=melee::segSeg(vec(first),vec(last),vec(part->a),vec(part->b),s,t);
                const float clearance=part->radius+1.414214f*w.radius+.002f;
                const float bound=clearance+length(w.halfWidth);
                if(gap2>=bound*bound)continue;
                const V point=add(first,mul(sub(last,first),s));
                const V other=add(part->a,mul(sub(part->b,part->a),t));
                V normal=sub(point,other);const float distance=length(normal);
                if(!std::isfinite(distance)||distance<.00001f||count==capacity)return 0;
                normal=mul(normal,1.f/distance);
                const float bladeSide=std::min(contact_constraints::dot(first,normal),contact_constraints::dot(last,normal));
                const float bodySide=std::max(contact_constraints::dot(part->a,normal),contact_constraints::dot(part->b,normal));
                planes[count++]={normal,bodySide-bladeSide+clearance+std::fabs(contact_constraints::dot(w.halfWidth,normal))};
            }
        }
        return count;
    }
};
// The sweeps resolve individual short strips. Where the two arm capsules
// meet, the winning strip can switch with tiny wrist movements and force
// a different sideways correction every sample. Fit the whole cutting
// surface to both links, starting on the side that was actually displayed.
// The result is only a candidate: it must pass the original full sweep,
// reach, free-hand solve and final posed-body checks before presentation.
inline bool slideAlongArm(const Frame& in,const Frame& old,const Scene& scene,
                          const Result& prior,V offset,const Result& result,V& refined,contact_scene::SweptBounds* area) {
    using contact_constraints::Plane;
    using contact_constraints::dot;
    if(!finite(offset) || !in.playerBlade || in.support || old.support || in.holder!=old.holder ||
       !result.valid || !result.nonWorldContact || result.externalContact ||
       !result.count || !prior.valid || prior.externalContact ||
       in.time<=old.time || in.time-old.time>100000000ull)return false;
    const unsigned side=in.holder,free=1-side;
    const auto& hand=in.hand[side];
    if(!hand.valid || !hand.item || !hand.weapons || hand.weapons>8 ||
       hand.item!=old.hand[side].item || hand.weapons!=old.hand[side].weapons)return false;
    const unsigned fore=2+4*free;
    for(unsigned i=0;i<result.count;++i){
        const auto& c=result.contacts[i];const auto index=unsigned(c.surface&31u);
        if((index!=fore && index!=fore-1) || c.handImpact || !(c.surface>>63))return false;
    }
    const auto& priorHand=old.hand[side];
    const BladeTurn turn(priorHand,hand);
    if(!turn.measured || turn.slices>8)return false;
    // A free palm striking a planted blade can sweep its forearm across
    // multiple strips in one sample. That is a palm stop, not a slide.
    // Retain the normal solve when the arm drives a new contact. Compare
    // in the body frame so locomotion cannot make the blade the driver.
    const float bladeTravel=length(sub(hand.wrist,priorHand.wrist))+turn.reach*turn.angle;
    const float freeTravel=length(sub(in.hand[free].wrist,old.hand[free].wrist));
    if(length(offset)<.0001f && freeTravel>bladeTravel+.00005f)return false;
    const contact_scene::Surface *links[2]{};
    for(const auto& ptr:scene.surfaces) {
        if(!ptr || ptr->kind!=Kind::Player || !ptr->bodyHistory || ptr->bodyTime!=in.time ||
           ptr->bodyPreviousTime!=old.time || ptr->attachedHandMask!=(1u<<free) ||
           !(ptr->parts&2) || ptr->form!=contact_scene::Form::Capsule)continue;
        const auto index=unsigned(ptr->id&31u);
        if(index==fore-1 || index==fore)links[index-(fore-1)]=ptr.get();
    }
    if(!links[1])return false;
    for(unsigned i=0;i<result.count;++i){
        const auto id=result.contacts[i].surface;
        if(id!=links[1]->id && (!links[0] || id!=links[0]->id))return false;
    }
    constexpr float skin=.0008f;
    const auto dt=float(in.time-old.time)*1.e-9f;
    const float relax=std::exp(-dt/.046f);
    const V keep=mul(offset,relax);
    V trial=prior.nonWorldContact ? offset : result.translation;
    const contact_constraints::ArmReach reach[2]={hand.reach,{}};
    bool nearArm=false;
    for(unsigned pass=0;pass<4;++pass){
        Plane planes[16]{};unsigned n=0;
        for(const auto *link:links)if(link)for(unsigned j=0;j<hand.weapons;++j){
            auto p=hand.weapon[j];
            if(p.gripHardware)continue;
            const auto a=link->a,b=link->b;
            const V shift=sub(trial,scene.origin);
            p.a=add(p.a,shift);p.b=add(p.b,shift);
            float t,u;V normal{},onAxis{};
            const V delta=contact_scene::closestLinks(p.a,p.b,a,b,t,u);
            const float r=link->radius+p.radius;
            if(length(delta)>r+length(p.halfWidth)+.03f)continue;
            V gap=delta;
            if(length(p.halfWidth)>0 && !axisToBladePanel(a,b,p,gap,onAxis))return false;
            const float dist=length(gap);
            if(!contact_geometry::normal(gap,normal))return false;
            // A separating tangent of a finite panel accounts for taper
            // and endpoints. No change to the blade or capsule radii.
            const float limit=dot(normal,trial)+(r+skin-dist);
            if(dist<r+.006f)nearArm=true;
            if(limit<-.004f)continue;
            planes[n++]={normal,limit};
        }
        if(!n)return false;
        V fit=keep;
        if(!contact_constraints::project(fit,planes,n) ||
           !contact_constraints::fitReach(fit,planes,n,reach) || length(fit)>.24f)return false;
        const float move=length(sub(fit,trial));trial=fit;
        if(move<.00004f)break;
    }
    if(!nearArm || length(sub(trial,offset))>.06f ||
       length(sub(trial,result.translation))<.00003f)return false;
    auto start=old,end=in;
    translateDrawn(start.hand[side],offset);
    translateDrawn(end.hand[side],trial);
    if(!clearGripPath(start,end,scene,area,true,true,0,false,0,0,nullptr,nullptr,true)){
        // A clear endpoint can have an obstructed chord crossing the end of
        // the forearm. Find a plane for the entire sweep. An inactive
        // neighbour (e.g. upper arm) must not apply its own old tangent
        // to a wrist which has already slid past it.
        const auto preferred=trial;
        Plane planes[16]{};unsigned n=0;
        for(const auto* link:links)if(link)for(unsigned j=0;j<hand.weapons;++j){
            if(hand.weapon[j].gripHardware)continue;
            auto p=start.hand[side].weapon[j],q=end.hand[side].weapon[j];
            p.a=sub(p.a,scene.origin);p.b=sub(p.b,scene.origin);
            q.a=sub(q.a,scene.origin);q.b=sub(q.b,scene.origin);
            const auto a=link->bodyPreviousA,b=link->bodyPreviousB;
            float t,u;V before{},after{},onAxis{};
            V gap=contact_scene::closestLinks(p.a,p.b,a,b,t,u);
            const float r=std::max(link->bodyPreviousRadius,link->radius)+p.radius;
            if(length(gap)>r+length(p.halfWidth)+.025f)continue;
            if(length(p.halfWidth)>0 && !axisToBladePanel(a,b,p,gap,onAxis))return false;
            if(!contact_geometry::normal(gap,before))return false;
            gap=contact_scene::closestLinks(q.a,q.b,link->a,link->b,t,u);
            if(length(q.halfWidth)>0 && !axisToBladePanel(link->a,link->b,q,gap,onAxis))return false;
            if(!contact_geometry::normal(gap,after))return false;
            const auto margin=[&](const Capsule& c,V x,V y,V axis){
                return std::min(dot(axis,c.a),dot(axis,c.b))-std::fabs(dot(axis,c.halfWidth))-
                    std::max(dot(axis,x),dot(axis,y))-r;
            };
            // Keep the separating axis closest to the desired endpoint
            // that still covers the entire displayed starting panel.
            V normal=before;float low=0.f,high=1.f;
            if(margin(p,a,b,after)>.0001f)normal=after;
            else for(unsigned k=0;k<6;++k){
                const float f=(low+high)*.5f;
                V probe;if(!contact_geometry::normal(add(mul(before,1.f-f),mul(after,f)),probe))return false;
                if(margin(p,a,b,probe)>.0001f){normal=probe;low=f;}
                else high=f;
            }
            const float limit=dot(normal,trial)+skin-margin(q,link->a,link->b,normal);
            if(limit<-.005f)continue;
            planes[n++]={normal,limit};
        }
        if(!n || !contact_constraints::project(trial,planes,n) ||
           !contact_constraints::fitReach(trial,planes,n,reach) ||
           length(sub(trial,offset))>.06f || length(trial)>.24f)return false;
        end=in;translateDrawn(end.hand[side],trial);
        if(!clearGripPath(start,end,scene,area,true,true,0,false,0,0,nullptr,nullptr,true)){
            // The detailed query can use a more conservative strip.
            // Try small outward corrections first, bounded by wrist travel
            // plus a millimetre, and certify the whole path each time.
            V axis{};
            if(!contact_geometry::normal(preferred,axis))return false;
            const float step=length(sub(hand.wrist,priorHand.wrist));
            const V base=trial;
            bool found=false;
            const float room=fminf(.016f,.16f*step+.001f);
            for(float f:{.085f,.24f,.53f,1.f}){
                trial=add(base,mul(axis,f*room));
                if(!contact_constraints::fitReach(trial,planes,n,reach) ||
                   length(sub(trial,offset))>.06f || length(trial)>.24f)return false;
                end=in;translateDrawn(end.hand[side],trial);
                if(clearGripPath(start,end,scene,area,true,true,0,false,0,0,nullptr,nullptr,true)){
                    found=true;break;
                }
            }
            if(!found)return false;
        }
        if(length(sub(trial,preferred))>.003f){
            const V middle=mul(add(trial,preferred),.5f);
            end=in;translateDrawn(end.hand[side],middle);
            if(clearGripPath(start,end,scene,area,true,true,0,false,0,0,nullptr,nullptr,true))trial=middle;
        }
    }

    refined=trial;
    return true;
}

class Resolver {
    State state[2];
    uint64_t epoch=0,tick=0,time=0,worldSample=0,item[2]{};
    bool support=false,hands=false,weapons=false,playerOnly=false,hadWorld=false;unsigned holder=1;
    Output last{};
    Frame previous{};
    V palmEntryNormal{};
    struct GripRest {
        uint64_t id=0;
        V a{},b{},width{},raw{},shown{},normal{};
        contact_scene::HandShape shape{};
        struct Obstacle:contact_scene::HandObstacle {bool world=false;};
        bool material(const contact_scene::QueryContext &query,uint64_t previousTime,uint64_t surface,Obstacle &found)const{
            if(!surface)return false;
            const uint64_t piece=isHiltSurface(surface)?hiltSurface:surface;
            for(unsigned k=0;k<query.bladeCount;++k){
                const auto &item=query.heldBlade[k];
                if(item.id!=piece)continue;
                static_cast<contact_scene::HandObstacle &>(found)=item;
                if(item.palm){
                    V axis{},across{};
                    if(item.palm->materialBasis(axis,across)){
                        found.b=add(item.a,axis);found.halfWidth=across;
                    }
                }
                return true;
            }
            if(!query.scene)return false;
            for(auto it=query.scene->surfaces.rbegin();it!=query.scene->surfaces.rend();++it){
                if(!*it||(*it)->id!=surface)continue;
                const auto &part=**it;
                if(!(part.parts&1)||(part.attachedHandMask&query.handMask))return false;
                if(part.kind==contact_constraints::Kind::World){
                    const auto &scene=*query.scene;
                    const size_t index=size_t(std::distance(it,scene.surfaces.rend())-1);
                    if(scene.playerOnly && (!scene.retainedFrom || index>=scene.retainedMasks.size() ||
                       !(scene.retainedMasks[index]&(((query.handMask&1)?1:0)|((query.handMask&2)?4:0)))))return false;
                    if(!scene.motion.empty()&&index>=scene.motion.size())return false;
                    found.id=surface;found.world=true;found.a=id==surface?a:scene.origin;
                    found.previousA=found.a;
                    if(!scene.motion.empty()){
                        const auto &motion=scene.motion[index];
                        if(!motion.known&&!motion.stationaryFaces)return false;
                        const bool refresh=query.previousWorldSample&&query.previousWorldSample!=scene.time&&
                                           query.previousWorldSample==scene.previousWorldSample;
                        if(refresh&&motion.translates)found.a=add(found.a,motion.translation);
                        else if(part.moving || (refresh && (length(motion.gradient[0])+length(motion.gradient[1])+
                            length(motion.gradient[2])>1e-5f)))return false;
                    }else if(part.moving)return false;
                    found.b=found.a;found.previousB=found.previousA;
                    found.continuous=previousTime!=0;return true;
                }
                if(part.kind!=contact_constraints::Kind::Player || part.form!=contact_scene::Form::Capsule)return false;
                found.a=add(query.scene->origin,part.a);found.b=add(query.scene->origin,part.b);
                found.id=part.id;found.radius=part.radius;
                found.continuous=part.bodyHistory&&part.bodyPreviousTime==previousTime;
                if(found.continuous){
                    found.previousA=add(query.scene->origin,part.bodyPreviousA);
                    found.previousB=add(query.scene->origin,part.bodyPreviousB);
                }
                return true;
            }
            return false;
        }
        // A buried controller runs on a smaller circle than the visible knuckles.
        // Carry the wrist through its angular travel around the cylindrical grip.
        // Preserve lengthwise and radial tracking. The ordinary sweep verifies the pose.
        static V followGripArc(const Obstacle &grip,V oldRaw,V newRaw,V oldShown,V movement){
            V axis{};
            const V shaft=sub(grip.b,grip.a);
            if(!contact_geometry::normal(shaft,axis))return movement;
            const float extent=length(shaft);
            const auto radial=[&](V at){const V d=sub(at,grip.a);return sub(d,mul(axis,contact_constraints::dot(d,axis)));};
            for(V wrist:{oldRaw,newRaw}){
                const float along=contact_constraints::dot(sub(wrist,grip.a),axis);
                if(along<.008f||along>extent-.008f)return movement;
            }
            const V start=radial(oldRaw),end=radial(newRaw),shown=radial(oldShown);
            const float r0=length(start),r1=length(end),visible=length(shown);
            if(std::min(r0,r1)<.004f||visible<r0||visible>r0+.065f)return movement;
            const V from=mul(start,1.f/r0),to=mul(end,1.f/r1);
            const float cosine=std::clamp(contact_constraints::dot(from,to),-1.f,1.f);
            if(cosine<.82f||contact_constraints::dot(from,shown)<=0)return movement;
            const float sine=contact_constraints::dot(axis,contact_geometry::cross(from,to));
            // Crossing the shaft head-on is a push into a solid.
            if(std::fabs(r1-r0)>std::fabs(sine)*r0+.0005f)return movement;
            const V difference=sub(shown,start);
            const V rotation=add(mul(difference,cosine-1.f),mul(contact_geometry::cross(axis,difference),sine));
            const V rotated=add(mul(shown,cosine),mul(contact_geometry::cross(axis,shown),sine));
            // A world-space float can round a tiny tangent to zero far from the map origin.
            // Recover that angular drift only while tracking actually travels around the grip.
            const float error=contact_constraints::dot(axis,contact_geometry::cross(to,rotated))/visible;
            const float limit=.25f*std::fabs(sine);
            const float correction=std::clamp(error,-limit,limit);
            return sub(add(movement,rotation),mul(contact_geometry::cross(axis,rotated),correction));
        }
        // This per-body-sample step starts at the pose that was actually shown.
        // Independent static and swept checks include current fingers, reach,
        // Jin, hardware and native scenery. An active pickup bypasses this path.
        bool slide(const Hand &hand,const Point &p,const contact_scene::QueryContext &query,uint64_t previousTime,
                   const Obstacle &current,const contact_feedback::Contact &touch,const contact_constraints::PalmContact &palm,
                   V before,V change,V n,const fbik::Rot &rotation,State &state,Result &result){
            V candidate=add(before,change);
            const V pull=sub(p.position,candidate);
            const float offset=length(pull),travel=length(change);
            float articulation=0;
            for(unsigned i=0;i<shape.count;++i)
                articulation=std::max(articulation,length(sub(hand.shape.pads[i].offset,
                    BladeTurn::rotate(rotation,shape.pads[i].offset))));
            bool releasing=false;
            contact_constraints::Hit rawContact{};
            if((result.valid&&!result.constrained&&offset<=travel+articulation+.00045f)||
               (current.world&&!result.count)){
                auto release=query;contact_constraints::Hit swept{};
                const contact_constraints::Sweep rest{p.position,p.position,p.radius,p.part,query.time,query.time,&p,&p};
                const contact_constraints::Sweep path{shown,p.position,p.radius,p.part,previousTime,query.time,&p,&p};
                if(contact_scene::query(&release,&rest,1,&rawContact)&&!rawContact.touching&&
                   contact_scene::query(&release,&path,1,&swept)&&!swept.touching){
                    if(result.valid&&!result.constrained&&offset<=travel+articulation+.00045f){id=0;return true;}
                    releasing=true;
                    const float elapsed=float(query.time-previousTime)*1e-9f;
                    candidate=add(candidate,mul(pull,1.f-std::exp(-elapsed/contact_handtouch::kFade)));
                }
            }
            // Every tracked tangent increment already moved the candidate. Tiny
            // tracking noise must not also ratchet a buried wrist toward raw.
            if(offset>.0001f && travel>.0002f)
                candidate=add(candidate,mul(pull,std::min(1.f,(travel-.0002f)/offset)));
            auto ctx=query;
            const auto inspect=[&](V target,contact_constraints::Hit &hit){
                const contact_constraints::Sweep sweep{target,target,p.radius,p.part,query.time,query.time,&p,&p};
                return contact_scene::query(&ctx,&sweep,1,&hit);
            };
            for(unsigned step=0;step<16;++step){
                if(palm.surface && palm.surface==current.id && result.valid && result.constrained){
                    const float needed=contact_constraints::dot(sub(add(p.position,result.translation),candidate),palm.axis);
                    if(needed>0)candidate=add(candidate,mul(palm.axis,needed));
                }
                if(hand.reach.radius>0){
                    const V radius=sub(sub(candidate,p.position),hand.reach.center);
                    const float distance=length(radius);
                    // An absolute map coordinate can have a quarter-millimetre
                    // ULP. Fit the actual offset in the shoulder's local frame
                    // before publishing the rigid hand and both arm lengths.
                    const float roundoff=2.f*std::numeric_limits<float>::epsilon()*
                        std::max({1.f,std::fabs(p.position.x),std::fabs(p.position.y),std::fabs(p.position.z)});
                    const float allowed=hand.reach.radius-roundoff-.00002f;
                    if(distance>allowed)candidate=add(p.position,add(hand.reach.center,mul(radius,allowed/distance)));
                }
                // An articulating hand can touch at the final pose even if the finite
                // relative sweep supplied no entry from the previous finger shape.
                contact_constraints::Hit hit{};
                if(!inspect(candidate,hit))break;
                if(!hit.touching){
                    const contact_constraints::Sweep path{shown,candidate,p.radius,p.part,previousTime,query.time,&p,&p};
                    if(!contact_scene::query(&ctx,&path,1,&hit))break;
                }
                if(!hit.touching){
                    const V offset=sub(candidate,p.position);
                    if(length(offset)<=.75f && (hand.reach.radius<=0||length(sub(offset,hand.reach.center))<=hand.reach.radius+.0001f)){
                        if(releasing){result={};result.valid=true;}
                        else if(!result.valid||!result.count){
                            const auto saved=touch;
                            result={};result.valid=true;result.count=1;result.contacts[0]=saved;
                            result.contacts[0].handImpact=result.contacts[0].handDrag=true;
                            result.contacts[0].motionKnown=false;
                            if(current.world && rawContact.touching && rawContact.kind==contact_constraints::Kind::World &&
                               rawContact.surface==current.id){
                                result.externalContact=result.worldHand=true;
                                result.worldParts[0]=1;result.contacts[0].sound=rawContact.sound;
                                result.contacts[0].position=rawContact.point;
                            }
                        }
                        result.constrained=length(offset)>.00001f;
                        result.translation=offset;
                        const float dt=float(query.time-previousTime)*1e-9f;
                        auto &response=result.contacts[0];
                        const V movement=sub(candidate,before);
                        if(result.count&&dt>0){
                            auto incoming=response;incoming.shownSlide=-1;
                            const float tracked=std::max(incoming.maxSlide,contact_feedback::slidingSpeed(incoming));
                            auto resolved=incoming;
                            // Velocity was measured at the touching skin point:
                            // add the visual translation without discarding a
                            // fingertip moving along the surface at a fixed wrist.
                            resolved.velocity=add(resolved.velocity,mul(sub(movement,change),1.f/dt));
                            const float rotating=std::min(std::max(0.f,response.shownSlide),articulation/dt);
                            response.shownSlide=std::min(tracked,std::max(rotating,contact_feedback::slidingSpeed(resolved)));
                        }
                        state.accepted[0]=candidate;state.last=result;
                        a=current.a;b=current.b;width=current.halfWidth;raw=p.position;shown=candidate;normal=touch.normal;shape=hand.shape;
                        return true;
                    }
                    break;
                }
                const float depth=contact_constraints::dot(hit.normal,sub(hit.point,candidate))+p.radius+hit.supportAdjust;
                if(!contact_constraints::unit(hit.normal)||!std::isfinite(depth)||depth>.08f)break;
                candidate=add(candidate,mul(hit.normal,std::max(0.f,depth)+.00045f));
            }
            return false;
        }
        void apply(const Hand &hand,const Point &p,const contact_scene::QueryContext &query,
                   uint64_t previousTime,State &state,Result &result,const contact_constraints::PalmContact &palm){
            Obstacle current{},retained{};
            const contact_feedback::Contact *touch=nullptr;
            for(unsigned k=0;k<result.count;++k){
                if(material(query,previousTime,result.contacts[k].surface,current)){touch=&result.contacts[k];break;}
            }
            contact_feedback::Contact carried{};
            if(id&&material(query,previousTime,id,retained)&&retained.continuous){
                const float extent=std::max(hand.radius,hand.shape.bound)+retained.radius+
                    (retained.palm?retained.palm->bound:length(retained.halfWidth))+.06f;
                const bool nextWorld=touch&&current.id!=id&&(current.world||retained.world);
                if(!nextWorld && (retained.world || length(sub(p.position,contact_geometry::closestSegment(p.position,retained.a,retained.b)))<=extent)){
                    if(!touch||current.id!=id){carried.surface=id;carried.normal=normal;touch=&carried;}
                    current=retained;
                }
            }
            if(!touch){id=0;return;}
            const bool sameBody=(id&(uint64_t(1)<<63)) && (id>>5)==(current.id>>5);
            if(id && id!=current.id && (sameBody||current.world||retained.world) && current.continuous){
                // Crossing from the torso onto the upper arm changes the local
                // frame, never the last shown palm. Rebase it before sliding.
                id=current.id;a=current.previousA;b=current.previousB;width=current.previousWidth;
            }
            if(id==current.id && previousTime && query.time>previousTime && query.time-previousTime<=100000000ull &&
               current.continuous && shape.count==hand.shape.count){
                const V oldAxis=sub(b,a),newAxis=sub(current.b,current.a);
                const auto rotation=length(width)>.001f && length(current.halfWidth)>.001f ?
                    fbik::frameTo(&oldAxis.x,&width.x,&newAxis.x,&current.halfWidth.x):fbik::arc(&oldAxis.x,&newAxis.x);
                const auto carry=[&](V v){return add(current.a,BladeTurn::rotate(rotation,sub(v,a)));};
                const V n=BladeTurn::rotate(rotation,normal),oldRaw=carry(raw),oldShown=carry(shown);
                V change=sub(p.position,oldRaw);
                if(current.id==hiltSurface&&touch->surface==hiltSurface)
                    change=followGripArc(current,oldRaw,p.position,oldShown,change);
                if(slide(hand,p,query,previousTime,current,*touch,palm,oldShown,change,n,rotation,state,result))return;
            }
            id=current.id;a=current.a;b=current.b;width=current.halfWidth;
            raw=p.position;shown=add(raw,result.translation);normal=touch->normal;shape=hand.shape;
        }
    } gripRest[2];
    // A changing finger pose can be trapped between Jin and the guard, or two
    // physical hands can cross. Keep the nearest clear, reachable pose on
    // the path from the last displayed hand. Never change a claimed grip.
    void keepOwnedHand(const Frame &f,unsigned side,const Point &point,contact_scene::QueryContext &context,Result &result){
        const auto own=[&](uint64_t id){return id==palmSurface(1-side)||isHiltSurface(id);};
        const auto relevant=[&](const Result &r){
            for(unsigned j=0;j<r.count;++j)if(own(r.contacts[j].surface))return true;
            return false;
        };
        if(result.valid&&!relevant(result)&&!relevant(last.contact[side]))return;
        const auto &hand=f.hand[side];
        const V raw=point.position,goal=add(raw,result.translation);
        bool withinReach=false;
        for(unsigned i=0;i<context.bladeCount&&!withinReach;++i){
            const auto &b=context.heldBlade[i];
            if(!b.continuous||!own(b.id))continue;
            const float bound=hand.shape.bound+(b.palm?std::max(b.radius,b.palm->bound):b.radius+length(b.halfWidth))+.002f;
            const V delta=sub(goal,contact_geometry::closestSegment(goal,b.a,b.b));
            withinReach=contact_constraints::dot(delta,delta)<=bound*bound;
        }
        if(!withinReach)return;
        const V was=add(previous.hand[side].palm,last.translation[side]);
        contact_constraints::Sweep hold{goal,goal,point.radius,Part::Hand,f.time,f.time,&point,&point};
        const auto observe=[&](V from,V to,bool moving,contact_constraints::Hit &hit){
            auto path=hold;path.from=from;path.to=to;path.fromTime=moving?time:f.time;hit={};
            return contact_scene::query(&context,&path,1,&hit);
        };
        contact_constraints::Hit overlap;
        if(!observe(goal,goal,false,overlap)||!overlap.touching)return;
        uint64_t id=own(overlap.surface)?overlap.surface:0;V entry=overlap.normal;
        // The hip and guard can overlap in the same sample. Keep the
        // previous contact identity and verify all surfaces on every trial.
        if(!id&&!result.valid)for(unsigned i=0;i<last.contact[side].count;++i){
            const auto &h=last.contact[side].contacts[i];
            if(own(h.surface)){id=h.surface;entry=h.normal;break;}
        }
        const contact_scene::HandObstacle *block=nullptr;
        for(unsigned i=0;id&&i<context.bladeCount;++i)
            if(context.heldBlade[i].id==id){block=context.heldBlade+i;break;}
        if(!block||!block->continuous)return;
        const auto test=[&](V target){
            const V offset=sub(target,raw);
            if(length(offset)>.8f || (hand.reach.radius>0 &&
               length(sub(offset,hand.reach.center))>hand.reach.radius+.0001f))return false;
            contact_constraints::Hit at,swept;
            return observe(target,target,false,at)&&!at.touching&&observe(was,target,true,swept)&&!swept.touching;
        };
        const V base=add(was,sub(block->a,block->previousA));V best=base;
        if(!test(best)){
            if(length(sub(was,base))>1e-6f&&test(was))best=was;
            else{
                bool placed=false;
                for(unsigned i=0;i<6&&!placed;++i){
                    contact_constraints::Hit hit;
                    if(!observe(best,best,false,hit)||!hit.touching||!contact_constraints::unit(hit.normal))break;
                    const float depth=contact_constraints::dot(hit.normal,sub(hit.point,best))+point.radius+hit.supportAdjust;
                    if(!std::isfinite(depth)||depth>.06f)break;
                    best=add(best,mul(hit.normal,std::max(0.f,depth)+.0015f));
                    placed=test(best);
                }
                if(!placed)return;
            }
        }
        float lo=0,hi=1;
        for(unsigned i=0;i<8;++i){
            const float mid=(lo+hi)*.5f;
            if(test(add(best,mul(sub(goal,best),mid))))lo=mid;else hi=mid;
        }
        best=add(best,mul(sub(goal,best),lo));result={};result.valid=true;
        result.translation=sub(best,raw);result.constrained=length(result.translation)>.00001f;
        // A recovered, already-held contact is not a new impact.
        result.count=1;auto &h=result.contacts[0];h.surface=block->id;h.normal=entry;h.motionKnown=false;h.handImpact=h.handDrag=true;
        auto &st=state[side];st.restSurface=0;st.have=true;st.hands=f.hands;st.weapons=f.weapons;
        st.epoch=f.epoch;st.sample=f.time;st.count=1;st.accepted[0]=best;st.raw[0]=point;st.last=result;
    }
    static const contact_feedback::Contact *otherPalm(const Output &out,unsigned side){
        const auto &hit=out.contact[side];
        if(!out.valid[side])return nullptr;
        for(unsigned i=0;i<hit.count;++i)
            if(hit.contacts[i].surface==palmSurface(1-side))return &hit.contacts[i];
        return nullptr;
    }
    static bool continuousPalm(const Hand &now,const Hand &before,float maxTravel){
        return now.valid && before.valid && now.palmTracked && before.palmTracked &&
            now.fixedGrip==before.fixedGrip && std::fabs(now.radius-before.radius)<=1e-5f &&
            (length(sub(now.palm,before.palm))<=maxTravel || contact_constraints::sameArmTravel(before.palm,now.palm,now.reach));
    }
    static bool same(V a,V b){return a.x==b.x&&a.y==b.y&&a.z==b.z;}
    static bool sameSheath(const Frame &a,const Frame &b){
        if(a.sheathedHilt!=b.sheathedHilt || a.sheathedGuardCount!=b.sheathedGuardCount)return false;
        if(!a.sheathedHilt)return true;
        const auto equal=[](const Capsule &x,const Capsule &y){
            return same(x.a,y.a)&&same(x.b,y.b)&&same(x.halfWidth,y.halfWidth)&&x.radius==y.radius;
        };
        if(!equal(a.hilt,b.hilt))return false;
        for(unsigned i=0;i<a.sheathedGuardCount;++i)if(!equal(a.sheathedGuard[i],b.sheathedGuard[i]))return false;
        return true;
    }
    static bool same(const Hand &a,const Hand &b){
        if(a.valid!=b.valid||a.fixedGrip!=b.fixedGrip||a.forearmPalm!=b.forearmPalm||a.palmTracked!=b.palmTracked||a.item!=b.item||a.weapons!=b.weapons||a.weapons>8)return false;
        if(!a.valid)return true;
        if(!same(a.wrist,b.wrist)||!same(a.palm,b.palm)||!same(a.reach.center,b.reach.center)||a.reach.radius!=b.reach.radius||a.elbowTracked!=b.elbowTracked||
           (a.elbowTracked&&!same(a.elbow,b.elbow))||a.radius!=b.radius)return false;
        if(a.shape.count!=b.shape.count)return false;
        for(unsigned i=0;i<a.shape.count;++i)
            if(!same(a.shape.pads[i].offset,b.shape.pads[i].offset)||a.shape.pads[i].radius!=b.shape.pads[i].radius||a.shape.pads[i].parent!=b.shape.pads[i].parent)return false;
        for(unsigned i=0;i<a.weapons;++i)if(!same(a.weapon[i].a,b.weapon[i].a)||
            !same(a.weapon[i].b,b.weapon[i].b)||a.weapon[i].radius!=b.weapon[i].radius||
            a.weapon[i].lengthBound!=b.weapon[i].lengthBound||a.weapon[i].gripHardware!=b.weapon[i].gripHardware||a.weapon[i].swingForearm!=b.weapon[i].swingForearm||
            !same(a.weapon[i].halfWidth,b.weapon[i].halfWidth))return false;
        return true;
    }
    bool retainAcrossCoverage(const Scene &scene,const Frame &frame,contact_scene::SweptBounds *tested){
        if(last.contact[0].externalContact||last.contact[1].externalContact)return false;
        if(scene.playerOnly)return true; // no stored correction depended on the missing world
        contact_scene::QueryContext ctx{&scene,frame.epoch,frame.time,true,true};
        ctx.externalOnly=true;ctx.tested=tested;
        for(unsigned h=0;h<2;++h){
            const auto &prior=state[h];
            if(!prior.have||!prior.count)continue;
            const auto &hand=previous.hand[h];
            ctx.setWorldHand(hand.movable()?&hand.shape:nullptr,nullptr);
            ctx.setSupportHand(previous.support?&previous.hand[1-h].shape:nullptr,nullptr);
            contact_constraints::Sweep samples[State::capacity]{};
            contact_constraints::Hit hits[State::capacity]{};
            for(unsigned i=0;i<prior.count;++i)samples[i]={prior.accepted[i],prior.accepted[i],
                prior.raw[i].radius,prior.raw[i].part,frame.time,frame.time,&prior.raw[i],&prior.raw[i]};
            if(!contact_scene::query(&ctx,samples,prior.count,hits))return false;
            for(unsigned i=0;i<prior.count;++i)if(hits[i].touching)return false;
        }
        // Also test the proximal side of a thin newly acquired wall. A free
        // palm entirely behind it would pass an endpoint-only overlap test.
        for(unsigned h=0;h<2;++h){
            const auto &hand=previous.hand[h];if(!last.valid[h]||!hand.elbowTracked)continue;
            const contact_constraints::Sweep arm{hand.elbow,add(hand.wrist,last.translation[h]),
                hand.radius,Part::Hand,frame.time,frame.time};
            contact_constraints::Hit hit{};
            if(!contact_scene::query(&ctx,&arm,1,&hit)||hit.touching)return false;
        }
        return true;
    }
    // Keep the private retry off the normal pose callback's stack.
    template<class Accept>
    [[gnu::noinline]] bool tryOtherPalmOrder(const Frame &current,const std::shared_ptr<const Scene> &scene,
        contact_scene::SweptBounds *tested,bool observed,unsigned first,const Accept &accept,Output &chosen){
        std::unique_ptr<Resolver> alternate(new(std::nothrow) Resolver);
        if(!alternate)return false;
        Frame shown=previous;
        for(unsigned side=0;side<2;++side)translateDrawn(shown.hand[side],last.translation[side]);
        alternate->publish(previous,shown,last,hadWorld,playerOnly,worldSample);
        contact_scene::SweptBounds area;
        if(tested)area=*tested;
        const Output candidate=alternate->step(current,scene,tested?&area:nullptr,observed,int(first));
        if(!accept(candidate))return false;
        if(tested)*tested=area;
        chosen=candidate;
        *this=std::move(*alternate);
        return true;
    }
public:
    void reset(){state[0].reset();state[1].reset();epoch=tick=time=worldSample=item[0]=item[1]=0;
        support=hands=weapons=playerOnly=hadWorld=false;holder=1;last=contact_runtime::Output();previous={};palmEntryNormal={};gripRest[0].id=gripRest[1].id=0;}
    // The pose job may find a different reachable elbow/wrist, or rotate a
    // rigid weapon along the wall. Feed that displayed shape back into the
    // contact simulation. The physical tracking sample remains the input for
    // real hand speed and grab/attack ownership.
    void publish(const Frame &tracked,const Frame &shown,const Output &output,bool completeWorld,bool onlyPlayer,uint64_t worldTime){
        for(unsigned h=0;h<2;++h){
            if(!output.valid[h]||(tracked.support&&h!=tracked.holder)){state[h].reset();continue;}
            Group raw,actual;
            bool ok=raw.append(tracked.hand[h],tracked.hands,tracked.weapons)&&
                    actual.append(shown.hand[h],tracked.hands,tracked.weapons);
            if(tracked.support)ok=ok&&raw.append(tracked.hand[1-h],tracked.hands,tracked.weapons,true)&&
                                     actual.append(shown.hand[1-h],tracked.hands,tracked.weapons,true);
            auto result=output.contact[h];
            result.valid=true;
            result.translation=sub(shown.hand[h].wrist,tracked.hand[h].wrist);
            result.constrained=result.constrained||length(result.translation)>.0001f;
            if(!ok||raw.count!=actual.count||!state[h].publish(raw.points,actual.points,raw.count,tracked.epoch,
                    tracked.time,tracked.hands,tracked.weapons,result))state[h].reset();
        }
        previous=tracked;last=output;epoch=tracked.epoch;tick=tracked.tick;time=tracked.time;
        support=tracked.support;holder=tracked.holder;hands=tracked.hands;weapons=tracked.weapons;
        hadWorld=completeWorld;playerOnly=onlyPlayer;worldSample=worldTime;
        for(unsigned h=0;h<2;++h){
            item[h]=tracked.hand[h].item;
            if(output.valid[h])last.translation[h]=sub(shown.hand[h].wrist,tracked.hand[h].wrist);
        }
    }
    static bool samePlacement(const Frame &a,const Frame &b){
        return same(a.hand[0],b.hand[0])&&same(a.hand[1],b.hand[1])&&sameSheath(a,b);
    }
    bool hadCompleteWorld()const{return hadWorld;}
    void rejectSide(unsigned side){
        state[side].reset();gripRest[side].id=0;last.valid[side]=false;last.translation[side]={};last.contact[side]={};
    }
    Output step(const Frame &f,const std::shared_ptr<const Scene> &scene,contact_scene::SweptBounds *tested=nullptr,
                bool resolveObserved=false,int alternatePrimary=-1){
        if(!f.epoch||!f.tick||!f.time||f.holder>1||f.sheathedGuardCount>3||(!f.hands&&!f.weapons)||!scene||!scene->queryReady()||
           scene->epoch!=f.epoch||!scene->time||f.time<scene->time||f.time-scene->time>100000000ull){reset();return contact_runtime::Output();}
        const bool onlyPlayer=scene->playerOnly&&scene->retainedMasks.empty();
        const bool changed=epoch!=f.epoch||hands!=f.hands||weapons!=f.weapons||support!=f.support||previous.playerBlade!=f.playerBlade||(f.support&&holder!=f.holder)||
            item[0]!=f.hand[0].item||item[1]!=f.hand[1].item||
            (playerOnly!=onlyPlayer&&!retainAcrossCoverage(*scene,f,tested));
        if(!changed&&tick==f.tick){
            // Reuse is for the SAME publication, not another pose relabelled as
            // the second eye. Tracking loss or torn targets cannot reuse a grip.
            if(f.time!=time||f.touchHands!=previous.touchHands||f.playerBlade!=previous.playerBlade||
               f.gripTaken[0]!=previous.gripTaken[0]||f.gripTaken[1]!=previous.gripTaken[1]||
               !sameSheath(f,previous)||
               !same(f.hand[0],previous.hand[0])||!same(f.hand[1],previous.hand[1])){reset();return contact_runtime::Output();}
            auto result=last;result.repeated=true;return result;
        }
        if(changed||f.tick<tick||f.time<=time||f.time-time>250000000ull){
            state[0].reset();state[1].reset();gripRest[0].id=gripRest[1].id=0;
        }
        Output out;
        contact_constraints::PalmContact palm;
        const bool continuingPalms=!changed && previous.touchHands && f.touchHands && !f.support &&
            f.tick>tick && f.time>time && f.time-time<=100000000ull &&
            f.gripTaken[0]==previous.gripTaken[0] && f.gripTaken[1]==previous.gripTaken[1] &&
            continuousPalm(f.hand[0],previous.hand[0],contact_constraints::continuousTravel(f.time-time)) &&
            continuousPalm(f.hand[1],previous.hand[1],contact_constraints::continuousTravel(f.time-time));
        contact_scene::QueryContext context{scene.get(),f.epoch,f.time,f.hands,f.weapons};
        context.previousWorldSample=changed?0:worldSample;
        context.tested=tested;
        context.observedSurfacesOnly=resolveObserved;
        context.crossedUnresolved=&out.crossedUnresolved;
        const auto solve=[&](unsigned side,const Group &group){
            context.handMask=f.support?3u:1u<<side;
            contact_constraints::Frame frame{f.epoch,f.time,f.hands,f.weapons,true,group.points,group.count};
            if(!changed&&f.hands){
                // A wrist can be motionless when a fingertip curls off a wall.
                // This is tracked withdrawal, just like moving the whole hand.
                for(unsigned h=0;h<2;++h)if(h==side||f.support){
                    const auto &old=previous.hand[h],&next=f.hand[h];
                    if(!old.valid||!next.valid||old.shape.count!=next.shape.count)continue;
                    const V palmMotion=sub(next.palm,old.palm);
                    for(unsigned i=0;i<next.shape.count;++i){
                        const auto &a=old.shape.pads[i],&b=next.shape.pads[i];
                        if(a.parent!=b.parent)continue;
                        const V motion=add(palmMotion,sub(b.offset,a.offset));
                        frame.fingerTravel=std::max(frame.fingerTravel,length(motion)+std::fabs(b.radius-a.radius));
                    }
                }
            }
            // An open hand meets the held item at its posed finger pads.
            // The old enclosing sphere must not push it back again next tick.
            context.handShape=context.priorShape=nullptr;
            context.shapeOnlyOnSheath=false;
            context.setWorldHand(f.hands&&f.hand[side].movable()?&f.hand[side].shape:nullptr,
                                 changed?nullptr:&previous.hand[side].shape);
            context.setSupportHand(f.hands&&f.support?&f.hand[1-side].shape:nullptr,
                                   changed?nullptr:&previous.hand[1-side].shape);
            const bool drawn=f.playerBlade&&side!=f.holder;
            if((drawn||f.sheathedHilt)&&f.hand[side].shape.count){
                context.handShape=&f.hand[side].shape;
                context.shapeOnlyOnSheath=!drawn;
                if(!changed)context.priorShape=&previous.hand[side].shape;
            }
            if(palm.posed||!drawn||!context.handShape)frame.palm=palm;
            // If a new scene arrives with the tip already touching terrain, look
            // for a clear starting configuration back toward the grip. The solver
            // verifies every sphere and sweeps the whole group back to the target.
            const auto &hand=f.hand[side];
            BladeBody bladeBody{*scene,hand};
            if(f.playerBlade&&f.weapons&&hand.weapons){
                frame.wholeBladePlanes=BladeBody::separation;frame.bladeContext=&bladeBody;
            }
            frame.arms[0]=hand.reach;
            if((!f.playerBlade||side!=f.holder)&&f.hands&&!f.support&&scene->complete&&group.count==1){
                frame.displacedBodyRoute=+[](void *input,const contact_constraints::Sweep *paths,unsigned count,contact_constraints::Hit *hits){
                    auto tested=*static_cast<contact_scene::QueryContext*>(input);tested.allowArmSeparation=tested.allowBodySeparation=true;
                    return contact_scene::query(&tested,paths,count,hits);
                };
                frame.plantedPalmRoute=+[](void *input,const contact_constraints::Sweep *paths,unsigned count,contact_constraints::Hit *hits){
                    auto checked=*static_cast<contact_scene::QueryContext*>(input);checked.allowArmSeparation=true;
                    return contact_scene::query(&checked,paths,count,hits);
                };
                frame.palmScenery=+[](void* input,const contact_constraints::Sweep* paths,unsigned count,contact_constraints::Hit* hits){
                    auto world=*static_cast<contact_scene::QueryContext*>(input);
                    world.externalOnly=true;world.heldBlade=nullptr;world.bladeCount=0;
                    return contact_scene::query(&world,paths,count,hits);
                };
            }
            if(f.sheathedHilt&&!f.gripTaken[side]&&group.count==1)frame.reachablePalm=reachableHiltPalm;
            if(f.support)frame.arms[1]=f.hand[1-side].reach;
            frame.recoverOverlap=hand.elbowTracked || context.bladeCount>0;
            if(f.weapons&&hand.weapons&&hand.item){
                // The authored katana's cutting edge is four curved sections.
                // Retraction on first acquiring scenery must reach past its tip.
                const V base=hand.weapon[0].a;
                V back{};float span=0;
                for(unsigned i=0;i<hand.weapons;++i){
                    const auto &piece=hand.weapon[i];
                    if(piece.gripHardware)continue;
                    const V towardGrip=sub(base,piece.b);
                    const float distance=length(towardGrip);
                    if(distance>span){back=towardGrip;span=distance;}
                }
                if(span>.05f&&std::isfinite(span)){
                    frame.seedTranslation=mul(back,std::min(.74f,span+.04f)/span);
                    frame.hasSeed=true;frame.searchSeed=true;
                }
            }
            if(f.hands && hand.elbowTracked){
                const V retreat=sub(hand.elbow,hand.palm);
                const float distance=length(retreat);
                if(distance>.03f && distance<=.75f){
                    if(!frame.hasSeed){frame.seedTranslation=retreat;frame.hasSeed=true;frame.searchSeed=true;}
                    else {frame.otherSeed=retreat;frame.hasOtherSeed=true;}
                }
            }
            const bool arrivingPalm=f.hands&&!f.support&&group.count==1&&group.points[0].part==Part::Hand&&
                                    scene->complete&&(!hadWorld||!state[side].have);
            if(arrivingPalm){
                V approach;
                if(upperArmEntry(hand,context,approach)){
                    state[side].reset();frame.seedTranslation=approach;
                    frame.hasSeed=true;frame.searchSeed=false;
                }
            }
            const bool placing=arrivingPalm&&!state[side].have;
            auto result=state[side].step(frame,contact_scene::query,&context);
            V refined;
            if(!changed && f.holder==side && f.playerBlade && !f.support && result.nonWorldContact &&
               last.valid[side] && slideAlongArm(f,previous,*scene,last.contact[side],last.translation[side],result,refined,tested)){
                auto display=hand;
                translateDrawn(display,refined);
                Group actual;
                auto refinedContact=result;
                refinedContact.translation=refined;refinedContact.constrained=length(refined)>.00001f;
                if(actual.append(display,f.hands,f.weapons) && actual.count==group.count &&
                   state[side].publish(group.points,actual.points,group.count,f.epoch,f.time,f.hands,f.weapons,refinedContact))
                    result=refinedContact;
            }
            if(!changed&&f.sheathedHilt&&previous.sheathedHilt&&previous.hand[side].fixedGrip&&
               !hand.fixedGrip&&!f.gripTaken[side]&&hand.shape.count&&hand.reach.radius>0&&group.count==1&&
               result.valid&&result.constrained&&length(result.translation)>.015f){
                const Point &p=group.points[0];auto alternative=result;
                contact_constraints::Sweep fromGrip{previous.hand[side].palm,p.position,p.radius,Part::Hand,time,f.time,&p,&p};
                if(reachableHiltPalm(&context,fromGrip,hand.reach,true,alternative)&&
                   length(alternative.translation)+.001f<length(result.translation)){
                    auto actual=p;actual.position=add(p.position,alternative.translation);
                    if(state[side].publish(&p,&actual,1,f.epoch,f.time,f.hands,f.weapons,alternative))result=alternative;
                }
            }
            if(placing&&result.valid&&result.constrained&&result.worldHand&&result.count==1){
                // An elbow-to-hand sweep can touch the bevel of a solid first.
                // From that safe point the palm can reach the nearer flat face
                // in this pose. Keep the first placement if the route is unclear.
                State trial=state[side];auto check=context;
                contact_scene::SweptBounds footprint;
                if(context.tested){footprint=*context.tested;check.tested=&footprint;}
                const auto closer=trial.step(frame,contact_scene::query,&check,true);
                if(closer.valid&&closer.constrained&&closer.worldHand&&closer.count==1&&
                   closer.contacts[0].surface==result.contacts[0].surface&&
                   contact_constraints::dot(closer.contacts[0].normal,result.contacts[0].normal)>0&&
                   (hand.reach.radius<=0||length(sub(closer.translation,hand.reach.center))<=hand.reach.radius+.0001f)&&
                   length(closer.translation)+.0001f<length(result.translation)){
                    if(context.tested)*context.tested=footprint;
                    state[side]=trial;result=closer;
                }
            }
            V measuredSkinAt{};
            float measuredSkinDepth=0;
            if(!f.copiedPresentation&&!f.playerBlade&&!f.support&&!f.sheathedHilt&&group.count==1&&hand.shape.count&&
               result.valid&&result.worldHand&&last.valid[side]&&last.contact[side].worldHand&&
               f.time>time&&f.time-time<=50000000ull&&scene->complete){
                V n{};for(unsigned k=0;k<result.count;++k)if(result.worldParts[k]&1u){n=result.contacts[k].normal;break;}
                const auto &old=previous.hand[side];const V start=add(old.palm,last.translation[side]),end=add(hand.palm,result.translation);
                struct Moving {V a,b,va,vb;float r;};Moving parts[6];unsigned count=0;float speed=0;
                if(contact_constraints::unit(n))for(const auto &s:scene->surfaces){
                    if(!s||s->kind!=Kind::Player||s->attachedHandMask||s->form!=contact_scene::Form::Capsule||
                       !s->bodyPreviousTime||s->bodyTime<=s->bodyPreviousTime||s->bodyTime!=f.time)continue;
                    const V a=add(s->a,scene->origin),b=add(s->b,scene->origin),da=sub(s->a,s->bodyPreviousA),db=sub(s->b,s->bodyPreviousB);
                    const float movement=std::max(length(da),length(db)),seconds=(s->bodyTime-s->bodyPreviousTime)*1.e-9f;
                    if(movement<.0003f||seconds<=0||movement>.075f||count==6)continue;
                    if(length(sub(end,contact_geometry::closestSegment(end,a,b)))>s->radius+hand.shape.bound+std::min(.24f,movement*.24f/seconds)+.008f)continue;
                    parts[count++]={a,b,mul(da,1.f/seconds),mul(db,1.f/seconds),s->radius};
                    speed=std::max(speed,movement);
                }
                if(count){
                    const auto margin=[&](V at,float dt,unsigned *threats=nullptr){float value=1000;
                        for(unsigned i=0;i<count;++i){
                            const auto &c=parts[i];const V a=add(c.a,mul(c.va,dt)),b=add(c.b,mul(c.vb,dt));float clear=1000;
                            for(unsigned j=0;j<hand.shape.count;++j){
                                const auto& pad=hand.shape.pads[j];const V p=add(at,pad.offset),q=pad.parent<0?p:add(at,hand.shape.pads[pad.parent].offset);
                                float u,v;clear=std::min(clear,length(contact_scene::closestLinks(p,q,a,b,u,v))-pad.radius-c.r);
                            }
                            value=std::min(value,clear);if(threats&&clear<.016f)++*threats;
                        }return value;
                    };
                    unsigned threats=0;
                    const float now=margin(end,0),horizon=std::clamp(0.15f*float(f.time-time)*1.e-9f/std::max(speed,.0001f),.050f,.25f),later=margin(end,horizon,&threats);
                    measuredSkinAt=end;
                    measuredSkinDepth=-now;
                    if(threats>1&&later<.010f&&later<now-.003f){
                        V up{0,0,1};if(std::fabs(contact_constraints::dot(up,n))>.8f)up={1,0,0};V along=contact_geometry::cross(up,n);contact_geometry::normal(along,along);const V across=contact_geometry::cross(n,along);
                        const float limit=std::min(5.5f*float(f.time-time)*1e-9f,3.1f*speed);const float timestep=float(f.time-time)*1e-9f;
                        const auto score=[](float imminent,float early,float middle,float future){
                            return .36f*std::min(imminent,.055f)+.36f*std::min(early,.055f)+.28f*std::min({middle,future,.024f});
                        };
                        float best=score(margin(end,timestep),margin(end,.25f*horizon),margin(end,.5f*horizon),later);
                        V choice=end;
                        const float ticks=horizon/(float(f.time-time)*1.e-9f);
                        const auto &p=group.points[0];const auto clear=[&](V target){
                            if(length(sub(sub(target,hand.palm),hand.reach.center))>hand.reach.radius+.0001f)return false;
                            contact_constraints::Sweep path{start,target,p.radius,Part::Hand,time,f.time,&p,&p};contact_constraints::Hit hit{};
                            const auto valid=[&](){return contact_scene::query(&context,&path,1,&hit)&&(!hit.touching||
                                contact_constraints::dot(hit.normal,sub(hit.point,target))+p.radius+hit.supportAdjust<=.00035f);};
                            if(!valid())return false;path.from=target;path.fromTime=f.time;return valid();
                        };
                        // Preserve the last visible tangential position during continued wall pressure.
                        const V retained=add(start,mul(n,contact_constraints::dot(n,sub(end,start))));
                        for(V base:{end,retained})for(unsigned i=0;i<24;++i){const float angle=6.2831853f*i/24.f;
                            const V dir=add(mul(along,cosf(angle)),mul(across,sinf(angle)));
                            const V offset=mul(dir,limit),target=add(base,offset);
                            const V projected=add(base,mul(offset,ticks));
                            // Prefer a short escape that keeps positive clearance from all moving body parts.
                            const float future=std::min(margin(projected,horizon),.024f);
                            const float midpointMargin=margin(add(base,mul(offset,.5f*ticks)),.5f*horizon);
                            const float imminent=margin(target,timestep),early=margin(add(base,mul(offset,.25f*ticks)),.25f*horizon);
                            const float quality=score(imminent,early,midpointMargin,future)+.01f*contact_constraints::dot(dir,sub(hand.palm,end));
                            if(quality>best+.0003f&&clear(target)){choice=target;best=quality;}
                        }
                        const auto delta=sub(choice,end);
                        if(length(delta)>.0004f){
                           auto actual=p;actual.position=choice;result.translation=sub(choice,hand.palm);
                           state[side].publish(&p,&actual,1,f.epoch,f.time,f.hands,f.weapons,result);
                           measuredSkinAt=choice;
                           measuredSkinDepth=-margin(choice,0);
                        }
                    }
                }
            }
            if(group.count==1 && group.points[0].part==Part::Hand && !f.gripTaken[side] && context.heldBlade)
                gripRest[side].apply(hand,group.points[0],context,time,state[side],result,frame.palm);
            else gripRest[side].id=0;
            if(!changed && !f.support && !f.gripTaken[side] && group.count==1 && group.points[0].part==Part::Hand &&
               hand.shape.count && context.bladeCount && last.valid[side] && f.time>time &&
               f.time-time<=100000000ull && previous.hand[side].palmTracked)
                keepOwnedHand(f,side,group.points[0],context,result);
            if(f.rawPresentation&&!f.playerBlade&&!f.support&&!changed&&last.valid[side]&&result.valid&&!f.gripTaken[side]&&
               hand.shape.count&&hand.shape.count==previous.hand[side].shape.count&&group.count==1&&scene->complete&&
               (last.contact[side].constrained||result.constrained)&&f.time>time&&f.time-time<=50000000ull){
                const auto &p=group.points[0];const auto &old=previous.hand[side];const V start=add(old.palm,last.translation[side]);
                const V target=add(hand.palm,result.translation),change=sub(target,start);const float travel=length(change);
                const float raw=length(sub(hand.palm,old.palm));
                const float budget=raw+std::max(.0012f,.48f*float(f.time-time)*1.e-9f);
                if(travel>budget+.005f){
                    for(unsigned trial=0;trial<7;++trial){
                        const float d=budget+(travel-budget)*trial/7.f;
                        const auto next=add(start,mul(change,d/travel)),off=sub(next,hand.palm);
                        if(hand.reach.radius<=0||length(sub(off,hand.reach.center))>hand.reach.radius+.00002f)continue;
                        contact_constraints::Sweep path{start,next,p.radius,Part::Hand,time,f.time,&p,&p};
                        contact_constraints::Hit hit{};
                        if(!contact_scene::query(&context,&path,1,&hit)||hit.touching)continue;
                        path.from=next;path.fromTime=f.time;
                        if(!contact_scene::query(&context,&path,1,&hit)||hit.touching)continue;
                        auto actual=p;actual.position=next;result.translation=off;result.constrained=length(off)>.0001f;
                        state[side].publish(&p,&actual,1,f.epoch,f.time,f.hands,f.weapons,result);break;
                    }
                }
            }
            // A wall sweep can report the world contact first while fingers
            // overlap a moving body capsule. Keep that measured overlap only
            // if later palm corrections cannot have cleared its depth.
            if(result.valid&&measuredSkinDepth>.0005f&&
               measuredSkinDepth>.0005f+length(sub(add(hand.palm,result.translation),measuredSkinAt)))
                out.movingBodyOverlap=true;
            out.valid[side]=result.valid;out.translation[side]=result.translation;out.contact[side]=result;
        };
        unsigned primary=f.support||f.playerBlade?f.holder:1;
        if(f.touchHands&&!f.playerBlade&&!f.support&&f.hand[0].fixedGrip!=f.hand[1].fixedGrip){
            primary=f.hand[0].fixedGrip?0:1;
        }else if(f.touchHands&&!f.playerBlade&&!f.support&&!changed && f.hand[0].valid && f.hand[1].valid){
            // Once the two palms meet, keep sweeping the same hand against the
            // other. Tiny changes in controller speed must not swap their sides.
            if(continuingPalms && otherPalm(last,0))primary=1;
            else if(continuingPalms && otherPalm(last,1))primary=0;
            else if(length(sub(f.hand[1].palm,previous.hand[1].palm))>length(sub(f.hand[0].palm,previous.hand[0].palm)))primary=0;
        }
        if(alternatePrimary>=0)primary=unsigned(alternatePrimary);
        const unsigned secondary=1-primary;
        contact_scene::HandObstacle obstacles[14]{};
        context.heldBlade=obstacles;
        const auto obstacle=[&](const Capsule &shape,const Capsule *old,uint64_t id){
            auto &surface=obstacles[context.bladeCount++];
            surface.a=shape.a;surface.b=shape.b;surface.radius=shape.radius;surface.id=id;surface.halfWidth=shape.halfWidth;
            if(old&&!changed&&f.time>time&&f.time-time<=100000000ull){
                surface.previousA=old->a;surface.previousB=old->b;surface.previousWidth=old->halfWidth;surface.previousTime=time;surface.continuous=true;
            }
        };
        const auto sheath=[&](unsigned side){
            context.bladeCount=0;
            if(f.hands && f.sheathedHilt && !f.gripTaken[side]){
                const uint64_t handle=hiltSurface;
                obstacle(f.hilt,previous.sheathedHilt?&previous.hilt:nullptr,handle);
                for(unsigned i=0;i<f.sheathedGuardCount;++i)
                    obstacle(f.sheathedGuard[i],previous.sheathedHilt&&i<previous.sheathedGuardCount?
                             &previous.sheathedGuard[i]:nullptr,handle+1+i);
                for(unsigned i=0;i<context.bladeCount;++i)obstacles[i].sheathHardware=true;
            }
        };
        sheath(primary);
        Group group;
        const bool joined=f.support&&f.hand[primary].valid&&f.hand[secondary].valid&&f.hand[primary].item;
        if(f.support&&!joined){reset();return contact_runtime::Output();}
        if(group.append(f.hand[primary],f.hands,f.weapons)&&
           (!joined||group.append(f.hand[secondary],f.hands,f.weapons,true)))solve(primary,group);
        else state[primary].reset();
        if(joined){out.valid[secondary]=out.valid[primary];out.translation[secondary]=out.translation[primary];
            out.contact[secondary]=out.contact[primary];state[secondary].reset();}
        else {
            sheath(secondary);
            const auto &held=f.hand[primary];
            if(f.touchHands && f.hands && !f.gripTaken[secondary] && held.valid && held.palmTracked && (held.fixedGrip||out.valid[primary])){
                const V at=add(held.palm,out.translation[primary]);
                const auto &prior=previous.hand[primary];
                const V was=add(prior.palm,last.translation[primary]);
                Capsule volume{at,at,held.radius},old{was,was,held.radius};
                obstacle(volume,prior.valid&&prior.palmTracked&&(prior.fixedGrip||last.valid[primary])?&old:nullptr,palmSurface(primary));
                auto &opposite=obstacles[context.bladeCount-1];
                opposite.palm=&held.shape;opposite.priorPalm=&prior.shape;
                if(continuingPalms && otherPalm(last,secondary) && contact_constraints::unit(palmEntryNormal))
                    palm={palmSurface(primary),at,palmEntryNormal,held.radius,
                          held.shape.count!=0 || f.hand[secondary].shape.count!=0};
            }
            if(f.playerBlade && f.hands && held.valid && held.item && held.weapons<=8 && (out.valid[primary]||!f.weapons)){
                for(unsigned k=0;k<held.weapons;++k){
                    const auto &shape=held.weapon[k];
                    if(shape.gripHardware && f.gripTaken[secondary])continue;
                    auto &surface=obstacles[context.bladeCount++];
                    surface.id=heldBladeSurface(held.item);
                    surface.a=add(shape.a,out.translation[primary]);surface.b=add(shape.b,out.translation[primary]);
                    surface.radius=shape.radius;surface.halfWidth=shape.halfWidth;
                    if(!changed && last.valid[primary] && previous.hand[primary].weapons==held.weapons && f.time>time && f.time-time<=100000000ull){
                        const auto &old=previous.hand[primary].weapon[k];
                        surface.previousWidth=old.halfWidth;
                        surface.previousA=add(old.a,last.translation[primary]);
                        surface.previousB=add(old.b,last.translation[primary]);
                        surface.continuous=true;surface.previousTime=time;
                    }
                }

            }
            Group other;
            if(other.append(f.hand[secondary],f.hands,f.weapons))solve(secondary,other);
            else state[secondary].reset();
        }
        if(alternatePrimary<0&&!changed&&continuingPalms&&!f.playerBlade&&!f.support&&!f.sheathedHilt&&scene->complete&&
           last.valid[0]&&last.valid[1]&&out.valid[primary]&&(last.contact[0].worldHand||last.contact[1].worldHand)){
            const auto fits=[&](unsigned h,const Output &v){
                return v.valid[h]&&(f.hand[h].reach.radius<=0||length(sub(v.translation[h],f.hand[h].reach.center))<=f.hand[h].reach.radius+.00001f);
            };
            const auto seatsClear=[&](const Output& placement){
                const auto &left=f.hand[0],&right=f.hand[1];auto shownLeft=add(left.palm,placement.translation[0]);
                contact_scene::HandObstacle other{};other.a=other.b=add(right.palm,placement.translation[1]);other.radius=right.radius;other.palm=&right.shape;other.id=palmSurface(1);
                contact_constraints::Sweep at{shownLeft,shownLeft,left.radius,Part::Hand,f.time,f.time};
                contact_constraints::Hit contact{};
                contact_scene::sweepHands(other,at,&left.shape,&left.shape,f.time,contact);
                if(contact.touching&&contact_constraints::dot(contact.normal,sub(contact.point,shownLeft))+left.radius+contact.supportAdjust>.0005f)return false;
                for(unsigned h=0;h<2;++h)if(last.contact[h].worldHand){
                    const auto &tracked=f.hand[h],&old=previous.hand[h];
                    contact_scene::QueryContext world=context;world.handMask=1u<<h;world.externalOnly=true;world.heldBlade=nullptr;world.bladeCount=0;
                    world.setWorldHand(&tracked.shape,&old.shape);
                    contact_constraints::Point hitPoint{};hitPoint.part=Part::Hand;hitPoint.radius=tracked.radius;
                    auto target=add(tracked.palm,placement.translation[h]);
                    contact_constraints::Sweep path{add(old.palm,last.translation[h]),target,tracked.radius,Part::Hand,time,f.time,&hitPoint,&hitPoint};
                    contact_constraints::Hit wall{};
                    if(!contact_scene::query(&world,&path,1,&wall))return false;
                    if(wall.touching&&contact_constraints::dot(wall.normal,sub(wall.point,target))+tracked.radius+wall.supportAdjust>.0005f)return false;
                }
                return true;
            };
            const auto extraMovement=[&](const Output& result){
                float cost=0;
                for(unsigned h=0;h<2;++h){
                    const V raw=sub(f.hand[h].palm,previous.hand[h].palm);
                    const V shown=add(raw,sub(result.translation[h],last.translation[h]));
                    cost=std::max(cost,length(shown)-length(raw));
                }
                return cost;
            };
            const bool ordinaryValid=fits(secondary,out)&&seatsClear(out);
            const float effort=extraMovement(out);
            if(!ordinaryValid||out.movingBodyOverlap||effort>.035f){
                const auto useful=[&](const Output &candidate){
                    return !candidate.movingBodyOverlap&&fits(0,candidate)&&fits(1,candidate)&&seatsClear(candidate)&&
                           (!ordinaryValid||out.movingBodyOverlap||extraMovement(candidate)+.003f<effort);
                };
                if(tryOtherPalmOrder(f,scene,tested,resolveObserved,secondary,useful,out))return out;
                if(!ordinaryValid&&fits(0,out)&&fits(1,out)){
                    const auto &left=f.hand[0],&right=f.hand[1];
                    const V at=add(left.palm,out.translation[0]);
                    contact_scene::HandObstacle opposite{};
                    opposite.a=opposite.b=add(right.palm,out.translation[1]);opposite.radius=right.radius;
                    opposite.id=palmSurface(1);opposite.palm=&right.shape;
                    contact_constraints::Sweep probe{at,at,left.radius,Part::Hand,f.time,f.time};
                    contact_constraints::Hit pair{};
                    contact_scene::sweepHands(opposite,probe,&left.shape,&left.shape,f.time,pair);
                    const float depth=pair.touching?contact_constraints::dot(pair.normal,sub(pair.point,at))+left.radius+pair.supportAdjust:0;
                    // Both sequential seats can be reachable while their fingertip
                    // links still overlap. Test measured shared and single-hand
                    // separations from the last actual palms before publishing.
                    if(depth>.0005f&&contact_constraints::unit(pair.normal)){
                        const auto safe=[&](unsigned side,const Output &candidate){
                            const auto &old=previous.hand[side],&hand=f.hand[side];
                            auto other=1-side;const auto &peer=f.hand[other],&then=previous.hand[other];
                            contact_scene::HandObstacle peerSkin{};
                            peerSkin.id=palmSurface(other);peerSkin.a=peerSkin.b=add(peer.palm,candidate.translation[other]);
                            peerSkin.previousA=peerSkin.previousB=add(then.palm,last.translation[other]);
                            peerSkin.palm=&peer.shape;peerSkin.priorPalm=&then.shape;peerSkin.radius=peer.radius;
                            peerSkin.previousTime=time;peerSkin.continuous=true;
                            auto c=context;c.handMask=1u<<side;c.externalOnly=false;c.heldBlade=&peerSkin;c.bladeCount=1;
                            c.handShape=&hand.shape;c.priorShape=&old.shape;c.shapeOnlyOnSheath=false;
                            c.setWorldHand(&hand.shape,&old.shape);
                            contact_constraints::Point point{};point.part=Part::Hand;point.radius=hand.radius;
                            const V dest=add(hand.palm,candidate.translation[side]);
                            contact_constraints::Sweep path{add(old.palm,last.translation[side]),dest,hand.radius,Part::Hand,time,f.time,&point,&point};
                            contact_constraints::Hit hit{};
                            if(!contact_scene::query(&c,&path,1,&hit))return false;
                            if(hit.touching&&contact_constraints::dot(hit.normal,sub(hit.point,dest))+hand.radius+hit.supportAdjust>.0005f)return false;
                            path.from=dest;path.fromTime=f.time;path.oldPatch=path.patch;
                            if(!contact_scene::query(&c,&path,1,&hit))return false;
                            return !hit.touching||contact_constraints::dot(hit.normal,sub(hit.point,dest))+hand.radius+hit.supportAdjust<=.0005f;
                        };
                        Output result=out;float best=1000.f;
                        for(unsigned trial=0;trial<5;++trial){Output candidate=out;
                            if(trial<3){const float share=trial==0?.5f:float(trial-1);
                                candidate.translation[0]=add(candidate.translation[0],mul(pair.normal,(depth+.0007f)*share));
                                candidate.translation[1]=sub(candidate.translation[1],mul(pair.normal,(depth+.0007f)*(1.f-share)));
                            }else{
                                for(unsigned side=0;side<2;++side)candidate.translation[side]=trial==3?
                                    sub(add(previous.hand[side].palm,last.translation[side]),f.hand[side].palm):last.translation[side];
                            }
                            if(!fits(0,candidate)||!fits(1,candidate)||!seatsClear(candidate))continue;
                            const float travel=extraMovement(candidate);
                            if(travel>=best||!safe(0,candidate)||!safe(1,candidate))continue;
                            best=travel;result=candidate;
                        }
                        if(best<1000.f){
                            out=result;
                            for(unsigned side=0;side<2;++side){
                                out.contact[side].translation=out.translation[side];
                                out.contact[side].constrained=length(out.translation[side])>.0001f;
                            }
                        }
                    }
                }

            }
        }
        const auto *touch=otherPalm(out,secondary);
        if(!touch)palmEntryNormal={};
        else if(!palm.surface)palmEntryNormal=touch->normal;
        epoch=f.epoch;tick=f.tick;time=f.time;support=f.support;holder=f.holder;hands=f.hands;weapons=f.weapons;
        for(unsigned i=0;i<2;++i)item[i]=f.hand[i].item;
        last=out;previous=f;playerOnly=onlyPlayer;hadWorld=scene->complete;worldSample=hadWorld?scene->time:0;return out;
    }
};
}
