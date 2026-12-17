// Included inside fp, after the existing pose helpers. Session-only hand
// contacts can carry swords positively published by this job's pose helpers.
// The owner excludes bows and throwables, including hand-driven corrections.
namespace contacts {
[[gnu::used]] static const char upstreamNotice[]=R"license(TsushimaVR HandTouch - MIT License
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
)license";
#include "contact_world_sparks.inc"
#include "scenery_contact.inc"
// All collision reads for a skin job must describe the same rail and grip
// ownership that was used to place that job's wrists. A later tick may
// publish a release in the middle of an otherwise identical pose.
struct PosePublication {
    const SwordPub &value;
    const int index;
    inline static thread_local const PosePublication *current=nullptr;
    const PosePublication *previous=current;
    PosePublication(const SwordPub& v,int k,bool enabled=true):value(v),index(k){current=enabled?this:nullptr;}
    ~PosePublication(){current=previous;}
    PosePublication(const PosePublication&)=delete;
    static int snapshot(SwordPub& out){
        if(!current)return swordSnapshot(out);
        if(current->index>=0)out=current->value;
        return current->index;
    }
};
static void clearSupportArm();
static contact_runtime::Resolver resolver,freeHandResolver;
static contact_service::Service::Snapshot captured;
static contact_service::HeldWorld heldWorld;
static contact_pose::Workspace workspace;
static contact_avatar::Builder body;
static contact_avatar::Head headVolume;
static avatar_rig::Owner headOwner{};
static contact_avatar::HandVolume volumes[2];
static avatar_rig::Owner owner{};
static u64 epoch=0,tick=0,lastTime=0;static u32 renderEpoch=0;
static bool active=false;static float units=0;
static contact_constraints::V origin{},lastNode{};
// A repeated job on an already edited pose is not a new controller sample.
// Use exact pose/frame identity for that case, not a coarse wall-clock bucket.
static std::vector<float> appliedPose,visualPose,visualSeed;
static const float *appliedBuffer=nullptr;
static u32 appliedFrame=0;static float appliedNode[16]{},visualNode[16]{};
static bool appliedHands=false,appliedWeapons=false,appliedSupport=false;
static contact_runtime::Frame shownGrip{};
// The physics target and the pose the game actually drew have separate lifetimes.
struct DrawnContact {
    contact_blade_drive::Binding binding{};
    bool driven=false,impactDrive=false,gripReturning=false,finiteManifold=false,collarContact=false;
    u64 firstArmSurface=0,firstArmTime=0;
    u64 approachSurface=0;
    u64 joinedAt=0,releasedAt=0;
    contact_runtime::Frame tracked{},shown{};
    bool lastCopyWasRaw=false;
    contact_runtime::Output accepted{};
    contact_service::Service::Snapshot world{};
    contact_service::Request area{};
    std::shared_ptr<const contact_scene::Scene> scene;
    size_t worldCount=0;
    unsigned fixed=0;
    const float *source=nullptr;
    u32 sourceFrame=0;
    bool continued=false,following=false,worldSupportRemoved=false;
    uint64_t joinedFiniteSurface=0;
    bool useVisibleSteel=false,palmAgainstGrip=false;
    u64 restSurface=0,restTime=0;
    contact_runtime::Hand restRaw{};
    contact_constraints::V restSupport{};
    bool guidedHilt=false; // The hilt and open wrist yielded together against the body.
    contact_constraints::Hit face{};
    u64 angularSurface=0;
};
// Keep the source of a stopped wrist's next scenery sweep inside the native
// acquisition, even if the raw controller has moved across Jin's shoulder.
static void coverStoppedPalms(const contact_runtime::Frame &frame,const DrawnContact &previous,
                              contact_constraints::V &minimum,contact_constraints::V &maximum){
    if(!frame.hands || previous.shown.epoch!=frame.epoch || previous.shown.time>=frame.time ||
       frame.time-previous.shown.time>100000000ull)return;
    for(unsigned h=0;h<2;++h){
        const auto &shown=previous.shown.hand[h],&wanted=frame.hand[h];
        if(!previous.accepted.valid[h] || !previous.accepted.contact[h].worldHand ||
           !shown.movable() || !wanted.movable() || !shown.palmTracked || !wanted.palmTracked ||
           shown.item!=wanted.item)continue;
        const float radius=std::max({shown.radius,wanted.radius,
            std::max(shown.shape.bound,wanted.shape.bound)+contact_scene::HandShape::coverError});
        for(unsigned axis=0;axis<3;++axis){
            minimum[axis]=std::min(minimum[axis],shown.palm[axis]-radius-.001f);
            maximum[axis]=std::max(maximum[axis],shown.palm[axis]+radius+.001f);
        }
    }
}
static DrawnContact drawn;
// A repeated palette may reposition the body between tracking samples. It performs
// a geometric sweep, while the next tracking tick still owns its full recovery time.
static float recoverySeconds(uint64_t time,uint64_t origin){
    const uint64_t tracked=drawn.tracked.time;
    if(drawn.scene&&origin==drawn.shown.time&&tracked&&tracked<origin&&time>origin&&time-tracked<=100000000ull)
        origin=tracked;
    return time>origin?float(time-origin)*1e-9f:0.f;
}
static bool holdingContact=false;
static bool elbowGuided=false;
static std::vector<float> retainedPose,rawWhileHeld;
static void beforeHead(u8 *nd,const float *pose,int count,int neck,int head,bool copied,int stableAncestor){
    if(!contact_control::enabled.load(std::memory_order_relaxed)){headOwner={};headVolume={};return;}
    if(copied)return; // reused stereo poses never recapture collapsed head data
    headOwner={};
    if(nd&&parState.load()>0&&stableAncestor>=0&&headVolume.capture(pose,count,parents,neck,head,
        (const float*)(nd+0x150),g_cfg.unitsPerM,stableAncestor))headOwner=rigOwner(nd,count);
}
// The held item is published against the real game buffer. Trial bones are
// private; they are only alternative geometry for that same publication.
struct SlowInterval {
    const float *native=nullptr, *bones=nullptr, *matrix=nullptr;
    contact_service::Service::Snapshot sampled{};
    bool replay=false, final=false, invalidated=false, discarding=false, recovering=false;
    scenery_strike::TrialContacts scenery{};
    scenery_probe::Batch sceneryProbe{};
    bool finalProbePose=false;
    bool finalSceneryPose=false;
    unsigned reported=0;
    contact_service::Request area{};
    contact_scene::SweptBounds swept{};
    void cover(const contact_scene::SweptBounds &more) {
        if(!more.used)return;
        if(!swept.used){swept=more;return;}
        swept.include({more.minimum,more.maximum,0});
        swept.observedSurfacesOnly=swept.observedSurfacesOnly&&more.observedSurfacesOnly;
    }
    bool current(){return sampled.scene&&contact_control::service.validAtCommit(sampled,area,swept);}
    unsigned count[2]{};
    contact_feedback::Contact events[2][contact_feedback::BatchGate::capacity]{};
    const float* publication(const float* at)const { return replay&&at==bones?native:at; }
    void collect(unsigned h,const contact_feedback::Contact *v,unsigned n) {
        if(h>=2||!v)return;
        for(unsigned i=0;i<n;++i) {
            if(!v[i].surface)continue;
            unsigned k=0;
            while(k<count[h]&&(events[h][k].surface!=v[i].surface||events[h][k].handImpact!=v[i].handImpact))++k;
            if(k==count[h]){
                if(k==contact_feedback::BatchGate::capacity)continue;
                events[h][k]=v[i];++count[h];
            }else{
                const float maxSlide=std::max(events[h][k].maxSlide,v[i].maxSlide);
                if(contact_feedback::approachSpeed(v[i])>contact_feedback::approachSpeed(events[h][k]))events[h][k]=v[i];
                events[h][k].maxSlide=maxSlide;
            }
        }
    }
};
static SlowInterval lowInterval;
static contact_runtime::GripStroke gripStroke;

static void quiet(u64 now){
    if(lowInterval.replay||lowInterval.final){lowInterval.invalidated=true;return;}
    worldSparksStop();
    if(lowInterval.recovering)lowInterval.reported=3;
    for(int h=0;h<2;++h)vrin::contactFeedbackFrame(h,now,epoch,true,false,nullptr,0);
}
static void clear(u64 now){
    if(lowInterval.replay||lowInterval.final){lowInterval.invalidated=true;return;}
    if(!lowInterval.discarding){worldSparksStop();if(active)sceneryContinuity.fetch_add(1);}
    clearSupportArm();
    gripStroke={};
    appliedBuffer=nullptr;captured={};drawn={};heldWorld.reset();shownGrip={};holdingContact=false;elbowGuided=false;
    if(!active)return;active=false;resolver.reset();freeHandResolver.reset();body.reset();volumes[0]={};volumes[1]={};lastTime=0;
    if(!lowInterval.discarding) {
        contact_control::service.submit({});
        if(lowInterval.recovering)lowInterval.reported=3;
        for(int h=0;h<2;++h)vrin::contactFeedbackFrame(h,now,epoch,false,false,nullptr,0);
    }
}
// A loose katana has gravity even when optional wrist/blade constraints are
// off. Request only its current swept world bounds, without solving a single
// hand, producing haptics, or editing the native pose.
static void sampleLooseWorld(u8* nd,int count,u32 worldEpoch,u64 time){
    using namespace contact_constraints;
    static avatar_rig::Owner floorOwner{};
    static u32 world=0;static float floorUnits=0;static V base{};
    static u64 generation=0,previous=0;
    static contact_service::Service::Snapshot floor;
    if(g_playFlat||!nd||count!=655||!time||!scabbard_scene_link::link.needed(time))return;
    const auto current=rigOwner(nd,count);
    V lo{},hi{};if(!scabbard_scene_link::link.bounds(current,time,lo,hi,false))return;
    const float scale=g_cfg.unitsPerM;
    const auto matrix=reinterpret_cast<const float*>(nd+0x150);
    const V position{matrix[12],matrix[13],matrix[14]};
    if(!finite(position)||!std::isfinite(scale)||scale<=0)return;
    if(active)clear(GetTickCount64());
    if(!floorOwner.matches(current)||world!=worldEpoch||scale!=floorUnits||generation!=epoch||
       time<previous||time-previous>100000000ull||length(sub(position,base))>2.f*scale){
        floorOwner=current;floorUnits=scale;world=worldEpoch;base=position;generation=++epoch;floor={};previous=0;
    }
    if(time==previous)return;previous=time;
    contact_service::Request request{generation,time,0,(uintptr_t)heroPtr(),(uintptr_t)nd,scale,base,mul(lo,scale),mul(hi,scale)};
    if(contact_control::service.acquire(request,floor)==contact_service::Service::Access::Ready&&floor.scene)
        scabbard_scene_link::link.publish(current,request,floor,floor.scene);
}
static void readHands(contact_runtime::Frame &frame,const float *pose,int count,const float *nodeMatrix,
                      float scale,bool handOn,unsigned fixedGrips=0){
    using namespace contact_constraints;
    contact_pose::Basis model;
    const bool haveModel=model.set(nodeMatrix,scale);
    for(unsigned h=0;h<2;++h){
        contact_control::stage=4+h;
        const bool fixed=(fixedGrips&(1u<<h))!=0;
        if(!armSolvedJob[h]||(!fixed&&armW[h].load()<.999f))continue;
        auto &hand=frame.hand[h];
        const int el=armsD[h].el,wr=armsD[h].hand;
        if(el<0||el>=count||wr<0||wr>=count)continue;
        const auto jointPoint=[&](int j){
            const float *m=pose+size_t(j)*16;
            return contact_scene::worldPoint({m[12],m[13],m[14]},nodeMatrix,{},scale);
        };
        const V elbow=jointPoint(el),wrist=jointPoint(wr);
        if(!finite(elbow)||!finite(wrist))continue;
        const bool palmFit=handOn && fingState.load()==1 &&
            (volumes[h].ready||volumes[h].capture(pose,count,parents,fingD[h],nodeMatrix,scale)) &&
            volumes[h].apply(pose,count,nodeMatrix,scale,hand);
        if(!palmFit){
            // A curled or blended finger pose can exceed its calibration envelope.
            // Keep the valid wrist and a conservative palm proxy during that sample.
            hand.shape={};
            hand.wrist=hand.palm=wrist;hand.valid=true;hand.palmTracked=handOn;
            const V forearm=sub(wrist,elbow);const float reach=length(forearm);
            if(handOn && reach>.05f && reach<1.5f){
                hand.forearmPalm=true;hand.palm=add(wrist,mul(forearm,.12f));
                hand.radius=.045f;
            }
        }
        if(frame.playerBlade && (h==frame.holder || frame.support)){
            // A closed grip is centred on the palm, not the end of an
            // outstretched finger. Keep its radius fixed across finger poses.
            const V palmOffset=sub(hand.palm,wrist);
            const float extent=length(palmOffset);
            if(extent>.052f)hand.palm=add(wrist,mul(palmOffset,.052f/extent));
            hand.radius=.042f;
            // Re-express the posed fingers around the grip centre. Throwing
            // away these offsets makes the other hand collide with a ball.
            const V shift=sub(palmOffset,sub(hand.palm,wrist));
            hand.shape.bound=0;
            for(unsigned p=0;p<hand.shape.count;++p){
                auto &pad=hand.shape.pads[p];
                pad.offset=add(pad.offset,shift);
                hand.shape.bound=std::max(hand.shape.bound,length(pad.offset)+pad.radius);
            }
        }
        hand.elbow=elbow;hand.elbowTracked=true;hand.fixedGrip=fixed;
        const int shoulderJoint=armsD[h].sh;
        if(shoulderJoint>=0&&shoulderJoint<count&&haveModel){
            // IK measures its reach in model space. Subtracting two far-away
            // world positions can give the collision solver a longer forearm.
            const auto local=[&](int j){const auto p=fbik::P(pose,j);return V{p[0],p[1],p[2]};};
            const V shoulder=local(shoulderJoint),elbowLocal=local(el),wristLocal=local(wr);
            const float reach=model.metres(length(sub(elbowLocal,shoulder))+length(sub(wristLocal,elbowLocal)));
            if(finite(shoulder)&&std::isfinite(reach)&&reach>.05f)
                hand.reach={model.worldVector(sub(shoulder,wristLocal)),reach*.999f}; // same limit as fbik::solveArm
        }
    }
}
#include "contact_support_game.inc"
// The metal blade uses rounded panels. The wooden bokken uses two round capsules.
static bool hasBladeFace(const contact_runtime::Frame &frame){
    if(!frame.playerBlade||frame.holder>1)return false;
    const auto &hand=frame.hand[frame.holder];
    for(unsigned i=0;i<hand.weapons;++i){
        const auto &part=hand.weapon[i];
        if(!part.gripHardware&&contact_constraints::dot(part.halfWidth,part.halfWidth)>1e-10f)return true;
    }
    return false;
}
// A wall can leave a reachable grip with the blade touching the forearm
// after IK. Adjust only that elbow. Each trial uses the same rigid hand and
// blade, and the resulting palms and arm must clear Jin before publication.
static bool fitGripElbows(const contact_avatar::Rig &rig,contact_runtime::Frame &grip,
                         const contact_runtime::Output &stay,int blockedArm,unsigned drivenArms,
                         const contact_scene::Scene *world=nullptr,contact_scene::SweptBounds *tested=nullptr,
                         bool recoverBend=false,bool tryFingers=true){
    if(tryFingers && grip.support && grip.playerBlade && grip.holder<2 && blockedArm==int(grip.holder) && world && world->complete && hasBladeFace(grip)){
        using namespace contact_constraints;
        const unsigned support=1-grip.holder;
        const auto &arm=rig.arms[support];const auto hand=grip.hand[support];
        const V between=sub(grip.hand[grip.holder].wrist,hand.wrist),radial=sub(hand.palm,hand.wrist);
        contact_pose::Basis basis;
        if(arm.hand>=0&&arm.hand<rig.count&&arm.nSub[3]>0&&basis.set(rig.node,rig.units)){
            for(V axis:{contact_geometry::cross(between,radial),contact_geometry::cross(between,{0,0,1}),
                        contact_geometry::cross(between,{0,1,0})}){
                if(!contact_geometry::normal(axis,axis))continue;
                auto local=basis.modelVector(axis);
                if(!contact_geometry::normal(local,local))continue;
                for(float angle:{.06f,-.06f,.14f,-.14f,.43f,-.43f}){
                    const auto rotation=fbik::axisAngle(&axis.x,angle);
                    auto &trial=grip.hand[support];trial=hand;
                    trial.palm=add(hand.wrist,contact_runtime::BladeTurn::rotate(rotation,radial));
                    for(unsigned i=0;i<trial.shape.count;++i)
                        trial.shape.pads[i].offset=contact_runtime::BladeTurn::rotate(rotation,hand.shape.pads[i].offset);
                    if(!contact_avatar::clearFinal(rig,grip,stay))continue;
                    if(grip.hands&&!contact_avatar::clearWristArc(rig,support,angle,*world,tested,hand,trial))continue;
                    // The two roots, weapon, hilt grip offsets and elbows do not move.
                    // Apply the chosen local rotation only after its physical finger skin clears.
                    const float *p=fbik::P(retainedPose.data(),arm.hand);float pivot[3]={p[0],p[1],p[2]};
                    static std::vector<float> beforeDigits;
                    beforeDigits.resize(size_t(arm.nSub[3])*16);
                    for(int i=0;i<arm.nSub[3];++i)
                        std::copy_n(retainedPose.data()+16*arm.sub[3][i],16,beforeDigits.data()+16*i);
                    // Both hand roots carry the player's calibrated grip orientation.
                    // Flex only the distal finger bones around the fixed support wrist.
                    float wristBasis[16];std::copy_n(retainedPose.data()+16*arm.hand,16,wristBasis);
                    fbik::moveSet(retainedPose.data(),arm.sub[3],arm.nSub[3],fbik::axisAngle(&local.x,angle),pivot);
                    std::copy_n(wristBasis,16,retainedPose.data()+16*arm.hand);
                    contact_runtime::Frame measured;readHands(measured,retainedPose.data(),rig.count,rig.node,rig.units,true);
                    trial=measured.hand[support];trial.item=hand.item;
                    if(contact_avatar::clearFinal(rig,grip,stay))return true;
                    for(int i=0;i<arm.nSub[3];++i)
                        std::copy_n(beforeDigits.data()+16*i,16,retainedPose.data()+16*arm.sub[3][i]);
                }
            }
            grip.hand[support]=hand;
        }
    }
    static std::vector<float> original;
    unsigned tried=0;
    contact_runtime::Hand originalHand;
    contact_pose::Workspace::ElbowBend bend;
    const auto check=[&](int side,float angle,int &blocked){
        bend.setAngle(retainedPose.data(),original.data(),angle);
        // A calibrated palm follows the fixed wrist. Its tracking-loss proxy
        // follows the forearm, so recompute it for the elbow that will be drawn.
        // The bend changes the elbow only. Both wrist poses and all fingers
        // are identical on each trial; rebuilding two hand rigs here makes
        // repeated wall contact expensive.
        auto &hand=grip.hand[side];
        const float *p=fbik::P(retainedPose.data(),rig.arms[side].el);
        hand.elbow=contact_scene::worldPoint({p[0],p[1],p[2]},rig.node,{},rig.units);
        if(!contact_constraints::finite(hand.elbow))return false;
        if(hand.forearmPalm){
            using namespace contact_constraints;
            V offset=mul(sub(hand.wrist,hand.elbow),.12f);
            const float len=length(offset);
            if(grip.playerBlade&&(side==int(grip.holder)||grip.support)&&len>.052f)offset=mul(offset,.052f/len);
            hand.palm=add(hand.wrist,offset);
        }
        const bool clear=contact_avatar::clearFinal(rig,grip,stay,&blocked);
        if(clear && world && !contact_avatar::clearElbowPath(rig,original.data(),side,angle,*world,tested,originalHand,hand)){
            blocked=side;return false;
        }
        return clear;
    };
    while(blockedArm>=0&&blockedArm<2&&(drivenArms&(1u<<blockedArm))&&!(tried&(1u<<blockedArm))){
        const int side=blockedArm;
        tried|=1u<<side;
        if(!workspace.prepareBend(retainedPose.data(),rig.count,rig.parents,rig.arms[side],bend))return false;
        original=retainedPose;
        originalHand=grip.hand[side];
        bool found=false;
        float lower=0;
        // Two valid elbow bends can sit on opposite sides of the hilt.
        // Stay on the displayed side as the shoulder moves. Re-selecting the
        // smallest absolute angle every tick can flip the entire forearm.
        const bool recovering=elbowGuided&&grip.time>shownGrip.time&&grip.time-shownGrip.time<=100000000ull;
        float prior=0.f, elbowRadius=0.f;
        const float bendSeconds=!recovering?0.f:(recoverBend?recoverySeconds(grip.time,shownGrip.time):
                                float(grip.time-shownGrip.time)*1e-9f);
        float recovery=4.f*bendSeconds;
        if((holdingContact||elbowGuided) && shownGrip.hand[side].elbowTracked){
            using namespace contact_constraints;
            const V shoulder=add(originalHand.wrist,originalHand.reach.center);
            V axis;
            if(contact_geometry::normal(sub(originalHand.wrist,shoulder),axis)){
                const V a=sub(originalHand.elbow,shoulder);
                V b=sub(shownGrip.hand[side].elbow,shoulder);
                // Recover the previous bend in the current shoulder frame. A moving
                // root can otherwise push the OLD elbow across the NEW wrist axis
                // and select the opposite side of the hilt for the same local pose.
                // Keep genuinely planted world contacts in world space.
                contact_pose::Basis now;
                if(!drawn.face.touching && shownGrip.epoch==grip.epoch && grip.time>shownGrip.time &&
                   grip.time-shownGrip.time<=100000000ull && appliedPose.size()==size_t(rig.count)*16 &&
                   now.set(rig.node,rig.units)){
                    const float *sh=fbik::P(appliedPose.data(),rig.arms[side].sh);
                    const float *el=fbik::P(appliedPose.data(),rig.arms[side].el);
                    b=now.worldVector({el[0]-sh[0],el[1]-sh[1],el[2]-sh[2]});
                }
                // A nearly straight arm still has a bend direction. Compare each radial
                // distance independently so a short lever cannot erase the displayed bend.
                const V radialA=sub(a,mul(axis,dot(axis,a))),radialB=sub(b,mul(axis,dot(axis,b)));
                const float radius=length(radialA);
                elbowRadius=radius;
                if(radius>.0005f&&length(radialB)>.0005f)
                    prior=std::atan2(dot(axis,contact_geometry::cross(radialA,radialB)),dot(radialA,radialB));
                if(holdingContact && recovering && appliedPose.size()==size_t(rig.count)*16){
                    // A planted grip holds the elbow still. A moving grip or shoulder
                    // allows proportional recovery, including under continued pressure.
                    const auto &last=shownGrip.hand[side];
                    const float *joint=fbik::P(appliedPose.data(),rig.arms[side].sh);
                    const V oldShoulder=contact_scene::worldPoint({joint[0],joint[1],joint[2]},appliedNode,{},rig.units);
                    const auto distance2=[](V a,V b){const V delta=sub(a,b);return dot(delta,delta);};
                    float travel2=std::max(distance2(shoulder,oldShoulder),distance2(originalHand.wrist,last.wrist));
                    for(unsigned i=0;i<std::min(originalHand.weapons,last.weapons);++i){
                        const auto &now=originalHand.weapon[i],&old=last.weapon[i];
                        travel2=std::max({travel2,distance2(now.a,old.a),distance2(now.b,old.b)});
                    }
                    recovery=std::min(recovery,std::sqrt(travel2)/std::max(.0005f,radius));
                }
            }
        }
        // Once the weapon has left contact, let a severely displaced elbow
        // use a proportional return rate. Small bends retain their usual speed.
        if(recovering&&recoverBend&&!holdingContact){
            recovery=std::max(recovery,std::fabs(prior)*std::min(1.f,bendSeconds/.25f));
        }
        float bias=0;
        if(recovering){
            bias=std::copysign(std::max(0.f,std::fabs(prior)-recovery),prior);
            int ignored=side;
            // On release, settle the last fraction of a tick at the native elbow
            // only after its swept path clears. This caps the final correction at 3.5 mm.
            if(recoverBend&&!holdingContact&&elbowRadius>0.f&&std::fabs(bias)<=recovery&&
               2.f*elbowRadius*std::sin(.5f*std::fabs(bias))<=.0035f&&check(side,0.f,ignored))return false;
            if(std::fabs(bias)>.008f && check(side,bias,ignored))return true;
            if(std::fabs(bias)>.05f){
                // A new handle/forearm contact can make the desired recovery
                // angle unavailable. Find the nearest clear bend to the one
                // already on screen, not the next clear bend around zero.
                const float inward=bias<0?1.f:-1.f;
                for(float distance:{.06f,.14f,.28f,.5f,.78f,1.f,1.3f}){
                    for(float direction:{inward,-inward}){
                        const float angle=bias+direction*distance;
                        // Allow an already-guided arm to follow its existing side
                        // through a right angle around the shoulder-to-wrist axis.
                        if(std::fabs(angle)>1.85f || angle*bias<0)continue;
                        int next=side;
                        if(check(side,angle,next))return true;
                    }
                }
            }
            if(recoverBend)return false;
        }else if(recoverBend)return false;
        const float preferred=prior<0?-1.f:1.f;
        for(float upper:{.14f,.28f,.50f,.7853982f,1.f,1.2f,1.4f,1.57f}){
            // A real two-handed contact can require more than 45 degrees of elbow swivel.
            if(upper>.79f&&!grip.support&&!holdingContact&&!elbowGuided)break;
            for(float sign:{preferred,-preferred}){
                if(sign*prior<-.24f)continue;
                int next=side;
                bool clear=check(side,sign*upper,next);
                if(!clear&&(next<0||next==side))continue;
                float lo=lower,hi=upper;
                for(unsigned i=0;i<4;++i){
                    const float middle=.5f*(lo+hi);int other=side;
                    if(check(side,sign*middle,other)||(other>=0&&other!=side))hi=middle;
                    else lo=middle;
                }
                next=side;clear=check(side,sign*hi,next);
                if(clear)return true;
                if(next<0||next==side)return false;
                blockedArm=next;found=true;break;
            }
            if(found)break;
            lower=upper;
        }
        if(!found)return false;
    }
    return false;
}
// Read the case after the native joint was placed for this skin job. The
// hand and camera may have separate presentation offsets from the input tick.
static bool carriedCase(const SwordPub& sword,const float* pose,int count,const float* node,float scale,
                        scabbard_slide::Pose& visual){
    if(!sword.carrySheath||!sword.carrySerial||count!=655||sword.joint!=591||
       !sword.mouthLok||!sword.contactSword.valid())return false;
    auto mouth=fing::mul(fing::fromPose(node),fing::fromPose(pose+size_t(sword.joint)*16));
    for(int i=0;i<3;++i)for(int j=0;j<3;++j)mouth.t[i]+=mouth.R[3*i+j]*sword.mouthL[j];
    return scabbard_pair::poseAtMouth(mouth,sword.contactRailL,sword.contactSword.guardCm,scale,visual);
}
// Offer only the free hand that reached the rendered pose. A controller
// through the casing is not a second physical hand behind the visible one.
static std::shared_ptr<const contact_scene::Scene> freePalmAgainstCase(
        const contact_scene::Scene& base,const contact_avatar::Rig& rig,
        const contact_runtime::Frame& previous,const contact_runtime::Frame& visible,
        const scabbard_slide::Pose& casing,u64 serial,const contact_scene::Scene* prior,bool adjusted){
    auto pair=std::make_shared<contact_scene::Scene>();
    if(!adjusted || !contact_avatar::withPosedArms(rig,previous,visible,base,*pair))*pair=base;
    scabbard_pair::addFreeHand(*pair,visible.hand[1],casing,casing,serial,visible.time,prior);
    return pair;
}
static unsigned readSheath(contact_runtime::Frame &frame,const float *pose,int count,const float *nodeMatrix,
                           float scale,bool handOn,const SwordPub &sword,bool sheathed,bool onRail){
    using namespace contact_constraints;
    frame.sheathedHilt=false;frame.sheathedGuardCount=0;
    const bool touchHilt=(sheathed||onRail) && handOn && !sword.looseBlade && g_katanaOnHip.load()!=0;
    if(touchHilt && count==655 && sword.joint==591 && sword.blade==592 && parents[sword.blade]==sword.joint){
        const float* mesh=pose+size_t(sword.blade)*16;
        float shown[16];
        if(sword.carrySheath){
            const u64 tick=g_simTicks.load();
            const int joint=katanaShared.fresh(tick)&&katanaShared.entity.load()?katanaShared.joint.load():-1;
            if(joint==katana_gadget::handJoint && sword.gameBlade==joint && homeOk.load()){
                fing::Aff visible;
                if(scabbard_mount::bladeModel(fing::fromPose(pose+size_t(joint)*16),homeX,
                        fing::fromPose(pose+size_t(sword.joint)*16),fing::fromPose(mesh),visible)){
                    fing::toPose(visible,shown);mesh=shown;
                }else mesh=nullptr;
            }else if(joint!=katana_gadget::hipJoint)mesh=nullptr;
        }
        if(mesh)contact_items::sheathedModel(frame,mesh,nodeMatrix,scale);
    }else if(sheathed && touchHilt && sword.contactSword.valid() && sword.mouthLok && sword.joint>0 && sword.joint<count){
        const float *rail=pose+size_t(sword.joint)*16;
        const V local{sword.mouthL[0],sword.mouthL[1],sword.mouthL[2]};
        const V direction{sword.contactRailL[0],sword.contactRailL[1],sword.contactRailL[2]};
        const auto point=[&](V p){return contact_scene::worldPoint(contact_scene::worldPoint(p,rail,{},1),nodeMatrix,{},scale);};
        const V mouth=point(local),axis=sub(point(add(local,mul(direction,100.f))),mouth);
        const float span=length(axis);
        if(finite(axis)&&span>.0001f){
            const V unit=mul(axis,1.f/span);
            const float radius=.014f;
            const V guard=add(mouth,mul(unit,sword.contactSword.guardCm*.01f));
            frame.hilt={add(guard,mul(unit,radius)),add(guard,mul(unit,sword.contactSword.hiltCm*.01f-radius)),radius};
            frame.sheathedHilt=true;
            // Transform the guard with the final sheathed joint, including torso movement.
            V thin=sub(point(add(local,V{100,0,0})),mouth);
            thin=sub(thin,mul(unit,dot(thin,unit)));
            if(length(thin)<.01f){
                thin=sub(point(add(local,V{0,100,0})),mouth);
                thin=sub(thin,mul(unit,dot(thin,unit)));
            }
            if(contact_geometry::normal(thin,thin)){
                const V wide=contact_geometry::cross(thin,unit);
                contact_items::guardStrips(guard,thin,wide,.01f,[&](unsigned i,const contact_runtime::Capsule &strip){
                    frame.sheathedGuard[i]=strip;++frame.sheathedGuardCount;return true;
                });
            }
        }
    }
    // A hand attached to the sheath or hilt stays on its native grip. Its
    // rendered palm is still a physical surface for the other, free hand.
    unsigned fixedGrips=0;
    if(sheathed||onRail)for(unsigned h=0;h<2;++h)
        if(sword.contactGrip[h]||sword.holdW[h]>=.01f)fixedGrips|=1u<<h;
    // The detached case already resolved the left grip against the world.
    // Letting the palm solver move it again separates the hand from its socket.
    if(count==655&&sword.carrySheath&&sword.carrySerial)fixedGrips|=1u;
    return fixedGrips;
}
static bool measureDrawn(contact_runtime::Frame &frame,const float *source,const float *pose,int count,
                         const float *nodeMatrix,float scale,unsigned fixed){
    const auto leftItem=frame.hand[0].item,rightItem=frame.hand[1].item;
    frame.hand[0]={};frame.hand[1]={};
    readHands(frame,pose,count,nodeMatrix,scale,frame.hands,fixed);
    frame.hand[0].item=leftItem;frame.hand[1].item=rightItem;
    return !frame.playerBlade||contactItems.geometry(lowInterval.publication(source),nodeMatrix,scale,frame,pose);
}
// A moving shoulder can exhaust translational IK while the palm still rests on
// a measured wall. Tilt the fingers at the wrist; neither arm lengths nor
// tracked controller points change. Every actual drawn pad must clear its path.
template<class CurrentWorld>
static bool fitStrainedPalm(float *pose,int count,const contact_pose::Held held[2],
                            const contact_avatar::Rig &rig,const contact_scene::Scene &scene,
                            contact_runtime::Frame &frame,contact_runtime::Output &output,
                            unsigned side,unsigned fixed,contact_scene::SweptBounds &tested,CurrentWorld currentWorld){
    using namespace contact_constraints;
    const auto &was=drawn.shown.hand[side],&hand=frame.hand[side];
    const auto &before=drawn.accepted.contact[side];
    if(frame.playerBlade||frame.support||frame.gripTaken[side]||held[side].count||!hand.movable()||
       !hand.palmTracked||!was.palmTracked||!was.valid||!hand.shape.count||hand.shape.count!=was.shape.count||
       !before.worldHand||drawn.shown.epoch!=frame.epoch||drawn.shown.time>=frame.time||
       frame.time-drawn.shown.time>100000000ull||!scene.complete)return false;
    contact_scene::QueryContext probe{&scene,frame.epoch,frame.time,true,false};
    probe.tested=&tested;probe.externalOnly=true;probe.staticWorldOnly=true;probe.handMask=1u<<side;
    probe.setWorldHand(&hand.shape,&was.shape);
    contact_constraints::Sweep approach{was.palm,hand.palm,hand.radius,Part::Hand,drawn.shown.time,frame.time};
    Hit face;
    if(!contact_scene::query(&probe,&approach,1,&face)||!face.touching||face.kind!=Kind::World)return false;
    unsigned prior=0;while(prior<before.count&&(!(before.worldParts[prior]&1)||before.contacts[prior].surface!=face.surface||
            dot(before.contacts[prior].normal,face.normal)<.98f))++prior;
    if(prior==before.count)return false;
    const V shoulder=add(hand.wrist,hand.reach.center),n=face.normal;
    const float reach=hand.reach.radius-.0015f;
    if(reach<.05f)return false;
    const float shoulderGap=dot(sub(shoulder,face.point),n);
    const auto skin=[&](const contact_runtime::Hand &h){
        float low=1e10f;
        for(unsigned i=0;i<h.shape.count;++i){const auto &p=h.shape.pads[i];
            low=std::min(low,dot(add(sub(h.palm,face.point),p.offset),n)-p.radius);}
        return low;
    };
    const float oldGap=skin(was);
    if(oldGap<-.0015f||oldGap>.025f||skin(hand)>=-.001f)return false;
    const V palmFromWrist=sub(hand.palm,hand.wrist);
    V limiting{};float minOffset=1e10f;
    for(unsigned i=0;i<hand.shape.count;++i){
        const auto &p=hand.shape.pads[i];const V offset=add(palmFromWrist,p.offset);
        const float d=dot(offset,n)-p.radius;if(d<minOffset){minOffset=d;limiting=offset;}
    }
    if(shoulderGap+reach+minOffset>.010f)return false; // regular translation still has room
    V axis;
    if(!contact_geometry::normal(contact_geometry::cross(limiting,n),axis))return false;
    float best=1e10f;V anchor{};fbik::Rot chosen{};bool have=false;
    const V oldToShoulder=sub(was.wrist,shoulder);
    const V tangent=sub(oldToShoulder,mul(n,dot(oldToShoulder,n)));
    const float tangential=length(tangent);
    for(unsigned step=0;step<=13;++step){
        const float angle=step*.06981317f; // four degrees
        const auto rot=fbik::axisAngle(&axis.x,angle);float offset=1e10f;
        for(unsigned i=0;i<hand.shape.count;++i){
            const auto &p=hand.shape.pads[i];const V v=contact_runtime::BladeTurn::rotate(rot,add(palmFromWrist,p.offset));
            offset=std::min(offset,dot(v,n)-p.radius);
        }
        const float normalDistance=.0015f-offset-shoulderGap;
        if(std::fabs(normalDistance)>reach)continue;
        const float tangentLimit=std::sqrt(std::max(0.f,reach*reach-normalDistance*normalDistance));
        const V target=add(shoulder,add(mul(n,normalDistance),mul(tangent,tangential>.00001f?std::min(1.f,tangentLimit/tangential):0.f)));
        float travel=length(sub(target,was.wrist));
        for(unsigned i=0;i<hand.shape.count;++i){
            const V material=add(target,contact_runtime::BladeTurn::rotate(rot,add(palmFromWrist,hand.shape.pads[i].offset)));
            travel=std::max(travel,length(sub(sub(material,was.palm),was.shape.pads[i].offset)));
        }
        const float cost=travel+.018f*angle;
        if(cost<best){best=cost;chosen=rot;anchor=target;have=true;}
    }
    if(!have)return false;
    contact_runtime::Output other=output;other.valid[side]=false;other.translation[side]={};
    static thread_local std::vector<float> base,candidate;
    base.assign(pose,pose+size_t(count)*16);
    if(other.valid[1-side]&&length(other.translation[1-side])>.00001f&&
       !workspace.apply(base.data(),count,parents,armsD,held,rig.node,rig.units,g_armBodyA,other,false).accepted)return false;
    if(!workspace.pivotGrasp(candidate,base.data(),count,parents,armsD,held,side,false,rig.node,
                              rig.units,g_armBodyA,chosen,n,0,&anchor))return false;
    auto now=frame;
    if(!measureDrawn(now,pose,candidate.data(),count,rig.node,rig.units,fixed)||skin(now.hand[side])<.0001f)return false;
    auto actual=scene;
    if(!contact_avatar::withPosedArms(rig,drawn.shown,now,scene,actual))return false;
    if(frame.sheathedHilt!=drawn.shown.sheathedHilt ||
       frame.sheathedGuardCount!=drawn.shown.sheathedGuardCount || frame.sheathedGuardCount>3)return false;
    contact_scene::HandObstacle hardware[4]{};
    unsigned hardwareCount=0;
    if(frame.sheathedHilt){
        const auto addHardware=[&](const contact_runtime::Capsule &a,const contact_runtime::Capsule &b){
            auto &item=hardware[hardwareCount];item.id=contact_runtime::hiltSurface+hardwareCount++;
            item.a=b.a;item.b=b.b;item.previousA=a.a;item.previousB=a.b;
            item.radius=std::max(a.radius,b.radius);item.halfWidth=b.halfWidth;item.previousWidth=a.halfWidth;
            item.sheathHardware=true;item.continuous=true;item.previousTime=drawn.shown.time;
        };
        addHardware(drawn.shown.hilt,frame.hilt);
        for(unsigned i=0;i<frame.sheathedGuardCount;++i)addHardware(drawn.shown.sheathedGuard[i],frame.sheathedGuard[i]);
    }
    for(unsigned h=0;h<2;++h){
        const auto &a=drawn.shown.hand[h],&b=now.hand[h];if(!a.valid&&!b.valid)continue;
        if(!a.valid||!b.valid||a.item!=b.item||!a.shape.count||a.shape.count!=b.shape.count)return false;
        contact_scene::QueryContext ctx{&actual,frame.epoch,frame.time,true,false};
        ctx.tested=&tested;ctx.handMask=1u<<h;ctx.allowArmSeparation=true;ctx.allowBodySeparation=true;
        ctx.setWorldHand(&b.shape,&a.shape);
        if(hardwareCount && !frame.gripTaken[h]){
            ctx.heldBlade=hardware;ctx.bladeCount=hardwareCount;ctx.handShape=&b.shape;ctx.priorShape=&a.shape;
            ctx.shapeOnlyOnSheath=true;
        }

        Sweep path{a.palm,b.palm,b.radius,Part::Hand,drawn.shown.time,frame.time};
        Hit hit;if(!contact_scene::query(&ctx,&path,1,&hit))return false;
        if(hit.touching){
            if(h!=side||hit.kind!=Kind::World||hit.surface!=face.surface||dot(hit.normal,n)<.9995f||
               std::fabs(dot(sub(hit.point,face.point),n))>.001f||actual.retainedFrom)return false;
            size_t index=actual.surfaces.size();
            for(size_t i=0;i<actual.surfaces.size();++i)if(actual.surfaces[i]->id==hit.surface){
                if(index!=actual.surfaces.size())return false;
                index=i;
            }
            if(index==actual.surfaces.size())return false;
            const auto &wall=*actual.surfaces[index];
            if(wall.moving||wall.bodyHistory||wall.solidTree||wall.form!=contact_scene::Form::Mesh||
                !wall.mesh.supportsPlaneNormal(n)||(!actual.motion.empty()&&actual.motion[index].translates))return false;
            for(unsigned j=0;j<b.shape.count;++j){
                const auto &p=a.shape.pads[j],&q=b.shape.pads[j];if(p.parent!=q.parent)return false;
                const V va=add(sub(a.palm,a.wrist),p.offset),vb=add(sub(b.palm,b.wrist),q.offset);
                const float ra=length(va),rb=length(vb);
                const float cosAngle=ra>.0001f&&rb>.0001f?std::clamp(dot(va,vb)/(ra*rb),-1.f,1.f):1.f;
                const float turn=std::acos(cosAngle);
                // For linear wrist travel and a shortest arc between the measured
                // pad rays, the normal-error bound is K*t*(1-t). A palm moving
                // outward need not retain the maximum midpoint error at its start.
                const float curvature=.5f*(std::max(ra,rb)*turn*turn+2.f*std::fabs(ra-rb)*turn);
                const float aGap=dot(add(sub(a.palm,face.point),p.offset),n)-p.radius;
                const float bGap=dot(add(sub(b.palm,face.point),q.offset),n)-q.radius;
                const float fraction=curvature>.000001f?std::clamp((aGap-bGap+curvature)/(2.f*curvature),0.f,1.f):0.f;
                const float lower=aGap+(bGap-aGap)*fraction-curvature*fraction*(1.f-fraction);
                if(std::min(lower,bGap)<.00001f)return false;
            }
            auto remaining=actual;remaining.surfaces.erase(remaining.surfaces.begin()+index);
            if(!remaining.motion.empty())remaining.motion.erase(remaining.motion.begin()+index);
            ctx.scene=&remaining;hit={};if(!contact_scene::query(&ctx,&path,1,&hit)||hit.touching)return false;
        }
    }
    const unsigned otherHand=1-side;
    if(now.hand[otherHand].valid){
        const auto &oldOther=drawn.shown.hand[otherHand],&newOther=now.hand[otherHand],&fitted=now.hand[side];
        contact_scene::HandObstacle opposite{};opposite.a=opposite.b=newOther.palm;opposite.palm=&newOther.shape;
        opposite.previousA=opposite.previousB=oldOther.palm;opposite.priorPalm=&oldOther.shape;
        opposite.radius=newOther.radius;opposite.id=contact_runtime::palmSurface(otherHand);
        opposite.previousTime=drawn.shown.time;opposite.continuous=true;
        Sweep path{was.palm,fitted.palm,fitted.radius,Part::Hand,drawn.shown.time,frame.time};
        Hit hit;contact_scene::sweepHands(opposite,path,&fitted.shape,&was.shape,frame.time,hit);if(hit.touching)return false;
    }
    if(!currentWorld())return false;
    std::memcpy(pose,candidate.data(),size_t(count)*64);
    auto &accepted=output.contact[side];
    if(!accepted.worldHand){
        accepted={};accepted.valid=accepted.constrained=accepted.worldHand=true;accepted.count=1;accepted.worldParts[0]=1;
        accepted.contacts[0]=before.contacts[prior];accepted.contacts[0].position=face.point;
        accepted.contacts[0].impactMasked=accepted.contacts[0].dragMasked=accepted.contacts[0].soundMasked=true;
    }
    output.valid[side]=true;output.translation[side]=sub(now.hand[side].wrist,hand.wrist);
    accepted.translation=output.translation[side];return true;
}

static bool applyPose(u8 *nd,float *pose,int count,u32 worldEpoch,bool transition,u64 time,bool nativeRecoilPose=false){
    // A trapped hand can exhaust every seed, direction and fraction below.
    // Budget only the search for a better presentation. The physical sweep,
    // validation and last-safe fallback must still run when this expires.
    const u64 refinementStart=contact_control::nowNs();
    const auto canRefine=[&](){return contact_control::nowNs()-refinementStart<2200000ull;};
    const bool handOn=contact_control::hands.load(std::memory_order_relaxed);
    const bool weaponRequested=contact_control::weapons.load(std::memory_order_relaxed);
    if((!handOn&&!weaponRequested)||!contact_control::enabled.load(std::memory_order_relaxed)){
        if(active)clear(GetTickCount64());return false;
    }
    const u64 now=GetTickCount64();
    if(!time){clear(now);return false;}
    const bool scabbardRequested=count==655&&scabbard_scene_link::link.needed(time);
    const auto unrelatedPose=[&](){
        clear(now);
        if(scabbardRequested&&!transition&&!activityBody()&&!lowInterval.replay&&!lowInterval.final)
            sampleLooseWorld(nd,count,worldEpoch,time);
        return false;
    };
    contact_control::stage=1; // excluded held item
    if(vrin::bowHeld.load()||vrin::thrHeld[0].load()||vrin::thrHeld[1].load()){
        return unrelatedPose();
    }
    SwordPub sword{};const int have=PosePublication::snapshot(sword);
    contact_control::stage=2; // publication / ownership / pose gates
    const bool publication=have>=0&&sword.owner.matches(rigOwner(nd,count));
    const bool sheathed=publication&&sword.state==sword::S_SHEATHED;
    const bool onRail=publication&&(sword.state==sword::S_DRAWING||sword.state==sword::S_SHEATHING);
    const bool heldSword=publication&&!vrin::bowHeld.load()&&sword.state==sword::S_DRAWN&&
        (contactItems.has(1,contact_items::Sword)||contactItems.has(1,contact_items::TrainingSword));
    // Only the positively held katana/training sword has collision volumes.
    const bool weaponOn=weaponRequested&&heldSword;
    const bool support=heldSword&&(sword.twoHand||sword.twoW>.001f); // acquire immediately, retain through release blend
    const bool unresolvedItem=publication ? (!sheathed&&!onRail&&!heldSword) :
        (contactItems.has(1,contact_items::Sword)||contactItems.has(1,contact_items::TrainingSword));
    if(g_playFlat||transition||activityBody()||unresolvedItem||(!handOn&&!weaponOn&&!scabbardRequested)||
       !armsReady.load()||
       parState.load()<=0||(gateW.load()>.001f&&!(nativeRecoilPose&&heldSword&&armSolvedJob[1]))||!nd||!pose)return unrelatedPose();
    using namespace contact_constraints;
    contact_control::stage=3; // coordinates / continuity
    const auto current=rigOwner(nd,count);const float *nodeMatrix=lowInterval.replay?lowInterval.matrix:(const float*)(nd+0x150);
    const V position{nodeMatrix[12],nodeMatrix[13],nodeMatrix[14]};const float scale=g_cfg.unitsPerM;
    if(!finite(position)||!std::isfinite(scale)||scale<=0){clear(now);return false;}
    if(!active||!owner.matches(current)||worldEpoch!=renderEpoch||units!=scale||time<lastTime||
       time-lastTime>250000000ull||length(sub(position,lastNode))>scale*2.f){
        if(lowInterval.replay||lowInterval.final){lowInterval.invalidated=true;return false;}
        clear(now);active=true;++epoch;owner=current;renderEpoch=worldEpoch;units=scale;
        origin=position;resolver.reset();body.reset();lastTime=0;
    }
    // A fresh raw pose in the same uptime-millisecond still needs contact.
    // Conversely, never apply a correction twice to identical completed output.
    if(time-lastTime<=100000000ull&&appliedBuffer==pose&&appliedFrame==frameCtr()&&
       appliedHands==handOn&&appliedWeapons==weaponOn&&appliedSupport==support&&
       (drawn.following?visualPose:appliedPose).size()==size_t(count)*16&&
       !memcmp(drawn.following?visualNode:appliedNode,nodeMatrix,64)&&
       !memcmp((drawn.following?visualPose:appliedPose).data(),pose,size_t(count)*64))return false;
    if(time==lastTime)return false;
    appliedBuffer=nullptr;
    lastTime=time;lastNode=position;
    contact_runtime::Frame frame;frame.rawPresentation=drawn.lastCopyWasRaw;drawn.lastCopyWasRaw=false;frame.epoch=epoch;frame.tick=++tick;frame.time=time;frame.hands=handOn;frame.weapons=weaponOn;
    frame.support=support;frame.playerBlade=heldSword;
    frame.touchHands=handOn;frame.gripTaken[0]=publication&&sword.contactGrip[0];frame.gripTaken[1]=publication&&sword.contactGrip[1];
    // While drawing, only the rendered socket follows the moving hilt. A free palm
    // still meets it, Jin, and the world. The rail keeps full ownership of the blade.
    const unsigned fixedGrips=readSheath(frame,pose,count,nodeMatrix,scale,handOn,sword,sheathed,onRail);
    readHands(frame,pose,count,nodeMatrix,scale,handOn,fixedGrips);
    if((!scabbardRequested&&!frame.hand[0].movable()&&!frame.hand[1].movable())||
       (heldSword&&!frame.hand[frame.holder].valid)||(frame.support&&(!frame.hand[0].valid||!frame.hand[1].valid))){
        clear(now);return false;
    }
    contact_pose::Held held[2]{};uint64_t item[2]{};
    contact_control::stage=6; // item publication / geometry
    if(heldSword){
        if(!contactItems.held(current,frameCtr(),lowInterval.publication(pose),armsD,held,item)){clear(now);return false;}
        for(unsigned h=0;h<2;++h)frame.hand[h].item=item[h];
        if(!contactItems.geometry(lowInterval.publication(pose),nodeMatrix,scale,frame,pose)){
            if(weaponOn){++contact_control::refused;clear(now);return false;}
            for(auto &hand:frame.hand)hand.weapons=0;
        }
    }
    // Use the actual raw wrist and last cutting panel, before any collision
    // correction. Convert back through this tick's root so running and stick
    // turns never exempt a stationary hilt. Recoil copies do not start strokes.
    auto &heldHand=frame.hand[frame.holder];
    unsigned steel=0;while(steel<heldHand.weapons&&!heldHand.weapon[steel].gripHardware)++steel;
    contact_pose::Basis rawSpace;
    if(weaponOn&&!nativeRecoilPose&&steel&&steel<heldHand.weapons&&rawSpace.set(nodeMatrix,scale)){
        const auto local=[&](V p){
            return mul(rawSpace.modelVector(sub(p,mul(position,1.f/scale))),rawSpace.metres(1.f));
        };
        frame.swinging=gripStroke.update(frame,local(heldHand.wrist),local(heldHand.weapon[steel-1].b));
        if(frame.swinging)heldHand.weapon[steel].swingForearm=uint8_t(1u<<frame.holder);
    }else gripStroke={};
    // Keep a short visual release only for the same continuously measured native sword.
    const bool sameReleasedItem=frame.playerBlade&&frame.weapons&&frame.holder<2&&drawn.tracked.holder==frame.holder&&
        drawn.tracked.epoch==frame.epoch&&frame.hand[frame.holder].item&&
        drawn.tracked.hand[frame.holder].item==frame.hand[frame.holder].item&&
        drawn.tracked.time<time&&time-drawn.tracked.time<=100000000ull;
    if(!sameReleasedItem||frame.support)drawn.releasedAt=0;
    else if(drawn.tracked.support)drawn.releasedAt=time;
    const bool releasing=drawn.releasedAt&&time>=drawn.releasedAt&&time-drawn.releasedAt<160000000ull;
    V minimum{},maximum{};bool anyPoint=false;
    const auto coverHand=[&](const contact_runtime::Hand &hand){
        if(!hand.movable())return true;
        contact_runtime::Group group;
        if(!group.append(hand,frame.hands,frame.weapons))return false;
        if(group.count&&!anyPoint){minimum=maximum=group.points[0].position;anyPoint=true;}
        for(unsigned i=0;i<group.count;++i)for(unsigned axis=0;axis<3;++axis){const auto &point=group.points[i];
            minimum[axis]=std::min(minimum[axis],point.position[axis]-point.radius-.85f);
            maximum[axis]=std::max(maximum[axis],point.position[axis]+point.radius+.85f);
        }
        return true;
    };
    for(const auto &hand:frame.hand)if(!coverHand(hand)){clear(now);return false;}
    // The tracking target may be on the other side of the wall. The displayed
    // blade can be almost its full length away on the near side. Keep both
    // ends in the worker's next acquisition as the player turns or walks.
    if(weaponOn && shownGrip.epoch==frame.epoch && shownGrip.time<time &&
       time-shownGrip.time<=250000000ull && shownGrip.holder==frame.holder &&
       shownGrip.hand[frame.holder].item==frame.hand[frame.holder].item){
        if(!coverHand(shownGrip.hand[frame.holder])){clear(now);return false;}
    if(drawn.finiteManifold&&sameReleasedItem&&!frame.support&&!drawn.shown.support&&
       drawn.shown.hand[frame.holder].valid&&!coverHand(drawn.shown.hand[frame.holder])){clear(now);return false;}
        if(frame.support&&shownGrip.support&&!coverHand(shownGrip.hand[1-frame.holder])){clear(now);return false;}
    }
    // A long deflection can put the currently displayed blade on the opposite
    // side of Jin from the next clear physics target. Keep its swept path
    // inside the acquired scene while it rotates back to the controller.
    if(weaponOn&&(drawn.following||drawn.face.touching)&&drawn.shown.epoch==frame.epoch&&drawn.shown.time<time&&
       time-drawn.shown.time<=100000000ull&&drawn.shown.holder==frame.holder&&
       drawn.shown.hand[frame.holder].item==frame.hand[frame.holder].item){
        if(!coverHand(drawn.shown.hand[frame.holder])||
           (frame.support&&drawn.shown.support&&!coverHand(drawn.shown.hand[1-frame.holder]))){clear(now);return false;}
    }
    if(scabbardRequested && scabbard_scene_link::link.bounds(current,time,minimum,maximum,anyPoint))anyPoint=true;
    if(!anyPoint){clear(now);return false;}
    coverStoppedPalms(frame,drawn,minimum,maximum);
    contact_service::Request request{epoch,time,0,(uintptr_t)heroPtr(),(uintptr_t)nd,scale,origin,mul(minimum,scale),mul(maximum,scale)};
    contact_control::stage=7; // native acquisition / worker preparation
    if(lowInterval.replay)captured=lowInterval.sampled;
    const auto access=lowInterval.replay?contact_service::Service::Access::Ready:contact_control::service.acquire(request,captured);
    if(access==contact_service::Service::Access::Rejected){resolver.reset();heldWorld.reset();shownGrip={};holdingContact=false;quiet(now);return false;}
    if(access!=contact_service::Service::Access::Busy)++contact_control::requests;
    // Acquire checked this immutable scene. A refresh immediately after it is
    // handled at final validation, with the actual volume used by this solve.
    const auto acquireReplacement=[&](){
        if(lowInterval.replay)return false;
        const bool replaced=captured.scene?contact_control::service.replacedSinceHeldContact(captured,request):
                                           heldWorld.replaced(contact_control::service,request);
        if(!replaced)return false;
        contact_service::Service::Snapshot next;
        contact_control::service.acquire(request,next);
        if(!next.scene)return false;
        captured=std::move(next);return true;
    };
    for(unsigned attempt=0;attempt<2;++attempt){
        const bool worldReady=bool(captured.scene)||acquireReplacement();
        bool continuedWorld=false;
        std::shared_ptr<contact_scene::Scene> scene;
        if(worldReady)scene=std::make_shared<contact_scene::Scene>(*captured.scene);
        else {
            ++contact_control::missing;
            // This pose owns the body and both grips even before the physics
            // worker returns the trees and terrain. Keep world coverage unknown.
            scene=std::make_shared<contact_scene::Scene>();
            scene->playerOnly=true;scene->epoch=epoch;scene->time=time;
            scene->origin=mul(origin,1.f/scale);
            scene->minimum=sub(minimum,scene->origin);scene->maximum=sub(maximum,scene->origin);
            continuedWorld=heldWorld.append(contact_control::service,request,frame,*scene);
        }
        // The first native sample can gain measured motion before this pose is
        // committed. Retry that transition or a replaced held surface once.
        const bool mayRetry=attempt==0&&(continuedWorld||(worldReady&&!resolver.hadCompleteWorld()));
        const bool previouslyHolding=holdingContact;
        static contact_runtime::Resolver previousResolver;
        static contact_avatar::Builder previousBody;
        if(mayRetry){previousResolver=resolver;previousBody=body;}
        contact_control::stage=8; // own body geometry
        contact_avatar::Rig rig{(uintptr_t)nd,epoch,time,pose,nodeMatrix,parents,count,armsD,legsD,scale,origin,Kind::Player,
            headOwner.matches(current)?&headVolume:nullptr,true,
            (frame.hand[0].valid?1u:0u)|(frame.hand[1].valid?2u:0u)};
        if(frame.support)rig.seatedGrip=&frame;
        else if(releasing&&drawn.shown.support&&drawn.shown.epoch==frame.epoch&&drawn.shown.time<time&&time-drawn.shown.time<=100000000ull){
            rig.seatedGrip=&drawn.shown;
            rig.openingGrip=true;
        }
        // A one-handed blade does not drive the free arm. Its current upper arm
        // and forearm must take part in the solve; clearFinal also checks their
        // actual post-IK positions if that hand independently meets the world.
        const size_t worldCount=scene->surfaces.size();
        const unsigned deferredArms=weaponOn?(frame.support?3u:1u<<frame.holder):0u;
        bool haveBody=legsReady.load() && body.append(rig,*scene,deferredArms);
        if(!haveBody && legsReady.load() && rig.head){
            rig.head=nullptr;
            haveBody=body.append(rig,*scene,deferredArms);
        }
        // An invisible foot or incomplete body chain is independent of the
        // measured palms, handle and native world. Keep those contacts active.
        if(!haveBody){++contact_control::rejectedRig;body.reset();}
        scabbard_slide::Pose visualCase{};
        const bool freeRight=handOn&&!sword.contactGrip[1]&&!frame.support;
        const bool freeSteel=weaponOn&&sword.state==sword::S_DRAWN&&!frame.support;
        const unsigned caseParts=unsigned(freeRight)|(unsigned(freeSteel)<<1);
        const bool independentCase=caseParts&&carriedCase(sword,pose,count,nodeMatrix,scale,visualCase);
        std::shared_ptr<const contact_scene::Scene> pendingPalm;
        if(scabbardRequested&&worldReady&&!lowInterval.replay){
            std::shared_ptr<const contact_scene::Scene> withSteel;
            const bool handAvailable=freeRight&&frame.hand[1].valid&&frame.hand[1].palmTracked&&!frame.hand[1].fixedGrip;
            const bool steelAvailable=freeSteel&&sameReleasedItem&&drawn.accepted.valid[frame.holder];
            if(independentCase&&handAvailable){
                // The free palm is solved against this frame's fixed left
                // grip below. Publishing its raw target here would push the
                // next casing solve back through that same contact.
                pendingPalm=scene;
            }else if(independentCase&&steelAvailable){
                auto combined=std::make_shared<contact_scene::Scene>(*scene);
                const auto prior=scabbard_scene_link::link.previousPair(current,sword.carrySerial,false);
                scabbard_pair::addSteel(*combined,drawn.shown.hand[frame.holder],visualCase,visualCase,sword.carrySerial,time,prior.get());
                withSteel=std::move(combined);
            }
            const V sampledRoot=mul(position,1.f/scale);
            if(!pendingPalm)scabbard_scene_link::link.publish(current,request,captured,scene,withSteel,sword.carrySerial,false,&sampledRoot,jobTurnNow);
            if(independentCase)scene=std::make_shared<contact_scene::Scene>(*scene);
        }
        const auto publishPalm=[&](const contact_runtime::Frame& visible,bool adjusted){
            if(!pendingPalm)return;
            const auto prior=scabbard_scene_link::link.previousPair(current,sword.carrySerial,true);
            const auto paired=freePalmAgainstCase(*pendingPalm,rig,drawn.shown,visible,visualCase,sword.carrySerial,prior.get(),adjusted);
            const V sampledRoot=mul(position,1.f/scale);
            scabbard_scene_link::link.publish(current,request,captured,pendingPalm,paired,sword.carrySerial,true,&sampledRoot,jobTurnNow);
        };
        if(independentCase)
            scabbard_pair::addCasing(*scene,visualCase,(sword.contactSword.tipCm+sword.contactSword.guardCm)*.01f,
                                    sword.carrySerial,time,drawn.scene.get(),caseParts);
        contact_scene::SweptBounds tested;
        auto output=resolver.step(frame,scene,worldReady?&tested:nullptr,true);
        if(output.crossedUnresolved)++contact_control::partialQueries;
        contact_control::stage=9; // solver / final pose
        struct FinalCheck {contact_avatar::Rig rig;const contact_runtime::Frame *frame;const contact_runtime::Output *output;
            const contact_service::Request *request;const contact_scene::SweptBounds *tested;bool weapon,world,continued;
            int blockedArm=-1;contact_avatar::BlockedSkin obstruction{};
            bool worldValid()const{
                if(world)return contact_control::service.validAtCommit(captured,*request,*tested);
                return !continued||heldWorld.current(contact_control::service,*request);
            }
        };
        FinalCheck final{rig,&frame,&output,&request,&tested,weaponOn&&haveBody,worldReady,continuedWorld};
        const auto validate=+[](void *opaque,const float *finalPose,int finalCount){
            auto &v=*static_cast<FinalCheck*>(opaque);auto bodyRig=v.rig;bodyRig.pose=finalPose;bodyRig.count=finalCount;
            v.blockedArm=-1;
            return v.worldValid()&&
                (!v.weapon||contact_avatar::clearFinal(bodyRig,*v.frame,*v.output,&v.blockedArm,&v.obstruction));
        };
        const bool sameGrip=weaponOn&&shownGrip.epoch==frame.epoch&&shownGrip.time<time&&
            time-shownGrip.time<=250000000ull&&shownGrip.holder==frame.holder&&shownGrip.hands==frame.hands&&
            shownGrip.hand[frame.holder].item==frame.hand[frame.holder].item;
        // Physical IK can accept the free arm and discard its grip seed while
        // a separately swept pose still owns the visible sword. That pose can
        // continue only on the same rig, item and unbroken one-hand capture.
        const bool sameVisibleItem=sameReleasedItem&&!frame.support&&!drawn.shown.support&&
            drawn.shown.holder==frame.holder&&drawn.shown.hands==frame.hands&&
            drawn.shown.hand[frame.holder].item==frame.hand[frame.holder].item&&
            drawn.shown.epoch==frame.epoch&&drawn.shown.time<time&&time-drawn.shown.time<=100000000ull&&
            (drawn.following||drawn.accepted.valid[frame.holder]);
        const bool sameJoinedItem=sameReleasedItem&&frame.support&&drawn.shown.support&&frame.hands&&drawn.scene&&
            ((frame.gripTaken[1-frame.holder]&&drawn.shown.gripTaken[1-frame.holder])||
             (drawn.finiteManifold&&sword.twoW>.001f))&&drawn.shown.epoch==frame.epoch&&
            drawn.shown.time<time&&time-drawn.shown.time<=100000000ull;
        if(!sameVisibleItem&&!sameJoinedItem)drawn.finiteManifold=false;
        if(!sameReleasedItem||!drawn.shown.time||drawn.shown.time>=time||time-drawn.shown.time>100000000ull||
           !drawn.face.touching||drawn.face.kind!=Kind::World||drawn.face.surface!=drawn.joinedFiniteSurface)
            drawn.joinedFiniteSurface=0;
        if(!sameGrip){holdingContact=false;elbowGuided=false;}
        if(!sameGrip||!frame.support)drawn.worldSupportRemoved=false;
        // A fast turn or a new solve can place the tip entirely beyond a
        // thin face. A clear endpoint alone cannot certify that transition.
        const bool joining=sameGrip&&frame.support&&!shownGrip.support;
        if(!sameGrip||!frame.support)drawn.joinedAt=0;
        else if(joining&&!drawn.joinedAt)drawn.joinedAt=time;
        const bool useDrawnCollar=drawn.collarContact&&worldReady&&drawn.scene&&sameGrip&&
            !frame.support&&!drawn.shown.support&&drawn.shown.epoch==frame.epoch&&
            drawn.shown.holder==frame.holder&&drawn.shown.hand[frame.holder].item==frame.hand[frame.holder].item&&
            drawn.shown.time<time&&time-drawn.shown.time<=100000000ull;
        if(!useDrawnCollar)drawn.collarContact=false;
        const auto staticArmSurface=[&](uint64_t id){
            if(!id||!worldReady||!scene)return false;
            for(size_t i=0;i<scene->surfaces.size();++i){
                const auto &shape=scene->surfaces[i];
                if(!shape||shape->id!=id||shape->kind!=Kind::World)continue;
                if(shape->moving||shape->bodyHistory)return false;
                if(i<scene->motion.size()){
                    const auto &move=scene->motion[i];
                    if(!move.known||(move.translates&&length(move.translation)>.0001f)||move.awaitingSecondSample)return false;
                    for(const auto &column:move.gradient)if(length(column)>.0001f)return false;
                    if(length(move.atOrigin)>.001f)return false;
                }
                return true;
            }
            return false;
        };
        if(!sameGrip||!worldReady||!haveBody||!frame.hands||frame.support||
           drawn.shown.epoch!=frame.epoch||drawn.firstArmTime>time){
            drawn.firstArmSurface=0;drawn.firstArmTime=0;
        }
        // An early forearm response belongs to this finite static surface and this grip.
        const bool armOwnsApproach=drawn.firstArmTime<time&&time-drawn.firstArmTime<=90000000ull&&
            frame.playerBlade&&!drawn.shown.support&&staticArmSurface(drawn.firstArmSurface);
        const bool newArmSteel=armOwnsApproach&&(output.contact[frame.holder].worldWeapon||output.contact[frame.holder].worldHand)&&
             length(output.translation[frame.holder])>3.5f*recoverySeconds(time,shownGrip.time);
        bool checkTravel=holdingContact||joining||useDrawnCollar||newArmSteel;
        if(sameGrip&&!checkTravel){
            const auto &before=shownGrip.hand[frame.holder],&after=frame.hand[frame.holder];
            const float allowed=continuousTravel(time-shownGrip.time);
            checkTravel=!output.valid[frame.holder]||before.weapons!=after.weapons||
                        contact_runtime::BladeTurn(before,after).slices>1;
            for(unsigned k=0;k<after.weapons&&!checkTravel;++k)
                checkTravel=length(sub(before.weapon[k].a,after.weapon[k].a))>allowed ||
                            length(sub(before.weapon[k].b,after.weapon[k].b))>allowed;
        }
        if((sameVisibleItem&&drawn.face.touching)||checkTravel||mayRetry||drawn.impactDrive||drawn.gripReturning||drawn.finiteManifold)rawWhileHeld.assign(pose,pose+size_t(count)*16);
        const auto measureGrip=[&](contact_runtime::Frame &next){
            next.hand[0]={};next.hand[1]={};
            readHands(next,retainedPose.data(),count,nodeMatrix,scale,handOn);
            for(unsigned h=0;h<2;++h)next.hand[h].item=frame.hand[h].item;
            return contactItems.geometry(lowInterval.publication(pose),nodeMatrix,scale,next,retainedPose.data());
        };
        // A second stereo/tracking palette can move Jin between physics ticks. Every
        // sweep starting at that displayed palette needs the chest from the same time.
        std::unique_ptr<contact_scene::Scene> presentationScene;
        bool checkedPresentation=false;
        const auto sweepFromDisplayed=[&]() -> const contact_scene::Scene& {
            if(!checkedPresentation){
                checkedPresentation=true;
                if(worldReady&&drawn.scene&&drawn.shown.time>drawn.tracked.time&&drawn.shown.time<time&&time-drawn.shown.time<=100000000ull){
                    auto measured=std::make_unique<contact_scene::Scene>(*scene);
                    if(contact_avatar::useDisplayedTorso(*measured,*drawn.scene,rig.owner,drawn.shown.time,time))
                        presentationScene=std::move(measured);
                }
            }
            return presentationScene?*presentationScene:*scene;
        };
        // A second-eye or repeated palette can move the skeleton between physical samples.
        // Use the torso observed at the actual start of this blade sweep.
        const auto sweepFromShownGrip=[&]() -> const contact_scene::Scene& {
            return shownGrip.time==drawn.shown.time?sweepFromDisplayed():*scene;
        };
        contact_pose::Result applied{};
        auto displayed=frame;
        bool fitted=false;
        // A moving free arm is itself part of the collision scene. Solving the
        // grip first against an *unconstrained* forearm can carry a stationary
        // grip to the other side of that arm, or make the two single-arm
        // solutions incompatible. Sweep the pair again, yielding the incoming
        // free hand first. This only changes the displayed pose.
        const auto incomingPalm=[&]() -> bool {
            const unsigned h=frame.holder,p=1-h;
            if(!sameVisibleItem||!sameGrip||!haveBody||!handOn||!frame.weapons||!frame.playerBlade||
               !drawn.scene||!drawn.accepted.valid[p]||frame.gripTaken[p]||drawn.shown.gripTaken[p]||
               held[p].count||frame.swinging||fixedGrips||releasing||frame.support||drawn.tracked.support||
               !frame.hand[p].movable()||!frame.hand[p].palmTracked||!drawn.shown.hand[p].movable()||
               !drawn.shown.hand[p].palmTracked||!frame.hand[h].weapons||
               frame.hand[h].weapons!=drawn.shown.hand[h].weapons||drawn.tracked.hand[h].weapons!=frame.hand[h].weapons||
               output.crossedUnresolved||output.contact[h].worldWeapon||output.contact[h].worldHand||
               output.contact[p].worldHand||drawn.face.touching||!final.worldValid())return false;
            const auto &raw=frame.hand[h],&before=drawn.tracked.hand[h],&old=drawn.shown.hand[h];
            const auto &free=frame.hand[p],&was=drawn.shown.hand[p];
            const uint64_t blade=contact_runtime::heldBladeSurface(raw.item),palm=contact_runtime::palmSurface(h);
            const uint64_t arm=(1ull<<63)|(uint64_t(rig.owner)<<5)|(1u+4u*p);
            const auto touchesFreePalm=[&](const contact_runtime::Output &test){
                for(unsigned i=0;i<test.contact[h].count;++i){
                    const auto id=test.contact[h].contacts[i].surface;
                    if(id==arm||id==arm+1)return true;
                }
                for(unsigned i=0;i<test.contact[p].count;++i){
                    const auto id=test.contact[p].contacts[i].surface;
                    if(id==blade||id==palm)return true;
                }
                return false;
            };
            if(!drawn.palmAgainstGrip&&!touchesFreePalm(output)&&!touchesFreePalm(drawn.accepted)&&output.valid[h]&&output.valid[p])return false;
            const float seconds=recoverySeconds(time,drawn.shown.time);
            if(seconds<=0||seconds>.1f)return false;
            const V motion=sub(raw.wrist,before.wrist);
            const V arriving=sub(free.wrist,drawn.tracked.hand[p].wrist);
            const V priorOffset=sub(was.wrist,drawn.tracked.hand[p].wrist);
            if(!drawn.palmAgainstGrip&&length(motion)>length(arriving)+seconds*.18f)return false;
            if(!drawn.palmAgainstGrip&&length(arriving)<seconds*.012f&&length(priorOffset)<.0005f)return false;
            const V gripBase=sub(old.wrist,before.wrist);
            if(length(gripBase)>.28f||length(motion)>.07f||length(arriving)>.42f)return false;
            if(!drawn.palmAgainstGrip && output.valid[h] && output.valid[p] &&
               length(sub(output.translation[h],gripBase))<.0005f &&
               length(sub(output.translation[p],priorOffset))<.001f)return false;
            const float *start=pose;
            V base=sub(add(was.wrist,motion),free.wrist);
            if(length(base)>.65f)return false;
            contact_scene::Scene posed;
            const auto check=[&](V shift,V palmShift,contact_runtime::Frame &next,
                                 contact_runtime::GripPathContact *block=nullptr){
                contact_runtime::Output goal{};
                goal.valid[h]=goal.valid[p]=true;
                goal.translation[h]=shift;goal.translation[p]=palmShift;
                retainedPose.assign(start,start+size_t(count)*16);
                if(!workspace.apply(retainedPose.data(),count,parents,armsD,held,nodeMatrix,scale,g_armBodyA,goal,false).accepted)return false;
                next=frame;
                if(!measureGrip(next))return false;
                auto placed=rig;placed.pose=retainedPose.data();
                contact_runtime::Output both{};both.valid[h]=both.valid[p]=true;
                if(!contact_avatar::withPosedArms(placed,drawn.shown,next,sweepFromDisplayed(),posed,true)||
                   !contact_runtime::clearGripPath(drawn.shown,next,posed,worldReady?&tested:nullptr,true,false,0,false,0,0,nullptr,block)||
                   !contact_avatar::clearFinal(placed,next,both))return false;
                return final.worldValid();
            };
            contact_runtime::Frame next;
            V shift=gripBase;
            contact_runtime::GripPathContact block;
            auto accept=[&](V offset){
                std::memcpy(pose,retainedPose.data(),size_t(count)*64);
                displayed=next;applied.accepted=true;fitted=true;
                applied.moved[p]=length(offset)>.00001f;
                applied.moved[h]=length(shift)>.00001f;
                output.valid[h]=output.valid[p]=true;
                output.translation[h]=shift;output.translation[p]=offset;
                auto &grip=output.contact[h],&pad=output.contact[p];
                // An attempted correction against the unposed arm did not
                // actually happen. Count only the contact the palm made.
                for(unsigned i=0;i<grip.count;++i){
                    auto &touch=grip.contacts[i];
                    if(touch.surface==arm||touch.surface==arm+1)
                        touch.impactMasked=touch.soundMasked=touch.dragMasked=true;
                }
                grip.translation=shift;grip.valid=true;grip.constrained=applied.moved[h];
                pad.translation=offset;pad.valid=true;pad.constrained=applied.moved[p];
                if(applied.moved[p]&&block.hit.touching&&pad.count==0){
                    auto &touch=pad.contacts[pad.count++];
                    touch.surface=block.side==h?blade:block.hit.surface;
                    touch.normal=block.side==h?mul(block.hit.normal,-1.f):block.hit.normal;
                    touch.handImpact=touch.handDrag=true;touch.position=block.hit.point;
                    touch.velocity=mul(sub(arriving,motion),1.f/seconds);
                    touch.shownSlide=0;pad.nonWorldContact=true;
                }
                return true;
            };
            // As the palm leaves an edge, let it catch up at a rate in
            // metres/second. A large single-frame correction here looks like
            // a second impact even when the sweep itself is collision-free.
            const float reach=length(base);
            const float budget=length(sub(arriving,motion))+.40f*seconds;
            const V goal=mul(base,1-std::min(1.f,budget/std::max(.000001f,reach)));
            if(check(shift,goal,next,&block)){
                // On separation recover any old body correction as well as the
                // free hand. Do not keep carrying it after the obstruction ends.
                const float gap=length(shift);
                if(gap>.00001f && length(goal)<.00001f){
                    const float t=std::min(1.f,(length(motion)+seconds*1.8f)/gap);
                    const V back=mul(shift,1.f-t);
                    if(check(back,goal,next)){shift=back;return accept(goal);}
                    if(!check(shift,goal,next))return false;
                }
                return accept(goal);
            }
            if(length(base)<.00001f||(!drawn.palmAgainstGrip&&
               (!block.hit.touching||(block.hit.surface!=blade&&block.hit.surface!=palm&&
                block.hit.surface!=arm&&block.hit.surface!=arm+1))))return false;
            contact_runtime::GripPathContact fail;
            if(!check(shift,base,next,&fail)){
                // Pad orientation and elbow bend may have changed while the
                // wrist was planted. Re-establish clearance on the entry side.
                bool found=false;
                for(unsigned k=0;k<4&&canRefine();++k){
                    const auto &hit=fail.hit;
                    if(!hit.touching||!unit(hit.normal))break;
                    if(fail.side==p&&(hit.surface==blade||hit.surface==palm)){
                        const V center=add(free.palm,base);
                        float depth=dot(sub(hit.point,center),hit.normal)+free.radius+hit.supportAdjust;
                        base=add(base,mul(hit.normal,std::clamp(depth+.001f,.001f,.035f)));
                    }else if(fail.side==h&&hit.surface==arm+1){
                        base=sub(base,mul(hit.normal,std::clamp(.001f-dot(fail.materialStep,hit.normal)*(1-hit.fraction),.001f,.04f)));
                    }else if(fail.side==h&&hit.kind==Kind::Player&&hit.surface!=arm){
                        const V correction=mul(hit.normal,std::clamp(.001f-dot(fail.materialStep,hit.normal)*(1-hit.fraction),.001f,.04f));
                        shift=add(shift,correction);base=add(base,correction);
                    }else break;
                    fail={};
                    if(check(shift,base,next,&fail)){found=true;break;}
                }
                if(!found)return false;
            }
            // Retain the closest legal point on the entry side. Refit the arm
            // before every test so the elbow and fingers participate too.
            const V direction=sub(goal,base);
            float ok=0,blocked=1;
            const float span=length(direction);
            for(int i=0;i<8&&canRefine()&&(blocked-ok)*span>.00045f;++i){
                const float t=(ok+blocked)*.5f;
                if(check(shift,add(base,mul(direction,t)),next))ok=t;
                else blocked=t;
            }
            const V offset=add(base,mul(direction,ok));
            if(!check(shift,offset,next))return false;
            return accept(offset);
        };
        const bool handAnchored=incomingPalm();
        if(!handAnchored)applied=workspace.apply(pose,count,parents,armsD,held,nodeMatrix,scale,g_armBodyA,output,frame.support,validate,&final);
        if(!applied.accepted&&!weaponOn&&handOn&&worldReady&&haveBody&&drawn.scene&&final.worldValid()){
            for(unsigned h=0;h<2;++h)if(fitStrainedPalm(pose,count,held,rig,sweepFromDisplayed(),frame,output,h,fixedGrips,tested,[&]{return final.worldValid();})){
                applied.accepted=true;applied.moved[h]=true;fitted=true;break;
            }
        }
        // The resolved wrists can be reachable while the hilt or blade still
        // crosses a forearm. Keep the full grasp rigid and fit the affected elbow.
        if(!applied.accepted && output.valid[frame.holder] && final.blockedArm>=0 &&
           (frame.support?output.valid[1-frame.holder]:final.blockedArm==int(frame.holder))){
            retainedPose.assign(pose,pose+size_t(count)*16);
            auto placement=workspace.apply(retainedPose.data(),count,parents,armsD,held,nodeMatrix,scale,g_armBodyA,output,frame.support);
            if(placement.accepted && measureGrip(displayed)){
                auto placedRig=rig;placedRig.pose=retainedPose.data();
                contact_runtime::Output stay{};
                for(unsigned h=0;h<2;++h)stay.valid[h]=output.valid[h];
                if(fitGripElbows(placedRig,displayed,stay,final.blockedArm,frame.support?3u:1u<<frame.holder,scene.get(),worldReady?&tested:nullptr) && final.worldValid()){
                    std::memcpy(pose,retainedPose.data(),size_t(count)*64);
                    applied=placement;applied.moved[frame.holder]=true;fitted=true;
                }
            }
        }
        if(!applied.accepted && !frame.support && output.valid[0] && output.valid[1]){
            // One unreachable wrist must not undo an independent good arm. The
            // held blade is always checked against the other arm as actually drawn.
            const auto both=output;
            for(unsigned side : {1u,0u}){
                if(!length(both.translation[side]))continue;
                const unsigned skip=1-side;
                if(weaponOn && frame.hand[skip].weapons)continue;
                output=both;output.valid[skip]=false;output.translation[skip]={};output.contact[skip]={};
                applied=workspace.apply(pose,count,parents,armsD,held,nodeMatrix,scale,g_armBodyA,output,false,validate,&final);
                if(applied.accepted){resolver.rejectSide(skip);break;}
            }
            if(!applied.accepted)output=both;
        }
        if(applied.accepted && !fitted && elbowGuided && sameGrip && !frame.support){
            retainedPose.assign(pose,pose+size_t(count)*16);
            auto candidate=frame;
            if(measureGrip(candidate)){
                auto placedRig=rig;placedRig.pose=retainedPose.data();
                contact_runtime::Output stay{};
                for(unsigned h=0;h<2;++h)stay.valid[h]=output.valid[h];
                if(fitGripElbows(placedRig,candidate,stay,int(frame.holder),1u<<frame.holder,
                                 scene.get(),worldReady?&tested:nullptr,true) && final.worldValid()){
                    std::memcpy(pose,retainedPose.data(),size_t(count)*64);
                    displayed=candidate;applied.moved[frame.holder]=true;fitted=true;
                }
            }
        }
        if(!fitted)displayed=frame;
        if(weaponOn&&applied.accepted&&!fitted)
            for(unsigned h=0;h<2;++h)if(output.valid[h])contact_runtime::translateDrawn(displayed.hand[h],output.translation[h]);
        if(checkTravel&&!handAnchored&&applied.accepted&&(!output.valid[frame.holder]||
           !contact_runtime::clearGripPath(useDrawnCollar?drawn.shown:shownGrip,displayed,
                                          useDrawnCollar?sweepFromDisplayed():sweepFromShownGrip(),worldReady?&tested:nullptr,true,true)||
           !final.worldValid())){
            std::memcpy(pose,rawWhileHeld.data(),size_t(count)*64);applied={};
        }
        // A blocked wooden sword moves the holding arm away from its raw pose.
        // If that old arm rejected the open palm, solve the palm against the
        // forearm now on screen. Preserve the wall from its last accepted hand
        // sample and sweep both posed arms before updating either publication.
        if(applied.accepted&&sameGrip&&!frame.support&&!drawn.shown.support&&handOn&&worldReady&&drawn.scene&&
           output.valid[frame.holder]&&!output.valid[1-frame.holder]&&drawn.accepted.contact[1-frame.holder].worldHand&&
           contactItems.has(frame.holder,contact_items::TrainingSword)){
            const unsigned h=frame.holder,free=1-h;
            retainedPose.assign(pose,pose+size_t(count)*16);
            auto posed=frame;
            if(measureGrip(posed)){
                auto actual=std::make_shared<contact_scene::Scene>();
                if(contact_avatar::withPosedArms(rig,drawn.shown,posed,*scene,*actual)){
                    auto oldRaw=drawn.tracked,oldShown=drawn.shown,separate=posed;
                    for(auto sample:{&oldRaw,&oldShown,&separate}){
                        sample->weapons=false;
                        sample->hand[h].fixedGrip=true;
                    }
                    static contact_runtime::Resolver checked;checked.reset();
                    checked.publish(oldRaw,oldShown,drawn.accepted,true,false,drawn.scene->time);
                    auto solved=checked.step(separate,actual,&tested,true);
                    solved.valid[h]=false;
                    if(solved.valid[free]&&workspace.apply(retainedPose.data(),count,parents,armsD,held,nodeMatrix,scale,g_armBodyA,solved,false).accepted&&measureGrip(posed)){
                        contact_runtime::Output stay{};stay.valid[h]=stay.valid[free]=true;
                        auto placed=rig;placed.pose=retainedPose.data();int obstacle=-1;
                        const bool bodyOkay=contact_avatar::clearFinal(placed,posed,stay,&obstacle)||
                            (obstacle>=0&&fitGripElbows(placed,posed,stay,obstacle,1u<<free,scene.get(),&tested));
                        if(bodyOkay&&contact_avatar::withPosedArms(rig,drawn.shown,posed,*scene,*actual)&&
                           contact_runtime::clearGripPath(drawn.shown,posed,*actual,&tested,true,false)&&final.worldValid()){
                            std::memcpy(pose,retainedPose.data(),size_t(count)*64);displayed=posed;fitted=true;
                            applied.moved[free]=true;output.valid[free]=true;output.translation[free]=solved.translation[free];
                            output.contact[free]=solved.contact[free];
                        }
                    }
                }
            }
        }
        bool retained=false,glanced=false,keptFreeContact=false, guidedHilt=false;
        contact_constraints::Hit stop;bool arcOnly=false;
        if(!applied.accepted&&sameGrip)
            contact_runtime::firstWorldStop(shownGrip,frame,*scene,worldReady?&tested:nullptr,stop,&arcOnly);
        // A tracked grip can be clear of a wall only because it is inside the
        // avatar. Also sweep its previous body correction with the controller.
        // This is only a contact hint. Placement still has to pass every check.
        bool bodyAtWall=false;
        if(!applied.accepted && !stop.touching && sameGrip && holdingContact && worldReady &&
           sameReleasedItem && frame.support==shownGrip.support && drawn.tracked.time==shownGrip.time){
            auto carried=frame;
            const V offset=sub(shownGrip.hand[frame.holder].wrist,drawn.tracked.hand[frame.holder].wrist);
            if(length(offset)>.001f){
                contact_runtime::translateDrawn(carried.hand[frame.holder],offset);
                if(frame.support)contact_runtime::translateDrawn(carried.hand[1-frame.holder],offset);
                contact_runtime::firstWorldStop(shownGrip,carried,*scene,&tested,stop,&arcOnly);
                bodyAtWall=stop.touching&&stop.kind==Kind::World;
            }
        }
        const bool followTurn=arcOnly||(holdingContact&&drawn.angularSurface&&drawn.angularSurface==stop.surface);
        // Near the hilt, constraining just the holder can move its forearm into
        // the approaching or releasing palm. Reuse both last displayed arms if
        // they still clear the body and scenery. Preserve their actual prior
        // grip state so an approaching free hand retains every collision check.
        const bool plantedWood=weaponOn&&sameGrip&&!frame.support&&haveBody&&handOn&&worldReady&&
            holdingContact&&stop.touching&&stop.kind==Kind::World&&contactItems.has(frame.holder,contact_items::TrainingSword);

const bool worldArmEligible=worldReady&&sameGrip&&haveBody&&frame.playerBlade&&!frame.support&&!drawn.shown.support&&
            hasBladeFace(frame)&&!frame.gripTaken[1-frame.holder]&&!drawn.shown.gripTaken[1-frame.holder]&&
            drawn.shown.epoch==frame.epoch&&drawn.shown.time&&drawn.shown.time<time&&time-drawn.shown.time<=100000000&&
            frame.hand[frame.holder].weapons>0&&(drawn.finiteManifold||
            (frame.hands&&time-drawn.shown.time<22000000ull&&!lowInterval.replay&&!lowInterval.final));
        const bool releasedPalm=drawn.joinedFiniteSurface&&frame.playerBlade&&frame.hands&&frame.holder<2&&
            !frame.support&&!frame.gripTaken[1-frame.holder]&&drawn.face.touching&&drawn.face.kind==Kind::World&&
            drawn.face.surface==drawn.joinedFiniteSurface;
        const auto keepArmOutside=[&](float* current,contact_runtime::Frame &proposed,unsigned h,bool joined)->bool {
        if(!current||h>1||(joined?(!sameJoinedItem&&!releasedPalm):!worldArmEligible))return false;
    const auto &before=drawn.shown.hand[h],&after=proposed.hand[h];
    if(!before.elbowTracked||!after.elbowTracked||!before.valid||!after.valid)return false;
    const V oldS=add(before.wrist,before.reach.center),oldE=before.elbow,oldW=before.wrist;
    V S=add(after.wrist,after.reach.center),E=after.elbow,W=after.wrist;
    V axis{};if(!contact_geometry::normal(sub(W,S),axis))return false;
    const V C=add(S,mul(axis,dot(sub(E,S),axis))),A=sub(E,C),B=contact_geometry::cross(axis,A);
    if(length(A)<.0005f)return false;
    const auto &world=sweepFromDisplayed();
    contact_constraints::Sweep paths[26];contact_constraints::Hit hits[26];V relativeSkin[26]{};
    const auto sweep=[&](V target,float extra)->bool {
        const V from[]={oldS,oldE,oldW},to[]={S,target,W};
        unsigned index=0;
        for(unsigned segment=0;segment<2;++segment){
            const auto av=sub(from[segment+1],from[segment]),bv=sub(to[segment+1],to[segment]);
            const float lengthM=std::max(length(av),length(bv));V a{},b{};
            if(lengthM<.05f||!contact_geometry::normal(av,a)||!contact_geometry::normal(bv,b))return false;
            const float sag=lengthM*(1.f-std::sqrt(std::max(0.f,(1.f+dot(a,b))*.5f)));
            const float radius=std::hypot(lengthM*(segment?contact_avatar::forearmRadiusRatio:.18f),lengthM/24)+sag+extra;
            V skin{};
            if(joined){
                const float ratio=std::hypot(segment?contact_avatar::forearmRadiusRatio:.18f,1.f/24);
                const float turn=std::acos(std::clamp(dot(a,b),-1.f,1.f));
                skin={length(av)*ratio,length(bv)*ratio,.5f*lengthM*turn*turn+std::fabs(length(av)-length(bv))*turn};
            }
            for(unsigned k=0;k<=12;++k){const float t=k/12.f;
                if(joined)relativeSkin[index]={skin.x,skin.y,skin.z*t};
                paths[index++]={add(from[segment],mul(av,t)),add(to[segment],mul(bv,t)),radius,Part::Hand,drawn.shown.time,time};
            }
        }
        contact_scene::QueryContext ctx{&world,frame.epoch,time,true,false};
        ctx.externalOnly=true;ctx.handMask=1u<<h;ctx.tested=&tested;
        if(joined)ctx.joinedArmSkin=relativeSkin;
        return contact_scene::query(&ctx,paths,26,hits);
    };
    if(!sweep(E,0))return false;
    uint64_t surfaceID=0;
    bool ownArm=!joined&&armOwnsApproach;
    if(!joined&&!ownArm&&frame.hands&&time-drawn.shown.time<22000000ull&&!lowInterval.replay&&!lowInterval.final) {
        for(unsigned i=0;i<26;++i) {
            const auto &hit=hits[i];
            if(!hit.touching||hit.kind!=Kind::World||!unit(hit.normal)||length(hit.surfaceVelocity)>.001f)continue;
            const V dir=sub(paths[i].to,paths[i].from);
            if(dot(dir,hit.normal)>=-.0001f)continue;
            const auto id=std::find_if(world.surfaces.begin(),world.surfaces.end(),[&](const auto& shape){
                return shape&&shape->kind==Kind::World&&shape->id==hit.surface;
            });
            if(id==world.surfaces.end()||!staticArmSurface(hit.surface))continue;
            const float reach=length(sub(before.wrist,hit.point))+before.radius;
            if(!(*id)->bendsNear(sub(hit.point,world.origin),hit.normal,reach))continue;
            surfaceID=hit.surface;break;
        }
        if(surfaceID) {
            auto outside=drawn.shown,requested=frame;
            const float forearm=length(sub(after.elbow,after.wrist))*contact_avatar::forearmRadiusRatio;
            for(unsigned k=0;k<outside.hand[h].weapons;++k)outside.hand[h].weapon[k].radius+=forearm;
            for(unsigned k=0;k<requested.hand[h].weapons;++k)requested.hand[h].weapon[k].radius+=forearm;
            contact_constraints::Hit metalStop;
            ownArm=!contact_runtime::firstWorldStop(outside,requested,world,&tested,metalStop);
        }
    }
    if(!joined&&!ownArm&&!drawn.finiteManifold)return false;
    const auto rememberArm=[&](){
        if(!ownArm)return;
        if(surfaceID)drawn.firstArmSurface=surfaceID;
        drawn.firstArmTime=time;
    };
    V steelN{};float steelMinimum=0;bool needsSteel=false;const auto resolveArmWrist=[&](bool retry){
        unsigned h=frame.holder;
        struct Limit{float e,w,minimum;V n;};Limit limits[27]{};unsigned n=0;V nextE=E,nextW=W;
        const float upper=length(sub(E,S)),lower=length(sub(W,E));if(upper<.05f||lower<.05f)return false;
        for(unsigned i=0;i<26;++i){
            const auto& q=hits[i];if(!q.touching)continue;
            if(q.kind!=Kind::World||!unit(q.normal)||length(q.surfaceVelocity)>.001f)return false;
            const float t=(i%13)/12.f,en=i<13?t:1-t,wn=i<13?0:t;
            if(en*en+wn*wn<.0001f)return false;
            const float gap=paths[i].radius+.002f-dot(sub(paths[i].to,q.point),q.normal);
            if(gap>.00005f)limits[n++]={en,wn,gap,q.normal};
        }
        if(!n)return false;
        if(retry)limits[n++]={0.f,1.f,steelMinimum,steelN};

        const auto corners=[](const contact_runtime::Hand& hand,unsigned k,unsigned j){
            const auto& panel=hand.weapon[k];
            return add(j&2?panel.b:panel.a,mul(panel.halfWidth,j&1?1.f:-1.f));
        };
        if(before.weapons!=after.weapons||before.weapons!=frame.hand[h].weapons||
           before.weapons!=drawn.tracked.hand[h].weapons)return false;
        float rawDistance=0;
        for(unsigned k=0;k<before.weapons;++k)for(unsigned j=0;j<4;++j)
            rawDistance=std::max(rawDistance,length(sub(corners(frame.hand[h],k,j),corners(drawn.tracked.hand[h],k,j))));
        const float maxMove=rawDistance+3.5f*recoverySeconds(time,drawn.tracked.time);
        const float wrCost=.14f;
        for(int iteration=0;iteration<12;++iteration){
            for(unsigned j=0;j<n;++j){const auto &c=limits[j];
                const float margin=c.minimum-dot(add(mul(sub(nextE,E),c.e),mul(sub(nextW,W),c.w)),c.n);
                if(margin>0){
                    const float gain=margin/(c.e*c.e+wrCost*c.w*c.w);nextE=add(nextE,mul(c.n,c.e*gain));nextW=add(nextW,mul(c.n,wrCost*c.w*gain));
                }
            }
            for(unsigned k=0;k<before.weapons;++k)for(unsigned j=0;j<4;++j){
                const V delta=add(sub(nextW,W),sub(corners(after,k,j),corners(before,k,j)));
                const float dist=length(delta);
                if(dist>maxMove)nextW=add(nextW,mul(delta,maxMove/dist-1.f));
            }
            V u{},d{};if(!contact_geometry::normal(sub(nextE,S),u))return false;nextE=add(S,mul(u,upper));
            if(!contact_geometry::normal(sub(nextW,nextE),d))return false;nextW=add(nextE,mul(d,lower));
        }
        const V shift=sub(nextW,W);
        const auto& target=frame.hand[h];
        const float budget=length(sub(target.wrist,drawn.tracked.hand[h].wrist))+3.5f*recoverySeconds(time,drawn.shown.time);
        if(length(sub(add(W,shift),before.wrist))>budget+.001f)return false;
        static std::vector<float> adjusted; adjusted.assign(current,current+16*size_t(count));
        contact_runtime::Output delta{};delta.valid[h]=true;delta.translation[h]=shift;
        if(!workspace.apply(adjusted.data(),count,parents,armsD,held,nodeMatrix,scale,g_armBodyA,delta,false).accepted)return false;
        auto measured=frame;
        if(!measureDrawn(measured,pose,adjusted.data(),count,nodeMatrix,scale,fixedGrips))return false;
        {
            auto const& altered=measured.hand[h];
            auto newS=add(altered.wrist,altered.reach.center);V a{};if(!contact_geometry::normal(sub(altered.wrist,newS),a))return false;
            const V to=sub(nextE,newS),from=sub(altered.elbow,newS);
            V u{},v{};if(!contact_geometry::normal(sub(from,mul(a,dot(a,from))),u)||!contact_geometry::normal(sub(to,mul(a,dot(a,to))),v))return false;
            float angle=std::atan2(dot(a,contact_geometry::cross(u,v)),dot(u,v));
            if(std::fabs(angle)>.001f){
                contact_pose::Workspace::ElbowBend bend;if(!workspace.prepareBend(adjusted.data(),count,parents,armsD[h],bend))return false;
                static std::vector<float> rolled;rolled.assign(adjusted.begin(),adjusted.end());bend.setAngle(rolled.data(),adjusted.data(),angle);
                if(!measureDrawn(measured,pose,rolled.data(),count,nodeMatrix,scale,fixedGrips))return false;
                adjusted.swap(rolled);
            }
        }
        for(unsigned k=0;k<before.weapons;++k)for(unsigned j=0;j<4;++j)
            if(length(sub(corners(measured.hand[h],k,j),corners(before,k,j)))>maxMove+.0005f)return false;
        const auto& hand=measured.hand[h];auto checkRig=rig;checkRig.pose=adjusted.data();
        contact_runtime::Output both{};both.valid[0]=both.valid[1]=true;contact_scene::Scene merged;

        int chosenPart=-1;contact_avatar::BlockedSkin obstruction{};
        bool bOK=contact_avatar::clearFinal(checkRig,measured,both,&chosenPart,&obstruction);
        bool sceneOK=bOK&&contact_avatar::withPosedArms(checkRig,drawn.shown,measured,world,merged);
        contact_runtime::GripPathContact bad{};bool pathOK=sceneOK&&contact_runtime::clearGripPath(drawn.shown,measured,merged,&tested,true,false,0,false,0,0,nullptr,&bad);
        if(!pathOK){
            contact_constraints::Hit strike;bool hasWorld=sceneOK&&contact_runtime::firstWorldStop(drawn.shown,measured,merged,&tested,strike);
            if(!retry&&hasWorld&&bad.side==h&&bad.part==Part::Weapon&&bad.hit.kind==Kind::World&&unit(strike.normal)){needsSteel=true;steelN=strike.normal;steelMinimum=.0015f-contact_blade_anchor::faceGap(after,strike); }
            return false;
        }
        auto previousS=S,previousW=W;S=add(hand.wrist,hand.reach.center); W=hand.wrist;
        if(!sweep(hand.elbow,0)){S=previousS;W=previousW;return false;}
        bool clear=true;for(auto const& v:hits)clear=clear&&!v.touching;
        S=previousS;W=previousW;
        if(!clear||!final.worldValid())return false;
        std::memcpy(current,adjusted.data(),sizeof(float)*16*size_t(count));
        proposed=measured;
        return true;
    };
    if(ownArm&&(resolveArmWrist(false)||(needsSteel&&resolveArmWrist(true)))){rememberArm();return true;}
    if(!joined&&!sweep(E,0))return false;

    struct Limit{float c,b,need;};
    Limit planes[26]{};int n=0;
    for(unsigned i=0;i<26;++i)if(hits[i].touching){
        const auto &hit=hits[i];if(hit.kind!=Kind::World||!unit(hit.normal))return false;
        const float weight=(i<13?i:25-i)/12.f;
        if(weight<.001f)return false;
        const float ca=weight*dot(A,hit.normal),sb=weight*dot(B,hit.normal);
        const float missing=paths[i].radius+(joined?hit.supportAdjust:0.f)+.0025f-dot(sub(paths[i].to,hit.point),hit.normal);
        planes[n++]={ca,sb,ca+missing};
    }
    if(!n)return joined;
    const auto allowed=[&](float a){for(int k=0;k<n;k++){
        const auto &q=planes[k];
        if(q.c*std::cos(a)+q.b*std::sin(a)<q.need-.000025f)return false;
    }return true;};
    // Each witnessed capsule sample is a half-space on an elbow circle.
    // The nearest feasible point is at one of their analytic boundary roots.
    float best=9.f;
    for(int i=0;i<n;++i){
        const auto &q=planes[i];const float magnitude=std::hypot(q.c,q.b);
        if(magnitude<.000001f||q.need>magnitude+.000025f)return false;
        const float mid=std::atan2(q.b,q.c),side=std::acos(std::clamp(q.need/magnitude,-1.f,1.f));
        for(float a:{mid-side,mid+side}){
            a=std::remainder(a,6.28318531f);
            if(std::fabs(a)<std::fabs(best)&&std::fabs(a)<1.7f&&allowed(a))best=a;
        }
    }
    if(best==9.f)return false;
    const auto goal=add(C,add(mul(A,std::cos(best)),mul(B,std::sin(best))));
    const float input=length(sub(frame.hand[h].wrist,drawn.tracked.hand[h].wrist));
    if(length(sub(goal,oldE))>std::max(.015f,input*2.5f+.020f))return false;
    contact_pose::Workspace::ElbowBend bend;
    static std::vector<float> adjusted;
    if(!workspace.prepareBend(current,count,parents,armsD[h],bend))return false;
    adjusted.assign(current,current+16*size_t(count));bend.setAngle(adjusted.data(),current,best);
    auto measured=frame;
    if(!measureDrawn(measured,pose,adjusted.data(),count,nodeMatrix,scale,fixedGrips))return false;
    const auto &arm=measured.hand[h];
    if(length(sub(arm.elbow,goal))>.001f||length(sub(arm.wrist,W))>.0005f||
       length(sub(measured.hand[1-h].wrist,proposed.hand[1-h].wrist))>.0005f)return false;
    
    if(!sweep(arm.elbow,0.f))return false;
    for(const auto &hit:hits)if(hit.touching)return false;
    auto proof=rig;proof.pose=adjusted.data();contact_runtime::Output both{};both.valid[0]=both.valid[1]=true;
    if(!contact_avatar::clearFinal(proof,measured,both)||!final.worldValid())return false;
    std::memcpy(current,adjusted.data(),sizeof(float)*16*size_t(count));
    proposed=measured;
    rememberArm();return true;
};

        bool manifoldSelected=false;
        const auto manifoldGrip=[&]()->bool{
            if((!sameGrip&&!drawn.finiteManifold)||!worldReady||!haveBody||!hasBladeFace(frame)||((frame.support||drawn.shown.support)&&!sameJoinedItem)||
               !drawn.scene||!frame.playerBlade||drawn.shown.epoch!=frame.epoch||drawn.shown.time>=time||
               time-drawn.shown.time>100000000ull||(!checkTravel&&!drawn.finiteManifold)||rawWhileHeld.size()!=size_t(count)*16)return false;

            const unsigned h=frame.holder;
            const auto &old=drawn.shown.hand[h],&raw=frame.hand[h],&oldRaw=drawn.tracked.hand[h];
            if(!old.valid||!raw.valid||old.item!=raw.item||old.weapons!=raw.weapons||old.weapons==0||
               (frame.hands&&!old.palmTracked)||(!sameJoinedItem&&(frame.gripTaken[1-h]||drawn.shown.gripTaken[1-h])))return false;
            const auto &last=drawn.following?visualPose:appliedPose;
            const float *oldNode=drawn.following?visualNode:appliedNode;
            if(last.size()!=size_t(count)*16)return false;
            auto area=tested;contact_constraints::Hit hit;
            const bool wall=contact_runtime::firstWorldStop(drawn.shown,frame,sweepFromDisplayed(),&area,hit)&&
                hit.touching&&hit.kind==Kind::World&&unit(hit.normal)&&length(hit.surfaceVelocity)<.001f;
            if(wall){
                const auto &actual=sweepFromDisplayed();
                const V local=sub(hit.point,actual.origin);
                const float reach=length(sub(old.wrist,hit.point))+old.radius;
                const auto it=std::find_if(actual.surfaces.begin(),actual.surfaces.end(),[&](const auto &s){
                    return s&&s->id==hit.surface&&s->kind==Kind::World;
                });
                // Flat support already has a continuous slide. Rigid rotation
                // around an obstacle is needed when another face or edge is within reach.
                if(it==actual.surfaces.end()||!(*it)->bendsNear(local,hit.normal,reach)){
                    drawn.finiteManifold=false;
                    return false;
                }
            }
            if(!wall&&!drawn.finiteManifold)return false;
            if(!sameJoinedItem&&(contact_blade_drive::handOnHilt(frame)||contact_blade_drive::handOnHilt(drawn.shown)))return false;
            // Rigid velocity about the displayed wrist. Only material that reaches a
            // measured, finite surface can remove motion from the controller spring.
            const auto maxTravel=[](const contact_runtime::Hand &a,const contact_runtime::Hand &b){
                float farthest=length(sub(a.wrist,b.wrist));
                for(unsigned i=0;i<a.weapons;++i){
                    const V width=sub(a.weapon[i].halfWidth,b.weapon[i].halfWidth);
                    for(const V p:{sub(a.weapon[i].a,b.weapon[i].a),sub(a.weapon[i].b,b.weapon[i].b)})
                        farthest=std::max({farthest,length(add(p,width)),length(sub(p,width))});
                }return farthest;
            };
            const float input=maxTravel(raw,oldRaw); const float dt=recoverySeconds(time,drawn.shown.time);
            const bool sliding=!frame.support&&wall&&drawn.face.touching&&hit.surface==drawn.face.surface&&input<dt*1.4f&&dt>0&&
                               !frame.swinging&&!drawn.impactDrive&&!drawn.driven&&staticArmSurface(hit.surface);
            const float catchUp=sliding?std::min(3.5f*dt,.45f*input+.22f*dt):3.5f*dt;
            const float error=maxTravel(old,raw), budget=input+catchUp;
            if(error<.0001f||budget<.00001f)return false;
            if(sameJoinedItem&&!drawn.finiteManifold&&drawn.joinedFiniteSurface!=hit.surface){
                // Bound either complete hand around the holding wrist. A finite
                // contact made only by the distant blade keeps the usual response.
                float radius=0;
                for(const auto *state:{&drawn.shown,&frame}){
                    const V grip=state->hand[h].wrist;
                    for(const auto &hand:state->hand)radius=std::max(radius,
                        length(sub(hand.palm,grip))+std::max(hand.shape.bound,hand.radius));
                }
                const auto &geometry=sweepFromDisplayed();
                const V from=sub(old.wrist,geometry.origin),to=sub(raw.wrist,geometry.origin);
                const bool possible=std::any_of(geometry.surfaces.begin(),geometry.surfaces.end(),[&](const auto &surface){
                    if(!surface||surface->kind!=Kind::World)return false;
                    if(surface->form!=contact_scene::Form::Mesh||surface->traceSolid)return true;
                    return surface->mesh.intersectsPath(from,to,radius+budget);
                });
                if(!possible)return false;
            }
            const auto angular=contact_runtime::BladeTurn(old,raw);
            const auto differential=[&](const fbik::Rot &r){
                V axis{r.m[7]-r.m[5],r.m[2]-r.m[6],r.m[3]-r.m[1]};
                const float s=.5f*length(axis),c=std::clamp((r.m[0]+r.m[4]+r.m[8]-1)*.5f,-1.f,1.f);
                if(s>=.0001f)return mul(axis,.5f*std::atan2(s,c)/s);
                if(c>=0.f)return mul(axis,.5f);
                // At a half turn the antisymmetric matrix vanishes. Choose the
                // longest column of R+I, whose direction is the true rotation axis.
                unsigned dominant=0;
                if(r.m[4]>r.m[0])dominant=1;
                if(r.m[8]>r.m[4*dominant])dominant=2;
                V stable{r.m[dominant],r.m[3+dominant],r.m[6+dominant]};
                stable[dominant]+=1.f;
                if(!contact_geometry::normal(stable,stable))return V{};
                if(dot(stable,axis)<0)stable=mul(stable,-1);
                return mul(stable,std::atan2(s,c));
            };
            const auto angularStep=[](V axis){
                const float a=length(axis);if(a<.000001f)return fbik::Rot{{1,0,0,0,1,0,0,0,1}};
                axis=mul(axis,1/a);return fbik::axisAngle(&axis.x,a);
            };
            float moment=0;unsigned materialPoints=0;
            for(unsigned i=0;i<old.weapons;++i)if(!old.weapon[i].gripHardware){
                for(V q:{old.weapon[i].a,old.weapon[i].b}){const V r=sub(q,old.wrist);moment+=dot(r,r);++materialPoints;}
            }
            if(!materialPoints)return false;
            // A hand-held sword is driven at its handle. The radius of its
            // measured grasp weights how much a hit translates or turns that grasp.
            float handLever=old.radius;
            for(unsigned i=0;i<old.weapons;++i)if(old.weapon[i].gripHardware){
                const auto &p=old.weapon[i];float distance=length(sub(p.b,p.a));
                handLever=std::max(handLever,std::min(.5f*distance,p.radius+length(p.halfWidth)));
            }
            const float invI=1.f/std::max(.0001f,handLever*handLever);
            const float span=std::max(maxTravel(old,raw),length(sub(raw.wrist,old.wrist))+angular.angle*angular.reach);
            const float fraction=std::min(1.f,budget/std::max(.00001f,span));
            const V errorWrist=sub(raw.wrist,old.wrist);const float wristGap=length(errorWrist);
            const float wristLimit=length(sub(raw.wrist,oldRaw.wrist))+catchUp;
            V shift=mul(errorWrist,std::min(1.f,wristLimit/std::max(.00001f,wristGap)));
            V spin=mul(differential(angular.rotation),fraction);

            // A second edge/corner contact is acquired only by an actual shape sweep.
            struct Face{contact_constraints::Hit hit;contact_blade_anchor::Station material;float fraction=1.f;};
            Face faces[3]{};unsigned n=0;
            if(wall&&contact_blade_anchor::nearest(old,raw,hit,faces[0].material)){faces[0].hit=hit;++n;}
            const auto predict=[&](){
                const auto turn=angularStep(spin);
                return contact_blade_drive::place(old,turn,add(old.wrist,shift));
            };
            for(unsigned shape=0;shape<3;++shape){
                for(unsigned iter=0;iter<3;++iter)for(unsigned k=0;k<n;++k){
                    const auto &stop=faces[k].hit;const auto &point=faces[k].material;
                    const auto candidate=predict();const float t=faces[k].fraction;
                    const V initial=contact_blade_drive::material(old,point);
                    const V lever=contact_runtime::BladeTurn::rotate(angularStep(mul(spin,t)),sub(initial,old.wrist));
                    const V surface=add(add(old.wrist,mul(shift,t)),lever),grad=contact_geometry::cross(lever,stop.normal);
                    const float radial=length(lever);const float sweepRound=radial*(1.f-std::cos(.5f*t*length(spin)));
                    const float needed=candidate.weapon[point.piece].radius+.0005f+std::min(.0005f,sweepRound)-dot(sub(surface,stop.point),stop.normal);
                    const float missing=needed/t;
                    if(missing>0.f){
                        const float lambda=missing/(1.f+invI*dot(grad,grad));
                        shift=add(shift,mul(stop.normal,lambda));spin=add(spin,mul(grad,lambda*invI));
                    }
                }

                // With a moving shoulder, the next physics tick may exhaust
                // the arm's remaining reach before the wrist can get around
                // this corner. Drive the current wrist along the measured face
                // while a reachable configuration still exists.
                if(wall && n && haveBody) {
                    const V shoulderNow=add(raw.wrist,raw.reach.center);
                    const V shoulderBefore=add(oldRaw.wrist,oldRaw.reach.center);
                    const V arm=sub(add(old.wrist,shift),shoulderNow);
                    V out;
                    if(contact_geometry::normal(arm,out)){
                        const float growth=std::max(0.f,-dot(out,sub(shoulderNow,shoulderBefore)));
                        const float window=2.f*raw.radius/3.5f;
                        const float reserve=std::min(.05f*raw.reach.radius,growth*std::max(dt,window)/dt);
                        const float excess=length(arm)-(raw.reach.radius-reserve);
                        if(growth>.0001f&&excess>0){
                            V move=mul(out,-1.f);
                            for(unsigned iter=0;iter<3;++iter)for(unsigned k=0;k<n;++k){
                                const V normal=faces[k].hit.normal;
                                const float into=dot(move,normal);
                                if(into<0.f)move=sub(move,mul(normal,into));
                            }
                            const float gain=-dot(move,out);
                            if(gain>.001f)shift=add(shift,mul(move,std::min(budget,excess/gain)));
                        }
                    }
                }
                if(shape==2||!n)break;
                auto chosen=drawn.shown;chosen.time=time;chosen.hand[h]=predict();
                contact_constraints::Hit additional{};
                if(!contact_runtime::firstWorldStop(drawn.shown,chosen,sweepFromDisplayed(),&area,additional)||!additional.touching||
                   additional.kind!=Kind::World||!unit(additional.normal)||!contact_blade_anchor::nearest(old,chosen.hand[h],additional,faces[n].material))break;
                // Different stations on one finite face have different angular
                // leverage. Keep the actual CCD witness and the time it touches.
                faces[n].hit=additional;faces[n].fraction=std::clamp(additional.fraction,.28f,1.f);++n;
            }
            const auto shoulder=add(raw.wrist,raw.reach.center);
            const auto requested=predict();const float wantedStep=maxTravel(old,requested);
            const float wantedReach=length(sub(requested.wrist,shoulder));
            bool collarFit=false;
            if(sameJoinedItem){
                const float possible=length(shift)+angular.reach*length(spin);
                if(possible>budget){const float f=budget/possible;shift=mul(shift,f);spin=mul(spin,f);}
            }else if(wantedStep>budget+.001f||wantedReach>raw.reach.radius+.0004f){
                // Translation and rotation share one material-motion budget.
                // Truncating a rigid sweep also preserves its start and ownership.
                float minT=0,maxT=1;
                const float span=length(shift)+angular.reach*length(spin);
                if(span>budget)maxT=budget/span;
                const V arm=sub(old.wrist,shoulder);
                const float a=dot(shift,shift),b=dot(arm,shift),c=dot(arm,arm)-raw.reach.radius*raw.reach.radius;
                if(a>1e-9f){
                    const float disc=b*b-a*c;if(disc<0&&c>0)maxT=-1;
                    if(disc>=0){const float scale=std::sqrt(disc);minT=std::max(0.f,(-b-scale)/a);maxT=std::min(maxT,(-b+scale)/a);}
                }else if(c>0)maxT=-1;
                if(maxT<minT||maxT<=0){
                    if(!wall||c<=0.f)return false;
                    if(applied.accepted){
                        auto incumbent=frame;
                        if(!measureDrawn(incumbent,pose,pose,count,nodeMatrix,scale,fixedGrips)||
                           maxTravel(old,incumbent.hand[h])<=budget+.001f)return false;
                    }
                    collarFit=true;
                    maxT=std::min(1.f,budget/std::max(.00001f,span));
                }
                shift=mul(shift,maxT);spin=mul(spin,maxT);
            }
            const auto turn=angularStep(spin);
            const auto estimate=predict();const float step=maxTravel(old,estimate);
            if(step>budget+.001f||(!sameJoinedItem&&!collarFit&&length(sub(estimate.wrist,shoulder))>raw.reach.radius+.0004f))return false;
            const auto worldCarrier=[&](const fbik::Rot &rotation,V wrist,float *matrix){
                std::memcpy(matrix,oldNode,64);
                for(unsigned row=0;row<3;++row){
                    const V original{oldNode[4*row],oldNode[4*row+1],oldNode[4*row+2]};
                    const V axis=contact_runtime::BladeTurn::rotate(rotation,original);
                    for(unsigned col=0;col<3;++col)matrix[4*row+col]=axis[col];
                }
                const V originM=mul(V{oldNode[12],oldNode[13],oldNode[14]},1.f/scale);
                const V translated=add(wrist,contact_runtime::BladeTurn::rotate(rotation,sub(originM,old.wrist)));
                for(unsigned k=0;k<3;++k)matrix[12+k]=translated[k]*scale;
            };
            float carrier[16];
            worldCarrier(turn,estimate.wrist,carrier);
            std::vector<float> pivotedCollar;
            const float *sourcePose=rawWhileHeld.data();
            if(collarFit){
                const auto &arm=armsD[h];contact_pose::Basis model;
                if(arm.clav<0||arm.clav>=count||arm.sh<0||arm.sh>=count||arm.nSub[0]<=0||arm.nSub[0]>fbik::MAXSUB||
                   !model.set(nodeMatrix,scale))return false;
                bool coversShoulder=false;
                for(int i=0;i<arm.nSub[0];++i){
                    const unsigned j=arm.sub[0][i];
                    if(j>=unsigned(count)||int(j)==armsD[1-h].sh)return false;
                    if(int(j)==arm.sh)coversShoulder=true;
                }
                if(!coversShoulder)return false;
                const auto joint=[&](int k){const float *p=sourcePose+16*size_t(k)+12;return V{p[0],p[1],p[2]};};
                const V clav=joint(arm.clav),radial=sub(joint(arm.sh),clav);
                const V target=add(radial,model.modelVector(sub(estimate.wrist,shoulder)));
                const float dist=length(target),bone=length(radial),reach=raw.reach.radius*.997f/model.metres(1);
                if(dist<.0001f||bone<.0001f||dist>bone+reach)return false;
                if(length(sub(target,radial))>reach){
                    const V axis=mul(target,1.f/dist);
                    const float plane=(bone*bone+dist*dist-reach*reach)/(2*dist);
                    const float arc2=bone*bone-plane*plane;if(arc2<0)return false;
                    V tangent=sub(radial,mul(axis,dot(axis,radial)));
                    if(!contact_geometry::normal(tangent,tangent))return false;
                    const V updated=add(mul(axis,plane),mul(tangent,std::sqrt(arc2)));
                    const float offset=model.metres(length(sub(updated,radial)));
                    const V lastShoulder=add(oldRaw.wrist,oldRaw.reach.center);
                    const V priorCuff=add(old.wrist,old.reach.center);
                    const V currentCuff=add(shoulder,model.worldVector(sub(updated,radial)));
                    if(offset>model.metres(bone)*.145f||length(sub(currentCuff,priorCuff))>
                        length(sub(shoulder,lastShoulder))+input)return false;
                    pivotedCollar.assign(sourcePose,sourcePose+16*size_t(count));
                    const auto clavTurn=fbik::arc(&radial.x,&updated.x);
                    fbik::moveSet(pivotedCollar.data(),arm.sub[0],arm.nSub[0],clavTurn,&clav.x);
                    sourcePose=pivotedCollar.data();
                }
            }
            const auto joinedBones=[&](std::vector<float>& out,V wrist,const fbik::Rot& fromShown,const V* handContact=nullptr)->bool{
                // Map this actual pair of calibrated grips to one rigid sword transform.
                const auto candidate=contact_blade_drive::place(old,fromShown,wrist);
                const auto turnTo=contact_runtime::BladeTurn(raw,candidate);
                if(!turnTo.measured)return false;
                const V constraint=handContact?*handContact:(wall?hit.normal:(drawn.face.touching?drawn.face.normal:V{0,0,1}));
                return workspace.pivotGrasp(out,sourcePose,count,parents,armsD,held,h,true,nodeMatrix,scale,
                                           g_armBodyA,turnTo.rotation,constraint,0,&wrist);
            };
            bool bones=sameJoinedItem?joinedBones(retainedPose,estimate.wrist,turn):
                workspace.retainWorldGrasp(retainedPose,sourcePose,last,count,parents,armsD,held,h,false,nodeMatrix,carrier,scale,g_armBodyA);
            auto next=frame;bool measured=bones&&measureGrip(next);
            auto castRig=rig;castRig.pose=retainedPose.data();contact_runtime::Output valid{};valid.valid[0]=valid.valid[1]=true;
            int blocked=-1;contact_avatar::BlockedSkin skin{};
            if(collarFit&&measured)keepArmOutside(retainedPose.data(),next,h,false);
            const auto joinedArmPaths=[&](std::vector<float>& bones,contact_runtime::Frame& target){
                return keepArmOutside(bones.data(),target,h,true)&&keepArmOutside(bones.data(),target,1-h,true);
            };
            bool bodyOK=measured&&contact_avatar::clearFinal(castRig,next,valid,&blocked,&skin);
            if(collarFit){
                if(!old.elbowTracked||!next.hand[h].elbowTracked)return false;
                const auto &now=next.hand[h];const auto &currentWorld=sweepFromDisplayed();
                const V previousJoints[]={add(old.wrist,old.reach.center),old.elbow,old.wrist};
                const V currentJoints[]={add(now.wrist,now.reach.center),now.elbow,now.wrist};
                contact_constraints::Sweep bonePaths[26];contact_constraints::Hit boneHits[26];unsigned num=0;
                for(unsigned j=0;j<2;++j){
                    const V a=sub(previousJoints[j+1],previousJoints[j]),b=sub(currentJoints[j+1],currentJoints[j]);
                    const float len=std::max(length(a),length(b));
                    V startDir{},endDir{};
                    if(len<.05f||!contact_geometry::normal(a,startDir)||!contact_geometry::normal(b,endDir))return false;
                    const float sag=len*(1.f-std::sqrt(std::max(0.f,(1.f+dot(startDir,endDir))*.5f)));
                    const float r=len*(j?contact_avatar::forearmRadiusRatio:.18f);
                    const float cover=std::hypot(r,len/24.f)+sag;
                    for(unsigned k=0;k<=12;++k){
                        const float t=k/12.f;
                        bonePaths[num++]={add(previousJoints[j],mul(a,t)),add(currentJoints[j],mul(b,t)),cover,
                            contact_constraints::Part::Hand,drawn.shown.time,time};
                    }
                }
                contact_scene::QueryContext ctx{&currentWorld,frame.epoch,time,true,false};
                ctx.externalOnly=true;ctx.handMask=1u<<h;ctx.tested=&area;
                if(!contact_scene::query(&ctx,bonePaths,num,boneHits))return false;
                for(unsigned i=0;i<num;++i)if(boneHits[i].touching)return false;
            }
            // Between a post and Jin, the preceding wrist can put the hilt inside
            // the moving torso. Correct both contacts on the same rigid blade.
            const auto fitChestAndSurface=[&](){
                contact_avatar::Geometry body{};
                V shiftWrist{},turnBlade{};
                if(!contact_avatar::geometry(castRig,body)||
                   !contact_avatar::rigidChestStep(next.hand[h],body,mul(rig.originNative,1.f/rig.units),
                                                  hit.point,hit.normal,h,shiftWrist,turnBlade))return false;
                const auto rotation=angularStep(turnBlade);
                V wrist=add(next.hand[h].wrist,shiftWrist);
                if(!contact_blade_anchor::constrainWrist(next.hand[h],rotation,hit,wrist))return false;

                std::vector<float> fittedPose;
                if(!workspace.pivotGrasp(fittedPose,retainedPose.data(),count,parents,armsD,held,h,false,
                                         nodeMatrix,scale,g_armBodyA,rotation,hit.normal,0,&wrist))return false;
                auto fittedFrame=frame;
                if(!measureDrawn(fittedFrame,pose,fittedPose.data(),count,nodeMatrix,scale,fixedGrips))return false;
                const float motion=maxTravel(old,fittedFrame.hand[h]);
                if(motion>budget){
                    // A small wrist rotation can move the tip far. Bound the entire
                    // blade and measure it again after fitting the actual arm.
                    const auto change=contact_runtime::BladeTurn(old,fittedFrame.hand[h]);
                    const float fraction=std::clamp((budget-.00025f)/motion,0.f,1.f);
                    const auto partialTurn=fbik::scaled(change.rotation,fraction);
                    const V partialWrist=add(old.wrist,mul(sub(fittedFrame.hand[h].wrist,old.wrist),fraction));
                    float partialNode[16];
                    worldCarrier(partialTurn,partialWrist,partialNode);
                    if(!workspace.retainWorldGrasp(fittedPose,rawWhileHeld.data(),last,count,parents,armsD,held,h,
                                                   false,nodeMatrix,partialNode,scale,g_armBodyA))return false;
                    fittedFrame=frame;
                    if(!measureDrawn(fittedFrame,pose,fittedPose.data(),count,nodeMatrix,scale,fixedGrips))return false;
                }
                auto fittedRig=rig;
                fittedRig.pose=fittedPose.data();
                if(maxTravel(old,fittedFrame.hand[h])>budget+.001f||
                   !contact_avatar::clearFinal(fittedRig,fittedFrame,valid))return false;
                contact_scene::Scene inspectedScene;
                if(!contact_avatar::withPosedArms(fittedRig,drawn.shown,fittedFrame,sweepFromDisplayed(),inspectedScene))return false;
                auto inspected=area;
                if(!contact_runtime::clearGripPath(drawn.shown,fittedFrame,inspectedScene,&inspected,true,false,
                                                   0,false,0,0,nullptr,nullptr,false,hit.surface,.00005f)&&
                   !contact_runtime::clearOnContact(drawn.shown,fittedFrame,inspectedScene,hit,&inspected,false))return false;
                if(!contact_control::service.validAtCommit(captured,request,inspected))return false;
                retainedPose=std::move(fittedPose);
                next=fittedFrame;
                castRig.pose=retainedPose.data();
                area=inspected;
                return true;
            };
            if(!sameJoinedItem&&!bodyOK&&measured&&!applied.accepted&&drawn.finiteManifold&&wall&&drawn.face.surface==hit.surface&&
               skin.hand==h&&skin.part==contact_constraints::Part::Weapon&&skin.body==0)
                bodyOK=fitChestAndSurface();
            contact_scene::Scene real;contact_runtime::GripPathContact first{};
            bool history=measured&&contact_avatar::withPosedArms(castRig,drawn.shown,next,sweepFromDisplayed(),real);
            const float magnitude=std::max({1.f,std::fabs(old.wrist.x),std::fabs(old.wrist.y),std::fabs(old.wrist.z)});
            const float returnPrecision=std::clamp(2.f*(std::nextafter(magnitude,INFINITY)-magnitude),.00005f,.0005f);
            V lastBlockedDirection{};
            bool clear=history&&(contact_runtime::clearGripPath(drawn.shown,next,real,&area,true,false,0,false,0,0,nullptr,&first,false,wall?hit.surface:0,.00005f)||
                                        (wall&&contact_runtime::clearOnContact(drawn.shown,next,real,hit,&area,false)));

            if(sameJoinedItem&&!drawn.finiteManifold&&(!wall||!drawn.joinedFiniteSurface||drawn.joinedFiniteSurface!=hit.surface)){
                // The normal held-sword path already slides steel against a single
                // face. Bind the coupled solve only when the actual hand geometry
                // also obstructs the proposed common motion in the static scene.
                const auto handObstruction=[](const contact_runtime::GripPathContact& obstruction){
                    return obstruction.hit.touching&&obstruction.part==Part::Hand&&obstruction.hit.kind==Kind::World&&
                        unit(obstruction.hit.normal)&&length(obstruction.hit.surfaceVelocity)<.001f;
                };
                if(!handObstruction(first)){
                    auto before=drawn.shown,tracked=frame;
                    before.weapons=tracked.weapons=false;
                    for(unsigned side=0;side<2;++side)before.hand[side].weapons=tracked.hand[side].weapons=0;
                    contact_runtime::GripPathContact palm{};
                    contact_runtime::clearGripPath(before,tracked,sweepFromDisplayed(),&area,true,false,0,
                        false,0,0,nullptr,&palm);
                    if(!handObstruction(palm))return false;
                }
            }
            // A rendered support finger can meet a second face before the
            // steel does. It acts on the same grasp at its measured contact.
            if(sameJoinedItem&&history&&bodyOK&&!clear){
                V offset{};contact_constraints::Plane contactPlanes[4]{};unsigned planeCount=0;
                const V wantedWrist=next.hand[h].wrist;
                const fbik::Rot wantedTurn=contact_runtime::BladeTurn(old,next.hand[h]).rotation;
                for(unsigned attempt=0;attempt<4&&!clear;++attempt){
                    const auto &obstacle=first.hit;
                    if(!obstacle.touching||obstacle.kind!=Kind::World||!unit(obstacle.normal)||
                       length(obstacle.surfaceVelocity)>.001f)break;
                    const float part=std::clamp(1.f-obstacle.fraction,0.f,1.f);
                    const float inward=std::max(0.f,-dot(first.materialStep,obstacle.normal)*part);
                    const float distance=dot(offset,obstacle.normal)+inward+.001f;
                    contactPlanes[planeCount++]={obstacle.normal,distance};
                    if(!contact_constraints::project(offset,contactPlanes,planeCount)||length(offset)>budget)break;
                    std::vector<float> candidate;
                    if(!joinedBones(candidate,add(wantedWrist,offset),wantedTurn,&obstacle.normal))break;
                    auto both=frame;
                    if(!measureDrawn(both,pose,candidate.data(),count,nodeMatrix,scale,fixedGrips))break;
                    auto actual=rig;actual.pose=candidate.data();
                    if(!contact_avatar::clearFinal(actual,both,valid))break;
                    contact_scene::Scene checked;
                    if(!contact_avatar::withPosedArms(actual,drawn.shown,both,sweepFromDisplayed(),checked))break;
                    first={};
                    auto scan=area;
                    if(!contact_runtime::clearGripPath(drawn.shown,both,checked,&scan,true,false,0,false,0,0,
                            nullptr,&first,false,wall?hit.surface:0,.00005f)&&
                       !(wall&&contact_runtime::clearOnContact(drawn.shown,both,checked,hit,&scan,false)))continue;
                    if(!contact_control::service.validAtCommit(captured,request,scan))break;
                    retainedPose=std::move(candidate);next=both;castRig.pose=retainedPose.data();
                    real=std::move(checked);area=scan;clear=true;
                }
            }

            // Restoring a rigid held wrist also restores the unmodified independent
            // arm. Take that arm's current native contact solution before checking
            // the actual displayed pair against the world.
            const unsigned free=1-h;
            if(!sameJoinedItem&&frame.hands&&history&&bodyOK&&!clear&&first.side==free&&first.part==contact_constraints::Part::Hand&&
               first.hit.touching&&first.hit.kind==Kind::World&&output.valid[free]&&length(output.translation[free])>.0001f){
                auto fittedFree=retainedPose;
                auto freeGoal=output;freeGoal.valid[h]=false;
                if(workspace.apply(fittedFree.data(),count,parents,armsD,held,nodeMatrix,scale,g_armBodyA,freeGoal,false).accepted){
                    auto both=frame;
                    if(measureDrawn(both,pose,fittedFree.data(),count,nodeMatrix,scale,fixedGrips)){
                        auto bothRig=rig;bothRig.pose=fittedFree.data();contact_scene::Scene paired;
                        auto explored=area;
                        const bool allSafe=contact_avatar::clearFinal(bothRig,both,valid)&&
                            contact_avatar::withPosedArms(bothRig,drawn.shown,both,sweepFromDisplayed(),paired)&&
                            (contact_runtime::clearGripPath(drawn.shown,both,paired,&explored,true,false,0,false,0,0,nullptr,nullptr,false,wall?hit.surface:0,.00005f)||
                             (wall&&contact_runtime::clearOnContact(drawn.shown,both,paired,hit,&explored,false)))&&
                            contact_control::service.validAtCommit(captured,request,explored);
                        if(allSafe){retainedPose=std::move(fittedFree);next=both;castRig.pose=retainedPose.data();real=std::move(paired);area=explored;clear=true;}
                    }
                }
            }
            // The stored engine palette uses native float centimetres. Its actual
            // material can be slightly closer than the globally calculated wrist.
            // Correct only a real, current mesh witness. It still must sweep cleanly.
            if(measured&&history&&bodyOK&&!clear){
                contact_constraints::Hit realStop{};auto activeBounds=area;contact_blade_anchor::Station station{};
                const bool shortfall=contact_runtime::firstWorldStop(drawn.shown,next,real,&activeBounds,realStop)&&realStop.touching&&
                    realStop.kind==Kind::World&&unit(realStop.normal)&&length(realStop.surfaceVelocity)<.001f&&
                    contact_blade_anchor::nearest(old,next.hand[h],realStop,station);
                if(shortfall){
                    const auto &m=next.hand[h].weapon[station.piece];const V n=realStop.normal;
                    const V start=contact_blade_drive::material(old,station),end=contact_blade_drive::material(next.hand[h],station);
                    const float g0=dot(sub(start,realStop.point),n)-m.radius,g1=dot(sub(end,realStop.point),n)-m.radius;
                    const float precision=length(sub(estimate.wrist,next.hand[h].wrist))+maxTravel(estimate,next.hand[h]);
                    float nativeUlp=0.f;
                    for(unsigned k=0;k<3;++k){
                        const float cm=std::fabs(carrier[12+k]);const float ulp=(std::nextafter(cm,INFINITY)-cm)/scale;
                        nativeUlp+=std::fabs(n[k])*ulp;
                    }
                    const float pad=std::max(.0001f,2.f*nativeUlp+precision);
                    const float wanted=std::max(0.f,std::min(.004f,g0)-g1)+pad;
                    if(wanted<=.012f&&wanted<budget&&std::isfinite(wanted)){
                        float outgoing[16];std::memcpy(outgoing,carrier,64);
                        for(unsigned k=0;k<3;++k)outgoing[12+k]+=n[k]*wanted*scale;
                        std::vector<float> actualPose;
                        bool fit=!sameJoinedItem&&workspace.retainWorldGrasp(actualPose,rawWhileHeld.data(),last,count,parents,armsD,held,h,false,nodeMatrix,outgoing,scale,g_armBodyA);
                        auto adjusted=frame;bool shape=fit&&measureDrawn(adjusted,pose,actualPose.data(),count,nodeMatrix,scale,fixedGrips);
                        auto adjustedRig=rig;adjustedRig.pose=actualPose.data();contact_scene::Scene testedScene;contact_runtime::Output valid{};valid.valid[0]=valid.valid[1]=true;
                        const bool safeRig=shape&&contact_avatar::clearFinal(adjustedRig,adjusted,valid)&&
                            contact_avatar::withPosedArms(adjustedRig,drawn.shown,adjusted,sweepFromDisplayed(),testedScene);
                        const bool validSweep=safeRig&&(contact_runtime::clearGripPath(drawn.shown,adjusted,testedScene,&activeBounds,true,false,0,false,0,0,nullptr,nullptr,false,realStop.surface,std::min(.0005f,std::max(.00005f,nativeUlp)))||
                            contact_runtime::clearOnContact(drawn.shown,adjusted,testedScene,realStop,&activeBounds,false));
                        if(validSweep&&maxTravel(old,adjusted.hand[h])<=budget+.001f&&contact_control::service.validAtCommit(captured,request,activeBounds)){
                            retainedPose=std::move(actualPose);next=adjusted;castRig.pose=retainedPose.data();real=std::move(testedScene);area=activeBounds;clear=true;
                        }else if(safeRig&&realStop.fraction<.01f){
                           // Releasing a rounded tip from an edge may require a short
                           // translation before any further rotation can be swept.
                           float leave[16];std::memcpy(leave,oldNode,64);
                           const float chord=contact_runtime::BladeTurn(old,next.hand[h]).chordError;
                           const float lift=std::min(budget,std::clamp(pad+std::max(0.f,-g0)+chord,.002f,.012f));
                           for(unsigned k=0;k<3;++k)leave[12+k]+=n[k]*lift*scale;
                           std::vector<float> released;bool rebind=!sameJoinedItem&&workspace.retainWorldGrasp(released,rawWhileHeld.data(),last,count,parents,armsD,held,h,false,nodeMatrix,leave,scale,g_armBodyA);
                           auto depart=frame;bool measuredAgain=rebind&&measureDrawn(depart,pose,released.data(),count,nodeMatrix,scale,fixedGrips);
                           auto departureRig=rig;departureRig.pose=released.data();contact_scene::Scene rolled;contact_runtime::GripPathContact nearest{};
                           const bool bodyPass=measuredAgain&&contact_avatar::clearFinal(departureRig,depart,valid)&&contact_avatar::withPosedArms(departureRig,drawn.shown,depart,sweepFromDisplayed(),rolled);
                           const bool sweepPass=bodyPass&&(contact_runtime::clearGripPath(drawn.shown,depart,rolled,&activeBounds,true,false,0,false,0,0,nullptr,&nearest,false,realStop.surface,std::min(.0005f,std::max(.00005f,nativeUlp)))||
                                contact_runtime::clearOnContact(drawn.shown,depart,rolled,realStop,&activeBounds,false));
                           if(sweepPass&&maxTravel(old,depart.hand[h])<=budget+.001f&&contact_control::service.validAtCommit(captured,request,activeBounds)){
                                retainedPose=std::move(released);next=depart;castRig.pose=retainedPose.data();real=std::move(rolled);area=activeBounds;clear=true;
                           }
                        }
                    }
                }
            }
            if(wall && drawn.finiteManifold && history && bodyOK && error>.12f &&
               input<.3f*budget && wristGap<.035f && (!clear||maxTravel(old,next.hand[h])<.20f*budget)){
                // A straight return can cut through a post even after the wrist is home.
                // Rotate about the actual support normal to maintain clearance while the
                // blade follows the face toward an edge. The full measured grasp is swept
                // again for each candidate, including the two faces that meet at a corner.
                auto rest=frame;rest.time=time-1;
                auto rawRig=rig;rawRig.pose=rawWhileHeld.data();
                if(contact_avatar::clearFinal(rawRig,frame,valid) &&
                   contact_runtime::clearGripPath(rest,frame,*scene,&area,true,true,0,true)){
                    V shaft{};float longest=0;
                    for(unsigned i=0;i<old.weapons;++i)if(!old.weapon[i].gripHardware){
                        for(V at:{old.weapon[i].a,old.weapon[i].b}){
                            V ray=sub(at,old.wrist);float squared=dot(ray,ray);
                            if(squared>longest){longest=squared;shaft=ray;}
                        }
                    }
                    const V normal=hit.normal;
                    V shaftPlane=sub(shaft,mul(normal,dot(shaft,normal)));
                    V alongFace=sub(V{0,0,1},mul(normal,normal.z));
                    if(contact_geometry::normal(shaftPlane,shaftPlane)&&contact_geometry::normal(alongFace,alongFace)){
                        if(dot(shaftPlane,alongFace)<0)alongFace=mul(alongFace,-1);
                        const float around=std::atan2(dot(normal,contact_geometry::cross(shaftPlane,alongFace)),dot(shaftPlane,alongFace));
                        const float offset=std::min(.003f,.12f*budget);
                        const float limit=(budget-offset-.0007f)/angular.reach;
                        if(limit>.001f && std::fabs(around)>.005f){
                            const float stepAngle=std::clamp(around,-limit,limit);
                            for(int attempt=0;attempt<4;++attempt){
                                const V axis=attempt>=2&&unit(lastBlockedDirection)?lastBlockedDirection:normal;
                                const bool liftOnly=attempt==3;
                                const float leave=attempt==0?0.f:offset;
                                const auto rotate=fbik::axisAngle(&axis.x,liftOnly?0.f:stepAngle);
                                float pivot[16];worldCarrier(rotate,add(old.wrist,mul(axis,leave)),pivot);
                                std::vector<float> trial;
                                if(!workspace.retainWorldGrasp(trial,sourcePose,last,count,parents,armsD,held,h,false,nodeMatrix,pivot,scale,g_armBodyA))continue;
                                auto candidate=frame;
                                if(!measureDrawn(candidate,pose,trial.data(),count,nodeMatrix,scale,fixedGrips) ||
                                   maxTravel(old,candidate.hand[h])>budget+.001f)continue;
                                auto placed=rig;placed.pose=trial.data();contact_scene::Scene posed;
                                if(!contact_avatar::clearFinal(placed,candidate,valid) ||
                                   !contact_avatar::withPosedArms(placed,drawn.shown,candidate,sweepFromDisplayed(),posed))continue;
                                if(!contact_palm_egress::clearSingleGrasp(drawn.shown,candidate,posed,area,hit,returnPrecision,
                                                                          output.valid[1-h],lastBlockedDirection))continue;
                                retainedPose=std::move(trial);next=candidate;clear=true;break;
                            }
                        }
                    }
                }
            }

            if(!clear && history && bodyOK && wall && drawn.finiteManifold && !output.valid[1-h] && first.side==1-h)
                clear=contact_palm_egress::clearSingleGrasp(drawn.shown,next,real,area,hit,returnPrecision,false,lastBlockedDirection);
            if(sameJoinedItem&&clear&&bodyOK){
                const auto original=next;
                const auto s=1-h;
                const V previousWrist=drawn.shown.hand[s].wrist,goal=next.hand[s].wrist;
                const V move=sub(goal,previousWrist);const float travel=length(move);
                const float supportBudget=length(sub(frame.hand[s].wrist,drawn.tracked.hand[s].wrist))+3.5f*dt;
                const bool approachingSeat=sword.twoHand&&travel>supportBudget+.001f;
                if(approachingSeat){
                    const V intermediate=add(previousWrist,mul(move,supportBudget/travel));
                    contact_runtime::Output approach{};approach.valid[s]=true;
                    approach.translation[s]=sub(intermediate,goal);
                    if(!workspace.apply(retainedPose.data(),count,parents,armsD,held,nodeMatrix,scale,g_armBodyA,approach,false).accepted||
                       !measureGrip(next)||length(sub(next.hand[s].wrist,previousWrist))>supportBudget+.001f)return false;
                }
                if(!joinedArmPaths(retainedPose,next))return false;
                bool elbowChanged=false;
                for(unsigned arm=0;arm<2;++arm)elbowChanged=elbowChanged||
                    length(sub(original.hand[arm].elbow,next.hand[arm].elbow))>.000001f;
                if(elbowChanged||approachingSeat){
                    castRig.pose=retainedPose.data();
                    if(!contact_avatar::clearFinal(castRig,next,valid)||
                       !contact_avatar::withPosedArms(castRig,drawn.shown,next,sweepFromDisplayed(),real)||
                       (!contact_runtime::clearGripPath(drawn.shown,next,real,&area,true,false,0,false,0,0,
                           nullptr,nullptr,false,wall?hit.surface:0,.00005f)&&
                        !(wall&&contact_runtime::clearOnContact(drawn.shown,next,real,hit,&area,false))))return false;
                    if(approachingSeat){
                        auto freeFrom=drawn.shown,freeTo=next;
                        freeFrom.support=freeTo.support=false;
                        freeFrom.gripTaken[s]=freeTo.gripTaken[s]=false;
                        if(!contact_blade_drive::handOnHilt(freeFrom)&&!contact_blade_drive::handOnHilt(freeTo)&&
                           !contact_runtime::clearGripPath(freeFrom,freeTo,real,&area,true,false))return false;
                    }
                }
            }
            // Near a corner the wrist has to stay outside both the torso and
            // the prop. A good steady-state solution can be several cm from the
            // last display pose when the closest facet changes. Approach that
            // solution as a single rigid grip, with its own body and sweep tests.
            if(sliding && drawn.finiteManifold && applied.accepted && !collarFit &&
               (!bodyOK || !clear || maxTravel(old,next.hand[h])>budget+.001f)){
                auto goal=frame;
                if(measureDrawn(goal,pose,pose,count,nodeMatrix,scale,fixedGrips)){
                    const auto &grip=goal.hand[h];
                    const auto turnTo=contact_runtime::BladeTurn(old,grip);
                    const float span=maxTravel(old,grip);
                    if(turnTo.measured && span>budget+.001f){
                        const float f=std::min(1.f,budget/span);
                        const V step=sub(grip.wrist,old.wrist);
                        for(float t:{f,.5f*f,0.f}){
                            if(!canRefine())break;
                            float pivot[16];
                            worldCarrier(fbik::scaled(turnTo.rotation,t),add(old.wrist,mul(step,t)),pivot);
                            auto candidate=frame;
                            if(!workspace.retainWorldGrasp(retainedPose,sourcePose,last,count,parents,armsD,held,h,
                                                          false,nodeMatrix,pivot,scale,g_armBodyA)||
                               !measureGrip(candidate)||maxTravel(old,candidate.hand[h])>budget+.001f)continue;
                            auto trial=rig;trial.pose=retainedPose.data();
                            contact_scene::Scene posed;
                            if(!contact_avatar::clearFinal(trial,candidate,valid)||
                               !contact_avatar::withPosedArms(trial,drawn.shown,candidate,sweepFromDisplayed(),posed)||
                               !contact_runtime::clearGripPath(drawn.shown,candidate,posed,&area,true,false,0,false,0,0,
                                                               nullptr,nullptr,false,hit.surface,.00005f))continue;
                            next=candidate;clear=history=bodyOK=true;break;
                        }
                    }
                }
            }
            const bool covered=history&&contact_control::service.validAtCommit(captured,request,area);
            if(!bodyOK||!clear||!covered||maxTravel(old,next.hand[h])>budget+.001f)return false;
            std::memcpy(pose,retainedPose.data(),size_t(count)*64);
            displayed=next;applied.accepted=true;applied.moved[h]=maxTravel(old,next.hand[h])>.00001f;retained=true;fitted=true;
            if(sameJoinedItem&&wall)drawn.joinedFiniteSurface=hit.surface;
            output.valid[h]=true;output.translation[h]=sub(next.hand[h].wrist,raw.wrist);
            if(sameJoinedItem){const unsigned support=1-h;output.valid[support]=true;
                output.translation[support]=sub(next.hand[support].wrist,frame.hand[support].wrist);
                applied.moved[support]=length(output.translation[support])>.00001f;}
            // Returning a displaced rendered blade can touch the same object again
            // long after the tracked blade has left it. Keep tangential feedback
            // from the drawn blade, but require physical evidence for another impact.
            auto &response=output.contact[h];
            if(drawn.finiteManifold&&drawn.face.touching&&drawn.face.kind==Kind::World&&drawn.face.surface){
                const uint64_t source=drawn.face.surface;
                unsigned slot=0;
                while(slot<response.count&&response.contacts[slot].surface!=source)++slot;
                const bool blade=slot<response.count&&(response.worldParts[slot]&2u)&&!response.contacts[slot].handImpact;
                // A material point on the rigid sweep can move away from its
                // start panel by at most its corner travel plus the turn's
                // chord error. A miss by every expanded physical panel proves
                // this particular reported point came only from the visual return.
                const auto rawTurn=contact_runtime::BladeTurn(oldRaw,raw);
                const auto missesTrackedMaterial=[&](V point){
                    if(!finite(point)||!oldRaw.valid||oldRaw.weapons!=raw.weapons||!raw.weapons)return false;
                    const float roundoff=std::max(.0005f,2.f*std::numeric_limits<float>::epsilon()*
                        std::max({std::fabs(point.x),std::fabs(point.y),std::fabs(point.z)}));
                    for(unsigned k=0;k<raw.weapons;++k){
                        const auto &start=oldRaw.weapon[k],&now=raw.weapon[k];
                        const V da=sub(now.a,start.a),db=sub(now.b,start.b),dw=sub(now.halfWidth,start.halfWidth);
                        const float motion=std::max({length(add(da,dw)),length(sub(da,dw)),length(add(db,dw)),length(sub(db,dw))});
                        const float skin=std::max(start.radius,now.radius)+rawTurn.chordError+roundoff;
                        contact_geometry::Touch hit{};
                        if(contact_geometry::roundedPanel(point,point,motion, start.a,start.b,start.halfWidth,skin,hit)!=contact_geometry::Status::Miss)return false;
                    }
                    return true;
                };
                if(blade&&missesTrackedMaterial(response.contacts[slot].position)){
                    response.contacts[slot].impactMasked=true;response.contacts[slot].soundMasked=true;
                }
                unsigned keep=0;
                for(unsigned i=0;i<response.bladeWorldCount;++i){
                    const auto &hit=response.bladeWorld[i];const auto &p=hit.point;
                    if(hit.surface!=source||!missesTrackedMaterial({p[0],p[1],p[2]}))response.bladeWorld[keep++]=hit;
                }
                response.bladeWorldCount=keep;
            }
            drawn.finiteManifold=maxTravel(next.hand[h],raw)>.001f;
            drawn.collarContact=drawn.finiteManifold&&(drawn.collarContact||collarFit);return true;
        };
        // Adjacent faces can report different normals even when controller
        // and scenery stand still. Keep the last displayed, validated pose
        // during sustained pressure instead of re-solving from the raw grip.
        const auto restOnSurface=[&](){
            if(!sameGrip||!worldReady||!haveBody||!drawn.scene||!drawn.face.touching||
               !drawn.finiteManifold||frame.support!=drawn.shown.support||!sameReleasedItem||
               drawn.shown.time>=time||time-drawn.shown.time>100000000ull||
               !staticArmSurface(drawn.face.surface)||joining||releasing||fixedGrips||
               !hasBladeFace(frame)||handAnchored||frame.swinging||drawn.impactDrive||drawn.driven||!final.worldValid())return false;
            const unsigned h=frame.holder;
            const auto &last=drawn.following?visualPose:appliedPose;
            // Accumulate relative to the start of the hold, never to the
            // preceding sample. A slow drag must still leave the noise band.
            const bool holding=drawn.restTime==drawn.shown.time && drawn.restSurface==drawn.face.surface;
            const auto &raw=frame.hand[h],&before=holding?drawn.restRaw:drawn.tracked.hand[h];
            const V support=holding?drawn.restSupport:drawn.tracked.hand[1-h].wrist;
            if(last.size()!=size_t(count)*16||raw.weapons!=before.weapons||!raw.weapons)return false;
            float travel=length(sub(raw.wrist,before.wrist));
            for(unsigned i=0;i<raw.weapons;++i){
                const auto &a=raw.weapon[i],&b=before.weapon[i];
                travel=std::max(travel,std::max(length(sub(a.a,b.a)),length(sub(a.b,b.b)))+length(sub(a.halfWidth,b.halfWidth)));
            }
            if(travel>.0025f || (frame.support&&length(sub(support,frame.hand[1-h].wrist))>.0025f))return false;
            for(unsigned side=0;side<2;++side)if(side==h||frame.support){
                if(!output.valid[side]||!drawn.accepted.valid[side]||
                   frame.gripTaken[side]!=drawn.shown.gripTaken[side])return false;
            }
            Hit pressure;
            auto area=tested;
            if(!contact_runtime::firstWorldStop(drawn.shown,frame,sweepFromDisplayed(),&area,pressure)||
               !pressure.touching||pressure.surface!=drawn.face.surface||pressure.kind!=Kind::World)return false;
            const float *prior=drawn.following?visualNode:appliedNode;
            if(!workspace.retainWorldGrasp(retainedPose,pose,last,count,parents,armsD,held,h,
                                           frame.support,nodeMatrix,prior,scale,g_armBodyA))return false;
            auto next=frame;
            if(!measureGrip(next)||length(sub(next.hand[h].wrist,drawn.shown.hand[h].wrist))>.00035f)return false;
            auto placed=rig;placed.pose=retainedPose.data();
            contact_runtime::Output both{};both.valid[0]=both.valid[1]=true;
            contact_scene::Scene real;
            if(!contact_avatar::clearFinal(placed,next,both)||
               !contact_avatar::withPosedArms(placed,drawn.shown,next,sweepFromDisplayed(),real)||
               !contact_runtime::clearGripPath(drawn.shown,next,real,&area,true,false,0,false,0,0,
                                              nullptr,nullptr,false,pressure.surface,.00005f)||
               !contact_control::service.validAtCommit(captured,request,area))return false;
            std::memcpy(pose,retainedPose.data(),size_t(count)*64);
            displayed=next;applied.accepted=true;retained=true;fitted=true;stop=pressure;
            if(!holding){drawn.restRaw=before;drawn.restSupport=support;}
            drawn.restTime=time;drawn.restSurface=pressure.surface;
            for(unsigned side=0;side<2;++side)if(side==h||frame.support){
                applied.moved[side]=true;
                output.translation[side]=sub(next.hand[side].wrist,frame.hand[side].wrist);
            }
            return true;
        };
        manifoldSelected=restOnSurface()||manifoldGrip();
        if(!applied.accepted && sameGrip && !frame.support && haveBody &&
           (shownGrip.support || frame.gripTaken[1-frame.holder] || plantedWood)){
            const unsigned primary=frame.holder,free=1-primary;
            const auto &offhand=frame.hand[free],&holder=frame.hand[primary];
            bool overlapsHilt=false;
            for(unsigned k=0;k<holder.weapons;++k){
                const auto &part=holder.weapon[k];
                if(!part.gripHardware)continue;
                const V closest=contact_geometry::closestSegment(offhand.palm,part.a,part.b);
                const V wristClosest=contact_geometry::closestSegment(offhand.wrist,part.a,part.b);
                const float reach=offhand.radius+part.radius+length(part.halfWidth);
                if(length(sub(offhand.palm,closest))<=reach || length(sub(offhand.wrist,wristClosest))<=reach){
                    overlapsHilt=true;break;
                }
            }
            // The training publisher leaves both contactGrip flags unset. Near a
            // wall, the displayed handle can be several centimetres away from its
            // tracked pose. Certify the free hand against that actual handle.
            bool nearWood=false;
            if(plantedWood){
                const auto &shown=drawn.shown.hand[primary];
                for(unsigned k=0;k<shown.weapons&&!nearWood;++k){
                    const auto &part=shown.weapon[k];if(!part.gripHardware)continue;
                    const float margin=part.radius+offhand.radius+.005f;
                    for(V at:{offhand.wrist,offhand.palm}){
                        if(length(sub(at,contact_geometry::closestSegment(at,part.a,part.b)))<=margin){nearWood=true;break;}
                    }
                }
            }
            const bool release=shownGrip.support&&!frame.support;
            const bool approaching=(overlapsHilt||release||nearWood)&&handOn&&worldReady&&holdingContact&&stop.touching&&
                (release||nearWood||frame.gripTaken[free]);
            // The wooden hilt can already be planted while the open hand is
            // outside its grab radius. If ordinary solving failed, allow one
            // measured slide away from that hand's forearm on the same face.
            const bool clearWoodForearm=plantedWood&&!overlapsHilt&&!nearWood&&!release&&offhand.elbowTracked;
            const auto &prior=drawn.shown.hand[primary];
            V across{},along{};
            fbik::Rot heldDirection{};
            if(approaching||clearWoodForearm){
                heldDirection=contact_runtime::BladeTurn(holder,prior).rotation;
                V away=sub(prior.palm,contact_geometry::closestSegment(prior.palm,offhand.elbow,offhand.wrist));
                away=sub(away,mul(stop.normal,dot(away,stop.normal)));
                if(!contact_geometry::normal(away,across)&&
                   !contact_geometry::normal(contact_geometry::cross(stop.normal,V{0,0,1}),across))across={1,0,0};
                along=contact_geometry::cross(stop.normal,across);
            }
            static contact_runtime::Resolver offhandTrial;
            const unsigned limit=clearWoodForearm?4u:approaching?27u:(overlapsHilt||release||nearWood)?3u:0u;
            for(unsigned placement=clearWoodForearm?3u:0u;placement<limit;++placement){
                if(placement<3){
                    if(placement==0){
                        if(!workspace.retainGrasp(retainedPose,pose,appliedPose,count,parents,armsD,held,primary,true,nodeMatrix,scale))continue;
                    }else if((placement==2&&!stop.touching)||!workspace.retainWorldGrasp(retainedPose,pose,appliedPose,count,parents,armsD,held,
                                    primary,true,nodeMatrix,appliedNode,scale,g_armBodyA,placement==2?&stop.normal:nullptr))continue;
                }else {
                    // Give the approaching wrist space along the contacted surface
                    // while keeping the sword's last displayed orientation.
                    const unsigned attempt=placement-3, direction=attempt%8, ring=attempt/8;
                    const float phi=.78539816f*direction,rad=.018f*float(ring+1);
                    V wrist=add(prior.wrist,add(mul(across,rad*cosf(phi)),mul(along,rad*sinf(phi))));
                    wrist=add(wrist,mul(stop.normal,.007f*(ring+1)));
                    if(!contact_blade_anchor::constrainWrist(holder,heldDirection,stop,wrist))continue;
                    if(!workspace.pivotGrasp(retainedPose,pose,count,parents,armsD,held,primary,false,nodeMatrix,scale,g_armBodyA,
                                             heldDirection,V{},0,&wrist))continue;
                }
                auto next=frame;next.support=shownGrip.support;
                contact_runtime::Output stay{};stay.valid[0]=stay.valid[1]=true;
                auto placed=rig;placed.pose=retainedPose.data();
                int blocked=-1;
                if(!measureGrip(next))continue;
                contact_runtime::Output independent{};
                if(placement>=3&&next.hand[free].movable()){
                    auto separate=next;separate.weapons=false;separate.hand[primary].fixedGrip=true;
                    offhandTrial=freeHandResolver;
                    independent=offhandTrial.step(separate,scene,worldReady?&tested:nullptr,true);
                    if(!independent.valid[free])continue;
                    independent.valid[primary]=false;
                    if(!workspace.apply(retainedPose.data(),count,parents,armsD,held,nodeMatrix,scale,g_armBodyA,independent,false).accepted||!measureGrip(next))continue;
                }
                if(!contact_avatar::clearFinal(placed,next,stay,&blocked)&&
                   !(blocked>=0&&fitGripElbows(placed,next,stay,blocked,3u,scene.get(),worldReady?&tested:nullptr)))continue;
                bool clearPath=false;
                if(placement<3)clearPath=contact_runtime::clearGripPath(shownGrip,next,sweepFromShownGrip(),worldReady?&tested:nullptr,true,shownGrip.support,shownGrip.support?1u<<free:0u);
                if(!clearPath&&(approaching||clearWoodForearm)){
                    contact_scene::Scene actual;
                    if(contact_avatar::withPosedArms(rig,drawn.shown,next,sweepFromDisplayed(),actual))
                        clearPath=contact_runtime::clearGripPath(drawn.shown,next,actual,&tested,true,false);
                }
                if(clearPath&&final.worldValid()){
                    std::memcpy(pose,retainedPose.data(),size_t(count)*64);
                    applied.accepted=applied.moved[0]=applied.moved[1]=true;
                    displayed=next;output=stay;retained=true;
                    resolver.reset();
                    if(independent.valid[free]){
                        output.contact[free]=independent.contact[free];
                        freeHandResolver=offhandTrial;keptFreeContact=true;
                    }else freeHandResolver.reset();
                    break;
                }
            }
            // A controller can approach the hilt while the visible blade is already
            // stopped at a wall. Start this small deflection at that displayed
            // blade; using the raw target inside the wall creates an oversized turn.
            const auto &lastShownPose=drawn.following?visualPose:appliedPose;
            if(!applied.accepted&&approaching&&!release&&hasBladeFace(frame)&&
               workspace.retainGrasp(visualSeed,pose,lastShownPose,count,parents,armsD,held,primary,false,nodeMatrix,scale)){
                auto seam=frame;
                const bool seedValid=measureDrawn(seam,pose,visualSeed.data(),count,nodeMatrix,scale,fixedGrips);
                const auto &hand=seam.hand[primary];
                const auto &wasFree=drawn.shown.hand[free];
                const V carriedFree=add(wasFree.wrist,sub(add(offhand.wrist,offhand.reach.center),add(wasFree.wrist,wasFree.reach.center)));
                fbik::Rot clearance;
                if(seedValid&&contact_runtime::glanceRotation(hand,prior,stop,.004f,clearance)){
                    // Try the original tracked advances first. When a faster sample
                    // lands between them and the native grasp, keep the free palm
                    // on its preceding shoulder-relative target while steel yields.
                    struct Placement {float deflection,advance;bool separateSkin=false;};
                    for(auto trial:{Placement{.5f,1.f},Placement{.5f,.5f},Placement{.5f,0.f},Placement{.75f,0.f},
                                    Placement{.25f,0.f,true},Placement{.75f,0.f,true},Placement{.5f,0.f,true}}){
                        const auto turn=fbik::scaled(clearance,trial.deflection);
                        V anchor=hand.wrist;
                        if(!contact_blade_anchor::constrainWrist(hand,turn,stop,anchor))continue;
                        const float progress=trial.advance;
                        if(!workspace.pivotGrasp(retainedPose,visualSeed.data(),count,parents,armsD,held,primary,false,
                                                 nodeMatrix,scale,g_armBodyA,turn,stop.normal,0,&anchor))continue;
                        auto next=frame;if(!measureGrip(next))continue;
                        contact_runtime::Output separate{};separate.valid[free]=true;
                        const V target=add(carriedFree,mul(sub(offhand.wrist,carriedFree),progress));
                        separate.translation[free]=sub(target,next.hand[free].wrist);
                        if(!workspace.apply(retainedPose.data(),count,parents,armsD,held,nodeMatrix,scale,g_armBodyA,separate,false).accepted||!measureGrip(next))continue;
                        if(trial.separateSkin){
                            const V initial=next.hand[free].wrist;
                            for(unsigned pass=0;pass<5;++pass){
                                V step{};
                                if(!contact_avatar::freePalmForearmCorrection(drawn.shown,next,free,step))break;
                                const float distance=length(step);
                                if(distance>.06f)step=mul(step,.06f/distance);
                                if(length(add(sub(next.hand[free].wrist,initial),step))>.14f)break;
                                contact_runtime::Output correction{};
                                correction.valid[free]=true;correction.translation[free]=step;
                                if(!workspace.apply(retainedPose.data(),count,parents,armsD,held,nodeMatrix,scale,g_armBodyA,correction,false).accepted||
                                   !measureGrip(next))break;
                            }
                        }
                        auto placed=rig;placed.pose=retainedPose.data();
                        contact_runtime::Output stay{};stay.valid[0]=stay.valid[1]=true;int blocked=-1;
                        if(!contact_avatar::clearFinal(placed,next,stay,&blocked)&&
                           (blocked<0||!fitGripElbows(placed,next,stay,blocked,3u,scene.get(),&tested)))continue;
                        contact_scene::Scene actual;
                        if(!contact_avatar::withPosedArms(rig,drawn.shown,next,sweepFromDisplayed(),actual))continue;
                        bool pathClear=false;
                        for(unsigned trace=0;trace<3;++trace){
                            contact_constraints::Hit touch;
                            pathClear=contact_runtime::clearGripPath(drawn.shown,next,actual,&tested,true,false,0,false,0,0,&touch)||
                                contact_runtime::clearOnContact(drawn.shown,next,actual,stop,&tested,false);
                            if(pathClear||!trial.separateSkin||trace==2)break;
                            contact_runtime::Output open{};open.valid[free]=true;
                            if(!contact_sword_path::freeWristEscape(rig.owner,drawn.shown,next,free,touch,open.translation[free]))break;
                            if(!workspace.apply(retainedPose.data(),count,parents,armsD,held,nodeMatrix,scale,g_armBodyA,open,false).accepted||
                               !measureGrip(next))break;
                            blocked=-1;
                            if(!contact_avatar::clearFinal(placed,next,stay,&blocked)&&
                               (blocked<0||!fitGripElbows(placed,next,stay,blocked,1u<<free,scene.get(),&tested)))break;
                            if(!contact_avatar::withPosedArms(rig,drawn.shown,next,sweepFromDisplayed(),actual))break;
                        }
                        if(!pathClear)continue;
                        if(!final.worldValid())continue;
                        std::memcpy(pose,retainedPose.data(),size_t(count)*64);
                        applied.accepted=applied.moved[0]=applied.moved[1]=true;
                        displayed=next;output=stay;retained=true;resolver.reset();freeHandResolver.reset();break;
                    }
                }
            }

        }
        // A fast rotation requests an extra sweep. It is not evidence that
        // the sword hit anything. A rejected arm pair used to refresh the
        // previous wrist at the current shoulder on each such frame. Test
        // the live grip and both actual arms before falling back to that hold.
        bool recoveredTracking=false;
        unsigned posePath=1;
        if(!applied.accepted && sameGrip && checkTravel && sameReleasedItem && !joining && !releasing && !fixedGrips &&
           frame.support==drawn.shown.support && worldReady && scene->complete && haveBody &&
           drawn.scene && drawn.shown.time<time && time-drawn.shown.time<=100000000ull &&
           !output.crossedUnresolved && !stop.touching && !drawn.face.touching &&
           !drawn.following && !drawn.finiteManifold && !drawn.worldSupportRemoved &&
           !output.contact[frame.holder].worldWeapon && !output.contact[frame.holder].worldHand &&
           (!frame.support || (!output.contact[1-frame.holder].worldHand && !output.contact[1-frame.holder].worldWeapon)) &&
           !heldWorld.current(contact_control::service,request) && rawWhileHeld.size()==size_t(count)*16){
            const auto recoverTrackedGrip=[&](){
                const unsigned h=frame.holder,other=1-h;
                retainedPose=rawWhileHeld;
                contact_pose::Result trial{};
                // A free palm resting against an obstacle still owns its
                // correction. Never transfer that correction to the sword.
                if(!frame.support && output.valid[other] && length(output.translation[other])>1.e-7f){
                    contact_runtime::Output palm{};
                    palm.valid[other]=true;palm.translation[other]=output.translation[other];
                    trial=workspace.apply(retainedPose.data(),count,parents,armsD,held,nodeMatrix,scale,g_armBodyA,palm,false);
                    if(!trial.accepted)return false;
                }
                auto next=frame;
                if(!measureGrip(next)||!next.hand[h].valid||!next.hand[other].valid)return false;
                auto placed=rig;placed.pose=retainedPose.data();
                contact_runtime::Output verified{};verified.valid[0]=verified.valid[1]=true;
                contact_scene::Scene observed;
                // A blocked animation elbow does not imply a blocked wrist.
                // Fit the owned arms at the tracked grip, then measure and sweep
                // from the last displayed pose before publishing either hand.
                int blocked=-1;
                const unsigned driven=frame.support?3u:1u<<h;
                if(!contact_avatar::clearFinal(placed,next,verified,&blocked)){
                    if(blocked<0||blocked>1||!(driven&(1u<<blocked))||
                       !fitGripElbows(placed,next,verified,blocked,driven,scene.get(),&tested)||
                       !measureGrip(next)||!contact_avatar::clearFinal(placed,next,verified))return false;
                    trial.moved[h]=true;
                    if(frame.support)trial.moved[other]=true;
                }
                if(!contact_avatar::withPosedArms(placed,drawn.shown,next,sweepFromDisplayed(),observed) ||
                   !contact_runtime::clearGripPath(drawn.shown,next,observed,&tested))return false;
                contact_avatar::GripTurnArms movement{placed,drawn.shown,next,observed,tested};
                if(!movement.clearArmTravel(observed,drawn.shown,next)||!final.worldValid())return false;
                if(!frame.support && output.valid[other]){
                    verified.translation[other]=output.translation[other];
                    verified.contact[other]=output.contact[other];
                }
                std::memcpy(pose,retainedPose.data(),size_t(count)*64);
                applied=trial;applied.accepted=true;displayed=next;output=verified;
                return true;
            };
            recoveredTracking=recoverTrackedGrip();
            if(recoveredTracking)posePath=2;
        }
        // A small turn below the travel threshold can still jam the joined
        // grip on an upper arm. Refit it now, before the next sweep starts
        // several samples behind. This adds only the existing validated
        // world-grasp candidate and does not consume an old raw-pose buffer.
        const bool shortArmFit=!applied.accepted&&sameGrip&&sameJoinedItem&&!checkTravel&&
            !output.contact[frame.holder].count&&!output.contact[1-frame.holder].count&&
            frame.gripTaken[0]&&frame.gripTaken[1]&&worldReady&&scene->complete&&!drawn.face.touching&&!output.crossedUnresolved&&
            (final.obstruction.body==1||final.obstruction.body==5)&&length(sub(frame.hand[frame.holder].wrist,shownGrip.hand[frame.holder].wrist))>.01f;
        if(!applied.accepted&&sameGrip&&(shortArmFit||checkTravel||output.contact[frame.holder].count)){
            const auto &touch=output.contact[frame.holder];
            const bool worldGrip=shortArmFit||touch.worldWeapon||touch.worldHand||holdingContact||
                heldWorld.current(contact_control::service,request)||checkTravel;
            bool removedSupport=worldReady&&drawn.worldSupportRemoved&&!stop.touching&&
                                !touch.worldWeapon&&!touch.worldHand;
            if(worldReady&&frame.support&&!joining&&holdingContact&&drawn.face.touching&&
               !stop.touching&&!touch.worldWeapon&&!touch.worldHand&&unit(drawn.face.normal)){
                // A stale shape identity also survives when the same prop moves.
                // Require full, current scenery data on both sides of the old face.
                const auto radius=mul(drawn.face.normal,.012f);
                Sweep probe{add(drawn.face.point,radius),sub(drawn.face.point,radius),.002f,Part::Weapon,
                            frame.time,frame.time};
                contact_scene::QueryContext query{scene.get(),frame.epoch,frame.time,false,true};
                query.staticWorldOnly=true;query.tested=&tested;
                Hit supportHit;
                removedSupport=contact_scene::query(&query,&probe,1,&supportHit)&&!supportHit.touching;
                if(removedSupport){
                    // The prop can retain its native identity after it moves. Its old
                    // plane no longer constrains the grip, even if Jin's own body does.
                    drawn.worldSupportRemoved=true;drawn.face={};drawn.angularSurface=0;
                }
            }
            // The world can remain in place while a one-handed blade is withdrawn.
            // Certify a limited return through body and scenery before retaining its old arm pose.
            const auto &lastFace=drawn.face;
            const bool withdrewFromWorld=worldReady&&checkTravel&&!releasing&&!frame.support&&!shownGrip.support&&
                time-shownGrip.time<=100000000ull&&hasBladeFace(frame)&&
                holdingContact&&!stop.touching&&!touch.worldWeapon&&!touch.worldHand&&lastFace.touching&&
                lastFace.kind==Kind::World&&unit(lastFace.normal)&&
                contact_blade_anchor::faceGap(frame.hand[frame.holder],lastFace)>.003f&&
                contact_blade_anchor::faceGap(shownGrip.hand[frame.holder],lastFace)>=-.001f&&
                rawWhileHeld.size()==size_t(count)*16;
            enum class Placement {ReleaseFromWorld,ImpactTime,SlideAndTurn,SlideBack,ToBodyContact,TrackWrist,CarriedSlide,FollowShoulders,RequestedGrip,JoinShownGrip,WorldGrip,SlideOldGrip};
            static std::vector<float> slideFallback;
            bool haveSlideFallback=false,steered=false,reachedAgain=false;
            for(Placement placement:{Placement::ReleaseFromWorld,Placement::ImpactTime,Placement::SlideAndTurn,Placement::SlideBack,Placement::ToBodyContact,Placement::TrackWrist,Placement::CarriedSlide,Placement::FollowShoulders,Placement::RequestedGrip,Placement::JoinShownGrip,Placement::WorldGrip,Placement::SlideOldGrip}){
                // A newly joined wrist was free in the previous pose. Never
                // put it back at that freehand location as a two-handed grasp.
                if(shortArmFit&&placement!=Placement::WorldGrip)continue;
                if(joining && placement!=Placement::RequestedGrip && placement!=Placement::JoinShownGrip)continue;
                if(placement==Placement::SlideOldGrip&&!stop.touching)continue;
                const bool contactStep=placement==Placement::ImpactTime||placement==Placement::SlideAndTurn||placement==Placement::SlideBack;
                if(contactStep&&(!worldGrip||!followTurn))continue;
                if(!worldGrip&&placement!=Placement::FollowShoulders)break;
                if(placement==Placement::ReleaseFromWorld){
                    // A removed support or a clear withdrawal may return the grip toward the controllers.
                    if(!removedSupport&&!withdrewFromWorld)continue;
                    const auto &old=shownGrip.hand[frame.holder],&want=frame.hand[frame.holder];
                    const auto fromWanted=contact_runtime::BladeTurn(want,old);
                    const float travel=length(sub(want.wrist,old.wrist))+fromWanted.angle*fromWanted.reach;
                    const float budget=3.5f*recoverySeconds(time,shownGrip.time);
                    if(withdrewFromWorld&&travel<=budget){
                        retainedPose=rawWhileHeld;
                    }else{
                        if(travel<.003f)continue;
                        const auto fraction=std::min(1.f,budget/travel);
                        const auto turn=fbik::scaled(fromWanted.rotation,1.f-fraction);
                        const V next=add(old.wrist,mul(sub(want.wrist,old.wrist),fraction));
                        if(!workspace.pivotGrasp(retainedPose,pose,count,parents,armsD,held,frame.holder,frame.support,
                                                 nodeMatrix,scale,g_armBodyA,turn,V{},0,&next))continue;
                    }
                }else if(contactStep){
                    const auto &old=shownGrip.hand[frame.holder],&hand=frame.hand[frame.holder];
                    if(!stop.touching||shownGrip.support!=frame.support)continue;
                    fbik::Rot turn;V anchor;
                    if(placement==Placement::ImpactTime){
                        if(!contact_blade_anchor::stepToContact(old,hand,stop,turn,anchor))continue;
                    }else if(placement==Placement::SlideBack){
                        if(!contact_blade_anchor::slideBack(old,hand,stop,turn,anchor))continue;
                    }else{
                        turn=fbik::Rot{{1,0,0,0,1,0,0,0,1}};
                        if(!contact_blade_anchor::wrist(old,hand,stop,turn,true,anchor))continue;
                        anchor=add(anchor,mul(stop.normal,.0015f));
                    }
                    if(!workspace.pivotGrasp(retainedPose,pose,count,parents,armsD,held,frame.holder,frame.support,
                                             nodeMatrix,scale,g_armBodyA,turn,stop.normal,0,&anchor))continue;
                }else if(placement==Placement::ToBodyContact){
                    if(!haveBody||!checkTravel||stop.touching||touch.worldWeapon||touch.worldHand||
                       !shownGrip.playerBlade||shownGrip.support!=frame.support)continue;
                    const unsigned h=frame.holder;
                    const auto &start=shownGrip.hand[h],&target=frame.hand[h];
                    const contact_runtime::BladeTurn forward(start,target),back(target,start);
                    if(!forward.measured||!back.measured)continue;
                    const auto &history=sweepFromShownGrip();
                    contact_scene::QueryContext ctx{&history,frame.epoch,time,frame.hands,true};
                    ctx.handMask=frame.support?3u:1u<<h;
                    V arcShift{};
                    if(!forward.crossesBody(start,target,ctx,shownGrip.time,time,&arcShift)){
                        contact_runtime::GripPathContact cut;
                        if(contact_runtime::clearGripPath(shownGrip,frame,history,worldReady?&tested:nullptr,true,true,
                                0,false,0,0,nullptr,&cut)||!cut.hit.touching||cut.hit.kind!=Kind::Player||
                                cut.part!=Part::Weapon)continue;
                    }
                    // Cyberpunk VR PhysHands clips the moving visual mesh from
                    // the last safe transform. Test the actual wrists, sword and
                    // their swept path at each fraction before retaining it.
                    V carriedWrist=start.wrist;
                    const auto fits=[&](float amount,V shift=V{}){
                        const V wrist=add(add(carriedWrist,mul(sub(target.wrist,carriedWrist),amount)),shift);
                        const auto turn=fbik::scaled(back.rotation,1.f-amount);
                        if(!workspace.pivotGrasp(retainedPose,pose,count,parents,armsD,held,h,frame.support,
                                                nodeMatrix,scale,g_armBodyA,turn,V{},0,&wrist))return false;
                        auto proposed=frame;
                        if(!measureGrip(proposed))return false;
                        auto placed=rig;placed.pose=retainedPose.data();
                        contact_runtime::Output valid{};
                        for(unsigned side=0;side<2;++side)valid.valid[side]=proposed.hand[side].valid;
                        contact_scene::Scene posed;
                        if(!contact_avatar::clearFinal(placed,proposed,valid)||
                           !contact_avatar::withPosedArms(placed,shownGrip,proposed,history,posed,true)||
                           !contact_runtime::clearGripPath(shownGrip,proposed,posed,worldReady?&tested:nullptr,true,true))return false;
                        if(length(shift)==0)return true;
                        contact_avatar::GripTurnArms arms{placed,shownGrip,proposed,posed,tested};
                        return arms.clearArmTravel(posed,shownGrip,proposed);
                    };
                    const bool shifted=worldReady&&scene->complete&&!output.crossedUnresolved&&
                        !drawn.face.touching&&length(arcShift)>.0001f&&fits(1,arcShift);
                    // Transport the planted pose by the controller's new movement.
                    // Under inward pressure the old target is beyond the arm, but
                    // a slide along it can still be clear at the displayed angle.
                    bool carried=false;
                    if(!shifted&&drawn.tracked.time==shownGrip.time&&drawn.tracked.hand[h].item==target.item){
                        const V step=sub(target.wrist,drawn.tracked.hand[h].wrist);
                        const float distance=length(step);
                        V normal{};float gap;
                        if(distance<=continuousTravel(time-shownGrip.time)&&
                           contact_runtime::restingBodySide(start,history,ctx.handMask,normal,gap)&&
                           (distance>.00001f||gap<-.0001f)){
                            const V slide=add(step,mul(normal,std::max(0.f,.00075f-gap-dot(step,normal))));
                            if(length(slide)>.00001f){
                                carriedWrist=add(start.wrist,slide);
                                carried=fits(0);
                                if(!carried)carriedWrist=start.wrist;
                            }
                        }
                    }
                    const auto &m=forward.rotation.m;
                    const float angle=std::acos(std::clamp((m[0]+m[4]+m[8]-1.f)*.5f,-1.f,1.f));
                    const float span=length(sub(target.wrist,carriedWrist))+forward.reach*angle;
                    // Under sustained pressure the visible blade is already at
                    // the surface. A single submillimetre probe avoids repeating
                    // the full search for a pose that cannot advance.
                    float part=0;
                    if(!shifted&&span>.00025f&&fits(std::min(1.f,.00075f/span))){
                        part=cyberpunk_visual_contact::clearFraction(fits);
                        if(part<1.f&&span/64.f>.001f){
                            const float lower=part;
                            part+=cyberpunk_visual_contact::clearFraction([&](float t){return fits(lower+t/64.f);})/64.f;
                        }
                    }
                    // Clipping a grip right to the last fraction of a
                    // millimetre can trap the palm or the blade at the next
                    // shoulder update. Reserve up to 18 mm of the blocked arc,
                    // retaining at least 70% of the certified advance. This
                    // also has to fit today's two arms and their swept path.
                    // Preserve precise forearm contact when just rolling a resting
                    // single wrist or slowly sliding it along the surface.
                    const bool movingGrip=frame.support||length(sub(target.wrist,start.wrist))>.40f*recoverySeconds(time,shownGrip.time);
                    if(movingGrip&&!shifted&&!carried&&part>0.f&&part<1.f&&span>.0001f){
                        const float padded=std::max(part*.70f,part-.018f/span);
                        if(fits(padded))part=padded;
                    }
                    if(!shifted&&((part<=0&&!carried)||!fits(part)))continue;
                    // Carrying the grip along the body at the previous angle
                    // is a valid slide, but it must not pre-empt a clear turn.
                    // Keep that exact candidate if a fitted pivot cannot pass.
                    // A tiny nonzero clipped fraction can look exactly like a freeze.
                    // Keep the certified stop as a backup, but allow the wrist to
                    // move around the obstruction before committing that stop.
                    const float interval=recoverySeconds(time,shownGrip.time);
                    const bool pinned=part<.25f && interval>0 && span>interval*2.f &&
                                      length(sub(target.wrist,start.wrist))>interval && worldReady &&
                                      scene->complete && !output.crossedUnresolved && !drawn.face.touching;
                    if(movingGrip&&!shifted&&((part*angle<.001f&&angle>.03f)||pinned)){
                        slideFallback.swap(retainedPose);haveSlideFallback=true;continue;
                    }
                }else if(placement==Placement::CarriedSlide){
                    if(!haveSlideFallback)continue;
                    retainedPose.swap(slideFallback);
                }else if(placement==Placement::TrackWrist){
                    // A blocked turn need not pin the entire hand. Transport
                    // the last valid arm(s), then test wrist travel separately
                    // from angular progress. A stationary controller never creeps.
                    const unsigned h=frame.holder;
                    // A player-only solve can also reach a bent-arm limit.
                    // Do not pin it to the prior wrist merely because there
                    // is no scenery producer. Never use this path across a
                    // lost or retained world contact, or a pending shape.
                    const auto previousWorldClear=[&]{
                        if(!drawn.scene||drawn.continued||!drawn.scene->retainedMasks.empty()||
                           !drawn.scene->unavailable.empty())return false;
                        if(drawn.scene->playerOnly)return !drawn.worldCount;
                        const auto &prior=drawn.world.scene;
                        if(!prior||!prior->complete||prior->surfaces.size()!=drawn.worldCount||
                           prior->motion.size()!=drawn.worldCount||
                           !contact_control::service.unchangedForHeldContact(drawn.world,request))return false;
                        // First missed update. Use the previous acquisition only
                        // to veto motion, never as fresh scenery. Bound the whole
                        // swept grip plus the maximum 20 cm candidate step.
                        const contact_runtime::BladeTurn arc(shownGrip.hand[h],frame.hand[h]);
                        if(!arc.measured)return false;
                        const float cover=.2f+std::max(.9f,arc.reach);
                        for(size_t i=0;i<drawn.worldCount;++i){
                            const auto &surface=prior->surfaces[i];
                            const auto &motion=prior->motion[i];
                            if(!surface||surface->kind!=Kind::World||surface->form!=contact_scene::Form::Mesh||
                               surface->moving||surface->traceSolid||surface->bodyHistory||!motion.known||
                               motion.translates||length(motion.atOrigin)>.0001f)return false;
                            for(const auto &column:motion.gradient)if(length(column)>.0001f)return false;
                            for(unsigned side=0;side<2;++side){
                                if(!shownGrip.hand[side].valid||!frame.hand[side].valid)return false;
                                const V a=sub(shownGrip.hand[side].wrist,prior->origin);
                                const V b=sub(frame.hand[side].wrist,prior->origin);
                                if(surface->mesh.intersectsPath(a,b,cover))return false;
                            }
                        }
                        return true;
                    };
                    const bool bodyOnly=!worldReady&&scene->playerOnly&&!continuedWorld&&!worldCount&&
                        scene->retainedMasks.empty()&&scene->unavailable.empty()&&previousWorldClear()&&
                        !heldWorld.current(contact_control::service,request);
                    // A smoothing offset can outlive a floor/prop hit. Until the
                    // offset reached zero, the previous face vetoed all wrist
                    // tracking, even with both grips in open air. Refit only on
                    // the free side of a verified static surface. A correction
                    // must clear BOTH the physical and last displayed sweeps.
                    const auto &oldFace=drawn.face;
                    // In a one-hand withdrawal the normal slide is preferable.
                    // Only retry when the holding upper arm rejected that pose
                    // at the previous blade contact, with no other hand pin.
                    const bool liftingBlade=sameVisibleItem && frame.hands &&
                        !shownGrip.support && !drawn.tracked.support && !drawn.following &&
                        final.obstruction.body==(h?5u:1u) && oldFace.touching &&
                        drawn.accepted.contact[h].worldWeapon && !drawn.accepted.contact[h].worldHand &&
                        contact_blade_anchor::faceGap(shownGrip.hand[h],oldFace)<.01f;
                    const bool returningGrip=worldReady && drawn.scene && scene->complete &&
                        !continuedWorld && !drawn.continued && !drawn.fixed &&
                        !joining && !releasing && (sameJoinedItem || liftingBlade) &&
                        frame.support==drawn.shown.support && !stop.touching &&
                        oldFace.touching && oldFace.kind==Kind::World && unit(oldFace.normal) &&
                        !output.contact[1-h].worldWeapon && !output.contact[1-h].worldHand &&
                        scene->retainedMasks.empty() && scene->unavailable.empty() &&
                        staticArmSurface(oldFace.surface) &&
                        contact_blade_anchor::faceGap(frame.hand[h],oldFace)>.003f &&
                        contact_blade_anchor::faceGap(shownGrip.hand[h],oldFace)>=-.00047f &&
                        contact_blade_anchor::faceGap(drawn.shown.hand[h],oldFace)>=-.00047f;
                    if((!bodyOnly&&(!worldReady||!scene->complete))||!haveBody||!checkTravel||!sameReleasedItem||fixedGrips||
                       output.crossedUnresolved||drawn.worldSupportRemoved||
                       stop.touching||(!returningGrip&&(drawn.face.touching||drawn.following))||drawn.finiteManifold||
                       touch.worldWeapon||touch.worldHand||frame.support!=shownGrip.support||
                       drawn.tracked.time!=shownGrip.time||time-shownGrip.time>100000000ull||
                       !final.worldValid())continue;
                    // The presentation pose can be several ticks behind the
                    // physical solver. Try the physical grip first, then a
                    // bounded retry from the actual displayed grip. Both paths
                    // have to pass regardless of which seed supplies the pose.
                    const bool separate=returningGrip && (drawn.following||drawn.shown.time!=shownGrip.time);
                    bool advanced=false;
                    for(unsigned origin=0;origin<=(separate?1u:0u);++origin){
                        const bool useDisplayed=origin!=0;
                        const auto &trackingGrip=useDisplayed?drawn.shown:shownGrip;
                        const auto &trackingScene=useDisplayed?sweepFromDisplayed():sweepFromShownGrip();
                        const auto &trackingPose=useDisplayed&&drawn.following?visualPose:appliedPose;
                        const float *trackingNode=useDisplayed&&drawn.following?visualNode:appliedNode;
                        static std::vector<float> transported;
                        reachedAgain=false;
                        if(!workspace.retainGrasp(transported,pose,trackingPose,count,parents,armsD,held,h,frame.support,nodeMatrix,scale)){
                            if(returningGrip && !frame.support)continue;
                            // Either arm can change length as its tracked wrist
                            // extends. A rigid shoulder copy requires both link
                            // lengths (and a joined shoulder shift) within 0.5 mm.
                            // Refit the owned arm(s) even for a single-hand grip.
                            // Otherwise the fallback holds the previous world pose
                            // through an entire extended swing (path 20, arm 5/6).
                            // Using today's basis on both sides carries the previous
                            // grasp in actor space. This seed still needs every sweep.
                            const V freePlane{};
                            if(!workspace.retainWorldGrasp(transported,pose,trackingPose,count,parents,armsD,held,h,frame.support,
                                                         nodeMatrix,nodeMatrix,scale,g_armBodyA,&freePlane))continue;
                            reachedAgain=true;
                        }
                        // The seed already follows the shoulders in model space. Measure
                        // that seed in today's frame before steering it toward tracking.
                        // All clearance sweeps still start at the actual prior world pose.
                        retainedPose=transported;
                        auto carried=frame;
                        if(!measureGrip(carried))continue;
                        if(liftingBlade){
                            // Replacing an already working free slide with a partial fit
                            // can make the hand lag. Intervene only if the solver would
                            // otherwise carry the old pose along with the shoulders.
                            if(haveSlideFallback)continue;
                            auto fixed=rig;fixed.pose=retainedPose.data();
                            contact_runtime::Output anchor{};
                            for(unsigned i=0;i<2;++i)anchor.valid[i]=carried.hand[i].valid;
                            if(!contact_avatar::clearFinal(fixed,carried,anchor)||
                               !contact_runtime::clearGripPath(shownGrip,carried,sweepFromShownGrip(),&tested,true,true)||
                               !final.worldValid())continue;
                        }
                        contact_pose::Basis oldBasis,newBasis;
                        if(!oldBasis.set(trackingNode,scale)||!newBasis.set(nodeMatrix,scale))continue;
                        const auto &base=carried.hand[h];
                        const V start=base.wrist;
                        const V target=frame.hand[h].wrist;
                        V drift=sub(sub(target,start),newBasis.worldVector(oldBasis.modelVector(
                                    sub(drawn.tracked.hand[h].wrist,trackingGrip.hand[h].wrist))));
                        const float seek=length(sub(target,start));
                        const float recent=length(drift);
                        // Either grip can sweep the entire blade around a fixed
                        // dominant wrist. Measure only new controller-driven rotation
                        // in actor space. Neither body yaw nor a stationary request
                        // held beyond an obstacle can supply a fresh movement budget.
                        const bool pivotOnly=seek<.0005f||recent<.0005f;
                        float arc=0.f;
                        if(pivotOnly){
                            const auto &prior=drawn.tracked.hand[h],&current=frame.hand[h];
                            if(!prior.weapons||prior.weapons!=current.weapons||prior.item!=current.item)continue;
                            for(unsigned k=0;k<prior.weapons;++k){
                                const auto &a=prior.weapon[k],&b=current.weapon[k];
                                for(unsigned j=0;j<2;++j){
                                    const V oldRay=oldBasis.modelVector(sub(j?a.b:a.a,prior.wrist));
                                    const V newRay=sub(j?b.b:b.a,current.wrist);
                                    arc=std::max(arc,length(sub(newRay,newBasis.worldVector(oldRay))));
                                }
                            }
                            if(arc<.002f)continue;
                        }
                        const float dt=recoverySeconds(time,trackingGrip.time);
                        // The 20 cm coverage proof belongs only to a missing scenery
                        // sample. With fresh geometry use elapsed tracking time and
                        // the same continuity bound as the physical sweep.
                        const float cap=bodyOnly?.20f:std::min(.75f,continuousTravel(time-shownGrip.time));
                        const float allowed=std::min(cap,pivotOnly?std::min(arc,3.f*dt):std::min(seek,recent+3.5f*dt));
                        const auto forward=contact_runtime::BladeTurn(base,frame.hand[h]);
                        if(!forward.measured)continue;
                        float maxTurn=pivotOnly?std::min(1.f,(arc+3.5f*dt)/std::max(.0001f,forward.angle*forward.reach)):1.f;
                        // Allow the measured turn plus time-based recovery so
                        // one clear frame does not replay the entire blocked arc.
                        const unsigned lastPath=drawn.accepted.gripPath&63u;
                        if(frame.support && forward.angle>.5f && (lastPath==15 || lastPath==20 || lastPath==21)){
                            const contact_runtime::BladeTurn rawTurn(drawn.tracked.hand[h],frame.hand[h]);
                            if(rawTurn.measured)maxTurn=std::min(maxTurn,(rawTurn.angle+dt*9.f)/forward.angle);
                        }
                        bool found=false;
                        const V move=pivotOnly?V{}:mul(sub(target,start),allowed/seek);
                        V normal{};float gap=0;
                        const bool resting=contact_runtime::restingBodySide(base,trackingScene,frame.support?3u:1u<<h,normal,gap);
                        if(resting)drift=add(drift,mul(normal,std::max(0.f,.002f-gap-dot(drift,normal))));
                        // At a body corner neither the requested nor sliding step
                        // may clear. Test a short lift along the measured contact
                        // normal, bounded by time and the same wrist travel budget.
                        const bool retreat=resting||contact_geometry::normal(output.translation[h],normal);
                        const V outward=retreat?
                            mul(normal,std::min({.04f,allowed,2.f*recoverySeconds(time,shownGrip.time)})):V{};
                        // A rolled grip can jam against the forearm and chest
                        // before it reaches its resting plane, even one-handed.
                        // Try both sides of the chest inside the same motion
                        // budget. Every proposal still needs the full sweep.
                        V lift{},left{},right{};
                        if(frame.hand[0].valid&&frame.hand[1].valid){
                            V shoulder[2];
                            for(unsigned i=0;i<2;++i)shoulder[i]=add(frame.hand[i].wrist,frame.hand[i].reach.center);
                            V away=sub(start,mul(add(shoulder[0],shoulder[1]),.5f)),lateral;
                            away.z=0;
                            if(contact_geometry::normal(away,away)&&contact_geometry::normal(sub(shoulder[0],shoulder[1]),lateral)){
                                const float reach=std::min({.06f,allowed,3.f*recoverySeconds(time,shownGrip.time)});
                                lift=mul(away,reach);
                                if(contact_geometry::normal(add(away,mul(lateral,.55f)),left))left=mul(left,reach);
                                if(contact_geometry::normal(sub(away,mul(lateral,.55f)),right))right=mul(right,reach);
                            }
                        }
                        // A joined hilt can turn through a shorter wrist step even
                        // when the full step jams the lower hand at the arm limit.
                        // An early translation-only success used to stop all rotation
                        // for several samples, then release the accumulated angle at once.
                        // Try each reachable wrist step at this angle before giving
                        // up more rotation. Use the same order when a single arm owns the grip.
                        // A fixed wrist first turns in place, then tries returning
                        // toward its controller or retracting slightly to free the
                        // supporting arm. All candidates pass the same body sweep.
                        // Both wrists can be near their reach limits together. A
                        // shorter radius or an in-place pivot can clear where every
                        // outward step failed. These are still just candidates for
                        // the two-arm, body and scenery sweeps below.
                        // The previous first-fit order could pick a backwards nudge
                        // while the wrist was trying to cross an arm. Test tangential
                        // progress with clearance before trying arbitrary relief.
                        const bool advancing=!bodyOnly&&!pivotOnly && recent>dt && seek>.02f;
                        const auto slidePast=[&](V n){
                            if(!advancing||!contact_geometry::normal(n,n))return V{};
                            const V tangent=sub(move,mul(n,std::min(0.f,dot(move,n))));
                            const V proposed=add(tangent,mul(n,std::min(.045f,allowed*.50f)));
                            return mul(proposed,std::min(1.f,allowed/std::max(.0001f,length(proposed))));
                        };
                        // Around the elbow the free direction can be vertical. The
                        // torso lift vectors below are horizontal by construction.
                        // Try a short rising/falling arc before anchoring in space.
                        const float rise=std::min({allowed*.65f,dt*2.5f,.045f});
                        const V along=mul(move,.30f),up{0,0,move.z<0.f?-rise:rise};
                        // At the shoulder and chest seam a pure lateral or upward
                        // step can be blocked on both sides. Also try the diagonal
                        // tangent before giving up rotation. These are candidates
                        // only, subject to the same travel cap and full sweep.
                        const V moves[]={move,pivotOnly?mul(sub(target,start),std::min(1.f,allowed/std::max(.0001f,seek))):drift,
                                         slidePast(normal),slidePast(lift),
                                         pivotOnly?V{}:mul(move,.80f),pivotOnly?V{}:mul(move,.60f),
                                         pivotOnly?mul(lift,-.45f):mul(move,.35f),outward,lift,left,right,
                                         mul(lift,-.65f),mul(left,-1.f),mul(right,-1.f),
                                         advancing?add(along,up):V{},advancing?sub(along,up):V{},
                                         add(lift,up),sub(lift,up),add(right,up),sub(right,up),add(left,up),sub(left,up),
                                         mul(lift,1.5f),mul(left,1.5f),mul(right,1.5f),V{}};
                        // Try an oblique step before keeping the grip at the
                        // old angle. Compute the relative velocity of the closest
                        // material, not just the translation of the wrist: a blocked
                        // tip can slide as the hilt advances and turns around it.
                        const auto steerGrip=[&](float gain,V& motion,fbik::Rot& rotation){
                            if(!base.weapons||forward.angle<.003f)return false;
                            const auto &r=forward.rotation.m;
                            V axis;
                            if(!contact_geometry::normal({r[7]-r[5],r[2]-r[6],r[3]-r[1]},axis))return false;
                            V spin=mul(axis,std::min(.46f,forward.angle*maxTurn)*gain);
                            motion=mul(move,gain);
                            struct Constraint {V normal,angular;float need;};
                            Constraint planes[64];unsigned count=0;
                            const auto &current=trackingScene;
                            const auto collect=[&](const contact_runtime::Capsule &piece,const contact_scene::Surface& body){
                                const V a=add(current.origin,body.a),b=add(current.origin,body.b);
                                V apart,at;
                                if(length(piece.halfWidth)>.00001f){
                                    if(!contact_runtime::axisToBladePanel(a,b,piece,apart,at))return;
                                }else{
                                    float p,q;apart=contact_scene::closestLinks(piece.a,piece.b,a,b,p,q);
                                    at=add(a,mul(sub(b,a),q));
                                }
                                V n;
                                const float gap=length(apart)-body.radius-piece.radius;
                                if(gap>.20f||gap<-.08f||count>=std::size(planes)||!contact_geometry::normal(apart,n))return;
                                const V lever=sub(add(at,apart),start);
                                planes[count++]={n,contact_geometry::cross(lever,n),.002f-gap};
                            };
                            for(const auto &ptr:current.surfaces){
                                // The other arm is an independent moving obstacle
                                // when one hand owns the grip. Excluding that arm
                                // here steered the blade directly into the sweep veto.
                                if(!ptr||ptr->kind!=Kind::Player||ptr->form!=contact_scene::Form::Capsule)continue;
                                // Use the upper arm as a steering hint even when
                                // deferred to the final arm fit. Never project the
                                // holder away from its own hand or wrist seat.
                                const bool drivenArm=ptr->attachedHandMask&(frame.support?3u:(1u<<h));
                                const unsigned limb=unsigned(ptr->id&31u);
                                if(drivenArm&&limb!=1&&limb!=5)continue;
                                if((ptr->parts&2)||drivenArm)for(unsigned k=0;k<base.weapons;++k)collect(base.weapon[k],*ptr);
                                if(frame.hands&&(ptr->parts&1))for(unsigned side=0;side<2;++side){
                                    if((!frame.support&&side!=h)||(ptr->attachedHandMask&(1u<<side)))continue;
                                    const auto& hand=carried.hand[side];
                                    if(hand.valid&&hand.palmTracked)collect({hand.palm,hand.palm,hand.radius},*ptr);
                                }
                            }
                            if(!count)return false;
                            bool constrained=false;
                            constexpr float inertia=14.f;
                            for(unsigned pass=0;pass<6;++pass)for(unsigned i=0;i<count;++i){
                                const auto& p=planes[i];const float error=p.need-dot(motion,p.normal)-dot(spin,p.angular);
                                if(error<=.00005f)continue;
                                constrained=true;
                                const float impulse=error/(1.f+inertia*dot(p.angular,p.angular));
                                motion=add(motion,mul(p.normal,impulse));
                                spin=add(spin,mul(p.angular,inertia*impulse));
                            }
                            if(!constrained||!finite(motion)||!finite(spin))return false;
                            const float bound=std::min({1.f,allowed/std::max(.0001f,length(motion)),
                                                         std::min(.55f,forward.angle*maxTurn)/std::max(.0001f,length(spin))});
                            spin=mul(spin,bound);motion=mul(motion,bound);
                            if(length(spin)<.002f||!contact_geometry::normal(spin,axis))return false;
                            rotation=fbik::axisAngle(&axis.x,length(spin));return true;
                        };
                        // Prefer meaningful angular travel to a numerically valid
                        // 1.5% nudge that leaves the wrist pinned for several poses.
                        constexpr float gripTurns[]={1.f,.65f,.35f,.15f,.06f,0.f,-.20f};

                        const unsigned moveCount=std::size(moves);
                        const unsigned turnCount=std::size(gripTurns);
                        static std::vector<float> closestGrip,partialGrip;
                        bool partial=false,partialSteered=false;
                        const unsigned maxChecks=useDisplayed?4:8;
                        float bestCost=1.e10f;unsigned extra=0,upperMisses=0,displayTrials=0;
                        for(unsigned outer=0;outer<(useDisplayed?2u:turnCount) && displayTrials<=maxChecks;++outer){
                            for(unsigned inner=0;inner<moveCount+unsigned(outer<4);++inner){
                                // Repeated failed upper-arm fits are expensive.
                                // Use a deterministic reduced search after 14 misses,
                                // retaining each angle, direct and sliding motion,
                                // a shorter step, lift, pivot and contact steering.
                                const bool crowded=upperMisses>=14&&frame.support&&frame.gripTaken[0]&&frame.gripTaken[1];
                                if(found){if(useDisplayed||crowded||!extra)break;--extra;}
                                if((crowded||useDisplayed)&&inner<moveCount-1&&inner!=0&&inner!=1&&inner!=2&&inner!=6&&inner!=8)continue;
                                V motion{};fbik::Rot turn{};
                                if(inner==moveCount){
                                    if(!steerGrip(gripTurns[outer],motion,turn))continue;
                                }else{
                                    motion=moves[inner];
                                    if(pivotOnly){
                                        if(gripTurns[outer]<=0.f||(inner>0&&length(motion)<.00025f))continue;
                                    }else if(length(motion)>cap+.000001f||(length(motion)<.00025f&&
                                             !(inner+1==moveCount&&gripTurns[outer]>0.f)))continue;
                                    const float progress=gripTurns[outer]*maxTurn;
                                    turn=fbik::scaled(forward.rotation,std::max(progress,-.10f/std::max(.0001f,forward.angle)));
                                }
                                const V proposed=add(start,motion);
                                if(!workspace.pivotGrasp(retainedPose,transported.data(),count,parents,armsD,held,h,frame.support,
                                                    nodeMatrix,scale,g_armBodyA,turn,V{},0,&proposed))continue;
                                auto next=frame;
                                if(!measureGrip(next))continue;
                                auto placed=rig;placed.pose=retainedPose.data();
                                contact_runtime::Output stay{};
                                for(unsigned i=0;i<2;++i)stay.valid[i]=next.hand[i].valid;
                                // A pivot can put the default elbow on the wrong side
                                // of the blade. Only refit arms owned by this grip.
                                // A one-handed grip must never move the free elbow.
                                // Finger rotations cannot clear blocked hardware.
                                int blocked=-1;contact_avatar::BlockedSkin skin{};
                                if(!contact_avatar::clearFinal(placed,next,stay,&blocked,&skin)&&
                                   !(blocked>=0 && (frame.support||blocked==int(h)) &&
                                     fitGripElbows(placed,next,stay,blocked,frame.support?3u:1u<<h,bodyOnly?nullptr:scene.get(),
                                                   &tested,false,skin.part==Part::Hand))){
                                    if(skin.body==1||skin.body==5)++upperMisses;
                                    continue;
                                }
                                contact_scene::Scene observed;
                                if(!contact_avatar::withPosedArms(placed,trackingGrip,next,trackingScene,observed,bodyOnly))continue;
                                contact_runtime::GripPathContact cut;
                                if(!contact_runtime::clearGripPath(trackingGrip,next,observed,&tested,bodyOnly,false,0,false,0,0,nullptr,&cut,false,
                                    returningGrip?oldFace.surface:0,returningGrip?.00047f:0.f)){
                                    const unsigned bone=unsigned(cut.hit.surface&31u),side=bone>=5?1u:0u;
                                    if(!cut.hit.touching||cut.hit.kind!=Kind::Player||cut.part!=Part::Weapon||
                                       !contact_avatar::clearGraspArm(placed,trackingGrip,next,observed,side)||
                                       !contact_runtime::clearGripPath(trackingGrip,next,observed,&tested,bodyOnly,false,1u<<side))continue;
                                }
                                contact_avatar::GripTurnArms checked{placed,trackingGrip,next,observed,tested};
                                // clearArmTravel checks only external surfaces.
                                if(!bodyOnly&&!checked.clearArmTravel(observed,trackingGrip,next))continue;
                                if(returningGrip){
                                    if(++displayTrials>maxChecks)break;
                                    if(contact_blade_anchor::faceGap(next.hand[h],oldFace)<.001f)continue;
                                    if(separate){
                                        const auto &otherGrip=useDisplayed?shownGrip:drawn.shown;
                                        const auto &otherScene=useDisplayed?sweepFromShownGrip():sweepFromDisplayed();
                                        contact_scene::Scene previousHold;
                                        if(!contact_avatar::withPosedArms(placed,otherGrip,next,otherScene,previousHold)||
                                           !contact_runtime::clearGripPath(otherGrip,next,previousHold,&tested,false,false,0,false,0,0,nullptr,nullptr,false,oldFace.surface,.00047f))continue;
                                        contact_avatar::GripTurnArms otherTravel{placed,otherGrip,next,previousHold,tested};
                                        if(!otherTravel.clearArmTravel(previousHold,otherGrip,next))continue;
                                    }
                                }
                                // Rank only fully certified alternatives. Estimate the
                                // error at the wrist and a point 18 cm along the grip.
                                // A good full step still exits without extra solves.
                                const float gap=length(sub(next.hand[h].wrist,target));
                                // A pivot can follow the tip yet leave the wrist
                                // behind during a translating stroke. Keep this
                                // fully checked alternative as a fallback and try
                                // for a shorter arc with meaningful wrist travel.
                                if(!found&&advancing&&allowed>.01f&&gap>.02f&&
                                   length(sub(next.hand[h].wrist,start))<.10f*recent){
                                    if(!partial){partialGrip=retainedPose;partial=true;partialSteered=inner==moveCount;}
                                    continue;
                                }
                                if(!found&&(!advancing||gap<.015f)){
                                    steered=inner==moveCount;found=true;break;
                                }
                                const float remaining=contact_runtime::BladeTurn(next.hand[h],frame.hand[h]).angle;
                                const float cost=gap*gap+.0324f*remaining*remaining;
                                if(cost<bestCost){
                                    if(!found)extra=9;
                                    bestCost=cost;steered=inner==moveCount;
                                    closestGrip=retainedPose;found=true;
                                }
                            }
                            if(found)break;
                        }
                        if(!found&&partial){retainedPose.swap(partialGrip);steered=partialSteered;found=true;}
                        if(!found)continue;
                        if(bestCost<1.e10f)retainedPose.swap(closestGrip);
                        advanced=true;
                        break;
                    }
                    if(!advanced)continue;
                }else if(placement==Placement::FollowShoulders){
                    if(!workspace.retainGrasp(retainedPose,pose,appliedPose,count,parents,armsD,held,frame.holder,frame.support,nodeMatrix,scale))continue;
                }else if(placement==Placement::RequestedGrip){
                    if(!frame.support||!output.valid[0]||!output.valid[1])continue;
                    retainedPose.assign(pose,pose+size_t(count)*16);
                    if(!workspace.apply(retainedPose.data(),count,parents,armsD,held,nodeMatrix,scale,g_armBodyA,output,true).accepted)continue;
                }else if(placement==Placement::JoinShownGrip){
                    if(!joining||!holdingContact||!stop.touching)continue;
                    const auto &last=shownGrip.hand[frame.holder];
                    const auto &hand=frame.hand[frame.holder];
                    const auto turn=contact_runtime::BladeTurn(hand,last);
                    V anchor;
                    if(!contact_blade_anchor::wrist(last,hand,stop,turn.rotation,false,anchor))anchor=last.wrist;
                    if(!workspace.pivotGrasp(retainedPose,pose,count,parents,armsD,held,frame.holder,true,
                                             nodeMatrix,scale,g_armBodyA,turn.rotation,stop.normal,0,&anchor))continue;
                }else if(!workspace.retainWorldGrasp(retainedPose,pose,appliedPose,count,parents,armsD,held,
                          frame.holder,frame.support,nodeMatrix,appliedNode,scale,g_armBodyA,
                           placement==Placement::SlideOldGrip?&stop.normal:nullptr))continue;

                auto next=frame;
                if(!measureGrip(next))continue;
                contact_runtime::Output stay{};
                for(unsigned h=0;h<2;++h)stay.valid[h]=next.hand[h].valid;
                auto placedRig=rig;placedRig.pose=retainedPose.data();
                int blocked=-1;
                if(!contact_avatar::clearFinal(placedRig,next,stay,&blocked)&&
                   !(worldGrip&&blocked>=0&&fitGripElbows(placedRig,next,stay,blocked,
                       frame.support?3u:1u<<frame.holder,scene.get(),worldReady?&tested:nullptr)))continue;
                if(placement==Placement::ReleaseFromWorld&&withdrewFromWorld){
                    contact_scene::Scene visible;
                    if(!contact_avatar::withPosedArms(rig,shownGrip,next,sweepFromShownGrip(),visible)||
                       !contact_runtime::clearGripPath(shownGrip,next,visible,&tested,true))continue;
                // TrackWrist already swept both actual posed arms and the whole grip.
                // Repeating the cast against the rejected animation would pin it again.
                }else if(placement!=Placement::TrackWrist&&!contact_runtime::clearGripPath(shownGrip,next,sweepFromShownGrip(),worldReady?&tested:nullptr,true,true)&&
                         !(frame.support&&contact_runtime::clearOnContact(shownGrip,next,sweepFromShownGrip(),stop,worldReady?&tested:nullptr,true)))continue;
                if(!final.worldValid())continue;

                const bool moved=std::memcmp(pose,retainedPose.data(),size_t(count)*64)!=0;
                std::memcpy(pose,retainedPose.data(),size_t(count)*64);
                applied.accepted=true;applied.moved[frame.holder]=moved;
                if(frame.support)applied.moved[1-frame.holder]=moved;
                displayed=next;
                // 10 + Placement, bit 6 for moving-clavicle reseat, bit 7 for deflection.
                // Do not attribute a discarded pivot attempt to the later
                // fallback that actually reached the screen.
                posePath=10u+unsigned(placement);
                if(placement==Placement::TrackWrist)posePath|=(reachedAgain?64u:0u)|(steered?128u:0u);
                retained=placement!=Placement::RequestedGrip;
                if(retained){
                    for(unsigned h=0;h<2;++h){
                        output.valid[h]=stay.valid[h];output.translation[h]={};
                        if(h!=frame.holder&&!frame.support)output.contact[h]={};
                    }
                    // A retained pose is not a new impact. Never vibrate for
                    // sideways controller motion that the drawn grip could not follow.
                    for(auto &result:output.contact)for(unsigned i=0;i<result.count;++i){
                        result.contacts[i].shownSlide=0;
                        result.contacts[i].motionKnown=false;
                        result.contacts[i].awaitingSecondSample=false;
                    }
                    if(contactStep){
                        auto &touch=output.contact[frame.holder];
                        unsigned i=0;while(i<touch.count&&touch.contacts[i].surface!=stop.surface)++i;
                        if(i<std::size(touch.contacts)){
                            if(i==touch.count)++touch.count;
                            touch.contacts[i]=contact_blade_anchor::feedback(drawn.tracked,shownGrip,frame,next,stop);
                            touch.worldParts[i]|=2;
                        }
                        touch.valid=touch.constrained=touch.externalContact=touch.worldWeapon=true;
                    }
                    resolver.reset();
                }
                break;
            }
        }
        if(!applied.accepted&&sameGrip){
            if(stop.touching){
                // Translation can force the hand through the forearm, especially
                // when the player walks into a wall blade-first. Let the blade
                // turn along the actual wall and keep the wrist at its target.
                // A two-hand grasp can reach the deflected orientation by also
                // yielding a few centimetres at the wrist when one elbow is
                // fully extended. Every candidate is swept from the visible grip.
                struct Deflection {float extra,relief;bool atContact=false;float azimuth=0;};
                for(auto bend:{Deflection{.008f,0,true},Deflection{.008f,0},Deflection{.10f,0},Deflection{.30f,0},
                               Deflection{.10f,.045f},Deflection{.30f,.10f},Deflection{.65f,.16f},
                               Deflection{.008f,0,false,.24f},Deflection{.10f,0,false,.24f},
                               Deflection{.008f,0,false,.60f},Deflection{.10f,0,false,.60f},
                               Deflection{.008f,0,false,-.24f},Deflection{.10f,0,false,-.24f},
                               Deflection{.008f,0,false,-.60f},Deflection{.10f,0,false,-.60f}}){
                    if(bend.azimuth&&(!frame.support||stop.kind!=Kind::World||!hasBladeFace(frame)||!canRefine()))break;
                    fbik::Rot rotation;
                    if(!contact_runtime::glanceRotation(frame.hand[frame.holder],shownGrip.hand[frame.holder],stop,bend.extra,rotation,bend.azimuth))break;
                    V anchor;
                    if(bend.atContact&&(!holdingContact||!contact_blade_anchor::wrist(shownGrip.hand[frame.holder],
                        frame.hand[frame.holder],stop,rotation,true,anchor)))continue;
                    if(!workspace.pivotGrasp(retainedPose,pose,count,parents,armsD,held,frame.holder,frame.support,
                                             nodeMatrix,scale,g_armBodyA,rotation,stop.normal,bend.relief,
                                             bend.atContact?&anchor:nullptr))continue;
                    auto next=frame;if(!measureGrip(next))continue;
                    contact_runtime::Output stay{};
                    for(unsigned h=0;h<2;++h)stay.valid[h]=next.hand[h].valid;
                    auto placed=rig;placed.pose=retainedPose.data();
                    int blocked=-1;
                    if(haveBody&&!contact_avatar::clearFinal(placed,next,stay,&blocked) &&
                       (blocked<0||!fitGripElbows(placed,next,stay,blocked,frame.support?3u:1u<<frame.holder,
                                                  scene.get(),worldReady?&tested:nullptr)))continue;
                    // A fast one-handed approach can need the same curved path along the
                    // measured face as a two-handed one. Sweep the full blade at each step.
                    if(!contact_runtime::clearGripPath(shownGrip,next,sweepFromShownGrip(),worldReady?&tested:nullptr,true,true) &&
                       !contact_runtime::clearOnContact(shownGrip,next,sweepFromShownGrip(),stop,worldReady?&tested:nullptr,true))continue;
                    const unsigned free=1-frame.holder;
                    contact_runtime::Output other{};
                    if(handOn&&!frame.support&&next.hand[free].movable()){
                        // The off hand still meets the world and the newly
                        // deflected blade. Its separate solve cannot move the grip.
                        auto separate=next;separate.weapons=false;separate.hand[frame.holder].fixedGrip=true;
                        static contact_runtime::Resolver trial;
                        trial=freeHandResolver;
                        other=trial.step(separate,scene,worldReady?&tested:nullptr,true);
                        if(!other.valid[free])continue;
                        other.valid[frame.holder]=false;
                        if(!workspace.apply(retainedPose.data(),count,parents,armsD,held,nodeMatrix,scale,g_armBodyA,other,false).accepted ||
                           !measureGrip(next) || (haveBody&&!contact_avatar::clearFinal(placed,next,stay)))continue;
                        if(!final.worldValid())continue;
                        freeHandResolver=trial;
                    }else if(!final.worldValid())continue;
                    std::memcpy(pose,retainedPose.data(),size_t(count)*64);
                    displayed=next;applied.accepted=true;applied.moved[frame.holder]=true;
                    if(frame.support)applied.moved[1-frame.holder]=true;
                    output.valid[frame.holder]=true;output.translation[frame.holder]={};
                    if(!frame.support){
                        output.valid[free]=other.valid[free];output.translation[free]=other.translation[free];
                        output.contact[free]=other.contact[free];applied.moved[free]=other.contact[free].constrained;
                    }
                    auto &touch=output.contact[frame.holder];
                    touch.valid=touch.constrained=touch.externalContact=touch.worldWeapon=true;
                    if(!touch.count){
                        touch.count=1;
                        touch.contacts[0]=contact_blade_anchor::feedback(drawn.tracked,shownGrip,frame,next,stop);
                        touch.worldParts[0]=2;
                    }
                    resolver.reset();glanced=true;break;
                }
            }
        }
        if(!applied.accepted&&sameGrip&&haveBody&&stop.touching&&stop.kind==Kind::World&&frame.support&&shownGrip.support){
            const unsigned h=frame.holder;
            const auto &old=shownGrip.hand[h],&target=frame.hand[h];const contact_runtime::BladeTurn back(target,old);
            V along;
            if(!contact_geometry::normal(contact_geometry::cross(stop.normal,{0,0,1}),along))along={1,0,0};
            const V tangent=contact_geometry::cross(stop.normal,along);
            // A planted hilt and moving shoulders can leave one palm just inside
            // the torso. Search a small ring in the measured contact plane
            // around the previous visible grasp. A legal result must retain the
            // previous grip's orientation or lead gently toward tracking. Both
            // palms and the blade must clear Jin, scenery and the full sweep.
            const auto place=[&](const fbik::Rot &rotation,V wrist){
                if(!contact_blade_anchor::constrainWrist(target,rotation,stop,wrist))return false;
                if(!workspace.pivotGrasp(retainedPose,pose,count,parents,armsD,held,h,frame.support,nodeMatrix,
                                         scale,g_armBodyA,rotation,stop.normal,0,&wrist))return false;
                auto next=frame;if(!measureGrip(next))return false;
                auto placed=rig;placed.pose=retainedPose.data();
                contact_runtime::Output stay{};for(unsigned k=0;k<2;++k)stay.valid[k]=next.hand[k].valid;
                int blocked=-1;
                if(!contact_avatar::clearFinal(placed,next,stay,&blocked)&&
                   (blocked<0||!fitGripElbows(placed,next,stay,blocked,frame.support?3u:1u<<h,scene.get(),worldReady?&tested:nullptr)))return false;
                if(!contact_runtime::clearGripPath(shownGrip,next,sweepFromShownGrip(),worldReady?&tested:nullptr,true,true)&&
                   !contact_runtime::clearOnContact(shownGrip,next,sweepFromShownGrip(),stop,worldReady?&tested:nullptr))return false;
                if(!final.worldValid())return false;
                std::memcpy(pose,retainedPose.data(),size_t(count)*64);
                applied.accepted=applied.moved[h]=true;if(frame.support)applied.moved[1-h]=true;
                displayed=next;retained=true;output=stay;
                auto &touch=output.contact[h];touch.valid=touch.constrained=true;
                if(contact_blade_anchor::faceGap(next.hand[h],stop)<.003f){
                    touch.worldWeapon=touch.externalContact=true;touch.count=1;touch.worldParts[0]=2;
                    touch.contacts[0]=contact_blade_anchor::feedback(drawn.tracked,shownGrip,frame,next,stop);
                }
                resolver.reset();return true;
            };
            // At longer sample intervals the shoulder may have travelled much
            // further than the old two fixed tangent probes. Start where the
            // tracked motion meets the face, then solve sideways around the
            // body. Both hands stay rigidly attached to the same grip.
            if((bodyAtWall||holdingContact)&&unit(stop.normal)&&time>shownGrip.time&&time-shownGrip.time<=100000000ull){
                const V motion=sub(target.wrist,drawn.tracked.hand[h].wrist);
                const V incoming=add(old.wrist,motion);
                const float depth=std::max(.001f,-dot(motion,stop.normal));
                const float budget=std::min(.15f,length(motion)+3.5f*recoverySeconds(time,shownGrip.time));
                const V shoulder=add(target.wrist,target.reach.center);
                const V handed=dot(along,sub(shoulder,add(frame.hand[1-h].wrist,frame.hand[1-h].reach.center)))<0?mul(along,-1.f):along;
                for(float multiple:{0.f,1.f,2.f,3.f,4.f,6.f}){
                    float distance=std::min(budget,depth*multiple);
                    if(place(back.rotation,add(incoming,mul(handed,distance))))break;
                    if(distance>=budget||!canRefine())break;
                }
                // On short, irregular frames the shoulder can overtake the
                // active limiter. Try one final tangent with room to clear
                // the moving chest, only after all closer placements failed.
                if(!applied.accepted&&canRefine()&&budget<.15f)
                    place(back.rotation,add(incoming,mul(handed,std::min(.15f,budget+recoverySeconds(time,shownGrip.time)))));
            }
            for(float radius:{.015f,.035f})for(unsigned dir=0;dir<8&&!applied.accepted;++dir){
                if((dir||radius>.015f)&&!canRefine())break;
                const float phi=float(dir)*.78539816f;
                const V step=add(mul(tangent,std::cos(phi)),mul(along,std::sin(phi)));
                const V wrist=add(old.wrist,mul(step,radius));
                for(float keep:{1.f,.75f})if(place(fbik::scaled(back.rotation,keep),wrist))break;
            }
            // A round bokken can roll inside a planted two-hand grasp. If the
            // ordinary candidates leave a forearm in the shaft, try a small
            // turn about the shaft itself. Moving both wrists and the socket
            // together preserves their authored positions and orientations.
            if(!applied.accepted&&contactItems.has(h,contact_items::TrainingSword)){
                const auto &shaft=old.weapon[0];
                V axis;
                if(contact_geometry::normal(sub(shaft.b,shaft.a),axis))for(float angle:{-.08f,.08f}){
                    const auto spin=fbik::axisAngle(&axis.x,angle);
                    auto rotation=back.rotation;
                    for(int col=0;col<3;++col){
                        const V v{back.rotation.m[col],back.rotation.m[3+col],back.rotation.m[6+col]};
                        const auto turned=contact_runtime::BladeTurn::rotate(spin,v);
                        rotation.m[col]=turned.x;rotation.m[3+col]=turned.y;rotation.m[6+col]=turned.z;
                    }
                    const V offset=contact_runtime::BladeTurn::rotate(spin,sub(old.wrist,shaft.a));
                    if(place(rotation,add(shaft.a,add(offset,mul(tangent,.015f)))))break;
                }
            }
        }
        if(mayRetry&&acquireReplacement()){
            std::memcpy(pose,rawWhileHeld.data(),size_t(count)*64);
            resolver=previousResolver;body=previousBody;holdingContact=previouslyHolding;
            continue;
        }
        // An impossible katana pose leaves the blade at its rendered, raw
        // location. It must not cancel the separate arm pressing into scenery.
        // Solve the free hand again against that exact stationary grip/weapon,
        // after all attempts to retain the blocked blade have been exhausted.
        {
        const auto beforeRecovery=applied;
        const auto beforeFlags=output;
        const auto beforePose=displayed;
        const bool continuing=sameGrip&&!frame.support&&!drawn.shown.support&&hasBladeFace(frame)&&
           worldReady&&handOn&&haveBody&&drawn.scene&&drawn.shown.time<time&&time-drawn.shown.time<=100000000ull&&
           stop.touching&&stop.kind==Kind::World&&drawn.shown.hand[frame.holder].valid;
        const auto distance=[](const contact_runtime::Hand &a,const contact_runtime::Hand &b){
            if(!a.valid||!b.valid||a.weapons!=b.weapons)return 0.f;
            float travel=length(sub(a.wrist,b.wrist));
            for(unsigned i=0;i<a.weapons;++i)for(float rail:{-1.f,1.f}){
                const auto &x=a.weapon[i],&y=b.weapon[i];
                travel=std::max({travel,length(add(sub(x.a,y.a),mul(sub(x.halfWidth,y.halfWidth),rail))),
                                        length(add(sub(x.b,y.b),mul(sub(x.halfWidth,y.halfWidth),rail)))});
            }
            return travel;
        };
        const auto h=frame.holder;
        const float priorTravel=continuing&&applied.accepted?distance(drawn.shown.hand[h],displayed.hand[h]):0;
        const float rawBudget=continuing?distance(drawn.tracked.hand[h],frame.hand[h])+3.5f*recoverySeconds(time,drawn.shown.time):0;
        bool clearHand=true;
        if(continuing&&frame.hands){
            const auto &open=frame.hand[1-h],&beforeOpen=drawn.shown.hand[1-h];
            const auto &grip=drawn.shown.hand[h];
            const V relativeStep=sub(sub(open.palm,beforeOpen.palm),sub(frame.hand[h].palm,drawn.shown.hand[h].palm));
            const float travel=length(relativeStep);
            const float boundary=std::max(open.radius,open.shape.bound)+.045f+std::min(.16f,2.f*travel);
            if(open.valid&&beforeOpen.valid)for(const auto *reference:{&grip,static_cast<const contact_runtime::Hand*>(&frame.hand[h])}){
             for(unsigned j=0;j<reference->weapons&&clearHand;++j){
                const auto &piece=reference->weapon[j];if(!piece.gripHardware)continue;
                float u,v;const V gap=contact_scene::closestLinks(beforeOpen.palm,open.palm,piece.a,piece.b,u,v);
                clearHand=length(gap)>boundary+piece.radius+length(piece.halfWidth);
             }
            }
        }
        // A real movement of a full hand-width can require a large deflection.
        // Bias toward the visible orientation only during a relatively steady contact.
        clearHand=clearHand&&continuing&&distance(drawn.tracked.hand[h],frame.hand[h])<frame.hand[h].radius;
        const bool improve=clearHand&&continuing&&applied.accepted&&holdingContact&&checkTravel&&priorTravel>2.f*rawBudget+.003f&&
            contact_blade_anchor::faceGap(frame.hand[h],stop)<-.001f&&rawWhileHeld.size()==size_t(count)*16;
        static std::vector<float> knownLegal;
        if(improve){
            knownLegal.assign(pose,pose+size_t(count)*16);
            std::memcpy(pose,rawWhileHeld.data(),size_t(count)*64);
            applied={};
        }
        if(!applied.accepted&&continuing){
            const unsigned h=frame.holder,free=1-h;
            const auto &prior=drawn.shown.hand[h],&tracked=frame.hand[h];
            const auto back=contact_runtime::BladeTurn(tracked,prior);
            const V rawStep=sub(tracked.wrist,drawn.tracked.hand[h].wrist);
            const V tangent=sub(rawStep,mul(stop.normal,dot(rawStep,stop.normal)));
            const auto &lastPose=drawn.following?visualPose:appliedPose;
            auto carried=frame;
            const float *sourcePose=pose;
            if(workspace.retainGrasp(visualSeed,pose,lastPose,count,parents,armsD,held,h,true,nodeMatrix,scale)&&
               measureDrawn(carried,pose,visualSeed.data(),count,nodeMatrix,scale,fixedGrips)){
                sourcePose=visualSeed.data();
            }else carried=frame;
            const auto orient=contact_runtime::BladeTurn(carried.hand[h],prior);
            V sweptBody{};
            for(unsigned attempt=0;attempt<8&&!applied.accepted;++attempt){
                const bool originalArm=attempt>=5;
                const unsigned trial=originalArm?attempt-5:attempt;
                if(attempt==5)sweptBody={};
                V wrist=add(trial<2?add(prior.wrist,tangent):prior.wrist,sweptBody);
                const float keep=trial==0?1.f:trial==1?.94f:1.f;
                auto turn=fbik::scaled(orient.rotation,keep);
                if(!contact_blade_anchor::constrainWrist(carried.hand[h],turn,stop,wrist)||
                   !workspace.pivotGrasp(retainedPose,sourcePose,count,parents,armsD,held,h,false,nodeMatrix,scale,g_armBodyA,turn,stop.normal,0,&wrist))continue;
                auto next=frame;
                if(!measureGrip(next))continue;
                contact_avatar::Geometry bodyShape;
                if(!contact_avatar::geometry(rig,bodyShape)||!bodyShape.count)continue;
                auto chest=bodyShape.part[0];const V centre=mul(rig.originNative,1.f/rig.units);
                chest.a=add(chest.a,centre);chest.b=add(chest.b,centre);
                for(unsigned pass=0;pass<8;++pass){
                    V move{},spin{};float roll=0;
                    if(clearHand&&!originalArm){
                    auto posedRig=rig;posedRig.pose=retainedPose.data();
                    if(!contact_avatar::geometry(posedRig,bodyShape))break;
                    if(!contact_avatar::rigidChestStep(next.hand[h],bodyShape,centre,stop.point,stop.normal,h,move,spin))break;
                    V axis;
                    if(contact_geometry::normal(spin,axis)){
                        const auto delta=fbik::axisAngle(&axis.x,length(spin)),beforeTurn=turn;
                        for(unsigned k=0;k<3;++k){
                            const V v{beforeTurn.m[k],beforeTurn.m[3+k],beforeTurn.m[6+k]};
                            const auto col=contact_runtime::BladeTurn::rotate(delta,v);
                            turn.m[k]=col.x;turn.m[3+k]=col.y;turn.m[6+k]=col.z;
                        }
                    }
                    }else if(!contact_avatar::bladeChestRelief(next.hand[h],chest,stop.normal,move,roll,true,true))break;
                                        wrist=add(next.hand[h].wrist,move);
                    if(!contact_blade_anchor::constrainWrist(carried.hand[h],turn,stop,wrist)||
                       !workspace.pivotGrasp(retainedPose,sourcePose,count,parents,armsD,held,h,false,nodeMatrix,scale,g_armBodyA,turn,stop.normal,0,&wrist)||
                       !measureGrip(next))break;
                }
                contact_scene::Scene actual;
                if(!contact_avatar::withPosedArms(rig,drawn.shown,next,sweepFromDisplayed(),actual))continue;
                auto priorRaw=drawn.tracked,priorShown=drawn.shown,separate=next;
                for(auto sample:{&priorRaw,&priorShown,&separate}){sample->weapons=false;sample->hand[h].fixedGrip=true;}
                static contact_runtime::Resolver fresh;fresh.reset();
                auto priorOutput=drawn.accepted;priorOutput.valid[free]=true;
                fresh.publish(priorRaw,priorShown,priorOutput,true,false,drawn.scene->time);
                auto solved=fresh.step(separate,std::make_shared<contact_scene::Scene>(actual),&tested,true);
                if(!solved.valid[free]||trial>=3){
                    // The raw free palm may lie wholly inside the planted grip.
                    // Seed its last displayed wrist; certify the moved elbow,
                    // all actual finger links, blade and all world sweeps below.
                    solved={};solved.valid[free]=true;
                    solved.translation[free]=sub(drawn.shown.hand[free].wrist,next.hand[free].wrist);
                }
                solved.valid[h]=false;
                if(!workspace.apply(retainedPose.data(),count,parents,armsD,held,nodeMatrix,scale,g_armBodyA,solved,false).accepted||!measureGrip(next))continue;
                for(unsigned pass=0;pass<4;++pass){
                    V correction{};
                    if(!contact_avatar::freePalmForearmCorrection(drawn.shown,next,free,correction))break;
                    contact_runtime::Output move{};move.valid[free]=true;move.translation[free]=correction;
                    if(!workspace.apply(retainedPose.data(),count,parents,armsD,held,nodeMatrix,scale,g_armBodyA,move,false).accepted||
                       !measureGrip(next))break;
                }
                contact_runtime::Output stay{};stay.valid[h]=stay.valid[free]=true;
                stay.contact[free]=solved.contact[free];int blocked=-1;
                auto placed=rig;placed.pose=retainedPose.data();
                contact_avatar::BlockedSkin obstruction;
                if(!contact_avatar::clearFinal(placed,next,stay,&blocked,&obstruction)){
                    contact_avatar::Geometry original;
                    const bool savedArm=originalArm&&obstruction.hand==h&&obstruction.part==Part::Weapon&&
                        obstruction.hardware&&contact_avatar::geometry(placed,original);
                    if(blocked<0||!fitGripElbows(placed,next,stay,blocked,3u,scene.get(),&tested)){
                        if(obstruction.hand==h&&obstruction.part==Part::Weapon&&obstruction.hardware&&
                           (obstruction.body==0||obstruction.body==1||obstruction.body==5)){
                            contact_avatar::Geometry body;
                            if((savedArm?(body=original,true):contact_avatar::geometry(placed,body))&&obstruction.body<body.count){
                                auto limb=body.part[obstruction.body];
                                const V origin=mul(rig.originNative,1.f/rig.units);limb.a=add(limb.a,origin);limb.b=add(limb.b,origin);
                                float largest=0;V correction{};
                                for(unsigned k=0;k<next.hand[h].weapons;++k){
                                    const auto &piece=next.hand[h].weapon[k];V delta{};float depth=0;
                                    if(piece.gripHardware&&contact_avatar::hiltChestDisplacement(piece,limb,stop.normal,next.hand[h].wrist,delta,depth)&&depth>largest){
                                        largest=depth;correction=delta;
                                    }
                                }
                                sweptBody=add(sweptBody,correction);
                            }
                        }
                        continue;
                    }
                }
                bool pathClear=false;contact_runtime::GripPathContact crossed;
                for(unsigned crossing=0;crossing<3;++crossing){
                    if(!contact_avatar::withPosedArms(rig,drawn.shown,next,sweepFromDisplayed(),actual))break;
                    contact_constraints::Hit touch{};
                    pathClear=contact_runtime::clearGripPath(drawn.shown,next,actual,&tested,true,false,0,false,0,0,&touch,&crossed)||
                              contact_runtime::clearOnContact(drawn.shown,next,actual,stop,&tested,false);
                    if(pathClear||crossing==2)break;
                    contact_runtime::Output move{};move.valid[free]=true;
                    if(!contact_sword_path::freeWristEscape(rig.owner,drawn.shown,next,free,touch,move.translation[free])||
                       !workspace.apply(retainedPose.data(),count,parents,armsD,held,nodeMatrix,scale,g_armBodyA,move,false).accepted||
                       !measureGrip(next))break;
                    blocked=-1;
                    if(!contact_avatar::clearFinal(placed,next,stay,&blocked)&&
                       (blocked<0||!fitGripElbows(placed,next,stay,blocked,1u<<free,scene.get(),&tested)))break;
                }
                if(!pathClear&&crossed.side==h&&crossed.hit.touching&&crossed.hit.kind==Kind::Player&&crossed.hit.fraction>.03f){
                    const auto &hit=crossed.hit;
                    V away=sub(hit.normal,mul(stop.normal,std::min(0.f,dot(hit.normal,stop.normal))));
                    V direction;
                    if(contact_geometry::normal(away,direction)){
                        const float seconds=float(next.time-drawn.shown.time)*1e-9f;
                        const float pressure=std::max(0.f,-dot(sub(crossed.materialStep,mul(hit.surfaceVelocity,seconds)),hit.normal));
                        const float gradient=std::max(.12f,dot(direction,hit.normal));
                        const float step=(.001f+pressure*(1.f-hit.fraction))/(gradient*std::max(.12f,hit.fraction));
                        sweptBody=add(sweptBody,mul(direction,std::min(.09f,step)));
                    }
                }
                if(!pathClear||!final.worldValid())continue;
                if(improve&&distance(drawn.shown.hand[h],next.hand[h])>priorTravel-.003f)continue;
                std::memcpy(pose,retainedPose.data(),size_t(count)*64);
                applied.accepted=applied.moved[0]=applied.moved[1]=true;
                displayed=next;output=stay;retained=keptFreeContact=true;resolver.reset();freeHandResolver=fresh;
                guidedHilt=true;
                auto &touch=output.contact[h];touch.valid=touch.constrained=true;
                if(contact_blade_anchor::faceGap(next.hand[h],stop)<.004f){
                    touch.worldWeapon=touch.externalContact=true;touch.count=1;touch.worldParts[0]=2;
                    touch.contacts[0]=contact_blade_anchor::feedback(drawn.tracked,drawn.shown,frame,next,stop);
                }
            }
        }
        if(improve&&!applied.accepted){
            std::memcpy(pose,knownLegal.data(),size_t(count)*64);
            applied=beforeRecovery;output=beforeFlags;displayed=beforePose;
        }
        }
        if(!applied.accepted&&sameGrip&&!frame.support&&!drawn.shown.support&&hasBladeFace(frame)&&
           worldReady&&haveBody&&handOn&&drawn.scene&&drawn.shown.time<time&&time-drawn.shown.time<=100000000ull&&
           stop.touching&&stop.kind==Kind::World&&drawn.face.touching&&drawn.face.surface==stop.surface&&
           dot(stop.normal,drawn.face.normal)>.96f&&contact_blade_anchor::faceGap(drawn.shown.hand[frame.holder],stop)>=-.001f&&
           contact_blade_anchor::faceGap(frame.hand[frame.holder],stop)<-.001f){
            const unsigned h=frame.holder;
            // With an open hand against a planted hilt, the two current wrists may
            // have no independent solution. Start from both wrists that really
            // reached the screen, then sweep their current bones against the scene.
            const auto &priorPose=drawn.following?visualPose:appliedPose;
            const float *priorNode=drawn.following?visualNode:appliedNode;
            for(unsigned mode=0;mode<3&&!applied.accepted; ++mode){
                bool restored=mode==0?
                    workspace.retainGrasp(retainedPose,pose,priorPose,count,parents,armsD,held,h,true,nodeMatrix,scale):
                    workspace.retainWorldGrasp(retainedPose,pose,priorPose,count,parents,armsD,held,h,true,
                        nodeMatrix,priorNode,scale,g_armBodyA,mode==2?&stop.normal:nullptr);
                if(!restored)continue;
                auto next=frame;
                if(!measureGrip(next))continue;
                const float gap=contact_blade_anchor::faceGap(next.hand[h],stop);
                if(gap<-.001f){
                    if(mode!=0)continue;
                    contact_runtime::Output clearWall{};clearWall.valid[0]=clearWall.valid[1]=true;
                    clearWall.translation[0]=clearWall.translation[1]=mul(stop.normal,.0015f-gap);
                    if(!workspace.apply(retainedPose.data(),count,parents,armsD,held,nodeMatrix,scale,g_armBodyA,clearWall,false).accepted||
                       !measureGrip(next)||contact_blade_anchor::faceGap(next.hand[h],stop)<-.001f)continue;
                }
                auto posed=rig;posed.pose=retainedPose.data();int blocked=-1;
                contact_runtime::Output stay{};stay.valid[0]=stay.valid[1]=true;
                bool valid=false;
                for(unsigned pass=0;pass<5;++pass){
                    contact_avatar::BlockedSkin obstruction{};blocked=-1;
                    if(contact_avatar::clearFinal(posed,next,stay,&blocked,&obstruction)){valid=true;break;}
                    if(blocked>=0&&fitGripElbows(posed,next,stay,blocked,3u,scene.get(),&tested)&&measureGrip(next)){valid=true;break;}
                    if(obstruction.hand>=2||pass==4)break;
                    contact_avatar::Geometry body;if(!contact_avatar::geometry(posed,body)||obstruction.body>=body.count)break;
                    auto limb=body.part[obstruction.body];V origin=mul(rig.originNative,1.f/rig.units);
                    limb.a=add(limb.a,origin);limb.b=add(limb.b,origin);
                    auto hand=next.hand[obstruction.hand];V delta{};float angle{};
                    // When the pommel is between Jin and the wall, its actual
                    // contact lever can give a clear turn where translation cannot.
                    if(obstruction.hand==h&&mode!=2&&(obstruction.body==0||obstruction.body==1||obstruction.body==5)){
                        V step{},spin{},axis;
                        if(!contact_avatar::rigidChestStep(hand,body,origin,stop.point,stop.normal,h,step,spin))break;
                        const auto swing=contact_geometry::normal(spin,axis)?fbik::axisAngle(&axis.x,length(spin)):fbik::axisAngle(&stop.normal.x,0);
                        V wrist=add(hand.wrist,step);if(!contact_blade_anchor::constrainWrist(hand,swing,stop,wrist))break;
                        static std::vector<float> alternate;
                        if(!workspace.pivotGrasp(alternate,retainedPose.data(),count,parents,armsD,held,h,false,nodeMatrix,scale,g_armBodyA,swing,stop.normal,0,&wrist))break;
                        retainedPose.swap(alternate);posed.pose=retainedPose.data();
                        if(!measureGrip(next)||contact_blade_anchor::faceGap(next.hand[h],stop)<-.001f)break;
                        continue;
                    }
                    if(obstruction.part==Part::Hand)hand.weapons=0;
                    else if(!obstruction.hardware)break;
                    if(!contact_avatar::bladeChestRelief(hand,limb,stop.normal,delta,angle,true,obstruction.part==Part::Hand))break;
                    contact_runtime::Output slide{};slide.valid[obstruction.hand]=true;slide.translation[obstruction.hand]=delta;
                    if(!workspace.apply(retainedPose.data(),count,parents,armsD,held,nodeMatrix,scale,g_armBodyA,slide,false).accepted||
                       !measureGrip(next)||contact_blade_anchor::faceGap(next.hand[h],stop)<-.001f)break;
                }
                if(!valid)continue;
                contact_scene::Scene current;
                if(!contact_avatar::withPosedArms(rig,drawn.shown,next,sweepFromDisplayed(),current)||
                   (!contact_runtime::clearGripPath(drawn.shown,next,current,&tested,true,false)&&
                    !contact_runtime::clearOnContact(drawn.shown,next,current,stop,&tested,false))||!final.worldValid())continue;
                std::memcpy(pose,retainedPose.data(),size_t(count)*64);
                applied.accepted=applied.moved[0]=applied.moved[1]=true;
                displayed=next;output=stay;retained=keptFreeContact=true;resolver.reset();
                auto &touch=output.contact[h];touch.valid=touch.constrained=true;
                if(contact_blade_anchor::faceGap(next.hand[h],stop)<.004f){
                    touch.worldWeapon=touch.externalContact=true;touch.count=1;touch.worldParts[0]=2;
                    touch.contacts[0]=contact_blade_anchor::feedback(drawn.tracked,drawn.shown,frame,next,stop);
                }
            }
        }
        if(!applied.accepted && weaponOn && handOn && !frame.support && frame.hand[1-frame.holder].movable()){
            auto separate=frame;separate.weapons=false;
            separate.hand[frame.holder].fixedGrip=true;
            auto free=freeHandResolver.step(separate,scene,worldReady?&tested:nullptr,true);
            const unsigned side=1-frame.holder;
            if(free.valid[side] && free.contact[side].constrained){
                free.valid[frame.holder]=false;
                final.weapon=false;
                applied=workspace.apply(pose,count,parents,armsD,held,nodeMatrix,scale,g_armBodyA,free,false,validate,&final);
                if(applied.accepted){output=free;resolver.rejectSide(frame.holder);}
            }
        }else if(!glanced&&!keptFreeContact)freeHandResolver.reset();
        // An open palm can reject the pair while the planted steel is fully
        // legal. Restore the actual sword and its wrist in world space, then
        // give the free wrist the remaining contact. Both paths are certified.
        if((!applied.accepted||!output.valid[frame.holder])&&sameGrip&&!frame.support&&!drawn.shown.support&&
           hasBladeFace(frame)&&handOn&&worldReady&&haveBody&&drawn.scene&&drawn.shown.time<time&&time-drawn.shown.time<=100000000ull&&
           stop.touching&&stop.kind==Kind::World&&drawn.face.touching&&drawn.face.surface==stop.surface&&
           dot(stop.normal,drawn.face.normal)>.96f&&contact_blade_anchor::faceGap(frame.hand[frame.holder],stop)<-.001f){
            const unsigned h=frame.holder,free=1-h;
            const auto &last=drawn.following?visualPose:appliedPose;
            const auto *oldNode=drawn.following?visualNode:appliedNode;
            auto next=frame;
            if(workspace.retainWorldGrasp(retainedPose,pose,last,count,parents,armsD,held,h,false,nodeMatrix,oldNode,scale,g_armBodyA)&&measureGrip(next)){
                const auto &old=drawn.shown.hand[h],&now=next.hand[h];float error=length(sub(old.wrist,now.wrist));
                for(unsigned k=0;k<now.weapons&&k<old.weapons;++k){
                    const auto &p=old.weapon[k],&q=now.weapon[k];
                    error=std::max({error,length(sub(p.a,q.a)),length(sub(p.b,q.b)),length(sub(p.halfWidth,q.halfWidth))});
                }
                contact_runtime::Output stay{};stay.valid[0]=stay.valid[1]=true;
                auto posed=rig;posed.pose=retainedPose.data();
                contact_scene::Scene current;
                const auto &prior=old;
                const bool exact=error<.0007f&&old.weapons==now.weapons&&contact_blade_anchor::faceGap(now,stop)>=-.001f;
                int blocked=-1;
                bool bodyOK=contact_avatar::clearFinal(posed,next,stay,&blocked);
                if(!bodyOK&&blocked>=0)bodyOK=fitGripElbows(posed,next,stay,blocked,3u,scene.get(),&tested)&&measureGrip(next);
                contact_blade_anchor::Station station;
                contact_runtime::GripPathContact hit{};
                const bool haveScene=exact&&contact_avatar::withPosedArms(rig,drawn.shown,next,sweepFromDisplayed(),current);
                const auto clearRigidHeld=[&](){return contact_palm_egress::clearHeldWrist(drawn.shown,next,current,tested,(1ull<<63)|(rig.owner<<5),hit);};
                bool holdingOK=haveScene&&clearRigidHeld();
                if(!holdingOK&&exact&&haveScene&&hit.side==h&&hit.part==Part::Weapon&&hit.hit.kind==Kind::Player&&
                   contact_blade_anchor::nearest(prior,prior,drawn.face,station)){
                    const V fixed=contact_blade_anchor::point(prior.weapon[station.piece],station.along,station.rail);
                    const uint64_t upper=(1ull<<63)|(rig.owner<<5)|(1u+4u*free),lower=upper+1,torso=(1ull<<63)|(rig.owner<<5);
                    static std::vector<float> adjusted,beforeBend;
                    for(unsigned pass=0;pass<5&&!holdingOK;++pass){
                        if(hit.hit.surface!=upper&&hit.hit.surface!=lower&&hit.hit.surface!=torso)break;
                        const auto &hand=next.hand[h],&open=next.hand[free];
                        V turn{},normal{};float bendStep=0;
                        if(!contact_avatar::plantedHiltStep(prior,hand,open,current,upper,lower,torso,fixed,stop,turn,bendStep)||
                           !contact_geometry::normal(turn,normal))break;
                        const auto orientation=fbik::axisAngle(&normal.x,length(turn));
                        const V wrist=add(fixed,contact_runtime::BladeTurn::rotate(orientation,sub(hand.wrist,fixed)));
                        if(!workspace.pivotGrasp(adjusted,retainedPose.data(),count,parents,armsD,held,h,false,nodeMatrix,scale,g_armBodyA,orientation,stop.normal,0,&wrist))break;
                        retainedPose.swap(adjusted);posed.pose=retainedPose.data();
                        if(std::fabs(bendStep)>.00001f){
                            contact_pose::Workspace::ElbowBend bend;
                            if(!workspace.prepareBend(retainedPose.data(),count,parents,armsD[free],bend))break;
                            beforeBend=retainedPose;auto wasOpen=open;
                            bend.setAngle(retainedPose.data(),beforeBend.data(),bendStep);
                            if(!measureGrip(next)||!contact_avatar::clearElbowPath(posed,beforeBend.data(),free,bendStep,*scene,&tested,wasOpen,next.hand[free]))break;
                        }
                        if(!measureGrip(next)||contact_blade_anchor::faceGap(next.hand[h],stop)<-.001f)break;
                        bodyOK=contact_avatar::clearFinal(posed,next,stay,&blocked);
                        if(!contact_avatar::withPosedArms(rig,drawn.shown,next,sweepFromDisplayed(),current))break;
                        holdingOK=clearRigidHeld();
                    }
                }
                if(exact&&bodyOK&&holdingOK){
                    const auto baseline=next;
                    const auto openStep=sub(next.hand[free].palm,drawn.shown.hand[free].palm);
                    static std::vector<float> seated;seated=retainedPose;
                    V relief{};bool both=false;
                    for(unsigned attempt=0;attempt<=2&&!both;++attempt){
                        contact_runtime::GripPathContact hit{};
                        both=contact_palm_egress::clearIndependentPalm(drawn.shown,next,current,tested,hit);
                        if(both||attempt==2||!hit.hit.touching||hit.side!=free||hit.part!=Part::Hand)break;
                        const V n=hit.hit.normal;
                        const float inward=std::max(0.f,-dot(add(openStep,hit.hit.contactOffsetDelta),n));
                        relief=add(relief,mul(n,.002f+(1-hit.hit.fraction)*inward));
                        contact_runtime::Output shift{};shift.valid[free]=true;shift.translation[free]=relief;
                        retainedPose=seated;next=baseline;posed.pose=retainedPose.data();
                        if(!workspace.apply(retainedPose.data(),count,parents,armsD,held,nodeMatrix,scale,g_armBodyA,shift,false).accepted||
                           !measureGrip(next)||!contact_avatar::clearFinal(posed,next,stay)||
                           !contact_avatar::withPosedArms(rig,drawn.shown,next,sweepFromDisplayed(),current))break;
                    }
                    if(both&&final.worldValid()){
                        std::memcpy(pose,retainedPose.data(),size_t(count)*64);
                        const bool movedOpen=length(relief)>.00001f;
                        if(!movedOpen&&applied.accepted&&output.valid[free])stay.contact[free]=output.contact[free];
                        applied.accepted=applied.moved[h]=true;applied.moved[free]|=movedOpen;
                        displayed=next;output=stay;retained=keptFreeContact=true;resolver.reset();
                        auto &touch=output.contact[h];touch.valid=touch.constrained=true;
                        if(contact_blade_anchor::faceGap(next.hand[h],stop)<.004f){
                            touch.worldWeapon=touch.externalContact=true;touch.count=1;touch.worldParts[0]=2;
                            touch.contacts[0]=contact_blade_anchor::feedback(drawn.tracked,drawn.shown,frame,next,stop);
                        }
                    }
                }
            }
        }
        // When approaching a wall by more than the spare reach in one pose update,
        // a stationary wrist leaves the moving torso inside the pommel. Keep the
        // acquired material point on the wall and fit an actual alternate grip.
        const auto redirectFastGrip=[&](){
            if(applied.accepted&&output.valid[frame.holder])return false;
            if(!frame.playerBlade||!sameGrip||!haveBody||!worldReady||!drawn.scene||!hasBladeFace(frame)||drawn.shown.support!=frame.support||
               !stop.touching||stop.kind!=Kind::World||!unit(stop.normal)||drawn.shown.time>=time||time-drawn.shown.time>100000000ull)return false;
            const unsigned h=frame.holder;
            const auto &before=drawn.shown.hand[h],&raw=frame.hand[h];
            const float into=-dot(sub(raw.wrist,drawn.tracked.hand[h].wrist),stop.normal);
            const float depth=-contact_blade_anchor::faceGap(raw,stop);
            if(into<.04f||depth<.025f||!raw.weapons||raw.weapons!=before.weapons)return false;
            contact_blade_anchor::Station station;
            if(!contact_blade_anchor::nearest(before,raw,stop,station)||raw.weapon[station.piece].gripHardware)return false;
            auto source=frame;
            if(!measureDrawn(source,pose,pose,count,nodeMatrix,scale,fixedGrips))return false;
            const auto &grip=source.hand[h];
            if(!grip.valid||grip.item!=raw.item||grip.weapons!=raw.weapons||
               drawn.tracked.hand[h].item!=raw.item||drawn.tracked.hand[h].weapons!=raw.weapons)return false;
            const V previousPoint=contact_blade_drive::material(before,station),want=contact_blade_drive::material(grip,station);
            const V offset=sub(want,grip.wrist);
            const V drift=sub(contact_blade_drive::material(raw,station),contact_blade_drive::material(drawn.tracked.hand[h],station));
            const V goal=add(previousPoint,sub(drift,mul(stop.normal,dot(drift,stop.normal))));
            V side;if(!contact_geometry::normal(contact_geometry::cross(stop.normal,{0,0,1}),side))side={1,0,0};
            const V up=contact_geometry::cross(stop.normal,side);
            const float lean=std::acos(std::clamp(1.f-depth/std::max(.1f,length(offset)),-1.f,1.f));
            // Start at the lever angle implied by the measured depth. Test up to
            // five nearby bend planes and three wrist retention weights.
            constexpr float eighthTurn=.7853981634f;
            for(float az:{0.f,-.5f*eighthTurn,.5f*eighthTurn,eighthTurn,-eighthTurn})
            for(float keep:{.5f,1.f,0.f}){
                const V axis=add(mul(side,std::cos(az)),mul(up,std::sin(az)));
                const auto rot=fbik::axisAngle(&axis.x,lean);
                const V fixed=sub(goal,contact_runtime::BladeTurn::rotate(rot,offset));
                V wrist=add(grip.wrist,mul(sub(fixed,grip.wrist),keep));
                const auto estimated=contact_blade_drive::place(grip,rot,wrist);
                wrist=add(wrist,mul(stop.normal,.0025f-contact_blade_anchor::faceGap(estimated,stop)));
                if(!workspace.pivotGrasp(retainedPose,pose,count,parents,armsD,held,h,frame.support,nodeMatrix,scale,g_armBodyA,rot,stop.normal,0,&wrist))continue;
                auto next=frame;if(!measureGrip(next))continue;
                const float gap=contact_blade_anchor::faceGap(next.hand[h],stop);
                if(gap<-.0005f||gap>.015f)continue;
                contact_runtime::Output stay{};for(unsigned i=0;i<2;++i)stay.valid[i]=next.hand[i].valid;
                auto posed=rig;posed.pose=retainedPose.data();int blocked=-1;
                if(!contact_avatar::clearFinal(posed,next,stay,&blocked)&&
                   (blocked<0||!fitGripElbows(posed,next,stay,blocked,frame.support?3u:1u<<h,scene.get(),&tested)))continue;
                contact_scene::Scene measured;
                if(!contact_avatar::withPosedArms(posed,drawn.shown,next,sweepFromDisplayed(),measured))continue;
                contact_avatar::GripTurnArms path{posed,drawn.shown,next,measured,tested};
                bool clear=false;
                for(float lead:{0.f,.65f,.95f}){
                    const contact_runtime::GripTurnTiming timing{lead,&path,&contact_avatar::GripTurnArms::run};
                    if(contact_runtime::clearOnContact(drawn.shown,next,measured,stop,&tested,false,&timing)){
                        clear=true;break;
                    }
                }
                if(!clear)continue;
                if(!final.worldValid())continue;
                std::memcpy(pose,retainedPose.data(),size_t(count)*64);
                if(!frame.support&&applied.accepted&&output.valid[1-h])stay.contact[1-h]=output.contact[1-h];
                applied.accepted=applied.moved[h]=true;if(frame.support)applied.moved[1-h]=true;
                output=stay;displayed=next;retained=true;resolver.reset();
                if(gap<.004f){auto &touch=output.contact[h];touch.valid=touch.constrained=touch.externalContact=touch.worldWeapon=true;
                    touch.count=1;touch.worldParts[0]=2;touch.contacts[0]=contact_blade_anchor::feedback(drawn.tracked,drawn.shown,frame,next,stop);}
                return true;
            }
            return false;
        };
        redirectFastGrip();
        // A resolved obstruction is not permission to pay off the entire
        // previous tracking error in one display sample. Follow real controller
        // motion immediately, and recover only the displaced part over time.
        const auto recoverGripReturn=[&](){
            if(!sameGrip||!sameReleasedItem||frame.support!=shownGrip.support||frame.support!=drawn.tracked.support||
               !worldReady||!scene->complete||!haveBody||joining||fixedGrips||output.crossedUnresolved||
               drawn.tracked.time!=shownGrip.time||stop.touching||drawn.face.touching||drawn.following||
               drawn.finiteManifold||drawn.worldSupportRemoved||!final.worldValid())return false;
            const auto h=frame.holder;
            for(unsigned side=0;side<2;++side)if(output.contact[side].worldHand||output.contact[side].worldWeapon)return false;
            if(!frame.support&&!applied.accepted&&
               (output.contact[1-h].constrained||length(output.translation[1-h])>.0001f))return false;
            const auto &last=shownGrip.hand[h],&prior=drawn.tracked.hand[h],&raw=frame.hand[h];
            if(length(sub(last.wrist,prior.wrist))<.025f)return false;
            const float dt=recoverySeconds(time,shownGrip.time);
            const float budget=length(sub(raw.wrist,prior.wrist))+3.5f*dt;
            const auto &target=applied.accepted?displayed.hand[h]:raw;
            const V delta=sub(target.wrist,last.wrist);
            const float distance=length(delta);
            if(distance<=budget+.002f)return false;
            const auto back=contact_runtime::BladeTurn(target,last);
            if(!back.measured)return false;
            // Straight returns can put a gripping palm through the
            // torso. Slide the grip around the measured chest,
            // testing the grip rotation independently of that slide.
            V outward{},along{};
            const float ratio=std::min(1.f,budget/distance);
            for(unsigned trial=0;trial<13;++trial){
                const float fraction=ratio*(trial==0?1.f:trial==1?.60f:.25f);
                V wrist=add(last.wrist,mul(delta,fraction));
                float angular=fraction;
                if(trial>=3){
                    if(trial==3){
                        contact_avatar::Geometry body;
                        if(!contact_avatar::geometry(rig,body)||!body.count)break;
                        const V origin=mul(rig.originNative,1/rig.units);
                        const V a=add(origin,body.part[0].a),b=add(origin,body.part[0].b);
                        const auto &support=shownGrip.hand[frame.support?1-h:h];
                        float p=0,q=0;
                        V radial=contact_scene::closestLinks(support.wrist,support.palm,a,b,p,q);
                        if(!contact_geometry::normal(radial,outward))break;
                        const V slide=sub(delta,mul(outward,std::min(0.f,dot(delta,outward))));
                        if(!contact_geometry::normal(slide,along))along=V{};
                    }
                    const unsigned mode=(trial-3)/2;
                    const V displacement=mode==0?add(mul(along,.7f),mul(outward,.3f)):
                                         mode==1?mul(outward,.75f):mode==2?mul(outward,.25f):
                                         mode==3?mul(along,.25f):mul(outward,.95f);
                    wrist=add(last.wrist,mul(displacement,budget));
                    angular=(trial&1u)?ratio*.55f:ratio*.12f;
                }
                const auto turn=fbik::scaled(back.rotation,1.f-angular);
                if(!workspace.pivotGrasp(retainedPose,pose,count,parents,armsD,held,h,frame.support,nodeMatrix,scale,g_armBodyA,turn,V{},0,&wrist))continue;
                auto next=frame;
                if(!measureGrip(next)||length(sub(next.hand[h].wrist,last.wrist))>budget+.002f)continue;
                auto placed=rig;placed.pose=retainedPose.data();
                contact_runtime::Output stay{};for(unsigned side=0;side<2;++side)stay.valid[side]=next.hand[side].valid;
                int obstacle=-1;
                if(!contact_avatar::clearFinal(placed,next,stay,&obstacle)&&
                   (obstacle<0||(!frame.support&&obstacle!=int(h))||!fitGripElbows(placed,next,stay,obstacle,frame.support?3u:1u<<h,scene.get(),&tested)))continue;
                contact_scene::Scene observed;
                if(!contact_avatar::withPosedArms(placed,shownGrip,next,sweepFromShownGrip(),observed)||
                   !contact_runtime::clearGripPath(shownGrip,next,observed,&tested))continue;
                contact_avatar::GripTurnArms checked{placed,shownGrip,next,observed,tested};
                if(!checked.clearArmTravel(observed,shownGrip,next)||!final.worldValid())continue;
                std::memcpy(pose,retainedPose.data(),size_t(count)*64);
                if(!frame.support&&applied.accepted&&output.valid[1-h])stay.contact[1-h]=output.contact[1-h];
                applied.accepted=applied.moved[h]=true;if(frame.support)applied.moved[1-h]=true;
                displayed=next;output=stay;retained=true;
                if(frame.support)resolver.reset();else resolver.rejectSide(h);
                return true;
            }
            return false;
        };
        if(recoverGripReturn())posePath=3;
        elbowGuided=applied.accepted && !frame.support && (fitted||retained);
        holdingContact=retained || glanced || (weaponOn&&applied.accepted&&output.valid[frame.holder]&&output.contact[frame.holder].constrained);
#ifdef CONTACT_VALIDATION_TRACE
        if(weaponOn)fprintf(stderr,"contact: valid %d/%d delta %.5f %.5f %.5f hits %u accepted %d moved %d\n",
            output.valid[0],output.valid[1],output.translation[1].x,output.translation[1].y,output.translation[1].z,
            output.contact[1].count,applied.accepted,applied.moved[1]);
#endif
        if(worldReady)++contact_control::solved;
        contact_control::stage=worldReady?(applied.accepted?10:11):7;
            auto physical=displayed;
            // A valid raw release may be rejected by the physics trace from its
            // previous (more deflected) target. Its on-screen return still
            // starts at the visible sword and must be certified independently.
            const bool followSource=drawn.worldSupportRemoved||drawn.following||drawn.face.touching||stop.touching||output.contact[frame.holder].worldWeapon;
            const bool known=weaponOn&&sameGrip&&worldReady&&followSource&&
                measureDrawn(physical,pose,pose,count,nodeMatrix,scale,fixedGrips);
            const auto travel=[](const contact_runtime::Hand &from,const contact_runtime::Hand &to){
                float farthest=length(sub(from.wrist,to.wrist));
                if(from.weapons!=to.weapons)return farthest;
                for(unsigned part=0;part<from.weapons;++part){
                    const auto &a=from.weapon[part],&b=to.weapon[part];
                    const V radial=sub(b.halfWidth,a.halfWidth);
                    for(V delta:{sub(b.a,a.a),sub(b.b,a.b)})
                        farthest=std::max({farthest,length(add(delta,radial)),length(sub(delta,radial))});
                }
                return farthest;
            };
            bool follow=false;
            u64 approachedSurface=0;
            bool projectedJoin=false;
            contact_constraints::Hit face=stop;
            if(!face.touching&&worldReady&&output.contact[frame.holder].worldWeapon){
                const auto &touch=output.contact[frame.holder];
                for(unsigned i=0;i<touch.count;++i)if(touch.worldParts[i]&2){
                    const auto &c=touch.contacts[i];
                    if(unit(c.normal)){face.touching=true;face.kind=Kind::World;face.surface=c.surface;face.point=c.position;face.normal=c.normal;}
                    break;
                }
            }
            const bool hadWorld=drawn.worldSupportRemoved||drawn.face.touching||drawn.following;
            // Under two-hand pressure, the physical solve can switch between two reachable
            // postures on the same wall. Start the visible slide at the steel already on it.
            const auto glideHeldBlade=[&](bool rescue=false){
                if(!frame.support||!drawn.shown.support||!known||!haveBody||
                   (rescue?(applied.accepted||!stop.touching||stop.kind!=Kind::World):!applied.accepted)||
                   !hasBladeFace(frame)||drawn.shown.time>=time||time-drawn.shown.time>100000000ull)return;
                const auto &wall=face;
                if(!wall.touching||wall.kind!=Kind::World||!unit(wall.normal))return;
                const unsigned h=frame.holder;
                const auto &before=drawn.shown.hand[h];
                // A withdrawing controller, a moved prop, or a new body-only constraint
                // must release this glide. Its destination must still touch this face.
                if(contact_blade_anchor::faceGap(frame.hand[h],wall)>=-.001f||
                   contact_blade_anchor::faceGap(physical.hand[h],wall)>.012f)return;
                const float budget=3.5f*recoverySeconds(time,drawn.shown.time)+travel(drawn.tracked.hand[h],frame.hand[h]);
                float best=travel(before,follow?displayed.hand[h]:physical.hand[h]);
                if(best<=2.f*budget+.002f)return;
                const auto &lastPose=drawn.following?visualPose:appliedPose;
                if(!workspace.retainGrasp(visualSeed,pose,lastPose,count,parents,armsD,held,h,true,nodeMatrix,scale))return;
                auto seed=physical;
                if(!measureDrawn(seed,pose,visualSeed.data(),count,nodeMatrix,scale,fixedGrips))return;
                const auto &carried=seed.hand[h];
                const V movement=sub(carried.wrist,before.wrist);
                const V slide=sub(movement,mul(wall.normal,dot(movement,wall.normal)));
                // At short render intervals a constant 2 cm trial becomes a
                // visible jump. Try the same directions in this tick's budget.
                const float lateral=std::min(.02f,budget),vertical=std::min(.018f,budget);
                V across;
                if(!contact_geometry::normal(contact_geometry::cross(wall.normal,{0,0,1}),across))across={1,0,0};
                const V along=contact_geometry::cross(wall.normal,across);
                const auto parallel=contact_runtime::BladeTurn(carried,before).rotation;
                contact_avatar::Part chest{};
                for(unsigned pass=0;pass<(rescue?2u:1u)&&(!pass||!follow);++pass){
                    if(pass){
                        // Measure the torso only if all ordinary slide placements failed.
                        contact_avatar::Geometry body;
                        if(!contact_avatar::geometry(rig,body)||!body.count)break;
                        chest=body.part[0];
                        const V origin=mul(rig.originNative,1.f/rig.units);
                        chest.a=add(chest.a,origin);chest.b=add(chest.b,origin);
                    }
                    struct Trial{bool turn;float azimuth,relief,across,along;};
                    for(const auto trial:{Trial{true,0,.004f,0,0},Trial{false,0,0,0,0},
                            Trial{true,.07f,.004f,0,0},Trial{true,-.16f,.004f,0,0},
                            Trial{false,0,0,lateral,0},Trial{false,0,0,0,vertical},Trial{false,0,0,-lateral,0},
                            Trial{true,-.07f,.004f,0,0},Trial{true,0,.05f,0,0}}){
                        auto rotation=parallel;
                        V wrist=add(before.wrist,add(slide,add(mul(across,trial.across),mul(along,trial.along))));
                        if(trial.turn){
                            if(!contact_runtime::glanceRotation(carried,before,wall,trial.relief,rotation,trial.azimuth))continue;
                            wrist=carried.wrist;
                        }
                        if(!contact_blade_anchor::constrainWrist(carried,rotation,wall,wrist)||
                           !workspace.pivotGrasp(retainedPose,visualSeed.data(),count,parents,armsD,held,h,true,nodeMatrix,
                                                 scale,g_armBodyA,rotation,wall.normal,0,&wrist))continue;
                        auto next=physical;
                        if(!measureGrip(next))continue;
                        if(pass){
                            for(unsigned step=0;step<2;++step){
                                V movement{};float angle=0;
                                if(!contact_avatar::bladeChestRelief(next.hand[h],chest,wall.normal,movement,angle))break;
                                const auto correction=fbik::axisAngle(&wall.normal.x,angle);
                                const auto previous=rotation;
                                for(unsigned axis=0;axis<3;++axis){
                                    const V column{previous.m[axis],previous.m[3+axis],previous.m[6+axis]};
                                    const auto turned=contact_runtime::BladeTurn::rotate(correction,column);
                                    rotation.m[axis]=turned.x;rotation.m[3+axis]=turned.y;rotation.m[6+axis]=turned.z;
                                }
                                wrist=add(wrist,movement);
                                if(!contact_blade_anchor::constrainWrist(carried,rotation,wall,wrist)||
                                   !workspace.pivotGrasp(retainedPose,visualSeed.data(),count,parents,armsD,held,h,true,
                                                         nodeMatrix,scale,g_armBodyA,rotation,wall.normal,0,&wrist)||!measureGrip(next))break;
                            }
                        }
                        const float moved=travel(before,next.hand[h]);
                        if(moved>=best)continue;
                        auto placed=rig;placed.pose=retainedPose.data();
                        contact_runtime::Output stay{};stay.valid[0]=stay.valid[1]=true;
                        int blocked=-1;
                        if(!contact_avatar::clearFinal(placed,next,stay,&blocked)&&
                           (blocked<0||!fitGripElbows(placed,next,stay,blocked,3u,scene.get(),&tested)))continue;
                        contact_scene::Scene posed;
                        if(!contact_avatar::withPosedArms(rig,drawn.shown,next,sweepFromDisplayed(),posed)||
                           (!contact_runtime::clearGripPath(drawn.shown,next,posed,&tested,true,true)&&
                            !contact_runtime::clearOnContact(drawn.shown,next,posed,wall,&tested))||!final.worldValid())continue;
                        visualPose=retainedPose;std::memcpy(visualNode,nodeMatrix,64);
                        displayed=next;follow=true;best=moved;
                        if(best<budget)break;
                    }
                }
            };
            // On withdrawal let the existing path towards the controllers go first.
            const bool pressing=drawn.face.touching&&dot(sub(frame.hand[frame.holder].wrist,
                drawn.tracked.hand[frame.holder].wrist),drawn.face.normal)<=.001f;
            if(pressing)glideHeldBlade();


            if(!follow&&known&&
               drawn.shown.time<frame.time&&frame.time-drawn.shown.time<=100000000ull&&
               (drawn.shown.support==frame.support||joining||releasing)&&(hadWorld||face.touching)){
                const unsigned h=frame.holder;
                const auto &begin=drawn.shown.hand[h],&end=physical.hand[h];
                const auto &oldRaw=drawn.tracked.hand[h],&newRaw=frame.hand[h];
                const contact_runtime::BladeTurn target(end,begin);
                const float dt=recoverySeconds(time,drawn.shown.time);
                const float arcDistance=length(sub(begin.wrist,end.wrist))+target.angle*target.reach;
                // A sub-millimetre *arc error* only means a straight sweep
                // is adequate. It can still move the tip several cm. Budget
                // actual endpoints on a plane when the torso crowds the grip.
                const bool pinched=(sameVisibleItem||sameJoinedItem)&&(applied.accepted||bodyAtWall)&&haveBody&&!joining&&!releasing&&
                    !frame.swinging&&!drawn.driven&&!drawn.impactDrive&&hasBladeFace(frame)&&
                    face.touching&&(!drawn.face.touching||face.surface==drawn.face.surface)&&face.kind==Kind::World&&
                    unit(face.normal)&&staticArmSurface(face.surface);
                const bool finiteStroke=drawn.finiteManifold;
                const bool checkEndpoints=pinched||(drawn.following&&drawn.face.touching);
                // The fitted tip can change length as the elbow straightens. On
                // release from a plane, that difference is not an extra wrist
                // rotation. Finite edges still budget every material point.
                const float distance=(checkEndpoints||(!frame.support&&finiteStroke))?std::max(travel(begin,end),arcDistance):arcDistance;
                const float arcTravel=frame.support||finiteStroke?travel(oldRaw,newRaw):
                    length(sub(oldRaw.wrist,newRaw.wrist))+contact_runtime::BladeTurn(oldRaw,newRaw).angle*target.reach;
                const float controllerTravel=checkEndpoints&&!frame.support&&!finiteStroke?
                    std::max(arcTravel,travel(oldRaw,newRaw)):arcTravel;
                // A native two-hand release unlocks a second articulated wrist.
                // Converge its previous planted pose over elapsed time, retaining every blade/body sweep.
                const float drift=(releasing?7.f:3.5f)*dt;
                const float budget=drift+controllerTravel;
                const bool freeReturn=drawn.guidedHilt&&!face.touching&&!frame.support&&applied.accepted&&output.valid[h]&&
                    !drawn.shown.support&&travel(end,newRaw)<.002f;
                const float remaining=freeReturn?travel(begin,end):0.f;
                if(begin.valid&&end.valid&&oldRaw.valid&&distance>budget+.001f){
                    auto obstruction=face.touching?face:drawn.face;
                    const auto &priorPose=drawn.following?visualPose:appliedPose;
                    const float *priorNode=drawn.following?visualNode:appliedNode;
                    // After a second hand joins a planted blade, try the intended
                    // advance from each source before spending a frame re-fitting
                    // both elbows to slower variants of the same physical target.
                    const bool detached=drawn.following&&applied.accepted&&haveBody&&hasBladeFace(frame)&&
                          frame.support==drawn.shown.support&&!joining&&!releasing&&obstruction.touching&&obstruction.kind==Kind::World&&
                          (contact_blade_anchor::faceGap(begin,obstruction)>.015f||(!frame.support&&drawn.approachSurface&&drawn.approachSurface==obstruction.surface));
                      contact_avatar::Part chest{};bool checkedChest=false;
                      const bool joinedTarget=applied.accepted&&drawn.joinedAt&&time>=drawn.joinedAt&&
                                            time-drawn.joinedAt<180000000ull;
                    // On release retain the actual planted holder as a seed while the freed wrist follows its current native pose.
                    // Prefer a clear step toward tracking after leaving the wall.
                    // A real corner can still require a detour, so keep the swept fallback.
                    bool skippedDetour=false;
                    for(unsigned pass=0;!follow&&(pass==0||(freeReturn&&(pass==1||(pass==2&&skippedDetour))));++pass)
                    for(unsigned seedMode=0;seedMode<(releasing?5u:((frame.support&&drawn.shown.support)||detached?3u:1u))&&!follow;++seedMode){
                      if((pass||seedMode)&&!canRefine())break;
                      const float *source=pose;auto sourceGrip=physical;
                      if(seedMode){
                        const bool keepBoth=frame.support||(releasing&&seedMode>2);
                        bool created=(seedMode&1)?workspace.retainGrasp(visualSeed,pose,priorPose,count,parents,armsD,held,h,keepBoth,nodeMatrix,scale):
                            workspace.retainWorldGrasp(visualSeed,pose,priorPose,count,parents,armsD,held,h,keepBoth,nodeMatrix,priorNode,scale,g_armBodyA);
                        if(!created||!measureDrawn(sourceGrip,pose,visualSeed.data(),count,nodeMatrix,scale,fixedGrips))continue;
                        source=visualSeed.data();
                      }
                      auto carriedGrip=begin;
                      const auto tracking=contact_runtime::BladeTurn(oldRaw,newRaw).rotation;
                      const auto carry=[&](V v){return add(newRaw.wrist,contact_runtime::BladeTurn::rotate(tracking,sub(v,oldRaw.wrist)));};
                      carriedGrip.wrist=carry(begin.wrist);
                      for(unsigned i=0;i<carriedGrip.weapons;++i){
                          auto &q=carriedGrip.weapon[i];q.a=carry(q.a);q.b=carry(q.b);
                          q.halfWidth=contact_runtime::BladeTurn::rotate(tracking,q.halfWidth);
                      }
                      const bool canCarry=!face.touching||dot(sub(newRaw.wrist,oldRaw.wrist),face.normal)>.001f;
                      for(unsigned mode=canCarry?0u:1u;mode<2&&!follow;++mode){
                       const auto &base=mode?begin:carriedGrip;
                       const auto aimed=contact_runtime::BladeTurn(end,base);
                       const float arcToAim=length(sub(base.wrist,end.wrist))+aimed.angle*aimed.reach;
                        const float toAim=frame.support?arcToAim:std::max(travel(base,end),arcToAim);
                       const float rel=mode?budget/distance:std::min(1.f,drift/std::max(.0001f,toAim));
                       for(float fraction:{rel,.5f*rel,0.f}){
                        if(fraction!=rel&&!canRefine())break;
                        if(joinedTarget&&fraction!=rel)break;
                        const auto rotation=fbik::scaled(aimed.rotation,1-fraction);
                        const auto toPhysical=contact_runtime::BladeTurn(sourceGrip.hand[h],end).rotation;
                        auto poseTurn=rotation;
                        if(seedMode){
                            for(int col=0;col<3;++col){
                                const V axis{toPhysical.m[col],toPhysical.m[3+col],toPhysical.m[6+col]};
                                const V transformed=contact_runtime::BladeTurn::rotate(rotation,axis);
                                poseTurn.m[col]=transformed.x;poseTurn.m[3+col]=transformed.y;poseTurn.m[6+col]=transformed.z;
                            }
                        }
                        const V requested=add(base.wrist,mul(sub(end.wrist,base.wrist),fraction));
                        const V shoulderStep=sub(add(end.wrist,end.reach.center),add(begin.wrist,begin.reach.center));
                        const V carried=mul(shoulderStep,1.f-fraction);
                        for(unsigned attempt=0;attempt<(joinedTarget&&seedMode?3u:14u);++attempt){
                            if(attempt>=2&&!canRefine())break;
                            const bool extra=attempt>=8;
                            const bool project=!extra&&(attempt&1)!=0;if(project&&!obstruction.touching)continue;
                            if(!extra&&(attempt&2)&&length(carried)<.0005f)continue;
                            V wrist=!extra&&(attempt&2)?add(requested,carried):requested;
                            if(extra){
                                V dir;
                                const V candidates[3]={mul(begin.reach.center,-1),end.weapon[0].halfWidth,V{0,0,1}};
                                if(!contact_geometry::normal(candidates[(attempt-8)/2],dir))continue;
                                if(attempt&1)dir=mul(dir,-1);
                                float translation=.75f*budget;
                                if(freeReturn&&pass==0){
                                    // Try the smallest unobstructed correction that closes some of the grip error this tick.
                                    const float errorLimit=std::max(0.f,remaining-.11f*dt);
                                    const auto proposed=contact_blade_drive::place(end,rotation,wrist);
                                    if(!contact_blade_drive::returnAlong(proposed,end,dir,translation,
                                           errorLimit,translation))continue;
                                }
                                wrist=add(wrist,mul(dir,translation));
                            }else if(attempt&4){
                                if(!obstruction.touching)continue;
                                wrist=add(wrist,mul(obstruction.normal,std::min(.045f,.5f*budget)));
                            }
                            if(project&&!contact_blade_anchor::constrainWrist(end,rotation,obstruction,wrist))continue;
                            if(!workspace.pivotGrasp(retainedPose,source,count,parents,armsD,held,h,frame.support,nodeMatrix,
                                scale,g_armBodyA,poseTurn,project?obstruction.normal:V{},0,&wrist))continue;
                            auto next=physical;
                            if(!measureGrip(next))continue;
                            const auto &shown=next.hand[h];
                            if(!frame.support&&travel(begin,shown)>budget+.001f)continue;
                            if(freeReturn&&pass<2&&(travel(shown,end)+.0005f>=remaining)){
                                skippedDetour=true;
                                continue;
                            }
                            // Only active scenery pressure may keep the whole configuration still.
                            if(fraction==0&&!face.touching&&length(sub(shown.wrist,begin.wrist))<.001f)continue;
                            auto posed=rig;posed.pose=retainedPose.data();
                            contact_runtime::Output stay{};stay.valid[h]=next.hand[h].valid;
                            stay.valid[1-h]=frame.support?next.hand[1-h].valid:output.valid[1-h];
                            int blocked=-1;
                            bool bodyOkay=!haveBody||contact_avatar::clearFinal(posed,next,stay,&blocked)||
                                (blocked>=0&&fitGripElbows(posed,next,stay,blocked,frame.support?3u:1u<<h,scene.get(),&tested));
                            bool correctedChest=false;
                            if(!bodyOkay&&((detached&&attempt==0)||(pinched&&attempt<=1))){
                                if(!checkedChest){
                                    contact_avatar::Geometry body;checkedChest=true;
                                    if(contact_avatar::geometry(rig,body)&&body.count){
                                        chest=body.part[0];const V offset=mul(rig.originNative,1.f/rig.units);
                                        chest.a=add(chest.a,offset);chest.b=add(chest.b,offset);
                                    }
                                }
                                for(unsigned iter=0;iter<4&&!bodyOkay;++iter){
                                    V shift;
                                    if(pinched){
                                        // A radial torso correction may put the tip through the
                                        // obstacle. Try a tangent for either hand, moving the
                                        // whole grasp, then recheck the actual arms and sweep.
                                        float roll=0;
                                        V peer{};
                                        const bool primary=contact_avatar::bladeChestRelief(next.hand[h],chest,face.normal,shift,roll,true,true);
                                        if(frame.support&&contact_avatar::bladeChestRelief(next.hand[1-h],chest,face.normal,peer,roll,false,true)){
                                            if(!primary||length(peer)>length(shift))shift=peer;
                                        }else if(!primary)break;
                                    }else if(!contact_avatar::graspChestRelief(next,chest,shift))break;
                                    wrist=add(next.hand[h].wrist,shift);
                                    if(!workspace.pivotGrasp(retainedPose,source,count,parents,armsD,held,h,frame.support,
                                            nodeMatrix,scale,g_armBodyA,poseTurn,V{},0,&wrist)||!measureGrip(next))break;
                                    // This motion has to resolve both the world and a moving
                                    // body. Permit a little shoulder catch-up over the actual
                                    // sample duration instead of falling back to a remote pose.
                                    if(travel(begin,next.hand[h])>budget+(pinched?std::min(.02f,.5f*dt):.004f))break;
                                    posed.pose=retainedPose.data();blocked=-1;
                                    bodyOkay=contact_avatar::clearFinal(posed,next,stay,&blocked)||
                                        (blocked>=0&&fitGripElbows(posed,next,stay,blocked,frame.support?3u:1u<<h,scene.get(),&tested));
                                }
                                correctedChest=bodyOkay;
                            }

                            if(!bodyOkay)continue;
                            bool clearMotion=contact_runtime::clearGripPath(drawn.shown,next,sweepFromDisplayed(),&tested,true,true)||
                                contact_runtime::clearOnContact(drawn.shown,next,sweepFromDisplayed(),obstruction,&tested);
                            if(!clearMotion&&releasing){
                                contact_scene::Scene actual;
                                if(contact_avatar::withPosedArms(rig,drawn.shown,next,sweepFromDisplayed(),actual)){
                                    const auto wristId=(1ull<<63)|(uint64_t(rig.owner)<<5)|(2u+4u*(1-h));
                                    clearMotion=contact_runtime::clearGripPath(drawn.shown,next,actual,&tested,true,true,0,false,0,wristId);
                                }
                            }
                            if(clearMotion&&(correctedChest||(detached&&!frame.support&&seedMode))){
                                contact_scene::Scene actual;
                                clearMotion=contact_avatar::withPosedArms(posed,drawn.shown,next,sweepFromDisplayed(),actual)&&
                                    (contact_runtime::clearGripPath(drawn.shown,next,actual,&tested,true,false)||
                                     contact_runtime::clearOnContact(drawn.shown,next,actual,obstruction,&tested,false));
                            }
                            if(!clearMotion)continue;
                            if(!final.worldValid())continue;
                            visualPose=retainedPose;std::memcpy(visualNode,nodeMatrix,64);displayed=next;follow=true;
                            // Use the remaining movement of this render sample to
                            // bring a detached sword back to the face it still presses.
                            // Start from the already fitted hand, keeping the open arm.
                            const auto approachFace=[&](){
                                if(!detached||frame.support||!face.touching||face.kind!=Kind::World||
                                   !drawn.face.touching||drawn.face.surface!=face.surface||
                                   dot(drawn.face.normal,face.normal)<.995f||!unit(face.normal)||!finite(face.surfaceVelocity)||
                                   std::fabs(dot(sub(drawn.face.point,face.point),face.normal))>.004f||
                                   dot(face.surfaceVelocity,face.surfaceVelocity)>1e-6f||
                                   contact_blade_drive::handOnHilt(frame)||contact_blade_drive::handOnHilt(drawn.shown))return;
                                const float rawGap=contact_blade_anchor::faceGap(newRaw,face);
                                const float previousRaw=contact_blade_anchor::faceGap(oldRaw,face);
                                const float physicalGap=contact_blade_anchor::faceGap(end,face);
                                const float gap=contact_blade_anchor::faceGap(next.hand[h],face);
                                if(rawGap>-.002f||rawGap>previousRaw+.001f||physicalGap<-.001f||physicalGap>.012f||gap<.004f)return;
                                const float spare=budget-travel(begin,next.hand[h]);
                                const float advance=std::min(spare,gap-.002f);
                                if(advance<.001f)return;
                                const fbik::Rot straight{{1,0,0,0,1,0,0,0,1}};
                                for(float fraction:{1.f,.5f,.25f}){
                                    const V wrist=add(next.hand[h].wrist,mul(face.normal,-advance*fraction));
                                    if(!workspace.pivotGrasp(retainedPose,visualPose.data(),count,parents,armsD,held,h,false,
                                            nodeMatrix,scale,g_armBodyA,straight,V{},0,&wrist))continue;
                                    auto trial=next;
                                    if(!measureGrip(trial)||contact_blade_anchor::faceGap(trial.hand[h],face)>gap-.001f||
                                       travel(begin,trial.hand[h])>budget+.001f)continue;
                                    auto fitted=rig;fitted.pose=retainedPose.data();int obstacle=-1;
                                    if(!contact_avatar::clearFinal(fitted,trial,stay,&obstacle)&&
                                       (obstacle<0||!fitGripElbows(fitted,trial,stay,obstacle,1u<<h,scene.get(),&tested)))continue;
                                    contact_scene::Scene actual;
                                    if(!contact_avatar::withPosedArms(fitted,drawn.shown,trial,sweepFromDisplayed(),actual)||
                                       (!contact_runtime::clearGripPath(drawn.shown,trial,actual,&tested,true,false)&&
                                        !contact_runtime::clearOnContact(drawn.shown,trial,actual,face,&tested,false)))continue;
                                    auto from=trial;from.time=trial.time-1;
                                    if(!contact_avatar::withPosedArms(fitted,from,next,*scene,actual)||
                                       (!contact_runtime::clearGripPath(from,next,actual,&tested,true,false)&&
                                        !contact_runtime::clearOnContact(from,next,actual,face,&tested,false))||
                                       !contact_blade_drive::wallAhead(trial,*scene,face,&tested)||!final.worldValid())continue;
                                    visualPose=retainedPose;displayed=trial;approachedSurface=face.surface;return;
                                }
                            };
                            if(detached&&!frame.support&&drawn.approachSurface&&drawn.approachSurface==obstruction.surface&&
                               contact_blade_anchor::faceGap(newRaw,obstruction)<0.f)approachedSurface=drawn.approachSurface;
                            approachFace();

                            break;
                        }
                        if(follow)break;
                       }
                      }
                    }
                }
            }


            if(!pressing)glideHeldBlade();
            if(!follow&&!applied.accepted)glideHeldBlade(true);

            // The pending off hand may not be able to reach the last single-hand
            // socket. On the confirmed join, find the nearest reachable wrist seat
            // and keep it only when all moved material visibly travels less.
            if(joining&&known&&applied.accepted&&frame.gripTaken[1-frame.holder]&&!drawn.shown.support&&
               hasBladeFace(frame)&&drawn.shown.time<time&&time-drawn.shown.time<=100000000ull){
                const unsigned h=frame.holder,free=1-h;
                const auto &begin=drawn.shown.hand[h],&end=physical.hand[h],&off=physical.hand[free];
                const auto wall=face.touching?face:drawn.face;
                const float budget=3.5f*recoverySeconds(time,drawn.shown.time)+travel(drawn.tracked.hand[h],frame.hand[h]);
                float best=travel(begin,follow?displayed.hand[h]:end);
                if(best>budget+.001f&&wall.touching&&wall.kind==Kind::World&&unit(wall.normal)&&off.reach.radius>.05f){
                    const auto previous=contact_runtime::BladeTurn(end,begin);
                    const V shoulder=add(off.wrist,off.reach.center),seat=sub(off.wrist,end.wrist);
                    const bool unreachable=length(sub(shoulder,begin.wrist))>off.reach.radius+length(seat)+.001f;
                    V tip=begin.wrist;for(unsigned n=0;n<begin.weapons;++n)for(V v:{begin.weapon[n].a,begin.weapon[n].b})
                        if(length(sub(v,begin.wrist))>length(sub(tip,begin.wrist)))tip=v;
                    const auto compose=[](const fbik::Rot &a,const fbik::Rot &b){
                        fbik::Rot out{};for(int row=0;row<3;++row)for(int col=0;col<3;++col)for(int k=0;k<3;++k)
                            out.m[row*3+col]+=a.m[row*3+k]*b.m[k*3+col];return out;
                    };
                    const float scaledAngles[]={1.f,.875f,.75f,.625f,.5f,.375f,.25f,.125f,0.f};
                    for(unsigned trial=0;trial<(unreachable?24u:3u);++trial){
                        if(trial>=3&&!canRefine())break;
                        fbik::Rot rotation=previous.rotation;V wrist=begin.wrist;
                        if(!unreachable){
                            const float ordinary[]={.5f,.625f,.375f};rotation=fbik::scaled(previous.rotation,ordinary[trial]);
                        }else if(trial<15){
                            const V pivot=add(begin.wrist,mul(sub(tip,begin.wrist),.5f+.25f*(trial/5)));
                            V from=sub(begin.wrist,pivot);
                            const V projectedSeat=contact_runtime::BladeTurn::rotate(rotation,seat);
                            V toward=sub(sub(shoulder,projectedSeat),pivot);
                            if(!fbik::norm3(&from.x)||!fbik::norm3(&toward.x))continue;
                            const auto aim=fbik::scaled(fbik::arc(&from.x,&toward.x),.2f*(1+trial%5));
                            rotation=compose(aim,rotation);
                            wrist=add(pivot,contact_runtime::BladeTurn::rotate(aim,sub(begin.wrist,pivot)));
                        }else rotation=fbik::scaled(previous.rotation,scaledAngles[trial-15]);
                        const V need=sub(shoulder,add(wrist,contact_runtime::BladeTurn::rotate(rotation,seat)));
                        const float span=length(need);if(!std::isfinite(span)||span<.0001f||(!unreachable&&span<=off.reach.radius))continue;
                        wrist=add(wrist,mul(need,std::max(0.f,span-off.reach.radius+.001f)/span));
                        if(!contact_blade_anchor::constrainWrist(end,rotation,wall,wrist)||
                           !workspace.pivotGrasp(retainedPose,pose,count,parents,armsD,held,h,true,nodeMatrix,scale,
                                                 g_armBodyA,rotation,wall.normal,0,&wrist))continue;
                        auto next=physical;if(!measureGrip(next))continue;
                        const float moved=travel(begin,next.hand[h]);if(moved>=best)continue;
                        auto posed=rig;posed.pose=retainedPose.data();
                        contact_runtime::Output stay{};stay.valid[0]=stay.valid[1]=true;int blocked=-1;
                        if(haveBody&&!contact_avatar::clearFinal(posed,next,stay,&blocked)&&
                           (blocked<0||!fitGripElbows(posed,next,stay,blocked,3u,scene.get(),&tested)))continue;
                        contact_scene::Scene actual;
                        if(!contact_avatar::withPosedArms(rig,drawn.shown,next,sweepFromDisplayed(),actual))continue;
                        if(!contact_runtime::clearGripPath(drawn.shown,next,actual,&tested,true,true)&&
                           !contact_runtime::clearOnContact(drawn.shown,next,actual,wall,&tested))continue;
                        if(!final.worldValid())continue;
                        projectedJoin=unreachable;best=moved;visualPose=retainedPose;std::memcpy(visualNode,nodeMatrix,64);displayed=next;follow=true;
                        if(best<=budget)break;
                    }
                }
            }
            // On a continuing surface the measured controller delta drives the
            // same piece of steel that was touching it on the preceding draw.
            // Try this only while the raw sword is pressing and a current query
            // still observes that face. All independent palms share the sweep.
            const bool seating=drawn.joinedAt&&time>=drawn.joinedAt&&time-drawn.joinedAt<180000000ull;
            const auto driveBlade=[&](){if(manifoldSelected||!canRefine())return false;
                if(!known||!haveBody||!hasBladeFace(frame)||releasing||seating||drawn.shown.support!=frame.support||
                   drawn.shown.time>=time||time-drawn.shown.time>100000000ull)return false;
                const unsigned h=frame.holder;
                if(contact_blade_drive::handOnHilt(frame)||contact_blade_drive::handOnHilt(drawn.shown))return false;
                const auto &raw=frame.hand[h],&before=drawn.shown.hand[h];
                const auto &current=follow?displayed.hand[h]:physical.hand[h];
                // A distant physical/display split is an articulated re-seat.
                // The local rail must never select a different elbow posture
                // on the strength of a clear blade plane alone.
                constexpr float slack=.12f; // cvr-physhands BladeWristLeash
                if(!applied.accepted||travel(current,physical.hand[h])>slack)return false;
                fbik::Rot rotation;V anchor;
                const bool bound=face.touching&&contact_blade_anchor::faceGap(raw,face)<-.0015f&&
                    drawn.binding.target(drawn.tracked,drawn.shown,frame,face,rotation,anchor)&&
                    contact_blade_drive::project(raw,face,rotation,anchor);
                if(!bound&&!drawn.driven)return false;
                auto desired=bound?contact_blade_drive::place(raw,rotation,anchor):physical.hand[h];
                const float error=travel(desired,current),previousError=travel(before,desired);
                const float budget=3.5f*recoverySeconds(time,drawn.shown.time)+travel(drawn.tracked.hand[h],raw);
                const float limit=std::min(budget,previousError)+.004f;
                if(travel(before,current)<=limit||(!drawn.driven&&error<=.004f))return false;
                const float allowed=std::min(budget+.004f,travel(before,current)-.001f);
                const auto motion=contact_runtime::BladeTurn(before,desired);
                const float span=length(sub(desired.wrist,before.wrist))+motion.angle*motion.reach;
                const float fraction=std::min(1.f,budget/std::max(.0001f,span));
                const auto &previous=drawn.following?visualPose:appliedPose;
                contact_avatar::Part chest{};bool checkedChest=false;
                for(unsigned sourceIndex=0;sourceIndex<2;++sourceIndex){
                    const float *source=pose;auto sourceGrip=physical;
                    if(sourceIndex){
                        if(!workspace.retainGrasp(visualSeed,pose,previous,count,parents,armsD,held,h,frame.support,nodeMatrix,scale)||
                           !measureDrawn(sourceGrip,pose,visualSeed.data(),count,nodeMatrix,scale,fixedGrips))continue;
                        source=visualSeed.data();
                    }
                    const auto back=contact_runtime::BladeTurn(sourceGrip.hand[h],before).rotation;
                    for(float amount:{fraction,.5f*fraction,0.f}){
                        auto turn=contact_blade_drive::compose(fbik::scaled(motion.rotation,amount),back);
                        V wrist=add(before.wrist,mul(sub(desired.wrist,before.wrist),amount));
                        if(bound&&!contact_blade_drive::project(sourceGrip.hand[h],face,turn,wrist))continue;
                        auto next=physical;
                        bool fit=false;
                        for(unsigned correction=0;correction<4&&!fit;++correction){
                            if(!workspace.pivotGrasp(retainedPose,source,count,parents,armsD,held,h,frame.support,nodeMatrix,scale,
                                                    g_armBodyA,turn,bound?face.normal:V{},0,&wrist)||!measureGrip(next))break;
                            if(travel(before,next.hand[h])>allowed)break;
                            if(travel(next.hand[h],current)>slack)break;
                            if(!drawn.driven&&travel(desired,next.hand[h])>=error)break;
                            if(drawn.driven&&!bound&&travel(desired,next.hand[h])+.001f>=previousError)break;
                            auto placed=rig;placed.pose=retainedPose.data();
                            contact_runtime::Output stay{};stay.valid[0]=next.hand[0].valid;stay.valid[1]=next.hand[1].valid;
                            int blocked=-1;
                            fit=contact_avatar::clearFinal(placed,next,stay,&blocked)||
                                (blocked>=0&&fitGripElbows(placed,next,stay,blocked,frame.support?3u:1u<<h,scene.get(),&tested));
                            if(fit||!bound)break;
                            if(!checkedChest){
                                contact_avatar::Geometry body;checkedChest=true;
                                if(contact_avatar::geometry(rig,body)&&body.count){
                                    chest=body.part[0];const V origin=mul(rig.originNative,1.f/rig.units);
                                    chest.a=add(chest.a,origin);chest.b=add(chest.b,origin);
                                }
                            }
                            V shift;float roll;
                            if(!contact_avatar::bladeChestRelief(next.hand[h],chest,face.normal,shift,roll,true))break;
                            turn=contact_blade_drive::compose(fbik::axisAngle(&face.normal.x,roll),turn);
                            wrist=add(next.hand[h].wrist,shift);
                            if(!contact_blade_drive::project(sourceGrip.hand[h],face,turn,wrist))break;
                        }
                        if(!fit)continue;
                        contact_scene::Scene posed;
                        if(!contact_avatar::withPosedArms(rig,drawn.shown,next,sweepFromDisplayed(),posed)||
                           (!contact_runtime::clearGripPath(drawn.shown,next,posed,&tested,true)&&
                            (!bound||!contact_runtime::clearOnContact(drawn.shown,next,posed,face,&tested,false)))||!final.worldValid())continue;
                        // A new material anchor must have a continuous way back
                        // to the incumbent, too. Test both poses against this
                        // same sample; keep the live solver's two clocks intact.
                        auto bridge=next;bridge.time=next.time-1;
                        const auto &incumbent=follow?displayed:physical;
                        if(!contact_avatar::withPosedArms(rig,bridge,incumbent,*scene,posed)||
                           (!contact_runtime::clearGripPath(bridge,incumbent,posed,&tested,true)&&
                            (!bound||!contact_runtime::clearOnContact(bridge,incumbent,posed,face,&tested,false)))||!final.worldValid())continue;
                        visualPose=retainedPose;std::memcpy(visualNode,nodeMatrix,64);displayed=next;follow=true;
                        return true;
                    }
                }
                return false;
            };
                        const auto guideImpact=[&](){if(manifoldSelected)return false;
                if(!known||!applied.accepted||!haveBody||!hasBladeFace(frame)||(!checkTravel&&!drawn.impactDrive)||
                   releasing||seating||drawn.shown.support!=frame.support||
                   rawWhileHeld.size()!=size_t(count)*16||drawn.shown.time>=time||
                   time-drawn.shown.time>100000000ull)return false;
                const unsigned h=frame.holder;
                if(contact_blade_drive::handOnHilt(frame)||contact_blade_drive::handOnHilt(drawn.shown))return false;
                const auto &raw=frame.hand[h],&before=drawn.shown.hand[h],&prior=drawn.tracked.hand[h];
                const auto &wall=face.touching?face:drawn.face;
                if(!wall.touching||wall.kind!=Kind::World||!unit(wall.normal)||!wall.surface||
                   dot(wall.surfaceVelocity,wall.surfaceVelocity)>1e-6f||
                   contact_blade_anchor::faceGap(raw,wall)>-.0015f)return false;
                const bool onset=!drawn.face.touching&&contact_blade_anchor::faceGap(before,wall)>=-.0015f&&
                    contact_blade_anchor::faceGap(prior,wall)>=-.0015f;
                if(!onset&&(!drawn.face.touching||drawn.face.surface!=wall.surface||
                   dot(drawn.face.normal,wall.normal)<.995f||contact_blade_anchor::faceGap(before,wall)>.015f))return false;
                const auto legacy=follow?displayed:physical;
                const auto &last=legacy.hand[h];
                if(!raw.valid||!before.valid||!prior.valid||!last.valid||raw.weapons>8||
                   raw.weapons!=before.weapons||raw.weapons!=prior.weapons||raw.weapons!=last.weapons)return false;
                const float trackedTravel=travel(prior,raw);
                const float freeRecovery=3.5f*recoverySeconds(time,drawn.shown.time);
                const bool discontinuity=!frame.support&&glanced&&drawn.face.touching&&face.touching&&
                    travel(before,last)>2.f*(trackedTravel+freeRecovery)+.008f&&
                    length(sub(last.wrist,before.wrist))>
                      std::max(.5f*raw.reach.radius,3.f*(length(sub(raw.wrist,prior.wrist))+freeRecovery));
                if(!frame.support){
                    const auto &source=frame.hand[1-h],&placed=legacy.hand[1-h];
                    if(source.valid!=placed.valid||length(sub(source.wrist,placed.wrist))>.001f||
                       length(sub(source.palm,placed.palm))>.001f||length(sub(source.elbow,placed.elbow))>.001f)return false;
                    // A glancing solve may jump to a completely different valid arm configuration
                    // after several planted frames. Recheck the measured contact as for first impact.
                    if(!onset&&!drawn.impactDrive&&!discontinuity)return false;
                }
                contact_blade_anchor::Station station;
                if(!contact_blade_anchor::nearest(before,raw,wall,station)||raw.weapon[station.piece].gripHardware)return false;
                const auto tangent=[&](V x){return sub(x,mul(wall.normal,dot(x,wall.normal)));};
                const auto score=[&](const contact_runtime::Hand &candidate){
                    float largest=length(tangent(sub(candidate.wrist,raw.wrist)));
                    for(unsigned i=0;i<raw.weapons;++i){
                        const auto &a=candidate.weapon[i],&b=raw.weapon[i];
                        const auto width=sub(a.halfWidth,b.halfWidth);
                        for(V delta:{sub(a.a,b.a),sub(a.b,b.b)})
                            largest=std::max({largest,length(tangent(add(delta,width))),length(tangent(sub(delta,width)))});
                    }
                    const auto m=[&](const contact_runtime::Hand &hand){return contact_blade_drive::material(hand,station);};
                    return std::max(largest,1.5f*length(tangent(sub(m(candidate),m(raw)))));
                };
                const float material=travel(before,last);
                const float budget=3.5f*recoverySeconds(time,drawn.shown.time)+length(tangent(sub(raw.wrist,prior.wrist)));
                if(material<=budget+.004f)return false;
                if(!onset&&!drawn.impactDrive&&!discontinuity&&material<=3.f*budget+.008f)return false;
                const auto baseScore=score(last);
                if(baseScore<.008f)return false;
                const V wanted=contact_blade_drive::material(raw,station);
                const V oldContact=contact_blade_drive::material(before,station);
                const float tipBudget=.002f+std::max(length(tangent(sub(wanted,contact_blade_drive::material(prior,station)))),
                    length(tangent(sub(contact_blade_drive::material(last,station),oldContact))));
                const auto protectsContact=[&](const contact_runtime::Hand &hand){
                    return length(tangent(sub(contact_blade_drive::material(hand,station),oldContact)))<=tipBudget;
                };
                // A surface constraint binds the actual point on the blade. A pivot
                // about that point shares the tangential displacement between tip and
                // hilt, allowing the pommel to pass beside the current chest.
                const V contact=add(wanted,mul(wall.normal,raw.weapon[station.piece].radius+.0025f-dot(sub(wanted,wall.point),wall.normal)));
                const auto originalTurn=contact_runtime::BladeTurn(raw,last).rotation;
                const auto previousTurn=contact_runtime::BladeTurn(raw,before).rotation;
                const V lever=sub(wanted,raw.wrist);
                float best=baseScore;
                bool moved=false;
                struct Candidate {fbik::Rot turn;V wrist;float estimate;bool bridge=false;};
                Candidate candidates[96];unsigned available=0;
                contact_avatar::Geometry body;
                if(!contact_avatar::geometry(rig,body)||!body.count)return false;
                auto chest=body.part[0];
                const V origin=mul(rig.originNative,1.f/rig.units);
                chest.a=add(chest.a,origin);chest.b=add(chest.b,origin);
                // Test each rounded piece against the chest bounds before
                // casting both triangles of a distant blade or guard strip.
                const V torsoAxis=sub(chest.b,chest.a);
                const auto chestBlocks=[&](const contact_runtime::Hand &grip){
                    for(unsigned i=0;i<grip.weapons;++i){
                        const auto &p=grip.weapon[i];contact_geometry::Touch touch;
                        const V a=sub(p.a,chest.a),b=sub(p.b,chest.a);
                        const auto apart=[&](unsigned k){
                            const float pad=std::fabs(p.halfWidth[k])+p.radius+chest.radius+.0001f;
                            return std::min(a[k],b[k])>std::max(0.f,torsoAxis[k])+pad||
                                   std::max(a[k],b[k])<std::min(0.f,torsoAxis[k])-pad;
                        };
                        if(apart(0)||apart(1)||apart(2))continue;
                        const auto result=dot(p.halfWidth,p.halfWidth)>1.e-12f?
                            contact_geometry::roundedPanel(chest.a,chest.b,chest.radius-.001f,p.a,p.b,p.halfWidth,p.radius,touch):
                            contact_geometry::capsule(chest.a,chest.b,chest.radius-.001f,p.a,p.b,p.radius,touch);
                        if(result==contact_geometry::Status::Hit)return true;
                    }
                    return false;
                };
                const auto assess=[&](const fbik::Rot &turn,V wrist,bool bridge){
                    if(!contact_blade_anchor::constrainWrist(raw,turn,wall,wrist))return;
                    contact_constraints::ArmReach arms[2]{};
                    for(unsigned side=0;side<2;++side)if(side==h||frame.support){
                        const auto &arm=frame.hand[side];
                        const V from=sub(arm.wrist,raw.wrist);
                        arms[side]={sub(add(from,arm.reach.center),contact_runtime::BladeTurn::rotate(turn,from)),arm.reach.radius*(.998f/.999f)};
                    }
                    V offset=sub(wrist,raw.wrist);
                    const contact_constraints::Plane plane{wall.normal,dot(offset,wall.normal)};
                    if(!contact_constraints::fitReach(offset,&plane,1,arms))return;
                    const auto estimate=contact_blade_drive::place(raw,turn,add(raw.wrist,offset));
                    const float expected=score(estimate);
                    if(expected>=baseScore-.001f||travel(before,estimate)>=material-.001f||!protectsContact(estimate)||
                       available>=std::size(candidates)||chestBlocks(estimate))return;
                    // The incumbent can be on the other side of the torso. Reject
                    // an occupied midpoint before spending either arm's IK budget.
                    const auto bridgeTurn=contact_runtime::BladeTurn(estimate,last);
                    const V middle=mul(add(estimate.wrist,last.wrist),.5f);
                    if(!discontinuity&&chestBlocks(contact_blade_drive::place(estimate,fbik::scaled(bridgeTurn.rotation,.5f),middle)))return;
                    candidates[available++]={turn,wrist,expected,bridge};
                };
                const auto propose=[&](const fbik::Rot &turn,float share){
                    V wrist=sub(contact,contact_runtime::BladeTurn::rotate(turn,lever));
                    assess(turn,add(wrist,mul(tangent(sub(raw.wrist,wrist)),1-share)),false);
                };
                const auto tryPose=[&](const Candidate &sample){
                    const auto &turn=sample.turn;const auto &wrist=sample.wrist;
                    if(!workspace.pivotGrasp(retainedPose,rawWhileHeld.data(),count,parents,armsD,held,h,frame.support,nodeMatrix,
                                             scale,g_armBodyA,turn,wall.normal,0,&wrist))return;
                    auto next=frame;if(!measureGrip(next))return;
                    const float cost=score(next.hand[h]);
                    if(cost>=best-.001f||travel(before,next.hand[h])>=material-.001f||!protectsContact(next.hand[h]))return;
                    auto placed=rig;placed.pose=retainedPose.data();
                    contact_runtime::Output stay{};stay.valid[0]=next.hand[0].valid;stay.valid[1]=next.hand[1].valid;
                    int blocked=-1;
                    if(!contact_avatar::clearFinal(placed,next,stay,&blocked)&&
                       (blocked<0||!fitGripElbows(placed,next,stay,blocked,frame.support?3u:1u<<h,scene.get(),&tested)))return;
                    contact_scene::Scene posed;
                    if(!contact_avatar::withPosedArms(rig,drawn.shown,next,sweepFromDisplayed(),posed)||
                       (!contact_runtime::clearGripPath(drawn.shown,next,posed,&tested,!discontinuity)&&
                        ((discontinuity&&!posed.unavailable.empty())||!contact_runtime::clearOnContact(drawn.shown,next,posed,wall,&tested,false)))||!final.worldValid())return;
                    auto from=next;from.time=next.time-1;
                    const auto returnsTo=[&](const contact_runtime::Frame &end){
                        return contact_avatar::withPosedArms(rig,from,end,*scene,posed)&&
                            (contact_runtime::clearGripPath(from,end,posed,&tested,true)||
                             contact_runtime::clearOnContact(from,end,posed,wall,&tested,false))&&final.worldValid();
                    };
                    if(!discontinuity&&(!returnsTo(legacy) || (travel(last,physical.hand[h])>.004f&&!returnsTo(physical))))return;
                    best=cost;visualPose=retainedPose;std::memcpy(visualNode,nodeMatrix,64);displayed=next;follow=true;moved=true;
                };
                if(drawn.impactDrive||discontinuity){
                    const auto toCurrent=contact_runtime::BladeTurn(before,last).rotation;
                    for(float fraction:{0.f,.125f,.25f,.5f,.75f}){
                        const auto turn=contact_blade_drive::compose(fbik::scaled(toCurrent,fraction),previousTurn);
                        assess(turn,add(before.wrist,mul(sub(last.wrist,before.wrist),fraction)),true);
                    }
                }
                const V straightWrist=sub(contact,lever);
                for(float fraction:{.125f,.25f,.375f,.5f,.625f,.75f,.875f}){
                    const auto turn=fbik::scaled(originalTurn,1-fraction);
                    const auto projected=sub(contact,contact_runtime::BladeTurn::rotate(turn,lever));
                    const V affine=add(last.wrist,mul(sub(straightWrist,last.wrist),fraction));
                    assess(turn,affine,true);
                    assess(turn,add(affine,mul(tangent(sub(projected,affine)),fraction)),true);
                }
                for(float amount:{.25f,.5f,.75f,1.f}){
                    const auto turn=fbik::scaled(originalTurn,amount);
                    for(float share:{.5f,.75f,.25f,1.f})propose(turn,share);
                }
                const V bent=sub(contact_blade_drive::material(last,station),last.wrist);
                const auto direct=fbik::arc(&lever.x,&bent.x);
                V planeAxis;
                if(contact_geometry::normal(tangent(contact_geometry::cross(lever,bent)),planeAxis)){
                    const float depth=-contact_blade_anchor::faceGap(raw,wall);
                    const float hitAngle=std::acos(std::clamp(1.f-depth/std::max(.01f,length(lever)),0.f,1.f));
                    for(float bearing:{0.f,.35f,-.35f}){
                        const auto axis=contact_runtime::BladeTurn::rotate(fbik::axisAngle(&wall.normal.x,bearing),planeAxis);
                        for(float amount:{.5f,.75f,1.f,1.2f}){
                            const auto turn=fbik::axisAngle(&axis.x,hitAngle*amount);
                            for(float share:{.5f,.75f})propose(turn,share);
                        }
                    }
                }
                for(float bearing:{0.f,-.26f,.26f}){
                    const auto left=fbik::axisAngle(&wall.normal.x,bearing),right=fbik::axisAngle(&wall.normal.x,-bearing);
                    const auto pivot=contact_blade_drive::compose(left,contact_blade_drive::compose(direct,right));
                    for(float fraction:{.5f,.75f,1.f}){
                        const auto turn=fbik::scaled(pivot,fraction);
                        for(float weight:{.5f,.75f})propose(turn,weight);
                    }
                }
                {
                    const fbik::Rot straight{{1,0,0,0,1,0,0,0,1}};
                    V rest=sub(contact,lever),correction;
                    float roll;
                    if(contact_blade_anchor::constrainWrist(raw,straight,wall,rest)&&
                       contact_avatar::bladeChestRelief(contact_blade_drive::place(raw,straight,rest),chest,wall.normal,correction,roll,true)){
                        V outward,axis;
                        if(contact_geometry::normal(tangent(correction),outward)&&
                           contact_geometry::normal(contact_geometry::cross(outward,lever),axis)){
                           const float angle=std::asin(std::min(.9f,-contact_blade_anchor::faceGap(raw,wall)/std::max(.05f,length(lever))));
                           for(float ratio:{1.4f,2.1f})for(float side:{-1.f,1.f}){
                               const auto steer=fbik::axisAngle(&axis.x,side*ratio*angle);
                               for(float weight:{.5f,.75f})propose(steer,weight);
                           }
                        }
                    }
                }
                std::sort(candidates,candidates+available,[](const Candidate &a,const Candidate &b){return a.estimate<b.estimate;});
                // Search outwards along a known branch and retain coverage of
                // the whole reachable interval when the cheapest trials fail.
                bool spaced[std::size(candidates)]{};
                for(unsigned j=0;j<std::min(available,16u);++j)
                    spaced[available<=16?j:unsigned(j*(available-1)/15)]=true;
                for(unsigned i=0;i<available&&candidates[i].estimate<best-.001f&&canRefine();++i)
                    if(candidates[i].bridge||spaced[i])tryPose(candidates[i]);
                return moved;
            };

            bool seatedContinuously=false;
            const auto seatTrappedSteel=[&](){
                if(!worldReady||!known||!haveBody||!hasBladeFace(frame)||
                   !frame.support||!drawn.shown.support||!drawn.scene||!stop.touching||stop.kind!=Kind::World||
                   !drawn.face.touching||drawn.face.surface!=stop.surface||dot(drawn.face.normal,stop.normal)<.96f||
                   time<=drawn.shown.time||time-drawn.shown.time>100000000ull)return;
                const unsigned h=frame.holder;
                const auto &raw=frame.hand[h],&previous=drawn.shown.hand[h];
                // Compare material travel with actual controller motion and elapsed time.
                const bool existing=applied.accepted||follow;
                const float previousTravel=travel(previous,follow?displayed.hand[h]:physical.hand[h]);
                const float budget=travel(drawn.tracked.hand[h],raw)+3.5f*float(time-drawn.shown.time)*1e-9f;
                if(existing&&(previousTravel<2*budget+.002f||!checkTravel||rawWhileHeld.size()!=size_t(count)*16))return;
                // The ordinary accepted pose has already been deformed. Refit the
                // actual authored grip sockets from the unmodified tracked skeleton.
                const float *tracked=existing?rawWhileHeld.data():pose;
                const float oldGap=contact_blade_anchor::faceGap(previous,stop);
                if(oldGap<-.001f||oldGap>(existing?.027f:.018f)||contact_blade_anchor::faceGap(raw,stop)>=-.001f)return;
                contact_blade_anchor::Station station{};contact_avatar::Geometry geometry;
                if(!contact_blade_anchor::nearest(previous,previous,stop,station)||!contact_avatar::geometry(rig,geometry)||!geometry.count)return;
                auto chest=geometry.part[0];const auto origin=mul(rig.originNative,1.f/rig.units);
                chest.a=add(chest.a,origin);chest.b=add(chest.b,origin);
                const auto joint=[&](int index){const float *p=fbik::P(tracked,index);return contact_scene::worldPoint({p[0],p[1],p[2]},nodeMatrix,{},scale);};
                V shoulders[2];float reaches[2];
                for(unsigned side=0;side<2;++side){
                    const auto &arm=armsD[side];shoulders[side]=joint(arm.sh);const auto elbow=joint(arm.el);
                    reaches[side]=.997f*(length(sub(shoulders[side],elbow))+length(sub(elbow,joint(arm.hand))));
                }
                const V pivot=contact_blade_anchor::point(previous.weapon[station.piece],station.along,station.rail);
                const auto &history=sweepFromDisplayed();contact_avatar::Part oldChest{};bool measuredTorso=false;
                for(const auto &surface:history.surfaces){
                    if(!surface||surface->id!=((1ull<<63)|(uint64_t(rig.owner)<<5))||!surface->bodyHistory||
                       surface->bodyPreviousTime>drawn.shown.time||surface->bodyTime<time||surface->bodyTime<=surface->bodyPreviousTime)continue;
                    const float t=float(double(drawn.shown.time-surface->bodyPreviousTime)/double(surface->bodyTime-surface->bodyPreviousTime));
                    oldChest.a=add(history.origin,add(surface->bodyPreviousA,mul(sub(surface->a,surface->bodyPreviousA),t)));
                    oldChest.b=add(history.origin,add(surface->bodyPreviousB,mul(sub(surface->b,surface->bodyPreviousB),t)));
                    oldChest.radius=surface->bodyPreviousRadius+(surface->radius-surface->bodyPreviousRadius)*t;measuredTorso=true;break;
                }
                auto turn=contact_runtime::BladeTurn(raw,previous).rotation;V wrist=previous.wrist;
                // Keep the regular wall deflection unless an actual finger or palm
                // obstruction explains why the earlier displayed grip needs relief.
                bool palmOnChest=false,supportOnArm=false;
                for(unsigned step=0;step<10;++step){
                    if(step>0&&!canRefine())return;
                    const auto sword=contact_blade_drive::place(raw,turn,wrist);V wrists[2];
                    for(unsigned side=0;side<2;++side)wrists[side]=add(wrist,contact_runtime::BladeTurn::rotate(turn,sub(frame.hand[side].wrist,raw.wrist)));
                    V translation{},rotation{};float worst=0;
                    if(!contact_avatar::seatedBladeStep(sword,wrists,shoulders,reaches,chest,stop,pivot,previous,measuredTorso?&oldChest:nullptr,translation,rotation,worst,
                                                       palmOnChest?&frame:nullptr,&turn,&drawn.shown))return;
                    if(worst<.0015f){
                        V anchor=wrist;
                        if(contact_blade_anchor::constrainWrist(raw,turn,stop,anchor)&&workspace.pivotGrasp(retainedPose,tracked,count,parents,
                                armsD,held,h,true,nodeMatrix,scale,g_armBodyA,turn,stop.normal,0,&anchor)){
                            auto next=frame;
                            if(measureGrip(next)){
                                auto posed=rig;posed.pose=retainedPose.data();
                                contact_runtime::Output valid{};valid.valid[0]=valid.valid[1]=true;
                                int blocked=-1;contact_scene::Scene actual;contact_avatar::BlockedSkin skin;
                                bool haveSkin=contact_avatar::clearFinal(posed,next,valid,&blocked,&skin);
                                if(!haveSkin&&blocked>=0){
                                    const bool fitted=fitGripElbows(posed,next,valid,blocked,3u,scene.get(),&tested);
                                    if(fitted||existing){
                                        posed.pose=retainedPose.data();
                                        haveSkin=measureGrip(next)&&contact_avatar::clearFinal(posed,next,valid,&blocked,&skin);
                                    }
                                }
                                if(!haveSkin&&existing&&skin.part==Part::Hand&&skin.body==0&&!palmOnChest){
                                    palmOnChest=true;continue;
                                }
                                if(!haveSkin&&existing&&skin.hand==1-h&&skin.body==2+4*h&&skin.part==Part::Hand){
                                    fbik::Rot correction;
                                    if(contact_avatar::supportedHandTurn(posed,next,skin.body,correction)){
                                        supportOnArm=true;
                                        const auto center=next.hand[h].wrist;
                                        wrist=add(center,contact_runtime::BladeTurn::rotate(correction,sub(wrist,center)));
                                        turn=contact_blade_drive::compose(correction,turn);
                                        continue;
                                    }
                                }
                                if((!existing||((palmOnChest||supportOnArm)&&travel(previous,next.hand[h])<previousTravel-.005f))&&haveSkin&&
                                   contact_avatar::withPosedArms(posed,drawn.shown,next,sweepFromDisplayed(),actual)&&
                                   (contact_runtime::clearGripPath(drawn.shown,next,actual,&tested,true,true)||contact_runtime::clearOnContact(drawn.shown,next,actual,stop,&tested))&&final.worldValid()){
                                    visualPose=retainedPose;std::memcpy(visualNode,nodeMatrix,64);displayed=next;follow=true;seatedContinuously=existing;return;
                                }
                            }
                        }
                    }
                    if(length(translation)+length(rotation)<.00001f)return;
                    fbik::Rot adjust{{1,0,0,0,1,0,0,0,1}};V axis{};
                    if(contact_geometry::normal(rotation,axis))adjust=fbik::axisAngle(&axis.x,length(rotation));
                    wrist=add(add(pivot,contact_runtime::BladeTurn::rotate(adjust,sub(wrist,pivot))),translation);
                    turn=contact_blade_drive::compose(adjust,turn);
                }
            };
            seatTrappedSteel();
            const bool impactMoved=guideImpact();

            const bool driveMoved=!impactMoved&&driveBlade();
            const auto returnAcrossFace=[&](){
                if(!known||!haveBody||!worldReady||joining||releasing||
                   !frame.playerBlade||!hasBladeFace(frame)||!frame.support||!drawn.shown.support||
                   !drawn.scene||!drawn.face.touching||drawn.face.kind!=Kind::World||
                   time<=drawn.shown.time||time-drawn.shown.time>100000000ull||
                   rawWhileHeld.size()!=size_t(count)*16)return false;
                const auto &incumbent=follow?displayed:physical;
                const unsigned h=frame.holder;
                const auto &raw=frame.hand[h],&before=drawn.shown.hand[h],&to=incumbent.hand[h];
                const float material=travel(before,to);
                float input=travel(drawn.tracked.hand[h],raw);
                for(unsigned side=0;side<2;++side)
                    input=std::max(input,length(sub(frame.hand[side].wrist,drawn.tracked.hand[side].wrist)));
                const float budget=input+3.5f*recoverySeconds(time,drawn.shown.time);
                if(material<(drawn.gripReturning?1.35f:2.f)*budget+.004f)return false;
                const auto &lastFace=drawn.face;
                const bool onFace=stop.touching&&stop.kind==Kind::World&&lastFace.surface==stop.surface&&
                    dot(lastFace.normal,stop.normal)>.995f&&
                    std::fabs(contact_blade_anchor::faceGap(before,stop))<.015f&&
                    std::fabs(contact_blade_anchor::faceGap(to,stop))<.015f&&
                    contact_blade_anchor::faceGap(raw,stop)<-.001f;
                if(!onFace&&!drawn.gripReturning&&!drawn.accepted.contact[h].worldWeapon&&
                   !drawn.useVisibleSteel&&std::fabs(contact_blade_anchor::faceGap(before,lastFace))>.015f)return false;
                auto faceForSweep=onFace?stop:lastFace;
                bool tangent=onFace;
                if(!onFace){
                    contact_constraints::Hit obstacle;
                    if(contact_runtime::firstWorldStop(drawn.shown,incumbent,sweepFromDisplayed(),&tested,obstacle)&&obstacle.touching){
                        faceForSweep=obstacle;
                        tangent=contact_blade_anchor::faceGap(to,obstacle)>-.0015f;
                    }
                }
                if(!applied.accepted){
                    // This destination came from a refused native result. Only
                    // approach it if its actual arms and grip fit the current world.
                    if(onFace||(follow&&visualPose.size()!=size_t(count)*16))return false;
                    auto goal=rig;goal.pose=follow?visualPose.data():pose;contact_runtime::Output valid{};
                    valid.valid[0]=valid.valid[1]=true;int blocked=-1;
                    const bool fits=contact_avatar::clearFinal(goal,incumbent,valid,&blocked);
                    if(!fits)return false;
                }
                // This is a return of *both* wrists toward their tracked positions.
                // The normal impact and a new grip have their own physical responses.
                for(unsigned side=0;side<2;++side){
                    const V tracked=frame.hand[side].wrist;
                    const float oldError=length(sub(drawn.shown.hand[side].wrist,tracked));
                    const float newError=length(sub(incumbent.hand[side].wrist,tracked));
                    if(oldError-newError<.25f*budget)return false;
                }
                const auto initial=contact_runtime::BladeTurn(raw,before).rotation;
                const auto arc=contact_runtime::BladeTurn(before,to);
                float releaseLift=0;
                const auto sample=[&](float share,contact_runtime::Frame &next){
                    const auto turn=contact_blade_drive::compose(fbik::scaled(arc.rotation,share),initial);
                    V wrist=add(before.wrist,mul(sub(to.wrist,before.wrist),share));
                    wrist=add(wrist,mul(faceForSweep.normal,releaseLift*(1-share)));
                    if((tangent&&!contact_blade_anchor::constrainWrist(raw,turn,faceForSweep,wrist))||
                       !workspace.pivotGrasp(retainedPose,rawWhileHeld.data(),count,parents,armsD,held,h,true,nodeMatrix,
                                             scale,g_armBodyA,turn,faceForSweep.normal,0,&wrist))return false;
                    next=frame;if(!measureGrip(next))return false;
                    auto placed=rig;placed.pose=retainedPose.data();
                    contact_runtime::Output valid{};valid.valid[0]=valid.valid[1]=true;
                    int blocked=-1;contact_avatar::BlockedSkin skin;
                    if(contact_avatar::clearFinal(placed,next,valid,&blocked,&skin))return true;
                    if(onFace||skin.hand!=1-h||skin.body!=2+4*h||skin.part!=Part::Hand||blocked!=int(h))return false;
                    const bool fitted=fitGripElbows(placed,next,valid,blocked,3u,scene.get(),&tested);
                    placed.pose=retainedPose.data();
                    const bool okay=fitted&&measureGrip(next)&&contact_avatar::clearFinal(placed,next,valid);

                    return okay;
                };
                const auto sweep=[&](const contact_runtime::Frame &from,const contact_runtime::Frame &next,bool current,const float *targetRig){
                    auto start=from;if(current)start.time=next.time-1;
                    auto placed=rig;placed.pose=targetRig;
                    contact_scene::Scene actual;
                    const V point=start.hand[h].wrist;
                    const float extent=std::max({std::fabs(point.x),std::fabs(point.y),std::fabs(point.z),1.f});
                    const float allowance=std::min(.0005f,std::max(.00005f,2.f*(std::nextafter(extent,INFINITY)-extent)));
                    return contact_avatar::withPosedArms(placed,start,next,current?*scene:sweepFromDisplayed(),actual)&&
                        (contact_runtime::clearGripPath(start,next,actual,&tested,true,true,0,false,0,0,nullptr,nullptr,false,
                                                        !onFace&&!current?faceForSweep.surface:0,allowance)||
                         contact_runtime::clearOnContact(start,next,actual,faceForSweep,&tested));
                };
                // All samples lie on one continuously projected curve. A short move
                // is useful only when the remaining arc still reaches the incumbent.
                const float portion=std::clamp(budget/material,.1f,.4f);
                contact_runtime::Frame first;float firstShare=0;
                for(float gain:{1.f,1.65f,2.f}){
                    const float share=std::min(.6f,portion*gain);
                    if(!sample(share,first)||travel(before,first.hand[h])>1.65f*budget||
                       !sweep(drawn.shown,first,false,retainedPose.data()))continue;
                    firstShare=share;break;
                }
                bool departing=false;
                if(firstShare==0&&!onFace&&tangent){
                    const float clearance=contact_blade_anchor::faceGap(before,faceForSweep);
                    releaseLift=std::clamp(.004f-clearance,.002f,.012f);
                    const bool fits=sample(0.f,first);const bool clear=fits&&sweep(drawn.shown,first,false,retainedPose.data());

                    departing=clear&&travel(before,first.hand[h])<=budget;
                }
                if(firstShare==0&&!departing)return false;
                // The same workspace may be used by later re-projections. Preserve
                // just the candidate selected for this real update.
                const unsigned sections=std::max(2u,unsigned(std::ceil((1-firstShare)*
                    std::max(material/.045f,arc.angle/.22f))));
                if(sections>8)return false;
                visualSeed=retainedPose;
                auto previous=first;
                for(unsigned i=1;i<=sections;++i){
                    contact_runtime::Frame next;const float share=firstShare+(1-firstShare)*float(i)/sections;
                    if(!sample(share,next)||!sweep(previous,next,true,retainedPose.data()))return false;
                    previous=next;
                }
                if((follow&&visualPose.size()!=size_t(count)*16)||
                   !sweep(previous,incumbent,true,follow?visualPose.data():pose)||!final.worldValid())return false;
                visualPose=visualSeed;std::memcpy(visualNode,nodeMatrix,64);
                displayed=first;follow=true;seatedContinuously=true;
                return true;
            };
            const bool returning=returnAcrossFace();
            // The game publishes an independently tracked palm when its hilt
            // blend reaches zero. A still-planted sword cannot retain that
            // palm from the earlier shared grip palette.
            const auto releasePalm=[&](){
                if(!releasedPalm||!worldReady||!haveBody||!sameReleasedItem||(!follow&&!applied.accepted)||
                   rawWhileHeld.size()!=size_t(count)*16||drawn.shown.time>=time||time-drawn.shown.time>100000000ull)return;
                const unsigned h=frame.holder,s=1-h;
                if(held[s].count||!frame.hand[s].movable()||!drawn.shown.hand[s].valid)return;
                float *current=follow?visualPose.data():pose;
                if(!current||(follow&&visualPose.size()!=size_t(count)*16))return;
                auto actual=frame;
                if(!measureDrawn(actual,pose,current,count,nodeMatrix,scale,fixedGrips))return;
                const V past=drawn.shown.hand[s].wrist,wanted=frame.hand[s].wrist;
                const float error=length(sub(actual.hand[s].wrist,wanted)),distance=length(sub(wanted,past));
                const float limit=length(sub(wanted,drawn.tracked.hand[s].wrist))+3.5f*recoverySeconds(time,drawn.shown.time);
                const bool incumbentJump=length(sub(actual.hand[s].wrist,past))>limit+.001f;
                if((error<.001f&&!incumbentJump)||distance<.0001f)return;
                const V target=add(past,mul(sub(wanted,past),std::min(1.f,limit/distance)));
                const auto &arm=armsD[s];
                if(arm.nSub[0]<1||arm.nSub[0]>fbik::MAXSUB)return;
                std::vector<float> candidate(current,current+size_t(count)*16);
                for(int i=0;i<arm.nSub[0];++i){
                    const unsigned j=arm.sub[0][i];
                    if(j>=unsigned(count)||int(j)==armsD[h].sh||int(j)==armsD[h].hand)return;
                    std::copy_n(rawWhileHeld.data()+16*j,16,candidate.data()+16*j);
                }
                if(distance>limit){
                    contact_runtime::Output one{};one.valid[s]=true;one.translation[s]=sub(target,wanted);
                    if(!workspace.apply(candidate.data(),count,parents,armsD,held,nodeMatrix,scale,g_armBodyA,one,false).accepted)return;
                }
                auto next=frame;
                if(!measureDrawn(next,pose,candidate.data(),count,nodeMatrix,scale,fixedGrips)||
                   length(sub(next.hand[s].wrist,past))>limit+.001f||
                   (!incumbentJump&&length(sub(next.hand[s].wrist,wanted))>=error-.0002f))return;
                if(!keepArmOutside(candidate.data(),next,h,true)||!keepArmOutside(candidate.data(),next,s,true))return;
                auto active=rig;active.pose=candidate.data();active.seatedGrip=nullptr;
                contact_runtime::Output both{};both.valid[h]=both.valid[s]=true;
                if(!contact_avatar::clearFinal(active,next,both))return;
                auto from=drawn.shown,to=next;
                from.support=false;from.gripTaken[s]=false;
                // At release the old grip and the free palm use different broad
                // radii. Keep both true articulated shapes, covered by the larger.
                from.hand[s].radius=to.hand[s].radius=std::max(from.hand[s].radius,to.hand[s].radius);
                contact_scene::Scene covered;
                if(!contact_avatar::withPosedArms(active,from,to,sweepFromDisplayed(),covered)||
                   !contact_runtime::clearGripPath(from,to,covered,&tested,true,false)||!final.worldValid())return;
                std::memcpy(current,candidate.data(),size_t(count)*64);
                displayed=next;
                if(!follow)physical=next;
            };
            releasePalm();

            if(worldArmEligible&&(follow||applied.accepted)&&(!follow||visualPose.size()==size_t(count)*16)){
        auto &chosen=follow?displayed:physical;
        float *actual=follow?visualPose.data():pose;
        auto measured=frame;
        if(measureDrawn(measured,pose,actual,count,nodeMatrix,scale,fixedGrips)&&keepArmOutside(actual,measured,frame.holder,false)){chosen=measured;if(!follow){fitted=true;applied.moved[frame.holder]=true;}}
    }
            if(armOwnsApproach&&worldArmEligible&&(applied.accepted||follow)&&(!follow||visualPose.size()==size_t(count)*16)) {
                const unsigned holder=frame.holder;
                float *chosenPose=follow?visualPose.data():pose;
                auto& target=follow?displayed:physical;
                const auto &start=drawn.shown.hand[holder],&end=target.hand[holder];
                const float incoming=travel(drawn.tracked.hand[holder],frame.hand[holder]);
                const float allowed=incoming+3.5f*recoverySeconds(time,drawn.shown.time);
                const float moved=travel(start,end);
                if(moved>allowed+.0001f && start.item==end.item && start.weapons==end.weapons && start.weapons) {
                    // The constrained clavicle can remain rotated while its shoulder moves.
                    // Releasing that angle at once can throw the sword across the obstacle.
                    // Preserve the last real angle and find the smallest reachable rigid
                    // translation along the current face, then certify the whole motion.
                    static std::vector<float> carried, bounded;
                    contact_constraints::Hit second{};
                    contact_blade_anchor::Station crossing{};
                    bool revisit=false;

                    const auto fitBounded=[&](){
                        const auto &bone=armsD[holder];
                        contact_pose::Basis model;
                        if(bone.clav<0||bone.clav>=count||bone.sh<0||bone.sh>=count||
                           bone.nSub[0]<=0||bone.nSub[0]>fbik::MAXSUB||!model.set(nodeMatrix,scale))return false;
                        bool seen=false;
                        for(int i=0;i<bone.nSub[0];++i){
                            const unsigned j=bone.sub[0][i];
                            if(j>=unsigned(count)||int(j)==armsD[1-holder].sh)return false;
                            seen|=int(j)==bone.sh;
                        }
                        if(!seen||!drawn.face.touching||!unit(drawn.face.normal)||!staticArmSurface(drawn.face.surface))return false;
                        const auto &raw=frame.hand[holder],&lastRaw=drawn.tracked.hand[holder];
                        const V currentShoulder=add(raw.wrist,raw.reach.center);
                        const V priorShoulder=add(lastRaw.wrist,lastRaw.reach.center);
                        const V shownShoulder=add(start.wrist,start.reach.center);
                        const V heldOffset=sub(shownShoulder,priorShoulder);
                        if(length(heldOffset)<.001f)return false;
                        const auto joint=[&](int index){
                            const float *p=chosenPose+16*size_t(index)+12;
                            return V{p[0],p[1],p[2]};
                        };
                        const V clav=joint(bone.clav),radial=sub(joint(bone.sh),clav);
                        const float radius=length(radial);
                        if(radius<.002f)return false;
                        const V actualShoulder=add(end.wrist,end.reach.center);
                        V keep{};
                        if(!contact_geometry::normal(add(radial,model.modelVector(sub(add(currentShoulder,heldOffset),actualShoulder))),keep))return false;
                        const V preserved=mul(keep,radius);
                        const V shoulder=add(actualShoulder,model.worldVector(sub(preserved,radial)));
                        if(length(sub(shoulder,currentShoulder))>model.metres(radius)*.145f+.0001f||
                           length(sub(shoulder,shownShoulder))>length(sub(currentShoulder,priorShoulder))+incoming+.0001f)return false;
                        carried.assign(chosenPose,chosenPose+size_t(count)*16);
                        fbik::moveSet(carried.data(),bone.sub[0],bone.nSub[0],fbik::arc(&radial.x,&preserved.x),&clav.x);
                        const auto &hit=drawn.face;
                        contact_blade_anchor::Station station{};
                        if(!contact_blade_anchor::nearest(start,end,hit,station))return false;
                        const V rail=contact_blade_drive::material(start,station);
                        const float faceDepth=start.weapon[station.piece].radius+.0008f-dot(sub(rail,hit.point),hit.normal);
                        const float reach=raw.reach.radius*.996f;
                        V shift{};
                        for(unsigned iter=0;iter<8;++iter){
                            const V ray=sub(add(start.wrist,shift),shoulder);
                            const float dist=length(ray);
                            if(dist>reach)shift=sub(shift,mul(ray,(dist-reach)/dist));
                            const float into=faceDepth-dot(shift,hit.normal);
                            if(into>0)shift=add(shift,mul(hit.normal,into));
                            if(second.touching){
                                const auto earlier=contact_blade_drive::material(start,crossing);
                                const float depth=start.weapon[crossing.piece].radius+.0009f-dot(sub(earlier,second.point),second.normal);
                                const float miss=depth-dot(shift,second.normal);
                                if(miss>0)shift=add(shift,mul(second.normal,miss));
                            }
                        }
                        const auto &priorPalette=drawn.following?visualPose:appliedPose;
                        const float *priorNode=drawn.following?visualNode:appliedNode;
                        float carrier[16];std::memcpy(carrier,priorNode,sizeof(carrier));
                        for(unsigned i=0;i<3;++i)carrier[12+i]+=shift[i]*scale;
                        if(length(shift)>allowed||!workspace.retainWorldGrasp(bounded,carried.data(),priorPalette,count,parents,armsD,held,
                              holder,false,nodeMatrix,carrier,scale,g_armBodyA,&hit.normal))return false;
                        auto next=frame;
                        if(!measureDrawn(next,pose,bounded.data(),count,nodeMatrix,scale,fixedGrips))return false;
                        const auto &arm=next.hand[holder];
                        if(travel(start,arm)>allowed+.0001f)return false;
                        auto adjusted=rig;adjusted.pose=bounded.data();contact_runtime::Output both{};both.valid[0]=both.valid[1]=true;
                        contact_scene::Scene posed;
                        int blocked=-1;contact_avatar::BlockedSkin own{};
                        bool bodyOK=contact_avatar::clearFinal(adjusted,next,both,&blocked,&own);
                        bool built=bodyOK&&contact_avatar::withPosedArms(adjusted,drawn.shown,next,sweepFromDisplayed(),posed);
                        contact_runtime::GripPathContact cut{};
                        bool path=built&&contact_runtime::clearGripPath(drawn.shown,next,posed,&tested,true,true,0,false,0,0,nullptr,&cut);
                        if(!bodyOK||!built||!path){
                            if(built&&!second.touching&&cut.side==holder&&cut.part==Part::Weapon&&cut.hit.touching&&
                               cut.hit.kind==Kind::World&&unit(cut.hit.normal)&&length(cut.hit.surfaceVelocity)<.001f&&staticArmSurface(cut.hit.surface)&&
                               contact_blade_anchor::nearest(start,arm,cut.hit,crossing)){
                                second=cut.hit;revisit=true;
                            }
                            return false;
                        }
                        const V oldJ[]={add(start.wrist,start.reach.center),start.elbow,start.wrist};
                        const V newJ[]={add(arm.wrist,arm.reach.center),arm.elbow,arm.wrist};
                        contact_constraints::Sweep paths[26];contact_constraints::Hit stops[26];unsigned used=0;
                        for(unsigned j=0;j<2;++j){
                            const auto ab=sub(oldJ[j+1],oldJ[j]),cd=sub(newJ[j+1],newJ[j]);
                            const float len=std::max(length(ab),length(cd));V u{},v{};
                            if(!contact_geometry::normal(ab,u)||!contact_geometry::normal(cd,v))return false;
                            const float sag=len*(1-std::sqrt(std::clamp((1+dot(u,v))*.5f,0.f,1.f)));
                            const float radius=std::hypot(len*(j?contact_avatar::forearmRadiusRatio:.18f),len/24)+sag;
                            for(unsigned k=0;k<=12;++k){
                                const float t=k/12.f;paths[used++]={add(oldJ[j],mul(ab,t)),add(newJ[j],mul(cd,t)),radius,Part::Hand,drawn.shown.time,time};
                            }
                        }
                        contact_scene::QueryContext ctx{&sweepFromDisplayed(),frame.epoch,time,true,false};
                        ctx.externalOnly=true;ctx.handMask=1u<<holder;ctx.tested=&tested;
                        if(!contact_scene::query(&ctx,paths,used,stops))return false;
                        for(unsigned k=0;k<used;++k)if(stops[k].touching)return false;
                        if(!final.worldValid())return false;
                        std::memcpy(chosenPose,bounded.data(),size_t(count)*64);
                        target=next;if(!follow){fitted=true;applied.moved[holder]=true;}return true;
                    };
                    if(!fitBounded()&&revisit)fitBounded();
                }
            }
        bool independentGrasp=false;
        // The regular solve can put the arm on the far side of a post when the
        // player's moving torso reaches a planted sword. Start at the last visible
        // arm, keeping its bone lengths, and sweep the entire alternate route.
        const auto carryPlantedArm=[&](){
            if(armOwnsApproach||!worldArmEligible||!drawn.finiteManifold||!drawn.face.touching||
               !unit(drawn.face.normal)||!staticArmSurface(drawn.face.surface)||
               (follow&&visualPose.size()!=size_t(count)*16))return false;
            const unsigned side=frame.holder;
            float *current=follow?visualPose.data():pose;
            auto &target=follow?displayed:physical;
            const auto &old=drawn.shown.hand[side],&end=target.hand[side];
            if(!old.weapons||old.weapons!=end.weapons||old.item!=end.item)return false;
            const float incoming=travel(drawn.tracked.hand[side],frame.hand[side]);
            const float budget=incoming+3.5f*recoverySeconds(time,drawn.shown.time);
            // Use the same one-millimetre measured-material allowance as the manifold
            // solve. Sub-millimetre palette roundoff is common far from world zero.
            if(travel(old,end)<=budget+.001f)return false;
            const auto &face=drawn.face;
            const auto &last=drawn.following?visualPose:appliedPose;
            static std::vector<float> carried,base,trial;
            auto live=rig;live.pose=current;
            if(!contact_avatar::slideClavicleAlongFace(carried,live,side,face.normal,drawn.tracked.hand[side],
                                                       frame.hand[side],old,end,incoming) ||
               !workspace.retainGrasp(base,carried.data(),last,count,parents,armsD,held,side,false,nodeMatrix,scale))return false;
            auto anchored=frame;
            if(!measureDrawn(anchored,pose,base.data(),count,nodeMatrix,scale,fixedGrips))return false;
            const V wrist=anchored.hand[side].wrist;
            const float magnitude=std::max({1.f,std::fabs(wrist.x),std::fabs(wrist.y),std::fabs(wrist.z)});
            const float precision=std::clamp(2.f*(std::nextafter(magnitude,INFINITY)-magnitude),.00005f,.0005f);
            const auto shiftOutside=[&](const Hit &hit,V movement){
                if(!hit.touching||hit.kind!=Kind::World||!unit(hit.normal)||!staticArmSurface(hit.surface))return V{};
                const float into=std::max(0.f,-dot(movement,hit.normal));
                const float depth=.00085f+into*(1.f-std::clamp(hit.fraction,0.f,1.f));
                return depth<=budget*.5f?mul(hit.normal,depth):V{};
            };
            const auto fit=[&](V move,V spin,V &adjust){
                adjust={};float *candidate=base.data();
                if(length(move)>0||length(spin)>0){
                    const float angle=length(spin);
                    fbik::Rot turn{{1,0,0,0,1,0,0,0,1}};
                    if(angle>.000001f){const V axis=mul(spin,1.f/angle);turn=fbik::axisAngle(&axis.x,angle);}
                    float carrier[16];std::memcpy(carrier,nodeMatrix,64);
                    for(unsigned row=0;row<4;++row){
                        V v{nodeMatrix[4*row],nodeMatrix[4*row+1],nodeMatrix[4*row+2]};
                        if(row==3)v=mul(add(add(wrist,move),contact_runtime::BladeTurn::rotate(turn,sub(mul(v,1.f/scale),wrist))),scale);
                        else v=contact_runtime::BladeTurn::rotate(turn,v);
                        for(unsigned col=0;col<3;++col)carrier[4*row+col]=v[col];
                    }
                    if(!workspace.retainWorldGrasp(trial,base.data(),base,count,parents,armsD,held,side,false,
                                                   nodeMatrix,carrier,scale,g_armBodyA))return false;
                    candidate=trial.data();
                }
                auto next=anchored;
                if(candidate!=base.data()&&!measureDrawn(next,pose,candidate,count,nodeMatrix,scale,fixedGrips))return false;
                const auto &hand=next.hand[side];
                if(travel(old,hand)>budget+.0001f)return false;
                auto posedRig=rig;posedRig.pose=candidate;
                contact_runtime::Output validity{};validity.valid[0]=validity.valid[1]=true;
                contact_scene::Scene posed;
                if(!contact_avatar::clearFinal(posedRig,next,validity)||
                   !contact_avatar::withPosedArms(posedRig,drawn.shown,next,sweepFromDisplayed(),posed))return false;
                V blockedNormal{};contact_runtime::GripPathContact cut{};
                if(!contact_palm_egress::clearSingleGrasp(drawn.shown,next,posed,tested,face,precision,
                                                           output.valid[1-side],blockedNormal,&cut)){
                    if(cut.side==side&&cut.part==Part::Hand)adjust=shiftOutside(cut.hit,sub(hand.palm,old.palm));
                    else if(cut.side==side&&cut.part==Part::Weapon){
                        contact_blade_anchor::Station at{};
                        if(contact_blade_anchor::nearest(old,hand,cut.hit,at))
                            adjust=shiftOutside(cut.hit,sub(contact_blade_drive::material(hand,at),contact_blade_drive::material(old,at)));
                    }
                    return false;
                }
                Hit obstruction{};V motion{};
                if(!contact_avatar::sweepArmOutside(drawn.shown,next,side,sweepFromDisplayed(),tested,12,obstruction,motion)){
                    if(!obstruction.touching)return false;
                    if(!contact_avatar::sweepArmOutside(drawn.shown,next,side,sweepFromDisplayed(),tested,48,obstruction,motion)){
                        adjust=shiftOutside(obstruction,motion);return false;
                    }
                }
                if(!final.worldValid())return false;
                if(!follow&&!applied.accepted){
                    visualPose.assign(candidate,candidate+size_t(count)*16);
                    std::memcpy(visualNode,nodeMatrix,64);displayed=next;follow=true;independentGrasp=true;
                }else{
                    std::memcpy(current,candidate,size_t(count)*64);target=next;
                    if(!follow){fitted=true;applied.moved[side]=true;}
                }
                return true;
            };
            const auto slide=[&](V move,V spin){
                for(unsigned pass=0;pass<3;++pass){
                    V adjustment{};
                    if(fit(move,spin,adjustment))return true;
                    if(length(adjustment)<.0001f)break;
                    move=add(move,adjustment);
                }
                return false;
            };
            if(slide({},{}))return true;
            V edge{};
            if(!contact_geometry::normal(contact_geometry::cross(face.normal,{0,0,1}),edge))return false;
            const V vertical=contact_geometry::cross(face.normal,edge);
            for(float along:{-1.f,1.f})for(float up:{0.f,-1.f,1.f}){
                const V tangent=add(face.normal,add(mul(edge,along),mul(vertical,up)));
                const V move=mul(tangent,.2f*budget/length(tangent));
                for(float sign:{1.f,-1.f})
                    if(slide(move,mul(edge,sign*std::min(.09f,budget)*.75f)))return true;
            }
            return false;
        };
        // When the ordinary arm cannot reach its planted grip, try to slide
        // along the obstructing face while turning the wrist away from it.
        const auto slipPlantedGrip=[&](){
            if(follow||applied.accepted||frame.support||drawn.shown.support||!sameVisibleItem||!worldReady||
               !drawn.face.touching||!staticArmSurface(drawn.face.surface)||!stop.touching||
               drawn.shown.time>=frame.time||frame.time-drawn.shown.time>100000000ull||lowInterval.replay)return false;
            const unsigned h=frame.holder;
            const auto& old=drawn.shown.hand[h];const auto& raw=frame.hand[h];
            if(!old.weapons||old.item!=raw.item||old.weapons!=raw.weapons)return false;
            const auto& palette=drawn.following?visualPose:appliedPose;const float* oldNode=drawn.following?visualNode:appliedNode;
            if(palette.size()!=size_t(count)*16)return false;
            const float motion=travel(drawn.tracked.hand[h],raw);
            const float budget=motion+3.5f*recoverySeconds(time,drawn.shown.time);
            const V shoulder=add(raw.wrist,raw.reach.center);
            const float reach=.998f*(length(sub(shoulder,raw.elbow))+length(sub(raw.elbow,raw.wrist)));
            V edge,up;
            if(!contact_geometry::normal(contact_geometry::cross({0,0,1},drawn.face.normal),edge)||
               !contact_geometry::normal(contact_geometry::cross(drawn.face.normal,edge),up))return false;
            if(up.z<0)up=mul(up,-1.f);
            const V prevShoulder=add(drawn.tracked.hand[h].wrist,drawn.tracked.hand[h].reach.center);
            const float preferred=dot(sub(shoulder,prevShoulder),edge)<0?-1.f:1.f;
            for(float side:{preferred,-preferred})for(float lift:{1.f,-1.f}){
                const V tangent=mul(edge,side);
                V desired=add(old.wrist,mul(add(tangent,mul(up,lift)),.95f*.70710678f*budget));
                V d=sub(desired,shoulder);const float l=length(d);
                if(l>reach)desired=add(shoulder,mul(d,reach/l));
                if(length(sub(desired,old.wrist))>budget)continue;
                for(float sign:{-1.f,1.f}){
                    const auto turn=fbik::axisAngle(&tangent.x,sign*.9f*budget);
                    float carrier[16];std::memcpy(carrier,oldNode,64);
                    for(unsigned r=0;r<4;++r){
                        V v{oldNode[4*r],oldNode[4*r+1],oldNode[4*r+2]};
                        if(r==3)v=mul(add(desired,contact_runtime::BladeTurn::rotate(turn,sub(mul(v,1.f/scale),old.wrist))),scale);
                        else v=contact_runtime::BladeTurn::rotate(turn,v);
                        for(unsigned j=0;j<3;++j)carrier[4*r+j]=v[j];
                    }
                    static std::vector<float> candidate;
                    if(!workspace.retainWorldGrasp(candidate,pose,palette,count,parents,armsD,held,h,false,nodeMatrix,carrier,scale,g_armBodyA))continue;
                    auto next=frame;
                    if(!measureDrawn(next,pose,candidate.data(),count,nodeMatrix,scale,fixedGrips)||travel(old,next.hand[h])>budget+.0001f)continue;
                    auto posedRig=rig;posedRig.pose=candidate.data();
                    contact_runtime::Output valid{};valid.valid[0]=valid.valid[1]=true;
                    contact_scene::Scene actual;contact_runtime::GripPathContact cut{};
                    if(!contact_avatar::clearFinal(posedRig,next,valid)||
                       !contact_avatar::withPosedArms(posedRig,drawn.shown,next,sweepFromDisplayed(),actual)||
                       !contact_palm_egress::clearHeldWrist(drawn.shown,next,actual,tested,(1ull<<63)|(rig.owner<<5),cut)||
                       !contact_palm_egress::clearIndependentPalm(drawn.shown,next,actual,tested,cut))continue;
                    if(!contact_arm_egress::clear(drawn.shown,next,h,sweepFromDisplayed(),tested,contact_avatar::forearmRadiusRatio)||
                       !contact_arm_egress::clear(drawn.shown,next,1-h,sweepFromDisplayed(),tested,contact_avatar::forearmRadiusRatio))continue;
                    if(!final.worldValid())return false;
                    visualPose=candidate;std::memcpy(visualNode,nodeMatrix,64);
                    displayed=next;follow=true;independentGrasp=true;
                    if(!face.touching)face=stop;
                    return true;
                }
            }
            return false;
        };
        slipPlantedGrip();
        // A reachable single-hand pose can run out of arm span on the next
        // contact tick. Try a rigid wrist pivot about the measured obstacle
        // with enough remaining reach for the shoulder's observed motion.
        // The current rendered pose changes only after both arms, both palms
        // and all steel have independently passed the swept-world checks.
        const auto keepPlantedReach=[&](){
            if((!follow&&!applied.accepted)||frame.support||drawn.shown.support||!sameVisibleItem||!worldReady||
               !drawn.face.touching||!staticArmSurface(drawn.face.surface)||
               drawn.shown.time>=frame.time||frame.time-drawn.shown.time>100000000ull||lowInterval.replay)return false;
            const unsigned h=frame.holder;
            if(!output.contact[h].worldWeapon&&!output.contact[h].worldHand)return false;
            const auto &old=drawn.shown.hand[h],&raw=frame.hand[h],&priorRaw=drawn.tracked.hand[h];
            const auto &palette=drawn.following?visualPose:appliedPose;
            const float *priorNode=drawn.following?visualNode:appliedNode;
            if(old.item!=raw.item||!old.weapons||old.weapons!=raw.weapons||palette.size()!=size_t(count)*16)return false;
            const float budget=travel(priorRaw,raw)+3.5f*recoverySeconds(time,drawn.shown.time);
            const V shoulder=add(raw.wrist,raw.reach.center),shoulderTravel=sub(shoulder,add(priorRaw.wrist,priorRaw.reach.center));
            const float rawReach=.997f*(length(sub(shoulder,raw.elbow))+length(sub(raw.elbow,raw.wrist)));
            if(frame.gripTaken[1-h]||drawn.shown.gripTaken[1-h]||rawWhileHeld.size()!=size_t(count)*16)return false;
            const V incomingShoulder=add(shoulder,mul(shoulderTravel,std::clamp(.045f/recoverySeconds(time,drawn.shown.time),1.f,5.f)));
            const auto& incumbent=follow?displayed:physical;
            const float nextGap=rawReach-length(sub(incomingShoulder,incumbent.hand[h].wrist));
            if(nextGap>.012f||length(shoulderTravel)<.002f)return false;
            const float reach=rawReach-std::clamp(length(shoulderTravel)*1.3f,.008f,.025f);
            struct Constraint {V normal,spin;float min;};
            const float lever=.32f; // conversion from angular motion to material travel for the solver metric
            using R=contact_runtime::BladeTurn;
            const auto rotationOf=[](V spin){
                const float l=length(spin);if(l<1e-7f)return fbik::Rot{{1,0,0,0,1,0,0,0,1}};
                const V axis=mul(spin,1.f/l);return fbik::axisAngle(&axis.x,l);
            };

            const auto& wall=drawn.face;
            for(unsigned seed=0;seed<2;++seed){
                // Start with the measured shoulder displacement or the already
                // planted grip. A second pass is allowed only for an observed contact.
                const V intent=seed==0?shoulderTravel:V{};
                V displacement=intent,spin{};
                const V r=sub(wall.point,old.wrist);
                if(dot(r,r)>.0001f)spin=mul(contact_geometry::cross(r,mul(displacement,-1)),1.f/dot(r,r));
                Constraint limit{};
                for(unsigned attempt=0;attempt<2;++attempt){
                    const auto enforce=[&](V n,V angular,float amount){
                        if(amount<=.0000001f)return;
                        // Project one inequality into translation and angular displacement.
                        const float denominator=dot(n,n)+dot(angular,angular)/(lever*lever);
                        if(denominator<1e-7f)return;
                        const float scale=amount/denominator;
                        displacement=add(displacement,mul(n,scale));spin=add(spin,mul(angular,scale/(lever*lever)));
                    };
                    for(unsigned sweep=0;sweep<18;++sweep){
                        if(attempt)enforce(limit.normal,limit.spin,limit.min-dot(limit.normal,displacement)-dot(limit.spin,spin));
                        V delta=sub(add(old.wrist,displacement),shoulder);const float d=length(delta);
                        if(d>reach)enforce(mul(delta,-1.f/d),{},d-reach);
                        const auto rotation=rotationOf(spin);
                        for(unsigned k=0;k<old.weapons;++k){
                            const auto& section=old.weapon[k];
                            for(V p:{section.a,section.b})for(float side:{-1.f,1.f}){
                                const V radius=sub(add(p,mul(section.halfWidth,side)),old.wrist);
                                const V turned=R::rotate(rotation,radius);
                                const V movement=add(displacement,sub(turned,radius));const float len=length(movement);
                                if(len>budget){const V n=mul(movement,-1.f/len);enforce(n,contact_geometry::cross(turned,n),len-budget);}
                            }
                        }
                    }
                    const auto rotation=rotationOf(spin);const V desired=add(old.wrist,displacement);
                    if(length(sub(desired,shoulder))>reach+.0003f)break;
                    float carrier[16];std::memcpy(carrier,priorNode,64);
                    for(unsigned i=0;i<4;++i){
                        V p{priorNode[4*i],priorNode[4*i+1],priorNode[4*i+2]};
                        const V q=i==3?mul(add(desired,R::rotate(rotation,sub(mul(p,1.f/scale),old.wrist))),scale):R::rotate(rotation,p);
                        for(unsigned j=0;j<3;++j)carrier[4*i+j]=q[j];
                    }
                    static std::vector<float> candidate;
                    if(!workspace.retainWorldGrasp(candidate,rawWhileHeld.data(),palette,count,parents,armsD,held,h,false,nodeMatrix,carrier,scale,g_armBodyA))break;
                    auto next=frame;
                    if(!measureDrawn(next,pose,candidate.data(),count,nodeMatrix,scale,fixedGrips))break;
                    if(travel(old,next.hand[h])>budget+.0001f)break;
                    auto nextRig=rig;nextRig.pose=candidate.data();
                    contact_runtime::Output valid{};valid.valid[0]=valid.valid[1]=true;
                    contact_scene::Scene actual;contact_runtime::GripPathContact cut{};
                    if(!contact_avatar::clearFinal(nextRig,next,valid)||
                       !contact_avatar::withPosedArms(nextRig,drawn.shown,next,sweepFromDisplayed(),actual))break;
                    if(!contact_palm_egress::clearHeldWrist(drawn.shown,next,actual,tested,(1ull<<63)|(rig.owner<<5),cut)||
                       !contact_palm_egress::clearIndependentPalm(drawn.shown,next,actual,tested,cut)){
                        V blocked{};
                        if(!contact_palm_egress::clearSingleGrasp(drawn.shown,next,actual,tested,wall,.0001f,true,blocked,&cut)){
                            if(!cut.hit.touching||cut.side!=h||!unit(cut.hit.normal)||cut.hit.kind!=Kind::World||attempt)break;
                            const V n=cut.hit.normal;
                            const V arm=sub(cut.hit.point,desired);
                            const V angular=contact_geometry::cross(arm,n);
                            const float close=std::max(.0009f,-dot(cut.materialStep,n)*(1.f-cut.hit.fraction)+.0009f);
                            limit={n,angular,dot(displacement,n)+dot(spin,angular)+close};
                            continue;
                        }
                    }
                    if(!contact_arm_egress::clear(drawn.shown,next,h,sweepFromDisplayed(),tested,contact_avatar::forearmRadiusRatio)||
                       !contact_arm_egress::clear(drawn.shown,next,1-h,sweepFromDisplayed(),tested,contact_avatar::forearmRadiusRatio)||
                       !final.worldValid())break;
                    if(rawReach-length(sub(incomingShoulder,next.hand[h].wrist))<=nextGap+.004f)break;
                    visualPose=candidate;std::memcpy(visualNode,nodeMatrix,64);displayed=next;follow=true;independentGrasp=true;
                    if(!face.touching)face=drawn.face;
                    return true;
                }
            }
            return false;
        };
        keepPlantedReach();

        carryPlantedArm();
    const bool driven=driveMoved||(drawn.driven&&known&&!releasing&&!seating&&drawn.shown.support==frame.support&&
                follow&&travel(displayed.hand[frame.holder],physical.hand[frame.holder])>.004f);
        if(lowInterval.replay||lowInterval.final){
            lowInterval.cover(tested);
            if(!lowInterval.current()){
                lowInterval.invalidated=true;
                lowInterval.count[0]=lowInterval.count[1]=0;
                return false;
            }
        }
        // A followed visual pose may own the contact even though the IK proposal
        // was refused. It need not produce a spark event or retain a feedback point.
        const bool probeImpact=output.contact[frame.holder].worldWeapon||
            (face.touching&&face.kind==Kind::World)||(stop.touching&&stop.kind==Kind::World);
        const bool probePose=(probeImpact||(lowInterval.final&&lowInterval.sceneryProbe.count))&&
            rigKind.load()==655&&weaponOn&&frame.playerBlade&&sameReleasedItem&&
            contactItems.has(1,contact_items::Sword)&&!contactItems.has(1,contact_items::TrainingSword)&&
            worldReady&&(applied.accepted||follow)&&!lowInterval.recovering&&final.worldValid();
        if(lowInterval.final)lowInterval.finalProbePose=probePose;
        if(probePose&&probeImpact){
            ++probeBonks;
            scenery_probe::Batch local;
            auto &batch=(lowInterval.replay||lowInterval.final)?lowInterval.sceneryProbe:local;
            const auto previousCount=batch.count;
            scenery_probe::paths(batch,drawn.tracked,drawn.shown,frame,drawn.following?visualNode:appliedNode,nodeMatrix,
                                 scale,rigEpoch.load(),sceneryContinuity.load(),now);
            if(batch.count==previousCount)++probeNoMotion;
            if(local.count)offerSceneryProbe(local);
        }
        if(!applied.accepted){
            publishPalm(follow?displayed:frame,follow);
            ++contact_control::refused;resolver.reset();heldWorld.reset();if(!lowInterval.replay)worldSparksStop();
        }
        else {
            // The physical solver may select a second, distant two-hand deflection on
            // the same face. Carry the certified on-screen sword and its two actual
            // wrists into the next solve instead of priming it with the hidden pose.
            const unsigned holder=frame.holder;
            const bool onHeldFace=follow&&worldReady&&frame.support&&hasBladeFace(frame)&&
                face.touching&&face.kind==Kind::World;
            const float wristDifference=onHeldFace?
                length(sub(physical.hand[holder].wrist,displayed.hand[holder].wrist)):0.f;
            const bool confirmedSeat=projectedJoin&&joining&&frame.gripTaken[1-frame.holder]&&known&&onHeldFace&&drawn.face.touching&&
                drawn.face.surface==face.surface&&dot(drawn.face.normal,face.normal)>.96f&&
                std::fabs(contact_blade_anchor::faceGap(drawn.shown.hand[holder],face))<.018f&&
                std::fabs(contact_blade_anchor::faceGap(displayed.hand[holder],face))<.018f;
            const bool continuedSteel=onHeldFace&&
                (seatedContinuously||confirmedSeat||(!impactMoved&&!drawn.impactDrive&&drawn.shown.support&&
                (drawn.useVisibleSteel||(known&&contact_blade_anchor::faceGap(displayed.hand[holder],face)<.012f&&
                wristDifference>.5f*frame.hand[holder].reach.radius))));
            // The displayed sword can still move around scenery after the real
            // controller stops. Only relative physical motion can produce a new
            // sword impact or scrape. A moving surface or palm keeps its feedback.
            if(sameGrip && !frame.support && !drawn.shown.support && heldSword && applied.accepted &&
               time>drawn.tracked.time && time-drawn.tracked.time<=100000000ull){
                const auto &oldSteel=drawn.tracked.hand[holder];
                const float seconds=float(time-drawn.tracked.time)*1e-9f;
                if(oldSteel.weapons && travel(oldSteel,frame.hand[holder])<=.02f*seconds &&
                   travel(oldSteel,drawn.shown.hand[holder])>.005f){
                    auto &response=output.contact[holder];
                    for(unsigned i=0;i<response.count;++i){
                        auto &point=response.contacts[i];
                        if(!point.motionKnown || length(point.surfaceVelocity)>.01f)continue;
                        // A stationary second sample can confirm the real incoming
                        // velocity measured at first touch. It cannot start a hit.
                        if(!point.handImpact && length(point.velocity)>.02f)point.impactMasked=point.soundMasked=true;
                        if(!point.handDrag)point.dragMasked=true;
                    }
                }
            }
            const bool adjusted=applied.moved[0]||applied.moved[1]||retained||glanced||fitted||recoveredTracking;
            const bool measured=!adjusted||measureDrawn(physical,pose,pose,count,nodeMatrix,scale,fixedGrips);
            if(!follow&&measured)displayed=physical;
            publishPalm((follow||measured)?displayed:frame,follow||(adjusted&&measured));
            const bool sceneryPose=sameGrip&&measured&&worldReady&&output.valid[frame.holder]&&
               weaponOn&&contactItems.has(1,contact_items::Sword)&&!contactItems.has(1,contact_items::TrainingSword)&&
               drawn.world.scene&&captured.scene;
            if(lowInterval.final)lowInterval.finalSceneryPose=sceneryPose&&final.worldValid();
            if(sceneryPose&&output.contact[frame.holder].bladeWorldCount&&final.worldValid()&&!lowInterval.recovering){
                sceneryContacts(frame,drawn.tracked,*captured.scene,*drawn.world.scene,output.contact[frame.holder],
                                drawn.following?visualNode:appliedNode,nodeMatrix,scale,now,
                                (lowInterval.replay||lowInterval.final)?&lowInterval.scenery:nullptr);
            }
            if(!lowInterval.replay)worldSparksSample(epoch,frame.hand[frame.holder].item,time,now,worldEpoch,scale,
                measured&&worldReady&&output.valid[frame.holder]&&final.worldValid(),
                weaponOn&&contactItems.has(1,contact_items::Sword)&&!contactItems.has(1,contact_items::TrainingSword),
                output.contact[frame.holder]);
            // A valid free palm cannot certify the sword. Preserve its last recent,
            // same-surface origin while this frame has only a solved open hand.
            const bool holdOnlySeed=measured&&sameGrip&&!frame.support&&!drawn.shown.support&&hasBladeFace(frame)&&
                !output.valid[holder]&&output.valid[1-holder]&&worldReady&&haveBody&&drawn.scene&&drawn.accepted.valid[holder]&&
                time>drawn.shown.time&&time-drawn.shown.time<100000000ull&&drawn.face.touching&&
                stop.touching&&stop.kind==Kind::World&&drawn.face.surface==stop.surface&&dot(drawn.face.normal,stop.normal)>.96f&&
                contact_blade_anchor::faceGap(frame.hand[holder],stop)<-.001f&&
                contact_blade_anchor::faceGap(drawn.shown.hand[holder],stop)>=-.001f&&final.worldValid();
            if(holdOnlySeed){
                resolver.publish(drawn.tracked,drawn.shown,drawn.accepted,true,scene->playerOnly&&scene->retainedMasks.empty(),captured.scene->time);
                holdingContact=true;
            }
            if(measured && adjusted && !holdOnlySeed)
                resolver.publish(frame,continuedSteel?displayed:physical,output,worldReady,scene->playerOnly&&scene->retainedMasks.empty(),worldReady?captured.scene->time:0);
            if(measured&&!holdOnlySeed&&(output.valid[0]||output.valid[1])){
                drawn.binding.publish(frame,displayed,face);drawn.driven=driven;drawn.impactDrive=impactMoved;drawn.gripReturning=returning;
                drawn.approachSurface=approachedSurface;
                drawn.tracked=frame;drawn.shown=displayed;drawn.accepted=output;drawn.world=captured;
                drawn.accepted.gripPath=follow?4u:posePath;
                drawn.accepted.blockedBody=final.obstruction.body;
                // A collision can keep the sword deflected for several poses
                // after it loses the surface. Preserve that origin until the
                // actual weapon returns to its controller, including a later
                // physics rejection on the first otherwise clear target.
                bool displaced=false;
                if(hadWorld&&sameGrip&&worldReady){
                    const auto &held=displayed.hand[frame.holder],&raw=frame.hand[frame.holder];
                    if(held.valid&&held.item==raw.item&&held.weapons==raw.weapons){
                        for(unsigned k=0;k<held.weapons&&!displaced;++k){
                            const auto &x=held.weapon[k],&y=raw.weapon[k];
                            displaced=length(sub(x.a,y.a))>.002f||length(sub(x.b,y.b))>.002f||
                                      length(sub(x.halfWidth,y.halfWidth))>.002f;
                        }
                    }
                }
                drawn.guidedHilt=!frame.support&&sameGrip&&(guidedHilt||(drawn.guidedHilt&&(follow||displaced||holdingContact)));
                drawn.face=face.touching?face:((follow||displaced)?drawn.face:contact_constraints::Hit{});
                if(face.touching||(!displaced&&!follow))drawn.worldSupportRemoved=false;
                if(!displaced&&!follow&&!holdingContact)drawn.collarContact=false;
                drawn.palmAgainstGrip=handAnchored && applied.moved[1-holder];
            drawn.following=follow;
                drawn.useVisibleSteel=continuedSteel;
                if(joining&&onHeldFace&&contact_blade_anchor::faceGap(physical.hand[holder],face)<.012f&&
                   contact_blade_anchor::faceGap(displayed.hand[holder],face)<.012f){
                    // A newly closed second hand can choose a slightly different roll
                    // on the same hilt. Keep that seated rotation on a copied palette.
                    const float movedSteel=travel(physical.hand[holder],displayed.hand[holder]);
                    drawn.useVisibleSteel=movedSteel<std::min(frame.hand[0].radius,frame.hand[1].radius)&&
                        movedSteel>2.f*wristDifference;
                }
                drawn.angularSurface=followTurn?stop.surface:0;
                drawn.area=request;drawn.scene=scene;drawn.worldCount=worldCount;drawn.fixed=fixedGrips;
                drawn.source=pose;drawn.sourceFrame=frameCtr();drawn.continued=continuedWorld;
            }
            heldWorld.remember(worldReady?&captured:nullptr,frame,output);
            if(output.contact[0].worldWeapon||output.contact[1].worldWeapon)++contact_control::worldWeapon;
            if(output.contact[0].worldHand||output.contact[1].worldHand)++contact_control::worldHand;
            if(weaponOn&&output.valid[frame.holder]){
                shownGrip=continuedSteel?displayed:physical;
                for(unsigned h=0;h<2;++h)if(displayed.hand[h].elbowTracked){
                    const float *elbow=fbik::P(continuedSteel?visualPose.data():pose,armsD[h].el);
                    shownGrip.hand[h].elbow=contact_scene::worldPoint({elbow[0],elbow[1],elbow[2]},nodeMatrix,{},scale);
                }
            }else if(!holdOnlySeed)shownGrip={};
            if(continuedSteel)appliedPose=visualPose;
            else if(!holdOnlySeed)appliedPose.assign(pose,pose+size_t(count)*16);
            if(!holdOnlySeed){
                appliedBuffer=pose;appliedFrame=frameCtr();std::memcpy(appliedNode,nodeMatrix,64);
                appliedHands=handOn;appliedWeapons=weaponOn;appliedSupport=frame.support;
            }
            if(follow){std::memcpy(pose,visualPose.data(),size_t(count)*64);applied.moved[frame.holder]=true;}
        }
        if(!applied.accepted&&follow){
            // Preserve the physical resolver's rejection, while publishing the
            // independently certified displayed pose for this render tick.
            std::memcpy(pose,visualPose.data(),size_t(count)*64);
            drawn.binding.publish(frame,displayed,face);drawn.driven=driven;drawn.impactDrive=impactMoved;drawn.gripReturning=returning;drawn.approachSurface=approachedSurface;
            drawn.tracked=frame;drawn.shown=displayed;drawn.accepted={};
            drawn.accepted.gripPath=5u;drawn.accepted.blockedBody=final.obstruction.body;
            drawn.accepted.valid[frame.holder]=true;drawn.accepted.valid[1-frame.holder]=frame.support;
            drawn.palmAgainstGrip=false;drawn.following=true;drawn.face=face.touching?face:drawn.face;
            drawn.world=captured;drawn.scene=scene;drawn.area=request;
            drawn.worldCount=worldCount;drawn.fixed=fixedGrips;drawn.source=pose;drawn.sourceFrame=frameCtr();drawn.continued=continuedWorld;
            // A fully swept rigid grip also has a valid collision origin when the
            // tracked IK proposal failed. Reuse this displayed grip on the next
            // physics step while the same two hands press the same scenery face.
            if(worldReady&&(frame.support||independentGrasp)&&sameGrip&&hasBladeFace(frame)&&face.touching&&face.kind==Kind::World){
                resolver.publish(frame,displayed,drawn.accepted,true,scene->playerOnly&&scene->retainedMasks.empty(),captured.scene->time);
                shownGrip=displayed;appliedPose=visualPose;std::memcpy(appliedNode,nodeMatrix,64);
                holdingContact=true;
            }
            appliedBuffer=pose;appliedFrame=frameCtr();
            appliedHands=handOn;appliedWeapons=weaponOn;appliedSupport=frame.support;
            applied.moved[frame.holder]=true;
        }
        if(!output.valid[0]&&!output.valid[1])++contact_control::invalidHands;
        if(weaponOn&&!output.valid[frame.holder])++contact_control::invalidBlade;
        // A valid clear body pose still primes each hand's impact history while
        // the world worker catches up. The first real collision can then be felt.
        for(int h=0;h<2;++h){
            const bool valid=applied.accepted&&output.valid[h];
            auto publish=[&](const contact_feedback::Contact *contacts,unsigned count){
                if(lowInterval.replay||lowInterval.final)lowInterval.collect(h,contacts,count);
                if(!lowInterval.replay){
                    const unsigned combined=lowInterval.final?lowInterval.count[h]:count;
                    const auto *events=lowInterval.final?lowInterval.events[h]:contacts;
                    if(lowInterval.recovering)lowInterval.reported|=1u<<h;
                    vrin::contactFeedbackFrame(h,now,epoch,true,valid,events,combined,time,contact_sound::publish);
                }
            };
            if(frame.support && valid){
                contact_feedback::Contact owned[contact_feedback::BatchGate::capacity];
                const unsigned count=contact_feedback::gripMotorContacts(output.contact[h].contacts,
                    output.contact[h].count,unsigned(h)!=frame.holder,owned);
                publish(owned,count);
            } else publish(valid?output.contact[h].contacts:nullptr,valid?output.contact[h].count:0);
        }
        if(applied.moved[0]||applied.moved[1]){++contact_control::moved;return true;}
        break;
    }
    return false;
}
struct SlowSource {
    std::vector<float> raw,next,intermediate;
    float matrix[16]{};
    avatar_rig::Owner owner{};
    u64 time=0,item=0,contactEpoch=0;
    u32 epoch=0;
    bool held=false,constrained=false;
};
static SlowSource slowSource;
static void blendRecorded(const float *a,const float *b,float w,float *out) {
    if(!std::memcmp(a,b,64)){std::memcpy(out,b,64);return;}
    std::memcpy(out,b,64);
    const auto turn=fbik::scaled(fbik::frameTo(a,a+4,b,b+4),w);
    for(int row=0;row<3;++row){
        const float al=fbik::len3f(a+4*row),bl=fbik::len3f(b+4*row);
        if(al>.0001f&&bl>.0001f){
            fbik::rotv(turn,a+4*row,out+4*row);
            const float ratio=1.f+w*(bl/al-1.f);
            for(int k=0;k<3;k++)out[row*4+k]*=ratio;
        }
        out[12+row]=a[12+row]+w*(b[12+row]-a[12+row]);
    }
}
static bool applyAt(u8 *nd,float *pose,int count,u32 worldEpoch,bool transition,u64 time,bool recoil=false) {
    contact_scene::OriginMemo originMemo;
    const u64 replayStart=contact_control::nowNs();
    auto& s=slowSource;
    if(!time||!lastTime||time<=lastTime||time-lastTime<22000000ull||time-lastTime>50000000ull) {
        if(time!=s.time)s.held=s.constrained=false;
        return applyPose(nd,pose,count,worldEpoch,transition,time,recoil);
    }
    const bool real=nd&&pose&&count==655&&!transition&&!recoil&&!g_playFlat&&
        contact_control::enabled.load(std::memory_order_relaxed)&&contact_control::weapons.load(std::memory_order_relaxed)&&
        armsReady.load()&&parState.load()>0&&legsReady.load()&&contactItems.has(1,contact_items::Sword)&&!contactItems.has(1,contact_items::TrainingSword)&&
        !activityBody()&&!vrin::bowHeld.load()&&!vrin::thrHeld[0].load()&&!vrin::thrHeld[1].load();
    SwordPub sword{};
    const bool eligible=real&&PosePublication::snapshot(sword)>=0&&sword.owner.matches(rigOwner(nd,count))&&
        sword.state==sword::S_DRAWN&&!sword.twoHand&&sword.twoW<=.001f&&!sword.contactGrip[0]&&
        contactItems.matches(sword.owner,frameCtr(),pose);
    if(!eligible) {
        if(time!=s.time)s.held=s.constrained=false;
        return applyPose(nd,pose,count,worldEpoch,transition,time,recoil);
    }
    const auto *matrix=(const float*)(nd+0x150);
    bool risk=false;
    contact_scene::SweptBounds intervalBounds;
    bool noControllerMotion=false;
    const size_t floats=size_t(count)*16;
    if(s.held&&s.time==lastTime&&s.owner.matches(sword.owner)&&s.epoch==worldEpoch&&s.contactEpoch==epoch&&units==g_cfg.unitsPerM&&
       s.raw.size()==floats&&drawn.tracked.hand[1].item==s.item&&s.item&&
       drawn.shown.epoch==epoch&&drawn.shown.time<time&&drawn.world.scene&&drawn.scene&&
       !drawn.shown.support&&drawn.shown.hand[1].valid&&
       drawn.world.scene->time<=s.time&&drawn.world.scene->complete&&!drawn.world.scene->playerOnly) {
        auto measured=drawn.tracked;measured.time=time;
        readHands(measured,pose,count,matrix,units,measured.hands);
        measured.hand[0].item=drawn.tracked.hand[0].item;measured.hand[1].item=s.item;
        contact_scene::SweptBounds tested;
        contact_constraints::Hit hit;
        auto basis=drawn.area;basis.time=time;
        const bool coherent=contactItems.geometry(pose,matrix,units,measured);
        if(coherent){
            const auto &last=drawn.tracked.hand[1],&now=measured.hand[1];
            float travel=contact_constraints::length(contact_constraints::sub(last.wrist,now.wrist));
            if(last.weapons!=now.weapons)travel=1;
            else for(unsigned k=0;k<now.weapons;++k) {
                const auto &a=last.weapon[k],&b=now.weapon[k];
                travel=std::max({travel,contact_constraints::length(contact_constraints::sub(a.a,b.a)),
                                 contact_constraints::length(contact_constraints::sub(a.b,b.b))});
            }
            noControllerMotion=travel<.001f&&contact_constraints::length(contact_constraints::sub(
               contact_constraints::add(last.wrist,last.reach.center),contact_constraints::add(now.wrist,now.reach.center)))<.001f;

            const bool found=contact_runtime::firstWorldStop(drawn.shown,measured,*drawn.world.scene,&tested,hit)&&
                hit.touching&&hit.kind==contact_constraints::Kind::World;
            // A blade caught at a finite feature normally slides in one solve.
            // Split only when that same stroke also drives the holding arm
            // into scenery, or while recovering the contact that needed it.
            bool armAtWall=false;
            if(found&&!s.constrained) {
                const auto &surfaces=drawn.world.scene->surfaces;
                const auto target=std::find_if(surfaces.begin(),surfaces.end(),[&](const auto& p){return p&&p->id==hit.surface;});
                const auto &hand=drawn.shown.hand[1];
                const float span=contact_constraints::length(contact_constraints::sub(hand.wrist,hit.point))+hand.radius;
                const bool finiteEdge=target!=surfaces.end()&&(*target)->bendsNear(contact_constraints::sub(hit.point,drawn.world.scene->origin),hit.normal,span);
                const auto &before=drawn.shown.hand[1],&after=measured.hand[1];
                if(finiteEdge&&before.elbowTracked&&after.elbowTracked) {
                    const float len=std::max(contact_constraints::length(contact_constraints::sub(before.wrist,before.elbow)),
                                             contact_constraints::length(contact_constraints::sub(after.wrist,after.elbow)));
                    contact_constraints::Sweep probes[7];
                    contact_constraints::Hit cuts[7];
                    for(unsigned k=0;k<7;++k) {
                        const float t=float(k)/6.f;
                        const auto &c=before,&d=after;
                        probes[k]={contact_constraints::add(c.elbow,contact_constraints::mul(contact_constraints::sub(c.wrist,c.elbow),t)),
                                   contact_constraints::add(d.elbow,contact_constraints::mul(contact_constraints::sub(d.wrist,d.elbow),t)),
                                   len*std::hypot(contact_avatar::forearmRadiusRatio,1.f/12.f),contact_constraints::Part::Hand,drawn.shown.time,time};
                    }
                    contact_scene::QueryContext context{drawn.world.scene.get(),epoch,time,true,false};
                    context.externalOnly=true;context.handMask=2;context.tested=&tested;
                    if(contact_scene::query(&context,probes,7,cuts))for(const auto& cut:cuts)
                        if(cut.touching&&cut.kind==contact_constraints::Kind::World){armAtWall=true;break;}
                }
            }
            risk=(found&&armAtWall)||(s.constrained&&(found||drawn.finiteManifold||drawn.following||holdingContact));
            if(risk){
                bool stationary=true;
                for(size_t i=0;i<drawn.world.scene->surfaces.size();++i) {
                    const auto &shape=drawn.world.scene->surfaces[i];
                    if(!shape||shape->moving||i>=drawn.world.scene->motion.size()) {stationary=false;break;}
                    const auto &motion=drawn.world.scene->motion[i];
                    if(!motion.known&&!motion.stationaryFaces){stationary=false;break;}
                    const auto squared=[](contact_constraints::V v){return contact_constraints::dot(v,v);};
                    if(squared(motion.atOrigin)>1e-12f||squared(motion.gradient[0])+squared(motion.gradient[1])+squared(motion.gradient[2])>1e-12f){stationary=false;break;}
                }
                risk=stationary;
            }

            // An intermediate animation palette can move the torso through a pinned
            // blade before the next real game pose exists. Use the actual pose and
            // its full elapsed swept interval when the sword already intersects Jin.
            if(risk && drawn.finiteManifold && drawn.face.touching){
                const auto current=rigOwner(nd,count);
                contact_avatar::Rig realArm{(uintptr_t)nd,epoch,time,pose,matrix,parents,count,armsD,legsD,g_cfg.unitsPerM,
                    origin,contact_constraints::Kind::Player,headOwner.matches(current)?&headVolume:nullptr,true,3};
                contact_runtime::Output actual{};actual.valid[0]=actual.valid[1]=true;
                contact_avatar::BlockedSkin skin;int side=-1;
                if(!contact_avatar::clearFinal(realArm,measured,actual,&side,&skin)&&skin.hand==1&&
                   skin.part==contact_constraints::Part::Weapon && (skin.body==0||skin.body==1||skin.body==5))risk=false;
            }
            if(risk){
                if(contact_control::service.validAtCommit(drawn.world,basis,tested))intervalBounds=tested;
                else risk=false;
            }
        }
    }
    s.constrained=risk;
    if(noControllerMotion||contact_control::nowNs()-replayStart>=1500000ull)risk=false;
    s.next.assign(pose,pose+floats);
    const auto discardTrials=[&](){
        // Trial palettes are private. Restore the last original current frame
        // before reacquiring a replacement, including a late commit race.
        std::memcpy(pose,s.next.data(),floats*sizeof(float));
        lowInterval.final=false;lowInterval.count[0]=lowInterval.count[1]=0;
        lowInterval.scenery={};lowInterval.finalSceneryPose=false;
        lowInterval.sceneryProbe={};lowInterval.finalProbePose=false;
        lowInterval.discarding=true;clear(GetTickCount64());lowInterval.discarding=false;
        lowInterval.recovering=true;
    };
    if(risk) {
        s.intermediate.resize(floats);
        lowInterval={};lowInterval.native=pose;lowInterval.bones=s.intermediate.data();lowInterval.sampled=drawn.world;
        lowInterval.swept=intervalBounds;lowInterval.area=drawn.area;lowInterval.area.time=time;
        for(unsigned part=1;part<3;part++) {
            // A long frame may itself have been caused by the preceding
            // contact solve. Do not amplify it with two more slow replay
            // solves. Keep completed substeps and sweep all remaining time
            // in the real final pose. A slow frame must not reset contact.
            if(!lowInterval.current()){lowInterval.invalidated=true;break;}
            if(part>1&&contact_control::nowNs()-replayStart>=2000000ull)break;
            const float w=part/3.f;
            for(int j=0;j<count;++j)blendRecorded(s.raw.data()+j*16,s.next.data()+j*16,w,s.intermediate.data()+j*16);
            float m[16];blendRecorded(s.matrix,matrix,w,m);
            lowInterval.matrix=m;lowInterval.replay=true;
            applyPose(nd,s.intermediate.data(),count,worldEpoch,false,s.time+(time-s.time)*part/3,false);
            lowInterval.replay=false;lowInterval.matrix=nullptr;
            if(lowInterval.invalidated){lowInterval.count[0]=lowInterval.count[1]=0;break;}
        }
        if(!lowInterval.current())lowInterval.invalidated=true;
        if(lowInterval.invalidated)discardTrials();
        else lowInterval.final=true;
    }
    bool changed=applyPose(nd,pose,count,worldEpoch,transition,time,recoil);
    if(risk&&lowInterval.invalidated&&!lowInterval.recovering){
        discardTrials();
        changed=applyPose(nd,pose,count,worldEpoch,transition,time,recoil);
    }
    const bool restart=risk&&lowInterval.invalidated;
    if(risk){
      if(lowInterval.final&&lowInterval.finalProbePose&&lowInterval.sceneryProbe.count&&
         !lowInterval.invalidated&&!lowInterval.recovering&&lowInterval.current())offerSceneryProbe(lowInterval.sceneryProbe);
      if(lowInterval.final&&lowInterval.finalSceneryPose&&lowInterval.scenery.count&&
         !lowInterval.invalidated&&!lowInterval.recovering&&lowInterval.current())commitSceneryContacts(lowInterval.scenery);
      if(lowInterval.recovering&&lowInterval.reported!=3){
          worldSparksStop();
          for(unsigned h=0;h<2;++h)if(!(lowInterval.reported&(1u<<h)))
              vrin::contactFeedbackFrame(h,GetTickCount64(),epoch,false,false,nullptr,0);
      }
      if(appliedBuffer==s.intermediate.data())appliedBuffer=nullptr;
      if(drawn.source==s.intermediate.data())drawn.source=pose;lowInterval={};}
    s.raw.swap(s.next);std::memcpy(s.matrix,matrix,64);
    s.time=time;s.contactEpoch=epoch;s.owner=sword.owner;s.epoch=worldEpoch;s.item=drawn.tracked.hand[1].item;
    s.held=!restart&&active&&!drawn.tracked.support;
    return changed;
}

// The game can reuse the finished palette on a new simulation tick and
// move its entire skeleton. Reproject the shown palms and rigid blade through
// that motion before drawing. Stereo partners never advance the solver or
// consume a controller/haptic sample. As in Cyberpunk VR's physhands adjust
// path, both endpoints are expressed in the world in which they were drawn.
static bool applyCopiedAt(u8 *nd,float *pose,int count,u32 worldEpoch,bool transition,u64 at,bool nativeRecoilPose=false,
                          bool stereoPartner=false){
    using namespace contact_constraints;
    if(!active||!drawn.scene||!nd||!pose||transition||g_playFlat||activityBody()||
       !contact_control::enabled.load(std::memory_order_relaxed)||!armsReady.load()||parState.load()<=0||
       (gateW.load()>.001f&&!(nativeRecoilPose&&drawn.tracked.playerBlade&&armSolvedJob[1]))||worldEpoch!=renderEpoch||!owner.matches(rigOwner(nd,count))||
       units!=g_cfg.unitsPerM||at<=drawn.shown.time||at-drawn.tracked.time>100000000ull||
       vrin::bowHeld.load()||vrin::thrHeld[0].load()||vrin::thrHeld[1].load())return false;
    contact_scene::OriginMemo originMemo;
    const float *nodeMatrix=(const float*)(nd+0x150);
    const V root{nodeMatrix[12],nodeMatrix[13],nodeMatrix[14]};
    if(!finite(root)||length(sub(root,lastNode))>units*.5f)return false;
    auto wanted=drawn.shown;wanted.rawPresentation=false;
    SwordPub sword{};const bool known=PosePublication::snapshot(sword)>=0&&sword.owner.matches(owner);
    const bool sheathed=known&&sword.state==sword::S_SHEATHED;
    const bool onRail=known&&(sword.state==sword::S_DRAWING||sword.state==sword::S_SHEATHING);
    const bool blade=known&&sword.state==sword::S_DRAWN&&
        (contactItems.has(1,contact_items::Sword)||contactItems.has(1,contact_items::TrainingSword));
    if(wanted.hands!=contact_control::hands.load(std::memory_order_relaxed)||wanted.playerBlade!=blade||
       wanted.weapons!=(blade&&contact_control::weapons.load(std::memory_order_relaxed))||
       wanted.support!=(blade&&(sword.twoHand||sword.twoW>.001f)))return false;
    wanted.tick++;wanted.time=at;wanted.copiedPresentation=true;
    const unsigned fixed=readSheath(wanted,pose,count,nodeMatrix,units,wanted.hands,sword,sheathed,onRail);
    if(fixed!=drawn.fixed||wanted.sheathedHilt!=drawn.shown.sheathedHilt||
       wanted.gripTaken[0]!=(known&&sword.contactGrip[0])||wanted.gripTaken[1]!=(known&&sword.contactGrip[1])||
       !measureDrawn(wanted,drawn.source,pose,count,nodeMatrix,units,fixed)||
       contact_runtime::Resolver::samePlacement(wanted,drawn.shown))return false;
    contact_pose::Held held[2]{};uint64_t ids[2]{};
    if(blade&&(!contactItems.held(owner,drawn.sourceFrame,drawn.source,armsD,held,ids)||
       ids[0]!=wanted.hand[0].item||ids[1]!=wanted.hand[1].item))return false;
    // Refit Jin's capsules from this palette so a translated body cannot
    // leave an invisible torso or forearm standing at the preceding position.
    auto scene=std::make_shared<contact_scene::Scene>(*drawn.scene);
    scene->surfaces.resize(drawn.worldCount);
    if(!scene->motion.empty())scene->motion.resize(drawn.worldCount);
    if(scene->playerOnly)scene->time=at;
    const unsigned deferred=wanted.weapons?(wanted.support?3u:1u<<wanted.holder):0u;
    contact_avatar::Rig rig{(uintptr_t)nd,epoch,at,pose,nodeMatrix,parents,count,armsD,legsD,units,origin,Kind::Player,
        headOwner.matches(owner)?&headVolume:nullptr,true,
        (wanted.hand[0].valid?1u:0u)|(wanted.hand[1].valid?2u:0u),wanted.support?&drawn.tracked:nullptr};
    auto localBody=body;
    bool haveBody=legsReady.load()&&localBody.append(rig,*scene,deferred);
    if(!haveBody&&legsReady.load()&&rig.head){rig.head=nullptr;haveBody=localBody.append(rig,*scene,deferred);}
    scabbard_slide::Pose visualCase{};
    const unsigned caseParts=unsigned(wanted.hands&&!sword.contactGrip[1]&&!wanted.support)|
        (unsigned(wanted.weapons&&sword.state==sword::S_DRAWN&&!wanted.support)<<1);
    std::shared_ptr<const contact_scene::Scene> copiedPalmBase;
    if(caseParts&&carriedCase(sword,pose,count,nodeMatrix,units,visualCase)){
        // A copied animation palette can still be a new simulated body
        // tick. Save the casing-free scene for the next left-hand sweep.
        // Never publish the case as an obstacle to itself or advance the
        // physics hand a second time for the partner eye.
        if(!stereoPartner && (caseParts&1u) && haveBody && scene->complete && drawn.world.scene &&
           wanted.hand[1].movable() && wanted.hand[1].palmTracked && scabbard_scene_link::link.needed(at))
            copiedPalmBase=std::make_shared<contact_scene::Scene>(*scene);
        scabbard_pair::addCasing(*scene,visualCase,(sword.contactSword.tipCm+sword.contactSword.guardCm)*.01f,
                                sword.carrySerial,at,drawn.scene.get(),caseParts);
    }
    // A collapsed-head job may carry the arms already corrected by the primary pose,
    // even if the body has since translated. Verify all bones from shoulder through
    // fingertips before using their displayed history as the start of the next sweep.
    const auto sameDisplayedArms=[&](const std::vector<float> &referencePose){
        if(referencePose.size()!=size_t(count)*16)return false;
        for(unsigned side=0;side<2;++side){
            const auto &arm=armsD[side];const auto &hand=fingD[side];
            if(arm.sh<0||arm.sh>=count||!hand.ok)return false;
            const auto *reference=referencePose.data()+size_t(arm.sh)*16;
            const auto *now=pose+size_t(arm.sh)*16;
            const V shift{now[12]-reference[12],now[13]-reference[13],now[14]-reference[14]};
            const auto matches=[&](int id){
                if(id<0||id>=count)return false;
                const auto *before=referencePose.data()+size_t(id)*16;
                const auto *current=pose+size_t(id)*16;
                if(std::memcmp(before,current,12*sizeof(float))||before[15]!=current[15])return false;
                const V delta{current[12]-before[12],current[13]-before[13],current[14]-before[14]};
                return finite(delta)&&length(sub(delta,shift))<=units*.00002f;
            };
            if(!matches(arm.sh)||!matches(arm.el)||!matches(arm.hand))return false;
            for(int finger=0;finger<hand.nf;++finger)
                for(int j=0;j<hand.f[finger].n;++j)if(!matches(hand.f[finger].j[j]))return false;
        }
        return true;
    };
    const auto *fromDrawn=wanted.hands&&!wanted.playerBlade&&scene->complete&&
        (length(drawn.accepted.translation[0])>.001f||length(drawn.accepted.translation[1])>.001f)&&
        sameDisplayedArms(appliedPose)?&drawn.shown:nullptr;
    if(haveBody&&fromDrawn){
        contact_scene::Scene reconstructed;
        if(contact_avatar::withPosedArms(rig,*fromDrawn,wanted,*scene,reconstructed))*scene=std::move(reconstructed);
    }
    static contact_runtime::Resolver presentation;
    presentation.reset();
    contact_runtime::Output seed{};
    for(unsigned h=0;h<2;++h)seed.valid[h]=drawn.accepted.valid[h]&&drawn.shown.hand[h].movable();
    const bool onlyPlayer=scene->playerOnly&&scene->retainedMasks.empty();
    const auto sameTrackedShape=[](const contact_runtime::Hand &a,const contact_runtime::Hand &b){
        constexpr float tolerance=.0007f;
        const auto same=[](V x,V y){return length(sub(x,y))<=.0007f;};
        if(!a.valid||!b.valid||!a.elbowTracked||!b.elbowTracked||!a.shape.count||a.shape.count!=b.shape.count||
           !same(a.reach.center,b.reach.center)||!same(sub(a.elbow,a.wrist),sub(b.elbow,b.wrist))||
           !same(sub(a.palm,a.wrist),sub(b.palm,b.wrist)))return false;
        for(unsigned i=0;i<a.shape.count;++i)
            if(a.shape.pads[i].parent!=b.shape.pads[i].parent||std::fabs(a.shape.pads[i].radius-b.shape.pads[i].radius)>tolerance||
                !same(a.shape.pads[i].offset,b.shape.pads[i].offset))return false;
        return true;
    };
    if(!fromDrawn&&wanted.hands&&!wanted.playerBlade&&scene->complete&&
       sameTrackedShape(wanted.hand[0],drawn.tracked.hand[0])&&sameTrackedShape(wanted.hand[1],drawn.tracked.hand[1])){
        wanted.rawPresentation=true;
        auto original=drawn.tracked;original.time=drawn.shown.time;
        presentation.publish(original,drawn.shown,drawn.accepted,true,onlyPlayer,scene->time);
    }else presentation.publish(drawn.shown,drawn.shown,seed,scene->complete,onlyPlayer,scene->complete?scene->time:0);
    contact_scene::SweptBounds tested;
    // A following one-hand animation copy may already contain every corrected
    // wrist, finger and blade. Reconstruct the two actual arms before accepting it.
    // The physical controller clock remains owned by the primary callback.
    // A copied animation palette can restore the game's elbow bend even while
    // the tracked wrist, all fingers and the katana are still at the same pose.
    // The visible arm owns the next elbow sweep. Keep its pole only if the new
    // bend enters scenery and the complete corrected arm remains valid.
    const auto keepDisplayedElbow=[&]()->bool {
        if(!haveBody||!blade||wanted.support||!hasBladeFace(wanted)||!scene->complete||
           !contactItems.has(wanted.holder,contact_items::Sword)||
           contactItems.has(wanted.holder,contact_items::TrainingSword)||
           !drawn.face.touching||drawn.face.kind!=Kind::World||!drawn.accepted.valid[wanted.holder])return false;
        const unsigned h=wanted.holder;
        const auto &from=drawn.shown.hand[h],&next=wanted.hand[h];
        if(!from.elbowTracked||!next.elbowTracked||length(sub(from.elbow,next.elbow))<.0004f)return false;
        const auto sameAfterBend=[&](contact_runtime::Frame &value){
            value.hand[h].elbow=from.elbow;
            // Recomputing the sum of the two arm lengths after a fixed-wrist
            // swivel can round it by an ULP. The actual joints still must agree.
            if(std::fabs(value.hand[h].reach.radius-from.reach.radius)<=1.e-6f)
                value.hand[h].reach.radius=from.reach.radius;
            return contact_runtime::Resolver::samePlacement(value,drawn.shown);
        };
        auto comparable=wanted;
        if(!sameAfterBend(comparable))return false;
        const V shoulder=add(next.wrist,next.reach.center);
        V axis{};if(!contact_geometry::normal(sub(next.wrist,shoulder),axis))return false;
        V a=sub(next.elbow,shoulder),b=sub(from.elbow,shoulder);
        a=sub(a,mul(axis,dot(axis,a)));b=sub(b,mul(axis,dot(axis,b)));
        if(length(a)<.0005f||length(b)<.0005f)return false;
        const float angle=std::atan2(dot(axis,contact_geometry::cross(a,b)),dot(a,b));
        if(!std::isfinite(angle)||std::fabs(angle)<.0001f)return false;
        const auto &old=drawn.shown;contact_scene::SweptBounds armBounds;
        const auto armPath=[&](const contact_runtime::Hand &target,bool &blocked){
            constexpr unsigned divisions=12, count=2*(divisions+1);
            Sweep arms[count]{};Hit hits[count]{};unsigned n=0;
            const V start[]={add(from.wrist,from.reach.center),from.elbow,from.wrist};
            const V end[]={add(target.wrist,target.reach.center),target.elbow,target.wrist};
            for(unsigned part=0;part<2;++part){
                const V u=sub(start[part+1],start[part]),v=sub(end[part+1],end[part]);
                const float len=std::max(length(u),length(v));V ua{},va{};
                if(len<.05f||!contact_geometry::normal(u,ua)||!contact_geometry::normal(v,va))return false;
                const float sag=len*(1.f-std::sqrt(std::max(0.f,(1.f+dot(ua,va))*.5f)));
                const float r=std::hypot(len*(part?contact_avatar::forearmRadiusRatio:.18f),len/(2.f*divisions))+sag;
                for(unsigned k=0;k<=divisions;++k){
                    const float t=float(k)/divisions;
                    arms[n++]={add(start[part],mul(u,t)),add(end[part],mul(v,t)),r,Part::Hand,old.time,at};
                }
            }
            contact_scene::QueryContext ctx{scene.get(),wanted.epoch,at,true,false};
            ctx.externalOnly=true;ctx.handMask=1u<<h;ctx.tested=&armBounds;
            if(!contact_scene::query(&ctx,arms,count,hits))return false;
            blocked=false;
            for(const auto &hit:hits)if(hit.touching){
                if(hit.kind!=Kind::World)return false;
                blocked=true;
            }
            return true;
        };
        bool blocked=false;
        if(!armPath(next,blocked)||!blocked)return false;
        contact_pose::Workspace::ElbowBend bend;
        if(!workspace.prepareBend(pose,count,parents,armsD[h],bend))return false;
        static std::vector<float> adjusted;
        adjusted.assign(pose,pose+size_t(count)*16);
        bend.setAngle(adjusted.data(),pose,angle);
        auto measured=wanted;
        if(!measureDrawn(measured,drawn.source,adjusted.data(),count,nodeMatrix,units,fixed))return false;
        if(length(sub(measured.hand[h].elbow,from.elbow))>.0005f||!armPath(measured.hand[h],blocked)||blocked)return false;
        auto rest=measured;if(!sameAfterBend(rest))return false;
        contact_runtime::Output stable{};stable.valid[0]=wanted.hand[0].valid;stable.valid[1]=wanted.hand[1].valid;
        auto currentRig=rig;currentRig.pose=adjusted.data();
        contact_scene::Scene actual;
        if(!contact_avatar::clearFinal(currentRig,measured,stable)||
           !contact_avatar::withPosedArms(currentRig,old,measured,*scene,actual)||
           !(contact_runtime::clearGripPath(old,measured,actual,&armBounds)||
             contact_runtime::clearOnContact(old,measured,actual,drawn.face,&armBounds,false)))return false;
        auto requested=drawn.area;requested.time=at;
        if(drawn.world.scene&&!contact_control::service.validAtCommit(drawn.world,requested,armBounds))return false;
        if(drawn.continued&&!heldWorld.current(contact_control::service,requested))return false;
        memcpy(pose,adjusted.data(),sizeof(float)*16*size_t(count));
        wanted=measured;
        return true;
    };
    const bool carriedElbow=keepDisplayedElbow();
    auto result=carriedElbow?seed:presentation.step(wanted,scene,scene->complete?&tested:nullptr,true);
    bool inheritedSteel=false;
    if(result.valid[wanted.holder]&&length(result.translation[wanted.holder])>.12f&&blade&&!wanted.support&&drawn.following&&wanted.weapons&&haveBody&&scene->complete&&
       drawn.shown.time<at&&at-drawn.shown.time<=60000000ull&&drawn.accepted.valid[wanted.holder]&&
       sameDisplayedArms(visualPose)&&hasBladeFace(wanted)){
        const auto &prior=drawn.shown.hand[wanted.holder],&next=wanted.hand[wanted.holder];
        bool matches=prior.valid&&next.valid&&prior.weapons&&prior.weapons==next.weapons&&
            prior.item==next.item&&length(sub(prior.wrist,next.wrist))<=.012f;
        for(unsigned k=0;k<prior.weapons&&matches;++k){
            const auto &a=prior.weapon[k],&b=next.weapon[k];
            matches=length(sub(a.a,b.a))<=.012f&&length(sub(a.b,b.b))<=.012f&&
                length(sub(a.halfWidth,b.halfWidth))<=.002f&&a.gripHardware==b.gripHardware;
        }
        if(matches){
            contact_scene::Scene actual;
            contact_runtime::Output stay{};stay.valid[0]=wanted.hand[0].valid;stay.valid[1]=wanted.hand[1].valid;
            const bool fitted=contact_avatar::clearFinal(rig,wanted,stay);
            bool posed=fitted&&contact_avatar::withPosedArms(rig,drawn.shown,wanted,*scene,actual);
            bool path=posed&&contact_runtime::clearGripPath(drawn.shown,wanted,actual,&tested);
            if(!path&&posed&&actual.unavailable.empty()&&drawn.face.touching&&drawn.face.kind==Kind::World)
                path=contact_runtime::clearOnContact(drawn.shown,wanted,actual,drawn.face,&tested,false);
            inheritedSteel=path;
        }
    }
    if(inheritedSteel)result=seed;
    if((!result.valid[0]&&!result.valid[1])||(wanted.weapons&&!result.valid[wanted.holder]))return false;
    struct Commit {
        contact_avatar::Rig rig;
        const contact_runtime::Frame &frame;
        const contact_runtime::Output &result;
        contact_service::Request request;
        const contact_scene::SweptBounds &tested;
        bool body;
        unsigned fixed=0;
        bool checkPalms=false;
        int blocked=-1;
        bool worldValid()const{
            if(drawn.world.scene&&!contact_control::service.validAtCommit(drawn.world,request,tested))return false;
            return !drawn.continued||heldWorld.current(contact_control::service,request);
        }
    } commit{rig,wanted,result,drawn.area,tested,haveBody&&wanted.weapons};
    commit.request.time=at;commit.fixed=fixed;
    commit.checkPalms=blade&&wanted.hands&&!wanted.support&&!wanted.gripTaken[0]&&
                      contactItems.has(1,contact_items::TrainingSword)&&holdingContact;
    const auto validate=+[](void *data,const float *candidate,int count){
        auto &c=*static_cast<Commit*>(data);
        if(!c.worldValid())return false;
        auto rig=c.rig;rig.pose=candidate;rig.count=count;
        if(c.body&&!contact_avatar::clearFinal(rig,c.frame,c.result,&c.blocked))return false;
        if(!c.checkPalms)return true;
        auto next=c.frame;
        if(!measureDrawn(next,drawn.source,candidate,count,rig.node,units,c.fixed))return false;
        // A copied palette can move the open fingers through the other hand
        // even when each palm passes the body's own-limb validation.
        const auto &before=drawn.shown;
        const unsigned holder=next.holder,free=1-holder;
        const auto &was=before.hand[holder],&now=next.hand[holder],&open=next.hand[free],&oldFree=before.hand[free];
        if(!was.shape.count||!now.shape.count||!oldFree.shape.count||!open.shape.count)return true;
        contact_scene::HandObstacle opposite{};opposite.a=opposite.b=now.palm;opposite.previousA=opposite.previousB=was.palm;
        opposite.radius=now.radius;opposite.palm=&now.shape;opposite.priorPalm=&was.shape;
        opposite.id=contact_runtime::palmSurface(holder);opposite.previousTime=before.time;opposite.continuous=true;
        Sweep travel{oldFree.palm,open.palm,open.radius,Part::Hand,before.time,next.time};
        Hit hit;
        contact_scene::sweepHands(opposite,travel,&open.shape,&oldFree.shape,next.time,hit);
        return !hit.touching;
    };
    if(inheritedSteel&&!commit.worldValid())return false;
    contact_pose::Result applied;
    if(carriedElbow){applied.accepted=true;applied.moved[wanted.holder]=true;}
    else applied=workspace.apply(pose,count,parents,armsD,held,nodeMatrix,units,g_armBodyA,result,wanted.support,validate,&commit);
        if(!applied.accepted&&!blade&&wanted.hands&&haveBody&&scene->complete&&commit.worldValid()){
            for(unsigned h=0;h<2;++h)if(fitStrainedPalm(pose,count,held,rig,*scene,wanted,result,h,fixed,tested,[&]{return commit.worldValid();})){
                applied.accepted=true;applied.moved[h]=true;break;
            }
        }
    if(!applied.accepted&&commit.blocked>=0&&blade){
        retainedPose.assign(pose,pose+size_t(count)*16);
        auto placement=workspace.apply(retainedPose.data(),count,parents,armsD,held,nodeMatrix,units,g_armBodyA,result,wanted.support);
        auto shown=wanted;
        if(placement.accepted&&measureDrawn(shown,drawn.source,retainedPose.data(),count,nodeMatrix,units,fixed)){
            auto placed=rig;placed.pose=retainedPose.data();
            contact_runtime::Output stay{};stay.valid[0]=result.valid[0];stay.valid[1]=result.valid[1];
            const unsigned arms=wanted.support?3u:1u<<wanted.holder;
            if(fitGripElbows(placed,shown,stay,commit.blocked,arms,scene.get(),scene->complete?&tested:nullptr)&&
               contact_runtime::clearGripPath(drawn.shown,shown,*scene,scene->complete?&tested:nullptr,true,true)&&commit.worldValid()){
                memcpy(pose,retainedPose.data(),size_t(count)*64);
                applied=placement;applied.moved[wanted.holder]=true;
            }
        }
    }
    if(!applied.accepted)return false;
    const bool moved=applied.moved[0]||applied.moved[1];
    // A divergent partner palette still needs its own clearance check, but
    // it is the same simulation tick. Publishing its later render time here
    // separated shownGrip from the tracking sample and disabled wrist/turn
    // recovery on the next real frame. Only a new body tick can advance it.
    if(stereoPartner)return moved;
    if(moved&&!measureDrawn(wanted,drawn.source,pose,count,nodeMatrix,units,fixed))return moved;
    if(copiedPalmBase && result.valid[1] && commit.worldValid()){
        const auto prior=scabbard_scene_link::link.previousPair(owner,sword.carrySerial,true);
        const auto paired=freePalmAgainstCase(*copiedPalmBase,rig,drawn.shown,wanted,visualCase,sword.carrySerial,prior.get(),moved);
        const V sampledRoot=mul(root,1.f/units);
        scabbard_scene_link::link.publish(owner,commit.request,drawn.world,copiedPalmBase,paired,sword.carrySerial,true,&sampledRoot,jobTurnNow);
    }
    drawn.lastCopyWasRaw=wanted.rawPresentation;drawn.shown=wanted;
    drawn.scene=scene;
    if(drawn.following){visualPose.assign(pose,pose+size_t(count)*16);memcpy(visualNode,nodeMatrix,64);}
    else {appliedPose.assign(pose,pose+size_t(count)*16);memcpy(appliedNode,nodeMatrix,64);}
    appliedBuffer=pose;appliedFrame=frameCtr();
    // Carry forward the accepted position without advancing the physical
    // controller clock. Impact/drag still use the next real tracking sample.
    const bool physicalOrigin=!drawn.following||(drawn.useVisibleSteel&&wanted.support);
    if(physicalOrigin)resolver.publish(drawn.tracked,wanted,drawn.accepted,scene->complete,onlyPlayer,scene->complete?scene->time:0);
    if(physicalOrigin&&wanted.weapons&&result.valid[wanted.holder])shownGrip=wanted;
    return moved;
}
static bool applyCopied(u8 *nd,float *pose,int count,u32 worldEpoch,bool transition,bool nativeRecoilPose=false){
    return contact_control::enabled.load(std::memory_order_relaxed)&&
        applyCopiedAt(nd,pose,count,worldEpoch,transition,contact_control::nowNs(),nativeRecoilPose);
}
static bool apply(u8 *nd,float *pose,int count,u32 worldEpoch,bool transition,bool nativeRecoilPose=false){
    const auto start=contact_control::enabled.load(std::memory_order_relaxed)?contact_control::nowNs():0;
    const bool applied=applyAt(nd,pose,count,worldEpoch,transition,start,nativeRecoilPose);
    if(start)contact_control::poseDuration.recordSince(start);
    return applied;
}
}
