#pragma once
#include "game_layout.h"
#include "headwear_pose.h"
#include "headwear_motion.h"

// Pose ownership for the optional hat renderer. The caller serializes access.
// Native shadow-head history follows native animation identity. The rigid hat
// instead follows rendered headset samples, separately for each physical eye.
namespace headwear_runtime {
struct Pose {
    uintptr_t owner=0,buffer=0;uint64_t epoch=0;uint32_t frame=0,renderFrame=0,renderEpoch=0;
    unsigned count=0;bool ready=false;headwear_pose::Saved head;
    float final[headwear_pose::capacity*16]{};
};
struct Palette {
    uintptr_t owner=0,native=0,source=0;uint64_t epoch=0;
    uint32_t frame=0,renderEpoch=0;int eye=-1;unsigned count=0;float offset=0,units=0;
    bool ready=false,shadowHead=false,consumed=false;float world[16]{},origin[3]{},head[16]{},eyeOffset[3]{},rows[headwear_pose::capacity*12]{};
    bool matches(uintptr_t who,uint64_t generation,uint32_t render,uintptr_t palette,
                 uintptr_t cpu,unsigned n,float y,float scale,bool shadow=false)const {
        return ready&&owner==who&&epoch==generation&&renderEpoch==render&&native==palette&&
            source==cpu&&count==n&&offset==y&&units==scale&&shadowHead==shadow;
    }
};
inline bool fresh(uint32_t now,uint32_t then){return uint32_t(now-then)<=2;}
// Same-frame stereo increments the mod's render counter for the second eye,
// without advancing animation or its palette history. Both renders own one
// sample. In AER there is a simulation step per eye, so retain its counter.
inline uint32_t sampleFrame(uint32_t renderFrame,int nativePairPhase){
    return renderFrame-(nativePairPhase==1?1u:0u);
}
struct HeadView {
    uintptr_t owner=0;uint64_t rig=0;uint32_t frame=0,renderFrame=0,renderEpoch=0;int eye=-1;
    bool ready=false;float head[16]{},origin[3]{},eyeOffset[3]{};
    bool matches(uintptr_t who,uint64_t generation,uint32_t render,uint32_t sample)const {
        return ready&&owner==who&&rig==generation&&renderEpoch==render&&frame==sample;
    }
};
// AAD450 sets its history bit only for a moving draw with renderer+21 bit40
// and a nonempty native previous CPU palette (AAD4D4..AAD4FC). Unknown inputs
// conservatively retain the paired-history requirement. This is native data
// use, not a color/shadow pass classification.
inline bool historyRequired(bool moving,bool rendererKnown,unsigned rendererFlags,
                            bool previousKnown,uintptr_t previousSource){
    if(!moving||(rendererKnown&&!(rendererFlags&0x40))||(previousKnown&&!previousSource))return false;
    return true;
}
// AAD551 selects the previous palette unconditionally for pass 0x14. Other
// passes call 9D7AE0: binding+38 bit10 returns false immediately, selecting
// the CURRENT palette at AAD569. Its motion constants still exist, but an
// unused previous private palette must not veto current geometry.
// Unknown pass/flags retain the conservative previous-history requirement.
inline bool previousPaletteRequired(bool history,bool passKnown,unsigned pass,unsigned bindingFlags){
    return history&&(!passKnown||pass==0x14||!(bindingFlags&0x10));
}
inline bool compatible(const Palette &current,const Palette &previous){
    return current.ready&&previous.ready&&current.owner==previous.owner&&current.epoch==previous.epoch&&
        current.renderEpoch==previous.renderEpoch&&current.count==previous.count&&
        current.eye==previous.eye&&current.offset==previous.offset&&current.units==previous.units&&current.shadowHead==previous.shadowHead&&fresh(current.frame,previous.frame);
}
// A rigid hat has no native animation-buffer history: its animation is the
// rendered headset. Reuse the last sample of THIS physical eye, including in
// AER/AFW, rather than the last native pose (which can be the other eye).
inline bool hatPrevious(const Palette &p,uintptr_t owner,uint64_t rig,uint32_t epoch,
                        uint32_t frame,int eye,unsigned count,float offset,float units){
    const auto age=uint32_t(frame-p.frame);
    return p.ready&&p.consumed&&!p.shadowHead&&p.owner==owner&&p.epoch==rig&&p.renderEpoch==epoch&&
        p.eye==eye&&p.count==count&&p.offset==offset&&p.units==units&&age>0&&age<=2;
}
// The selected hide joint is off-centre on the adult face. The surviving
// anatomical neck supplies the model's centreline. An average of arbitrary
// hidden facial joints, or the body's camera side offset, is not a hat mount.
struct BindMount {
    uintptr_t owner=0,inverse=0;uint64_t rig=0,selection=0;
    unsigned head=0,neck=0,count=0;float lateral=0;bool ready=false;
    bool left(const headwear_pose::Saved &saved,const float *bind,const float *world,float units,float &out){
        if(!saved.have||saved.head>=saved.joints||!bind||!headwear_pose::finitePose(world)||!(units>0))return false;
        if(!ready||owner!=saved.owner||rig!=saved.epoch||selection!=saved.selection||
           inverse!=(uintptr_t)bind||head!=saved.head||neck!=saved.neck||count!=saved.joints){
            ready=false;fing::Aff pivot,centre;
            if(saved.neck>=saved.joints||!fing::inv(fing::fromRows34(bind+saved.head*12),pivot)||
               !fing::inv(fing::fromRows34(bind+saved.neck*12),centre))return false;
            lateral=centre.t[1]-pivot.t[1];
            owner=saved.owner;rig=saved.epoch;selection=saved.selection;inverse=(uintptr_t)bind;
            head=saved.head;neck=saved.neck;count=saved.joints;ready=std::isfinite(lateral);
        }
        const float scale=std::sqrt(world[4]*world[4]+world[5]*world[5]+world[6]*world[6]);
        const float limit=.08f*units;
        out=std::fmax(-limit,std::fmin(limit,lateral*scale));
        return ready&&std::isfinite(scale)&&scale>0&&std::isfinite(out);
    }
};
// Only these two reads inside the verified per-part binder may substitute a
// palette. Other descriptor requests (including nested draws) pass through.
struct Scope {
    uintptr_t current=0,previous=0;int currentDescriptor=-1,previousDescriptor=-1;
    bool headsetHistory=false;
    mutable bool currentRead=false;mutable unsigned previousRead=0;
    static constexpr bool paletteCaller(uintptr_t returnRva) {
        return returnRva==GV_RVA(0xaad536) || returnRva==GV_RVA(0xaad57c);
    }
    int select(uintptr_t handle,uintptr_t returnRva)const {
        if(returnRva==GV_RVA(0xaad536)&&handle==current){currentRead=currentDescriptor>=0;return currentDescriptor;}
        if(returnRva==GV_RVA(0xaad57c)){
            // Native 9D7AE0 only sees native animation. A stationary native
            // skeleton can still have a moving headset attachment. Replace
            // its current-palette fallback with the hat's own previous eye
            // geometry; keep the native path for every other draw.
            if(headsetHistory&&(handle==current||handle==previous)){
                previousRead=previousDescriptor>=0?2:(currentDescriptor>=0?1:0);
                return previousDescriptor>=0?previousDescriptor:currentDescriptor;
            }
            if(handle==current){previousRead=currentDescriptor>=0?1:0;return currentDescriptor;} // native history fallback
            if(handle==previous){previousRead=previousDescriptor>=0?2:0;return previousDescriptor;}
        }
        return -1;
    }
};
}
