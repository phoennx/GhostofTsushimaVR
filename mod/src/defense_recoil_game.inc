// Included inside fp, after the contact helpers. The controller and the
// combat sweep are sampled before this last visual operation.
namespace defense_view {
using contact_constraints::V;
struct JointEdit { unsigned joint;float raw[16],shown[16]; };
struct Saved {
    avatar_rig::Owner owner{};const float *buffer=nullptr;u32 epoch=0;
    u64 simulation=0,shownAt=0,impact=0;
    float wristCm=0,turnDeg=0;int root=-1;
    float model[16]{};
    bool support=false;
    std::vector<JointEdit> edits;
};
static Saved saved[2];
static const Saved *trialPalette=nullptr;
// The separate katana gadget can be evaluated before the late IK edit.
// Send only a measurement of a completed socket to the game thread. Never
// retain or write an animation buffer, entity pointer or cached transform there.
struct Attachment {
    avatar_rig::Owner owner{};
    u64 simulation=0,impact=0,shownAt=0;
    u32 epoch=0;
    int root=-1;
    float wristCm=0,turnDeg=0;
    fing::Aff raw{},shown{};
};
static std::mutex mailbox;
static Attachment latest{};
static std::atomic<u64> refreshUntil{0};
static void publishAttachment(u8 *nd,const float *pose,int count,u32 epoch){
    const auto *s=trialPalette;
    if(!s||s->root<0||count!=655||!nd||!pose||s->epoch!=epoch||
       s->simulation!=g_simTicks.load(std::memory_order_relaxed)||!s->owner.matches(rigOwner(nd,count)))return;
    for(const auto &j:s->edits)if(int(j.joint)==s->root){
        if(memcmp(pose+size_t(j.joint)*16,j.shown,64))return;
        const auto model=fing::fromPose((const float*)(nd+0x150));
        Attachment info{s->owner,s->simulation,s->impact,s->shownAt,epoch,s->root,s->wristCm,s->turnDeg,
                        fing::mul(model,fing::fromPose(j.raw)),fing::mul(model,fing::fromPose(j.shown))};
        std::lock_guard<std::mutex> lock(mailbox);
        latest=info;
        // Refresh against the LIVE socket through the return to neutral.
        refreshUntil.store(s->shownAt+120,std::memory_order_release);
        return;
    }
}
static bool readAttachment(Attachment &out,u64 now,u32 epoch){
    if(now>=refreshUntil.load(std::memory_order_acquire))return false;
    std::lock_guard<std::mutex> lock(mailbox);
    if(latest.epoch!=epoch||latest.shownAt>now||now-latest.shownAt>=120)return false;
    out=latest;return true;
}
static unsigned nextSlot=0;
static avatar_rig::Owner sourceOwner{};
static const float *sourcePose=nullptr;
static u32 sourceFrame=0;
static u64 discardThrough=0;
static bool begin(avatar_rig::Owner now,u32 frame,const float *pose,u64 at){
    sourceOwner=now;sourceFrame=frame;sourcePose=pose;
    return g_defenseRecoil.active(at);
}
// A copied animation carries the prior drawn kick. Restore only joints whose
// exact published matrix survived the copy, before body registration or CCD.
static bool restore(u8 *nd,float *pose,int count,u32 epoch){
    const auto who=rigOwner(nd,count);
    for(unsigned attempt=0;attempt<2;++attempt){
        for(const auto &slot:saved){
            if((attempt==0)!=(slot.buffer==pose)||!slot.owner.matches(who)||slot.epoch!=epoch||slot.edits.empty())continue;
            bool matches=true;
            for(const auto &j:slot.edits)if(memcmp(pose+size_t(j.joint)*16,j.shown,64)){matches=false;break;}
            if(!matches)continue;
            for(const auto &j:slot.edits)memcpy(pose+size_t(j.joint)*16,j.raw,64);
            return true;
        }
    }
    return false;
}
// The frozen eye can get a newly evaluated palette. It cannot reuse the
// first eye's collision scene with a different source pointer. Replay only
// the identical, already-cleared joint edits for the same body and tick.
static bool replayFrozen(u8 *nd,float *pose,int count,u32 epoch,bool transition,u64 at){
    const auto *s=trialPalette;
    if(!s||!nd||!pose||transition||g_playFlat||s->epoch!=epoch||s->edits.empty()||
       s->simulation!=g_simTicks.load(std::memory_order_relaxed)||!contacts::frozenView()||
       at<s->shownAt||at-s->shownAt>100||!s->owner.matches(rigOwner(nd,count))||
       memcmp(s->model,nd+0x150,64)||activityBody()||vrin::bowHeld.load()||
       vrin::thrHeld[0].load()||vrin::thrHeld[1].load())return false;
    SwordPub held{};
    if(contacts::PosePublication::snapshot(held)<0||held.looseBlade||held.state!=sword::S_DRAWN||!held.owner.matches(s->owner)||
       s->support!=(held.twoHand||held.twoW>.001f))return false;
    bool changed=false;
    for(const auto &j:s->edits){
        const auto *m=pose+size_t(j.joint)*16;
        if(!memcmp(m,j.shown,64))continue;
        if(!contact_stereo::Pair::matchesJoint(m,j.raw)&&
           !contact_stereo::Pair::matchesJoint(m,j.shown))return false;
        changed=true;
    }
    if(!changed)return false;
    for(const auto &j:s->edits)memcpy(pose+size_t(j.joint)*16,j.shown,64);
    g_defenseRecoil.stats.partners.fetch_add(1,std::memory_order_relaxed);
    return true;
}
static bool clearPath(u8 *nd,const float *pose,const float *candidate,int count,u32 worldEpoch,
                      const float *node,float scale,u64 time){
    const auto &d=contacts::drawn;
    if(!contact_control::enabled.load(std::memory_order_relaxed))return true;
    if(!contact_control::hands.load(std::memory_order_relaxed)&&!contact_control::weapons.load(std::memory_order_relaxed))return true;
    if(!d.scene||!d.world.scene||d.source!=sourcePose||worldEpoch!=contacts::renderEpoch||
       !d.accepted.valid[1]||time<d.shown.time||time-d.tracked.time>100000000ull)return false;
    auto before=d.shown,after=d.shown;
    after.time=std::max<uint64_t>(time,before.time+1);
    if(!contacts::measureDrawn(before,sourcePose,pose,count,node,scale,d.fixed)||
       !contacts::measureDrawn(after,sourcePose,candidate,count,node,scale,d.fixed))return false;
    contact_scene::SweptBounds tested;
    if(!contact_runtime::clearGripPath(before,after,*d.scene,&tested,false,false,0,true))return false;
    if(after.weapons&&legsReady.load()){
        contact_runtime::Output stay{};
        for(unsigned h=0;h<2;++h)stay.valid[h]=after.hand[h].valid;
        const auto who=rigOwner(nd,count);
        contact_avatar::Rig rig{(uintptr_t)nd,before.epoch,after.time,candidate,node,parents,count,armsD,legsD,
            scale,contacts::origin,contact_constraints::Kind::Player,contacts::headOwner.matches(who)?&contacts::headVolume:nullptr,true,
            (after.hand[0].valid?1u:0u)|(after.hand[1].valid?2u:0u)};
        if(!contact_avatar::clearFinal(rig,after,stay))return false;
    }
    auto area=d.area;area.time=after.time;
    return contact_control::service.validAtCommit(d.world,area,tested);
}
static bool applyAt(u8 *nd,float *pose,int count,u32 poseEpoch,bool transition,u64 at,u64 time){
    if(contacts::frozenView()&&trialPalette&&trialPalette->simulation==g_simTicks.load(std::memory_order_relaxed))
        return replayFrozen(nd,pose,count,poseEpoch,transition,at);
    if(!g_defenseRecoil.active(at)&&!g_defenseRecoil.checkActive(at))return false;
    const auto who=rigOwner(nd,count);
    SwordPub sword{};
    if(!nd||!pose||!sourceOwner.matches(who))return false;
    if(g_playFlat||transition||activityBody()||vrin::bowHeld.load()||
       vrin::thrHeld[0].load()||vrin::thrHeld[1].load()){
        discardThrough=at;return false;
    }
    // Native defensive blends can cover the spring peak. The VR solver owns
    // this output exactly when it has supplied the hand and the drawn sword.
    // A missing sample skips this palette without consuming a native hit.
    if(!armSolvedJob[1]||contacts::PosePublication::snapshot(sword)<0||!sword.owner.matches(who))return false;
    if(sword.looseBlade||sword.state!=sword::S_DRAWN){discardThrough=at;return false;}
    static defense_recoil::Events events{};
    g_defenseRecoil.read(events);
    defense_recoil::Presentation reaction;
    const V turn=defense_recoil::angleAt(events,who,at,discardThrough,&reaction);
    const float angle=contact_constraints::length(turn);
    if(angle<.0003f)return false;
    // Never invent a response on the second eye alone.
    if(reaction.trial&&contacts::frozenView())return false;
    const auto unavailable=[&](){
        if(reaction.trial)g_defenseRecoil.stats.unavailable.fetch_add(1,std::memory_order_relaxed);
        return false;
    };
    const bool support=sword.twoHand||sword.twoW>.001f;
    if(support&&!armSolvedJob[0])return unavailable();
    contact_pose::Held held[2]{};uint64_t ids[2]{};
    if(!contactItems.held(who,sourceFrame,sourcePose,armsD,held,ids)||!ids[1]||
       !(contactItems.has(1,contact_items::Sword)||contactItems.has(1,contact_items::TrainingSword)))return unavailable();
    const V worldAxis=contact_constraints::mul(turn,1.f/angle);
    static contact_pose::Workspace fit;
    static std::vector<float> trial;
    const float *node=(const float*)(nd+0x150);
    const float scale=g_cfg.unitsPerM;
    contact_pose::Basis basis;if(!basis.set(node,scale))return unavailable();
    // pivotGrasp rotates world vectors before returning them to model space.
    // Pre-transforming the axis here can turn a deflection into axial roll
    // on a rotated character. Preserve the original path outside the trial.
    V axisIn=worldAxis;
    if(!reaction.trial&&!contact_geometry::normal(basis.modelVector(worldAxis),axisIn))return unavailable();
    const float axis[3]={axisIn.x,axisIn.y,axisIn.z};
    if(contact_control::enabled.load(std::memory_order_relaxed)&&
       (contact_control::weapons.load(std::memory_order_relaxed)||contact_control::hands.load(std::memory_order_relaxed))){
        const auto &d=contacts::drawn;
        if(!d.scene||!d.world.scene||d.source!=sourcePose||poseEpoch!=contacts::renderEpoch||
           !d.accepted.valid[1]||time<d.shown.time||time-d.tracked.time>100000000ull)return unavailable();
    }
    // A rotation at a stationary wrist is nearly invisible looking down the
    // blade. Carry the wrist, fingers, equipment and any support grip on the
    // same spring. Never feed this offset back to tracking or hit detection.
    const float requested=contact_constraints::length(reaction.shift);
    const V shove=requested>1e-6f?contact_constraints::mul(reaction.shift,1.f/requested):worldAxis;
    const auto wrist=fbik::P(pose,armsD[1].hand);
    const auto offset=[&](){
        const auto b=fbik::P(trial.data(),armsD[1].hand);
        return basis.worldVector({b[0]-wrist[0],b[1]-wrist[1],b[2]-wrist[2]});
    };
    bool translate=requested>1e-6f;
    const auto poseAt=[&](float fraction){
        const auto rotation=fbik::axisAngle(axis,angle*fraction);
        const float travel=translate?requested*fraction:0.f;
        if(!fit.pivotGrasp(trial,pose,count,parents,armsD,held,1,support,node,scale,g_armBodyA,rotation,
                           translate?shove:worldAxis,travel))return false;
        const V got=offset();
        if(contact_constraints::length(contact_constraints::sub(got,contact_constraints::mul(shove,travel)))>.012f||
           contact_constraints::length(got)>.065f)return false;
        return clearPath(nd,pose,trial.data(),count,poseEpoch,node,scale,time);
    };
    float fraction=cyberpunk_visual_contact::clearFraction(poseAt);
    if(translate&&fraction<.25f){
        // Reaching a wall or full extension can stop the hand while leaving
        // room for rotation. Keep whichever safe response has more travel.
        translate=false;
        const float pivot=cyberpunk_visual_contact::clearFraction(poseAt);
        if(pivot>fraction)fraction=pivot;
        else translate=true;
    }
    if(fraction*angle<.0003f|| (fraction<1.f && !poseAt(fraction)))return unavailable();
    Saved *slot=nullptr;
    for(auto &s:saved)if(s.buffer==pose){slot=&s;break;}
    if(!slot)slot=&saved[nextSlot++%2];
    trialPalette=nullptr;
    slot->impact=reaction.at;slot->root=-1;slot->turnDeg=angle*fraction*57.29578f;
    slot->wristCm=100.f*contact_constraints::length(offset());
    slot->buffer=pose;slot->owner=who;slot->epoch=poseEpoch;slot->edits.clear();
    for(int i=0;i<count;++i){
        auto *raw=pose+size_t(i)*16;const auto *shown=trial.data()+size_t(i)*16;
        if(!memcmp(raw,shown,64))continue;
        if(count==655&&(i==katana_gadget::handJoint||i==katana_gadget::hipJoint)&&
           (slot->root<0||i==sword.gameBlade)&&contactItems.ownsJoint(1,i))slot->root=i;
        slot->edits.emplace_back();auto &change=slot->edits.back();change.joint=unsigned(i);
        memcpy(change.raw,raw,64);memcpy(change.shown,shown,64);memcpy(raw,shown,64);
    }
    if(slot->edits.empty())return unavailable();
    if(reaction.trial){
        slot->simulation=g_simTicks.load(std::memory_order_relaxed);slot->shownAt=at;slot->support=support;
        memcpy(slot->model,node,64);
        trialPalette=slot;
        g_defenseRecoil.stats.drew(reaction,angle,fraction);
    }
    if(reaction.kind!=3)g_defenseRecoil.noteShown(events,who,at,discardThrough);
    return true;
}
static bool apply(u8 *nd,float *pose,int count,u32 poseEpoch,bool transition,u64 at){
    return applyAt(nd,pose,count,poseEpoch,transition,at,contact_control::nowNs());
}
}
