#pragma once
/* The contact-release response adapts TsushimaVR HandTouch.h.
MIT License

Copyright (c) 2026 endynamoo

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
*/
#include "contact_feedback.h"
#include "contact_handtouch.h"
#include "world_spark_event.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>

// Kinematic contact resolution in METRES. The tracked target remains immutable;
// only the wrist target given to IK is translated. Never feed the resolved pose
// back as tracking, move the camera, or calculate impact speed from a clamped hand.
// Geometry queries must perform a volume sweep, not disguise a centre ray as one.
namespace contact_constraints {
using V=contact_feedback::Vec3;
inline V add(V a,V b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
inline V sub(V a,V b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
inline V mul(V a,float s){return {a.x*s,a.y*s,a.z*s};}
inline float dot(V a,V b){return a.x*b.x+a.y*b.y+a.z*b.z;}
inline float length(V a){return std::sqrt(dot(a,a));}
inline float continuousTravel(uint64_t elapsedNs){return 40.f*(float(elapsedNs)*1e-9f);}
using contact_feedback::finite;
inline bool unit(V a){const auto q=dot(a,a);return finite(a)&&q>.98f&&q<1.02f;}

enum class Kind { World,Player,Living,Other,ActorAttachment };
enum class Part { Hand,Weapon };
inline bool accepts(Part part,Kind kind,bool hands,bool weapons){
    // Owner rule: new physical constraints must never stop hands or held items
    // on another actor's weapon, or change the existing parry/combat path.
    // Unclassified attachments are excluded conservatively, not guessed to be
    // body geometry. Native body colliders retain their own classification.
    if(kind==Kind::ActorAttachment)return false;
    return part==Part::Hand ? hands : weapons&&kind!=Kind::Living;
}
struct Point { V position{}; float radius=0; Part part=Part::Hand;
    V along{},across{};float skin=0;
    bool supportPalm=false; // secondary palm in a shared rigid grip
    bool gripHardware=false; // retain blade-vs-hilt evidence for visual-only impacts
    // With capsuleSkin set, along/across point from this station to its actual round section ends.
    float capsuleSkin=0;
    uint8_t swingForearm=0; // one bit, primary arm only, never the support grip
};
struct Sweep {
    V from{},to{};float radius=0;Part part=Part::Hand;
    uint64_t fromTime=0,toTime=0; // owned body samples; zero is a static geometry query
    const Point *oldPatch=nullptr,*patch=nullptr;
};
struct Hit {
    bool touching=false;
    float fraction=1;             // centre sweep time, inclusive [0,1]
    V point{},normal{},surfaceVelocity{};
    uint64_t surface=0;           // stable owner, NOT triangle index
    Kind kind=Kind::World;
    bool motionKnown=true, awaitingSecondSample=false;
    float supportAdjust=0;
    V contactOffsetDelta{};       // movement of the touching material point relative to its sample centre
    contact_material::Kind sound=contact_material::Kind::None;
};
// Return false when unavailable/invalid, not for a successful miss. Normal is
// outward, point is ON the obstacle (not the swept sphere's centre).
using Query=bool (*)(void*,const Sweep*,unsigned,Hit*);
using Plane=contact_handtouch::Plane;
inline bool project(V &translation,const Plane *planes,unsigned count) {
    if(count>64 || (count&&!planes) || !finite(translation))return false;
    for(unsigned i=0;i<count;++i)
        if(!unit(planes[i].normal)||!std::isfinite(planes[i].minimum))return false;
    // Full upstream sequential plane response, preserving the existing 16-pass
    // budget and impossible-corner rejection of our swept geometry adapter.
    contact_handtouch::Resolve(translation,planes,count,16);
    for(unsigned i=0;i<count;++i)
        if(planes[i].minimum-dot(planes[i].normal,translation)>.0005f)return false;
    return finite(translation);
}

// The translation that keeps a wrist within arm reach lies in a ball
// centered on (shoulder - wrist), in the same world-space metres as contact.
struct ArmReach {V center{};float radius=0;};
inline bool sameArmTravel(V from,V to,const ArmReach &arm){
    if(!(arm.radius>.05f && arm.radius<1.2f) || !finite(arm.center))return false;
    // center is the shoulder relative to the tracked wrist. The posed palm
    // may be up to a hand's breadth from that wrist.
    const float limit=arm.radius+.12f;
    return length(arm.center)<=limit && length(sub(sub(from,to),arm.center))<=limit;
}
inline bool fitReach(V &offset,const Plane *planes,unsigned count,const ArmReach (&arms)[2]){
    if(!count)return true;
    const auto within=[&](V point){
        // The final bone-length check can reject an entire frame if the wrist
        // is even a tenth of a millimetre outside the solver's reach.
        for(const auto &a:arms)if(a.radius>0&&length(sub(point,a.center))>a.radius+.000001f)return false;
        return true;
    };
    if(within(offset))return true;
    V point=offset;
    for(unsigned pass=0;pass<12;++pass){
        for(const auto &a:arms){
            if(a.radius<=0)continue;
            const V fromCenter=sub(point,a.center);const float distance=length(fromCenter);
            if(distance>a.radius)point=add(a.center,mul(fromCenter,a.radius/distance));
            for(unsigned i=0;i<count;++i){
                const auto &p=planes[i];const float missing=p.minimum-dot(p.normal,point);
                if(missing<=0)continue;
                const V onPlane=add(point,mul(p.normal,missing));
                if(length(sub(onPlane,a.center))<=a.radius){point=onPlane;continue;}
                // Nearest point on the intersection of this contact plane
                // and the reach sphere. It can slide tangentially to the wall.
                const float height=p.minimum-dot(p.normal,a.center);
                if(height>a.radius)return false;
                const V center=add(a.center,mul(p.normal,height));
                const V tangent=sub(onPlane,center);const float span=length(tangent);
                const float radius=std::sqrt(std::max(0.f,a.radius*a.radius-height*height));
                point=span>1e-8f?add(center,mul(tangent,radius/span)):center;
            }
        }
        if(!within(point))continue;
        bool clear=true;
        for(unsigned i=0;i<count;++i)if(planes[i].minimum-dot(planes[i].normal,point)>.00005f){clear=false;break;}
        if(clear&&finite(point)){offset=point;return true;}
    }
    return false;
}
struct Result {
    bool valid=false, constrained=false;
    V translation{};
    contact_feedback::Contact contacts[16]{};unsigned count=0;
    unsigned char worldParts[16]{}; // which palm/blade actually touched this world surface
    bool worldWeapon=false,worldHand=false,externalContact=false;
    bool nonWorldContact=false,feedbackLimited=false;
    world_spark_event::Contact bladeWorld[16]{};unsigned bladeWorldCount=0;
};
// Preserve which side of the other palm was touched while the controllers
// press through one another. Sliding past the outside of the sphere is free.
struct PalmContact {
    uint64_t surface=0;
    V center{},axis{};
    float radius=0;
    bool posed=false;
    void constrain(const Hit &hit,const Point &p,V destination,Plane &plane) const{
        if(!surface||hit.surface!=surface||p.part!=Part::Hand)return;
        if(posed){
            // Keep the entry side under pressure without reintroducing the
            // enclosing sphere. Project only the measured pad/segment plane.
            // A different face or a real slide off its end releases the axis.
            const float alignment=dot(plane.normal,axis);
            if(alignment>.8f && plane.minimum>0)
                plane={axis,plane.minimum/alignment};
            return;
        }
        const V relative=sub(destination,center);
        const float along=dot(relative,axis);
        const V across=sub(relative,mul(axis,along));
        const float radii=p.radius+radius,span2=radii*radii-dot(across,across);
        if(span2<=0)return;
        const float front=std::sqrt(span2);
        if(along<front)plane={axis,front-dot(sub(p.position,center),axis)+.001f};
    }
};
struct Frame {
    uint64_t epoch=0,sample=0;     // sample is the actual pose time in nanoseconds
    bool hands=false,weapons=false,valid=false;
    const Point *points=nullptr;unsigned count=0;
    // Optional recovery placement, supplied by the body/held-item adapter. It
    // translates the WHOLE rigid group; every enabled volume is checked before
    // use. A chest/shoulder position is not assumed clear merely by its name.
    V seedTranslation{};bool hasSeed=false,searchSeed=false;
    V otherSeed{};bool hasOtherSeed=false,recoverOverlap=false;
    ArmReach arms[2]{};
    unsigned (*wholeBladePlanes)(void*,Plane*,unsigned)=nullptr;
    void *bladeContext=nullptr;
    PalmContact palm{};
    // The adapter can recover a free palm pressing a finite rendered grip when
    // a tangent-plane correction falls outside the wrist's reachable sphere.
    bool (*reachablePalm)(void*,const Sweep&,const ArmReach&,bool,Result&)=nullptr;
    // A forearm can be the closest hit while the same skin also crosses scenery.
    bool (*palmScenery)(void*,const Sweep*,unsigned,Hit*)=nullptr;
    bool (*plantedPalmRoute)(void*,const Sweep*,unsigned,Hit*)=nullptr;
    bool (*displacedBodyRoute)(void*,const Sweep*,unsigned,Hit*)=nullptr;
    float fingerTravel=0; // measured world-space movement of posed pads, including finger curl
};
struct State {
    static constexpr unsigned capacity=64; // joined bow + arrow + both hand volumes
    uint64_t epoch=0,sample=0;
    unsigned count=0;bool have=false,hands=false,weapons=false;
    Point raw[capacity]{},shownShape[capacity]{};V accepted[capacity]{};
    // Advance the origin of the next sweep only to what the arm actually drew.
    // In particular a blade turned by the wall did not travel through it.
    bool publish(const Point *tracked,const Point *shown,unsigned size,uint64_t owner,uint64_t at,
                 bool palms,bool items,const Result &result){
        if(!tracked||!shown||!size||size>capacity||!owner||!at)return false;
        for(unsigned i=0;i<size;++i){
            if(tracked[i].part!=shown[i].part||tracked[i].supportPalm!=shown[i].supportPalm||
               !finite(shown[i].position)||!finite(shown[i].along)||!finite(shown[i].across))return false;
        }
        const bool restarted=!have||epoch!=owner||count!=size||hands!=palms||weapons!=items;
        if(restarted){reset();}
        have=true;epoch=owner;count=size;sample=at;hands=palms;weapons=items;last=result;
        // A retained/rotated pose can republish after resetting the solver.
        // Its shape is the next CCD origin, not a newly measured world stop.
        if(!restarted)handTouch.Published(result.translation);
        for(unsigned i=0;i<count;++i){raw[i]=tracked[i];shownShape[i]=shown[i];accepted[i]=shown[i].position;}
        return true;
    }
    Result last{};
    uint64_t restSurface=0;
    V restOffset{};
    Point restPose[capacity]{};
    // Projecting the same unreachable target on each tick can walk the drawn
    // hand or blade around a rounded tree while the controller is held still.
    // The palm/forearm and scenery can be active together. Sliding from a different
    // initial estimate every tick alternates solutions at adjacent facets. Prefer
    // the nearest continuous solution, but only after sweeping the *whole* grip to
    // it against this tick's scenery, arms and reach limits.
    bool continueGrip(const Frame &frame,Result &result,Query query,void *context,
                      Sweep *sweeps,Hit *hits,unsigned n,float dt,bool settled){
        if(!frame.wholeBladePlanes || !last.valid || !last.constrained ||
           !last.worldWeapon || !result.worldWeapon || !result.nonWorldContact || result.feedbackLimited ||
           dt<=0 || dt>.1f)return false;
        bool common=false;
        for(unsigned i=0;i<result.count;++i)if(result.worldParts[i]){
            const auto &hit=result.contacts[i];
            if(!hit.motionKnown || length(hit.surfaceVelocity)>.00001f)return false;
            for(unsigned j=0;j<last.count;++j)
                if(last.worldParts[j] && last.contacts[j].surface==hit.surface)common=true;
        }
        if(!common)return false;
        float travel=0;
        for(unsigned i=0;i<count;++i){
            const auto &a=raw[i],&b=frame.points[i];
            travel=std::max(travel,length(sub(a.position,b.position))+
                            length(sub(a.along,b.along))+length(sub(a.across,b.across)));
        }
        if(travel>.09f || travel>dt*1.6f)return false;
        const V difference=sub(result.translation,last.translation);
        const float distance=length(difference),limit=travel*1.1f+dt*.012f;
        if(settled && distance<=limit)return false;
        bool sampled=false;
        auto accept=[&](V candidate){
            sampled=false;
            for(const auto &arm:frame.arms)
                if(arm.radius>0 && length(sub(candidate,arm.center))>arm.radius+.0001f)return false;
            for(unsigned q=0;q<n;++q){
                sweeps[q].to=add(sweeps[q].patch->position,candidate);
                hits[q]={};
            }
            if(!query(context,sweeps,n,hits))return false;
            sampled=true;
            for(unsigned q=0;q<n;++q)if(hits[q].touching)return false;
            result.translation=candidate;return true;
        };
        V point=settled&&travel>.00015f?add(last.translation,mul(difference,limit/distance)):last.translation;
        if(accept(point))return true;
        // Clip against the faces actually encountered on this short move.
        // Normals of distant faces along the uncorrected path can disagree.
        if(travel>.00001f){
            for(unsigned i=0;sampled&&i<3;++i){
                bool clipped=false;
                for(unsigned q=0;q<n;++q){
                    const auto &hit=hits[q];
                    if(!hit.touching || !unit(hit.normal))continue;
                    const auto &patch=*sweeps[q].patch;
                    const float inset=patch.radius+hit.supportAdjust+.00065f-
                        dot(sub(add(patch.position,point),hit.point),hit.normal);
                    if(inset>.00001f){
                        point=add(point,mul(hit.normal,inset));clipped=true;
                    }
                }
                if(!clipped || length(sub(point,last.translation))>1.9f*travel+dt*.06f+.00075f)break;
                if(accept(point))return true;
            }
        }
        return settled&&travel>.00015f&&accept(last.translation);
    }

    void stabilizeStaticContact(const Frame &frame,Result &result,Query query,void *context,
                                Sweep *sweeps,Hit *hits,unsigned n,bool refining){
        if(refining || result.count!=1 || !result.worldParts[0] || !result.contacts[0].motionKnown ||
           length(result.contacts[0].surfaceVelocity)>=.00001f){
            restSurface=0;return;
        }
        const auto surface=result.contacts[0].surface;
        if(surface==restSurface){
            float motion=0;
            for(unsigned i=0;i<count;++i){
                const auto &a=restPose[i],&b=frame.points[i];
                motion=std::max(motion,length(sub(a.position,b.position))+
                    length(sub(a.along,b.along))+length(sub(a.across,b.across)));
            }
            // Measure from a fixed physical pose. A slow slide accumulates
            // genuine travel even when each individual step is tiny.
            if(motion<=.002f){
                // Preserve the normal geometry solve within its one-millimetre skin.
                if(length(sub(result.translation,restOffset))<=motion+.001f)return;
                const auto withinReach=[&](const ArmReach &arm){
                    return arm.radius<=0 || length(sub(restOffset,arm.center))<=arm.radius+.0001f;
                };
                for(unsigned q=0;q<n;++q)sweeps[q].to=add(sweeps[q].patch->position,restOffset);
                if(withinReach(frame.arms[0]) && withinReach(frame.arms[1]) &&
                   query(context,sweeps,n,hits) &&
                   std::none_of(hits,hits+n,[](const Hit &h){return h.touching;})){
                    result.translation=restOffset;return;
                }
            }
        }
        restSurface=surface;restOffset=result.translation;
        std::copy_n(frame.points,count,restPose);
    }
    contact_handtouch::Response handTouch{};
    void recoverDisplayed(const Frame &frame,Result &result,Query query,void *context,
                          Sweep *sweeps,Hit *hits,unsigned n,float dt,
                          const Plane *planes,unsigned planeCount,bool cornerHold){
        // All world hand/held-katana response goes through the upstream state.
        // Moving hands, Jin and held items retain their own immediate release.
        // A mixed body+world solve is not a world-only offset: opening the
        // support hand may remove a large sideways body correction while a
        // tiny terrain stop remains. Never relabel that correction as edge glide.
        if(result.feedbackLimited&&result.nonWorldContact){handTouch.Seed({});return;}
        for(unsigned i=0;i<result.count;++i)if(!result.worldParts[i]){
            handTouch.Seed({});return;
        }
        if(dt<=0 || dt>.10f || (result.count&&!result.worldHand&&!result.worldWeapon) ||
           (!last.worldHand&&!last.worldWeapon&&
            length(handTouch.contact().extra)<.000001f)){
            handTouch.Seed(result.translation);return;
        }
        float travel=std::max(0.f,frame.fingerTravel);
        for(unsigned i=0;i<count;++i){
            const auto &a=raw[i],&b=frame.points[i];
            travel=std::max(travel,length(sub(a.position,b.position))+
                length(sub(a.along,b.along))+length(sub(a.across,b.across)));
        }
        for(unsigned i=0;i<result.count;++i)
            if(result.contacts[i].motionKnown)travel=std::max(travel,dt*length(result.contacts[i].surfaceVelocity));
        const V previousStop=handTouch.offset();
        handTouch.Begin(dt,travel);
        if(cornerHold)handTouch.Hold(result.translation);
        else handTouch.Finish(planeCount,planes,result.translation);
        // A real withdrawal can catch the displayed group before an edge
        // follower has decayed. The already verified raw sweep is then the
        // exact target. Tangential motion, one rotating tip, or pressure into
        // the surface cannot claim this: every enabled point must catch up
        // along the remaining recovery direction, and no stop may remain.
        const V extra=handTouch.contact().extra;const float lag=length(extra);
        if(!result.count && length(result.translation)<.000001f && lag>0){
            // A changing measured surface normal may leave a tangential glide.
            // Recognize deliberate withdrawal by the actual prior stop planes,
            // not that incidental glide direction. Every group point must move
            // outward through every prior world stop; sliding off an edge fails
            // this test and retains the complete upstream release response.
            bool withdrew=last.count>0&&!last.feedbackLimited;
            for(unsigned k=0;k<last.count&&withdrew;++k){
                if(!last.worldParts[k]){withdrew=false;break;}
                const V normal=last.contacts[k].normal;
                const float needed=std::max(.0001f,dot(previousStop,normal));
                for(unsigned q=0;q<n;++q){const auto i=unsigned(sweeps[q].patch-frame.points);
                    if(dot(sub(frame.points[i].position,raw[i].position),normal)<needed){withdrew=false;break;}
                }
            }
            if(withdrew){handTouch.Seed({});return;}
            const V direction=mul(extra,1.f/lag);float caught=lag;
            for(unsigned q=0;q<n;++q){const auto i=unsigned(sweeps[q].patch-frame.points);
                caught=std::min(caught,dot(sub(frame.points[i].position,raw[i].position),direction));
            }
            if(caught>=lag){handTouch.Seed({});return;}
        }
        V base{};contact_handtouch::Resolve(base,planes,planeCount);
        const V response=contact_handtouch::Apply(handTouch.contact());
        const V next=cornerHold?response:add(result.translation,sub(response,base));
        // The donor's response cannot bypass whole-blade/finger CCD or reach.
        // A failed candidate leaves the current proven physical solve intact.
        const auto refuse=[&](){handTouch.Seed(result.translation);};
        for(const auto &reach:frame.arms)
            if(reach.radius>0&&length(sub(next,reach.center))>reach.radius+.0001f){refuse();return;}
        if(length(sub(next,result.translation))<.000001f){handTouch.Accept(result.translation);return;}
        for(unsigned j=0;j<n;++j){sweeps[j].to=add(sweeps[j].patch->position,next);hits[j]={};}
        if(!query(context,sweeps,n,hits)||
           std::any_of(hits,hits+n,[](const Hit &h){return h.touching;})){refuse();return;}
        result.translation=next;handTouch.Accept(next);
    }
    void reset(){*this=State();}
    Result step(const Frame &frame,Query query,void *context,bool refinePlacement=false) {
        if(!frame.valid||(!frame.hands&&!frame.weapons)||!query||!frame.points||
           !frame.sample||!frame.count||frame.count>capacity){reset();return Result();}
        for(unsigned i=0;i<frame.count;++i) {
            const auto &p=frame.points[i];
            if(!finite(p.position)||!std::isfinite(p.radius)||p.radius<=0||p.radius>.25f||
               (p.part!=Part::Hand&&p.part!=Part::Weapon)){reset();return Result();}
        }
        const bool fresh=!have||epoch!=frame.epoch||frame.sample<sample||
            frame.sample-sample>250000000ull||count!=frame.count||hands!=frame.hands||weapons!=frame.weapons;
        if(!fresh&&frame.sample==sample){
            // The paired eye always reuses its completed pose. Initial palm
            // placement alone can sweep again from the accepted position at
            // this same time; the measured displacement and impact speed are zero.
            if(!refinePlacement||count!=1||frame.points[0].part!=Part::Hand||
               length(sub(frame.points[0].position,raw[0].position))!=0)return last;
        }
        float dt=fresh?0:float(frame.sample-sample)*1e-9f;
        bool discontinuity=fresh,unmeasuredHandSpeed[2]{};
        if(!fresh)for(unsigned i=0;i<count;++i) {
            const auto &a=raw[i],&b=frame.points[i];
            // Geometry/held-item changes need a new episode, even if count matches.
            // A verified, continuously owned blade can traverse a thin wall
            // entirely in one pose. Re-seeding it at the far endpoint loses the
            // only crossing. The outer rig rejects identity changes/teleports.
            const float travel=length(sub(b.position,a.position));
            const float limit=frame.wholeBladePlanes?std::max(1.5f,continuousTravel(frame.sample-sample)):continuousTravel(frame.sample-sample);
            if(a.part!=b.part||a.supportPalm!=b.supportPalm||std::fabs(a.radius-b.radius)>1e-5f)discontinuity=true;
            else if(travel>limit){
                // The pose jobs can arrive close together even on the same, still
                // tracked arm. Re-seeding at the far endpoint would skip a wall.
                if(b.part==Part::Hand && sameArmTravel(a.position,b.position,frame.arms[b.supportPalm?1:0]))
                    unmeasuredHandSpeed[b.supportPalm?1:0]=true;
                else discontinuity=true;
            }
        }
        if(discontinuity) {
            // A sweep starting inside a native solid may report no entry. Never
            // bless the tracked pose as an accepted starting point without an
            // overlap query. On recovery, test the complete translated weapon,
            // not just its wrist, then sweep toward the immutable raw target.
            const auto clear=[&](V translation){
                Sweep checks[capacity]{};Hit overlaps[capacity]{};unsigned n=0;
                for(unsigned i=0;i<frame.count;++i){const auto &p=frame.points[i];
                    if(!accepts(p.part,Kind::World,frame.hands,frame.weapons))continue;
                    const V position=add(p.position,translation);
                    checks[n++]={position,position,p.radius,p.part,frame.sample,frame.sample,&p,&p};
                }
                if(!n||!query(context,checks,n,overlaps))return false;
                for(unsigned i=0;i<n;++i)if(overlaps[i].touching)return false;
                return true;
            };
            V seed{};
            const auto useSeed=[&](V direction){
                const float span=length(direction);
                if(!finite(direction)||span<.001f||span>1.f)return false;
                const unsigned probes=frame.searchSeed?8u:1u;
                for(unsigned i=1;i<=probes;++i){
                    const V candidate=mul(direction,float(i)/probes);
                    if(clear(candidate)){seed=candidate;return true;}
                }
                return false;
            };
            // A thin surface can already be between the elbow and the hand on
            // acquisition. Sweep from the clear proximal side even if the target
            // is no longer overlapping the surface at its far side.
            const bool rawClear=clear(seed);
            if(rawClear && frame.hasSeed && !frame.hasOtherSeed && frame.points[0].part==Part::Hand &&
               frame.count==1 && length(frame.seedTranslation)<=.75f && clear(frame.seedTranslation))seed=frame.seedTranslation;
            if(!rawClear && !(frame.hasSeed && useSeed(frame.seedTranslation)) &&
               !(frame.hasOtherSeed && useSeed(frame.otherSeed))){
                // A free hand can start directly on the held blade when the support grip opens.
                // Resolve only measured surface overlaps. Never assume an arbitrary seed is safe.
                bool recovered=false;
                if(frame.recoverOverlap)for(unsigned pass=0;pass<6;++pass){
                    Sweep probes[capacity]{};Hit overlaps[capacity]{};Plane planes[capacity]{};
                    unsigned active=0,used=0;bool trustworthy=true;
                    for(unsigned i=0;i<frame.count;++i){
                        const auto &p=frame.points[i];if(!accepts(p.part,Kind::World,frame.hands,frame.weapons))continue;
                        const auto at=add(p.position,seed);probes[active++]={at,at,p.radius,p.part,frame.sample,frame.sample,&p,&p};
                    }
                    if(!active||!query(context,probes,active,overlaps))break;
                    for(unsigned i=0;i<active;++i){
                        const auto &hit=overlaps[i];if(!hit.touching)continue;
                        if(!hit.surface||!unit(hit.normal)||!finite(hit.point)){trustworthy=false;break;}
                        const auto &s=probes[i];const auto n=mul(hit.normal,1.f/length(hit.normal));
                        planes[used++]={n,dot(n,sub(hit.point,s.from))+s.radius+hit.supportAdjust+.001f};
                    }
                    if(!trustworthy)break;
                    if(!used){recovered=true;break;}
                    V step{};if(!project(step,planes,used)||length(step)<.00001f)break;
                    seed=add(seed,step);if(length(seed)>.75f)break;
                }
                if(!recovered){reset();return Result();}
            }
            reset();have=true;epoch=frame.epoch;count=frame.count;dt=0;
            hands=frame.hands;weapons=frame.weapons;
            for(unsigned i=0;i<count;++i){raw[i]=frame.points[i];shownShape[i]=raw[i];accepted[i]=add(raw[i].position,seed);shownShape[i].position=accepted[i];}
        }
        Sweep sweeps[capacity]{};Hit hits[capacity]{};unsigned map[capacity]{},n=0;
        for(unsigned i=0;i<count;++i) {
            const auto &p=frame.points[i];
            if(!accepts(p.part,Kind::World,frame.hands,frame.weapons))continue;
            map[n]=i;sweeps[n++]={accepted[i],p.position,p.radius,p.part,dt>0?sample:frame.sample,frame.sample,&shownShape[i],&p};
        }
        if(!n){reset();return Result();}
        Result result{};Plane planes[64]{};unsigned np=0;bool settled=false,ownBladeContact=false,cornerHold=false;
        contact_feedback::Contact drag[16]{};
        // Resolve, then query the corrected path again. A closest-hit query can
        // hide a second wall behind the first; a single pass alternates at corners.
        for(unsigned iteration=0;iteration<8;++iteration){
          for(unsigned q=0;q<n;++q){sweeps[q].to=add(frame.points[map[q]].position,result.translation);hits[q]={};}
          if(!query(context,sweeps,n,hits)){reset();return Result();}
          if(frame.palmScenery && n==1 && !result.worldHand && hits[0].touching && hits[0].kind==Kind::Player){
              Hit world{};
              if(!frame.palmScenery(context,sweeps,1,&world)){reset();return Result();}
              if(world.touching&&world.kind==Kind::World)hits[0]=world;
          }
          for(unsigned q=0;q<n;++q) {
            const auto &h=hits[q];const auto i=map[q];const auto &p=frame.points[i];
            if(!h.touching)continue;
            if(!h.surface||!std::isfinite(h.fraction)||h.fraction<0||h.fraction>1||
               !finite(h.point)||!unit(h.normal)||!finite(h.surfaceVelocity)||!finite(h.contactOffsetDelta)||
               !accepts(p.part,h.kind,frame.hands,frame.weapons)){reset();return Result();}
            if(h.kind!=Kind::Player)result.externalContact=true;
            if(h.kind!=Kind::World)result.nonWorldContact=true;
            if(h.kind==Kind::Player&&p.part==Part::Weapon)ownBladeContact=true;
            if(h.kind==Kind::World){
                if(p.part==Part::Weapon)result.worldWeapon=true;else result.worldHand=true;
            }
            const V normal=mul(h.normal,1/std::sqrt(dot(h.normal,h.normal)));
            Plane plane{normal,dot(normal,sub(h.point,p.position))+p.radius+h.supportAdjust+.001f};
            if(!discontinuity)frame.palm.constrain(h,p,sweeps[q].to,plane);
            unsigned planeIndex=0;
            for(;planeIndex<np;++planeIndex)if(length(sub(planes[planeIndex].normal,plane.normal))<.000001f)break;
            if(planeIndex<np)planes[planeIndex].minimum=std::max(planes[planeIndex].minimum,plane.minimum);
            else {if(np==64){reset();return Result();}planes[np++]=plane;}
            // Recovery/enable is a placement, not a physical impact. Even a
            // moving obstacle must not turn it into a haptic hit.
            const V displacement=add(sub(p.position,raw[i].position),h.contactOffsetDelta);
            const V velocity=dt>0?mul(displacement,1.f/dt):h.surfaceVelocity;
            const bool speedOK=p.part!=Part::Hand||!unmeasuredHandSpeed[p.supportPalm?1:0];
            contact_feedback::Contact c{h.surface,velocity,h.surfaceVelocity,normal,h.motionKnown&&speedOK,h.awaitingSecondSample&&speedOK};
            c.handImpact=c.handDrag=p.part==Part::Hand;
            c.supportPalmImpact=c.supportPalmDrag=p.supportPalm;
            c.sound=h.sound;c.position=h.point;
            // Visual evidence stays separate from the hand/hilt haptic winner.
            if(p.part==Part::Weapon&&!p.gripHardware&&h.kind==Kind::World){
                world_spark_event::Contact evidence{h.surface,{h.point.x,h.point.y,h.point.z},
                    {normal.x,normal.y,normal.z},contact_feedback::approachSpeed(c),c.motionKnown,-dot(velocity,normal)};
                unsigned k=0;for(;k<result.bladeWorldCount;++k)if(result.bladeWorld[k].surface==h.surface)break;
                if(k==result.bladeWorldCount&&k<16)result.bladeWorld[result.bladeWorldCount++]=evidence;
                else if(k<16&&evidence.speed>result.bladeWorld[k].speed)result.bladeWorld[k]=evidence;
            }
            // Multiple blade samples on one wall are one episode. Keep its
            // fastest incoming point for feedback, while solving every plane.
            unsigned j=0;for(;j<result.count;++j)if(result.contacts[j].surface==h.surface)break;
            if(j==result.count){
                if(j==contact_feedback::BatchGate::capacity){
                    // Every physical plane above still constrains the pose. Only
                    // the simultaneous sound and motor reports have a lower limit.
                    result.feedbackLimited=true;
                    const auto priority=[](const contact_feedback::Contact &hit,const contact_feedback::Contact &slide){
                        const float speed=contact_feedback::approachSpeed(hit);
                        const float bump=contact_feedback::impact(speed,hit.impactScale()).amplitude;
                        const float scrape=contact_feedback::scrapeLevel(contact_feedback::slidingSpeed(slide))*slide.dragScale();
                        return std::make_pair(std::max(bump,scrape),speed);
                    };
                    unsigned weakest=0;
                    auto lowest=priority(result.contacts[weakest],drag[weakest]);
                    for(unsigned k=1;k<j;++k){
                        const auto level=priority(result.contacts[k],drag[k]);
                        if(level<lowest){weakest=k;lowest=level;}
                    }
                    if(priority(c,c)<=lowest)continue;
                    j=weakest;result.worldParts[j]=0;
                }else ++result.count;
                drag[j]=result.contacts[j]=c;
            }
            else {
                auto &best=result.contacts[j];
                const float slide=std::max(contact_feedback::slidingSpeed(best),contact_feedback::slidingSpeed(c));
                const auto impactLevel=[](const auto &hit){
                    return contact_feedback::impact(contact_feedback::approachSpeed(hit),hit.impactScale()).amplitude;
                };
                const float nextLevel=impactLevel(c),priorLevel=impactLevel(best);
                if(nextLevel>priorLevel || (nextLevel==priorLevel && nextLevel>0 &&
                   contact_feedback::approachSpeed(c)>contact_feedback::approachSpeed(best)) ||
                   (!best.motionKnown && c.motionKnown))best=c;
                if(contact_feedback::scrapeLevel(contact_feedback::slidingSpeed(c))*c.dragScale()>
                   contact_feedback::scrapeLevel(contact_feedback::slidingSpeed(drag[j]))*drag[j].dragScale())drag[j]=c;
                best.maxSlide=slide;
            }
            if(h.kind==Kind::World)result.worldParts[j]|=p.part==Part::Hand?1u:2u;
          }
          const V before=result.translation;
          if(!project(result.translation,planes,np))break;
          // Keep the existing pose/refusal behavior if the rigid group truly
          // cannot fit. The subsequent volume sweep and final IK still verify it.
          if(!fitReach(result.translation,planes,np,frame.arms)&&ownBladeContact&&frame.wholeBladePlanes){
              Plane bodyPlanes[64]{};
              const unsigned bodyCount=frame.wholeBladePlanes(frame.bladeContext,bodyPlanes,64);
              V trial=last.valid?last.translation:V{};
              if(bodyCount&&project(trial,bodyPlanes,bodyCount)&&fitReach(trial,bodyPlanes,bodyCount,frame.arms)&&length(trial)<=.75f){
                  for(unsigned q=0;q<n;++q)sweeps[q].to=add(frame.points[map[q]].position,trial);
                  if(query(context,sweeps,n,hits)){
                      bool clear=true;for(unsigned q=0;q<n;++q)if(hits[q].touching){clear=false;break;}
                      if(clear){result.translation=trial;settled=true;}
                  }
              }
              if(settled)break;
          }
          if(length(result.translation)>1.f){reset();return Result();}
          if(length(sub(before,result.translation))<=.00001f){settled=true;break;}
        }
        if(frame.reachablePalm && n==1 && frame.points[0].part==Part::Hand && result.count &&
           frame.arms[0].radius>0 && length(sub(result.translation,frame.arms[0].center))>frame.arms[0].radius+.0001f &&
           frame.reachablePalm(context,sweeps[0],frame.arms[0],discontinuity,result))settled=true;
        if(!settled && !discontinuity && n==1 && frame.points[map[0]].part==Part::Hand &&
           frame.plantedPalmRoute && last.constrained && result.worldHand && result.count>1){
            // A wall and the opposite arm can trap the linear solver. Try locations
            // along their intersection from the last drawn skin. Both the full
            // fingertip shape and the path to it must fit before accepting a pose.
            const auto &p=frame.points[map[0]];const auto &reach=frame.arms[0];V normal{};
            for(unsigned i=0;i<result.count;++i)if(result.worldParts[i]&1){normal=result.contacts[i].normal;break;}
            V along{};float longestTangent=0;
            for(unsigned i=0;i<result.count;++i)if(!result.worldParts[i]){
                const V n=result.contacts[i].normal,v=sub(n,mul(normal,dot(n,normal)));
                if(length(v)>longestTangent){along=v;longestTangent=length(v);}
            }
            if(unit(normal)&&longestTangent>.01f){
                along=mul(along,1.f/longestTangent);const V across{normal.y*along.z-normal.z*along.y,normal.z*along.x-normal.x*along.z,normal.x*along.y-normal.y*along.x};
                const auto accept=[&](V next,bool displaced=false){
                    const V offset=sub(next,p.position);
                    if(length(offset)>.75f||(reach.radius>0&&length(sub(offset,reach.center))>reach.radius+.00001f))return false;
                    Sweep end=sweeps[0];end.from=end.to=next;end.fromTime=end.toTime;end.oldPatch=end.patch;
                    Hit hit{};if(!query(context,&end,1,&hit)||hit.touching)return false;
                    Sweep path=sweeps[0];path.to=next;
                    auto trace=displaced?frame.displacedBodyRoute:frame.plantedPalmRoute;
                    if(!(trace?trace:query)(context,&path,1,&hit)||hit.touching)return false;
                    result.translation=offset;return true;
                };
                for(V seed:{sweeps[0].from,add(p.position,result.translation)})for(float radius:{0.f,.003f,.007f,.014f,.025f,.045f,.085f,.14f,.21f}){
                    if(settled)break;
                    for(V direction:{along,mul(along,-1),across,mul(across,-1),add(along,across),sub(along,across),add(normal,along)}){
                        if(accept(add(seed,mul(direction,radius)))){settled=true;cornerHold=true;break;}
                        if(radius==0.f)break; // same exact palm candidate in every direction
                    }
                }
                if(!settled&&frame.displacedBodyRoute){
                    V shoulderDiff=add(p.position,reach.center);shoulderDiff=sub(shoulderDiff,sweeps[0].from);
                    V proximal=sub(shoulderDiff,mul(normal,dot(normal,shoulderDiff)));
                    if(length(proximal)>.00001f)proximal=mul(proximal,1.f/length(proximal));else proximal=along;
                    for(float radius:{.004f,.009f,.018f,.032f,.05f,.08f,.12f,.18f,.24f,.32f}){
                        if(settled)break;
                        for(V direction:{proximal,normal,along,mul(along,-1),across,mul(across,-1),
                                mul(add(along,across),.7071f),mul(sub(along,across),.7071f),mul(sub(across,along),.7071f),
                                mul(add(along,across),-.7071f),mul(add(normal,proximal),.7071f)}){
                            if(accept(add(sweeps[0].from,mul(direction,radius)),true)){settled=true;cornerHold=true;break;}
                        }
                    }
                }
            }
        }
        if(!discontinuity && !refinePlacement && continueGrip(frame,result,query,context,sweeps,hits,n,dt,settled)){
            settled=true;cornerHold=true;
        }
        if(!settled){
            // Two contacts can trap a palm where the projected sliding direction
            // has no solution within the iteration budget. Keep its last shown
            // position only if that sphere is still clear and reachable now.
            if(discontinuity || count!=1 || frame.points[0].part!=Part::Hand ||
               !last.constrained || !result.count){
                reset();return Result();
            }
            const V offset=sub(accepted[0],frame.points[0].position);
            const auto &reach=frame.arms[0];
            Sweep stay=sweeps[0];stay.to=stay.from;
            Hit hit{};
            const bool unreachable=reach.radius>0 && length(sub(offset,reach.center))>reach.radius+.0001f;
            if(length(offset)>1.f || unreachable || !query(context,&stay,1,&hit) || hit.touching){reset();return Result();}
            result.translation=offset;cornerHold=true;
        }
        stabilizeStaticContact(frame,result,query,context,sweeps,hits,n,refinePlacement);
        if(!discontinuity&&!refinePlacement)recoverDisplayed(frame,result,query,context,sweeps,hits,n,dt,planes,np,cornerHold);
        else {
            bool worldOnly=result.count&&(result.worldHand||result.worldWeapon)&&!(result.feedbackLimited&&result.nonWorldContact);
            for(unsigned i=0;i<result.count;++i)worldOnly=worldOnly&&result.worldParts[i]!=0;
            handTouch.Seed(worldOnly?result.translation:V{});
        }
        result.valid=true;result.constrained=length(result.translation)>.00001f;
        // Impact is the incoming speed. Scrape is how far that material
        // point actually travelled after the rigid contact correction.
        const V correction=dt>0?mul(sub(result.translation,last.translation),1.f/dt):V{};
        for(unsigned j=0;j<result.count;++j){
            // A tangent correction produced by IK or a changing contact normal
            // cannot add scrape energy when the controller presses straight in.
            const float requested=contact_feedback::slidingSpeed(drag[j]);
            drag[j].velocity=add(drag[j].velocity,correction);
            result.contacts[j].shownSlide=dt>0?std::min(requested,contact_feedback::slidingSpeed(drag[j])):0;
            result.contacts[j].handDrag=drag[j].handDrag;
            result.contacts[j].supportPalmDrag=drag[j].supportPalmDrag;
        }
        sample=frame.sample;
        for(unsigned i=0;i<count;++i){raw[i]=frame.points[i];shownShape[i]=raw[i];accepted[i]=add(raw[i].position,result.translation);shownShape[i].position=accepted[i];}
        last=result;return result;
    }
};
}
