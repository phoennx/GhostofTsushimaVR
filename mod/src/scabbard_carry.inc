// Included in swd. State belongs exclusively to the game tick. The skin job
// only consumes the current rig's published placements.
namespace carry {
using scabbard_slide::Pose;
using scabbard_slide::V;
static avatar_rig::Owner owner{};
static scabbard_pickup::DoubleTap pickup;
static scabbard_slide::State slide;
static scabbard_slide::PickupRest pickupRest;
static u64 floorReturn=0;
static bool returnSocket=false;
static bool held=false,manual=false,rightHeld=false,rightGap=false,suppressTap=false,suspended=false;
static fing::Aff inHand{},gripInGuard{},railTarget{},looseTarget{};
static fing::Aff socketAtGuard{},nativeSource{};
static float socketMouth[3]{},socketAxis[3]{};
static u64 serial=0;
static Pose native{},requested{},resolved{};
static u64 lastTurn=0;
static bool looseTargetOk=false,caughtThisFrame=false,returnedThisFrame=false;
static bool notedWait=false,notedTravel=false;
static bool freeCarry=false;
// The left controller is the pivot, never an integration target. Only the
// angle of a detached case has inertia. Use the same LOCAL sample clock,
// turn transport, reset rules and soft spring limits as the free katana.
// The raw rail remains authoritative for gestures and two-grip draw travel.
static draw_visual::Follow caseWeight;
static Pose weightedPose(const Pose& raw,V pivot,const draw_visual::Sample* clock,
                         bool loaded,bool guided,const atk::Cfg& settings){
    if(!clock||!clock->valid()||!(settings.weight>0)||!scabbard_slide::finite(pivot)){
        caseWeight.clear();return raw;
    }
    auto cfg=settings;
    // The empty wooden casing is lighter. The right grip only lends support
    // while it is actually holding the hilt on this same rail.
    if(!loaded)cfg.weight*=.5f;
    const auto tip=caseWeight.step(*clock,{-raw.out.x,-raw.out.y,-raw.out.z},guided?1.f:0.f,cfg);
    const float axis[]={-tip.x,-tip.y,-tip.z};
    const auto r=fbik::arc(&raw.out.x,axis);
    const auto rotate=[&](V v){V out{};fbik::rotv(r,&v.x,&out.x);return out;};
    Pose pose{scabbard_slide::add(pivot,rotate(scabbard_slide::sub(raw.guard,pivot))),
              rotate(raw.out),rotate(raw.side)};
    if(!scabbard_slide::validPose(pose)){caseWeight.clear();return raw;}
    return pose;
}
static bool pullBound=false,grabbedDuringGap=false;
static bool visualReady=false,returningGrip=false;
static scabbard_tracking::CarryInput<GvPose> tracking;
static bool placementReady(){return gripOk[0]||visualReady;}
static unsigned inferredPoses=0,lostPoses=0,returningPoses=0;
static void noteTracking(bool valid,bool tracked,bool recovering){
    if(!valid)++lostPoses;
    else if(!tracked)++inferredPoses;
    else if(recovering)++returningPoses;
}
static V tickRoot{};static bool rootValid=false,bodyMount=false;
static unsigned trackingClear=0,trackingBody=0,trackingOther=0,trackingMissing=0;
static u64 trackingSince=0;
static float maxGripError=0;
static const char* worstTrackingState="free";
static u64 lastMeasuredAt=0,worstTrackingAge=0;
static float bladeM=0,hiltM=0;

// Read the same unfiltered OpenXR packet that owns this frame, before the
// visual hand filter or calibration mutates its copy. A whole-body translation
// cancels against the head; the physical grip rotation bounds wrist-pivot travel.
static scabbard_slide::Flick motion;
static bool passiveSample=false,passiveFlick=false;
static scabbard_haptics::State slideHap;   // 7 Dec: the left hand's feel of the flick and of the blade sliding in the held sheath
static u64 flickUntil=0,landedUntil=0;
static int64_t motionStamp=0;
// Track packet cadence even before the pickup interlock arms. Otherwise
// ordinary two-packet intervals can restart that interlock indefinitely.
static int64_t previousInterval=0,olderInterval=0;
static u64 motionStampAt=0;
static bool motionPaused=false;
static uint32_t motionOrigin=0,popSerial=0;
static uintptr_t popBlade=0;
// Aggregate the best recent hand motion in each direction, including
// attempts which never met the classifier. No per-pose logging.
struct GestureReport {
    unsigned samples=0,blocked=0,resets=0,detected=0,expired=0;
    float down=0,up=0,reach=0,back=0;
    void observe(const scabbard_slide::Flick &f){
        ++samples;
        if(f.count<2)return;
        const auto &end=f.prior(0);
        for(unsigned i=1;i<f.count;++i){
            const auto &begin=f.prior(i);
            if(end.ns-begin.ns>280000000ull)break;
            const V v=scabbard_slide::sub(end.relative,begin.relative);
            down=std::max(down,-v.y);up=std::max(up,v.y);
            const float horizontal=std::sqrt(v.x*v.x+v.z*v.z);
            if(v.y<-.018f)reach=std::max(reach,horizontal);
            if(v.y>.018f)back=std::max(back,horizontal);
        }
    }
};
static GestureReport flickReport;
static float roomHipCm=1e9f;
static bool roomHold=false;
static void sampleMotion(const render_tracking::Sample& frame){
    const auto now=GetTickCount64();
    // Use the untouched head and left grip from this simulated eye, before
    // arm smoothing, controller calibration or game-space composition.
    roomHipCm=frame.valid && frame.inputsValid && frame.active && frame.inputTime>0 &&
        frame.inputTime==frame.time && g_sheathOwnHip
        ? sheath_own_hip::MovingHip{g_sheathHipBackCm,cfg.grabCm}.distanceCm(frame.head,frame.hand[0]) : 1e9f;
    const auto& raw=frame.hand[0].grip;
    const V physical{raw.p[0],raw.p[1],raw.p[2]},head{frame.head.p[0],frame.head.p[1],frame.head.p[2]};
    const V up=scabbard_slide::gripUp(raw.q);
    const bool tracked=frame.valid && frame.inputsValid && frame.active && frame.inputTime>0 &&
        (frame.hand[0].poseValid&21u)==21u && scabbard_slide::finite(physical) && scabbard_slide::finite(head) &&
        scabbard_slide::dot(up,up)>.99f;
    const bool continuousTick=motionStamp>0 && now>=motionStampAt && now-motionStampAt<=44;
    const bool changedSpace=motionStamp>0 && motionOrigin!=frame.localOrigin;
    motionPaused=!tracked || changedSpace || lastTurn!=vrin::turnSeq.load();
    bool twoPackets=false;
    if(!motionStamp || motionPaused)previousInterval=olderInterval=0;
    if(tracked){
        // Copied eyes can reuse a sample. If the host stops advancing its
        // input entirely, that same sample cannot finish a gravity or grab timer.
        if(frame.inputTime!=motionStamp || changedSpace){
            const int64_t gap=motionStamp>0 ? frame.inputTime-motionStamp : 0;
            twoPackets=continuousTick && gap<=67000000 &&
                scabbard_slide::Flick::doubleInterval(gap,olderInterval,previousInterval);
            motionPaused|=gap<0 || (gap>50000000 && !twoPackets);
            olderInterval=motionPaused?0:previousInterval;
            previousInterval=motionPaused?0:gap;
            motionStamp=frame.inputTime;motionStampAt=now;motionOrigin=frame.localOrigin;
        }else motionPaused|=now-motionStampAt>50;
    }
    // Learn the input clock before pickup, but never retain pre-grip motion.
    if(!held){motion={};flickUntil=0;motionPaused=false;flickReport={};return;}
    if(motionPaused || returningGrip || !pickupRest.armed || manual || slide.loose || !slide.canSampleAgain()){
        ++flickReport.blocked;motion={};flickUntil=0;return;
    }
    if (flickUntil && now>flickUntil) { ++flickReport.expired; flickUntil=0; }
    if (motion.count && motion.prior(0).ns==uint64_t(frame.inputTime))return;
    const auto prev=motion.count;
    if(motion.step(uint64_t(frame.inputTime),scabbard_slide::sub(physical,head),up,physical,twoPackets)){
        ++flickReport.detected;
        flickUntil=now+240;
    }
    if(prev && motion.count<2)++flickReport.resets;
    flickReport.observe(motion);
}

static void reset() {
    vrin::movingSheath.clear();roomHold=false;
    slideHap.clear();passiveSample=passiveFlick=false;
    caseWeight.clear();
    pullBound=grabbedDuringGap=false;
    const bool abandoned=slide.loose || (held && !sys.onHilt && sys.state==sword::S_DRAWING);
    if(abandoned)sys.resetForScene();
    if(held||slide.loose){
        fp::retireCarriedSword();
        scabbard_contact_game::resetHeld();
    }
    owner={};pickup={};slide={};pickupRest={};held=manual=rightHeld=rightGap=suppressTap=suspended=looseTargetOk=false;
    motion={};flickUntil=0;landedUntil=0;motionStamp=0;motionPaused=false;
    returnSocket=false;vrin::sheathTriggerReserved=false;
}
static void pause() {
    vrin::movingSheath.clear();
    caseWeight.clear();
    pullBound=grabbedDuringGap=false;
    pickup={};pickupRest={};motion={};flickUntil=0;slide.pauseRail();slide.pauseCatch();suspended=true;vrin::sheathTriggerReserved=false;
}
static void release() {
    caseWeight.clear();
    pullBound=grabbedDuringGap=false;
    held=false;manual=false;scabbard_contact_game::resetHeld();
    if(!slide.loose)slide={};
    sys.onSheath=false;lockOn[0]=false;lw[0]=0;
    sys.pauseGeometry();
}
static bool allowed() {
    return physicalBank.kind==655 && on && !g_playFlat && !g_flatRender.load() &&
        !vrin::manualThird() && !vrin::trainingCinematic() && shade::gameplayNow() &&
        !activityBody() && !fp::ridingNow.load() && !g_ghOn.load() &&
        // Mode 21 arrives before mth::tick publishes the challenge. Its latch
        // covers the later duel state without excluding ordinary mode 16.
        g_jinMode.load()!=21 && !g_mythStandoff.load() &&
        !vrin::bowHeld.load() && !vrin::thrHeld[0].load() && !twoHand &&
        g_katanaOnHip.load()!=0;
}
static V vec(const float* p,float scale) {return {p[0]*scale,p[1]*scale,p[2]*scale};}
// The physical carrier can put a blade on the visual hand joint to show a
// protruding hilt. That is not the player's grip. The draw toggle is only
// needed once the right hand actually takes it. Its visual attachment is
// driven independently by tutorial_frozen_blade_game.inc::in.bladeOut.
static bool nativeBladeOnHand();
struct DrawIntent {
    bool puttingAway=false,fromPop=false;
    u64 waitingSince=0;
    bool wantsNativeDraw(u64 now){
        if(sys.state==sword::S_SHEATHING){puttingAway=true;fromPop=false;waitingSince=0;}
        else if(!sys.onHilt || sys.state!=sword::S_SHEATHED)puttingAway=false;
        // Inserting the blade leaves the hilt gripped at the seat. Do not
        // turn the very next tick into another draw before release or pull.
        if(puttingAway)return false;
        if(sys.state==sword::S_SHEATHED && !sys.onHilt){*this={};return false;}
        if(caughtThisFrame)fromPop=true;
        if((held || slide.loose || fromPop) && !sys.onHilt && sys.state==sword::S_DRAWING){
            fromPop=fromPop || slide.loose || slide.presenting();
            if(nativeBladeOnHand()){waitingSince=0;return false;}
            // Visual mounting takes two game ticks (32 ms on the reported
            // run). Keep the existing native fallback for a missing socket.
            if(!waitingSince || now<waitingSince)waitingSince=now;
            return now-waitingSince>=180;
        }
        waitingSince=0;
        return sys.onHilt || sys.state!=sword::S_SHEATHED;
    }
};
static bool nativeBladeOnHand(){
    return useGameBlade && !noGameDraw && gameBladeJ==katana_gadget::handJoint && fp::homeOk.load() &&
        fp::katanaShared.onHand(g_simTicks.load());
}
static void newPlacement(uintptr_t blade){
    if(++popSerial==0)++popSerial;
    popBlade=blade;
}
static void stepVisibleHilt(sword::In& in,sword::Out& effects){
    if(!held || sys.onHilt || manual || slide.loose || sys.state!=sword::S_DRAWING){
        sys.step(in,cfg,effects);return;
    }
    const bool attached=nativeBladeOnHand();
    if(attached && !slide.presenting()){sys.step(in,cfg,effects);return;}
    const uintptr_t blade=attached?fp::katanaShared.entity.load():0;
    if(slide.presenting() && blade!=popBlade)newPlacement(blade);
    // A native draw can still be seated, or its skin work can lag the game.
    // Test this grip against the last extension actually placed for this sword.
    const float pending=sys.s;
    const bool noGrab=in.noGrab;
    const bool seated=!attached && fp::katanaShared.fresh(g_simTicks.load()) && fp::katanaShared.joint.load()==katana_gadget::hipJoint;
    const float shown=seated?0.f:attached?fp::placedPopCm(popSerial,GetTickCount64()):-1.f;
    in.noGrab|=shown<0;
    if(shown>=0)sys.s=shown;
    if(sys.s<=.5f)sys.state=sword::S_SHEATHED;
    sys.step(in,cfg,effects);
    in.noGrab=noGrab;
    if(!sys.onHilt){sys.state=sword::S_DRAWING;sys.s=pending;}
}
static void stepSword(sword::In& in,sword::Out& effects){
    // The turned rail still works at rest. During movement also admit a
    // physical reach independent of the running pose, including when only
    // the extra hip bones are unavailable. Keep that hold through a stop.
    const bool worn=!held && !slide.loose && allowed() && !in.noSword && !in.leftBusy;
    const bool moving=worn && g_sheathOwnHip && fp::speedMs.load()>.3f;
    const bool room=moving || (worn && g_sheathOwnHip && roomHold && sys.onSheath);
    in.ownHipGrab=worn && (in.alt || room);
    in.roomHipCm=room ? roomHipCm : 1e9f;
    if(moving && in.valid[0] && in.valid[1] && !sys.requireGripRelease && !sys.trackingPaused)
        vrin::movingSheath.offer({g_sheathHipBackCm,cfg.grabCm},GetTickCount64());
    else vrin::movingSheath.clear();
    if(!held || slide.loose){
        pullBound=grabbedDuringGap=false;
        stepVisibleHilt(in,effects);
        roomHold=room && sys.onSheath && in.roomHipCm<cfg.grabCm*cfg.leaveMul;
        if(sys.onSheath)vrin::thrLeftFree=0; // do not publish a free hand for this grip
        return;
    }
    // Acquire and reinsert at the visible socket. Once both grips are locked,
    // measure pull from the two *tracked* grips. Comparing the raw right hand
    // to a case stopped by a wall converted walking into draw and slide rumble.
    const bool guided=sys.onHilt && sys.state!=sword::S_DRAWN;
    const bool known=in.valid[0] && in.valid[1] && !returningGrip;
    if(!known){
        pullBound=false;
        sword::In gap=in;
        gap.bladeOk=false;
        // A new right-hand catch at the visible hilt during left loss is
        // still a real draw. Only an existing two-grip pull loses its
        // reference when the left grip drops out.
        const bool fromGap=grabbedDuringGap && !in.valid[0] && !returningGrip;
        if(guided && !fromGap && (!in.valid[1] || in.grip[1]>=cfg.gripOff))gap.valid[1]=false;
        stepVisibleHilt(gap,effects);
        grabbedDuringGap=(!guided||fromGap) && !in.valid[0] && in.valid[1] && sys.onHilt && sys.state!=sword::S_DRAWN;
        return;
    }
    grabbedDuringGap=false;
    sword::In sample=in;
    const auto freeSocket=fing::mul(scabbard_mount::frame(requested,g_cfg.unitsPerM),socketAtGuard);
    auto bind=[&]{
        float axial=0;
        for(int c=0;c<3;++c)axial+=(in.hand[1][c]-freeSocket.t[c])*requested.out[c];
        sys.a0=sys.hAxLast=axial/(in.unitsPerCm>0?in.unitsPerCm:1.f);
        sys.s0=sys.s;
        if(sys.caughtBy==2)sys.caughtBy=1; // The hip is no longer the socket.
    };
    if(guided){
        if(!pullBound)bind();
        memcpy(sample.mouth,freeSocket.t,sizeof sample.mouth);
        for(int c=0;c<3;++c)sample.axis[c]=requested.out[c];
    }else if(sys.state==sword::S_DRAWN){
        // The returned tip must actually touch the collision-constrained mouth.
        const auto shown=fing::mul(scabbard_mount::frame(resolved,g_cfg.unitsPerM),gripInGuard);
        memcpy(sample.hand[0],shown.t,sizeof sample.hand[0]);
    }
    stepVisibleHilt(sample,effects);
    pullBound=sys.onHilt && sys.state!=sword::S_DRAWN;
    if(pullBound && !guided)bind(); // Preserve the first real pull after a grab/catch.
}
// The insertion pivot is a vector from the mouth to the right palm. Carry
// the relative vector through the same contact rotation as the case, without
// making the distance the case was pushed back part of the handle length.
static void insertionVector(float delta[3]){
    for(int c=0;c<3;++c)delta[c]=grip[1][c]-railMouth[c];
    if(!held || freeCarry || !pullBound)return;
    const auto wanted=scabbard_mount::frame(requested,g_cfg.unitsPerM);
    const auto shown=scabbard_mount::frame(resolved,g_cfg.unitsPerM);
    const auto mouth=fing::mul(wanted,socketAtGuard);
    float local[3]{};
    for(int c=0;c<3;++c)for(int r=0;r<3;++r)
        local[c]+=wanted.R[3*r+c]*(grip[1][r]-mouth.t[r]);
    for(int r=0;r<3;++r)
        delta[r]=shown.R[3*r]*local[0]+shown.R[3*r+1]*local[1]+shown.R[3*r+2]*local[2];
}
static bool rightPressed=false;
static void begin(fing::Aff& sf,float dt,bool railValid,const float *rootNative=nullptr,
                  float turnDegrees=0,const float* anchorNative=nullptr,
                  const draw_visual::Sample* weightClock=nullptr) {
    caughtThisFrame=false;returnedThisFrame=false;rightPressed=false;freeCarry=false;
    rootValid=rootNative&&g_cfg.unitsPerM>0;bodyMount=false;
    if(rootValid)tickRoot=vec(rootNative,1.f/g_cfg.unitsPerM);
    const auto next=fp::rigOwner(fp::node,fp::nJ);
    if(!owner.matches(next)){reset();owner=next;}
    if(!allowed()){if(held||slide.loose)sys.pauseGeometry();reset();return;}
    if(sys.onHilt || sys.state!=sword::S_SHEATHED)returnSocket=false;
    if(!held && !slide.loose && !sys.onSheath){
        pickup={};suppressTap=false;rightHeld=squeeze[1]>=cfg.gripOn;vrin::sheathTriggerReserved=false;return;
    }
    const float units=g_cfg.unitsPerM,guard=guardNow()*.01f*units;
    Pose hip{};
    if(joint!=591){pause();if(held)railOk=false;return;}
    if(railValid&&pubMLok&&scabbard_mount::railPose(sf,railAxis,guard,units,hip)){
        native=hip;nativeSource=sf;
    }else if(held){
        // Once detached, the physical carrier is the controller. A missing
        // hip animation sample cannot freeze the left wrist or its socket.
        railOk=true;pubMLok=true;memcpy(pubML,socketMouth,sizeof socketMouth);
    }else{pause();return;}
    if(trigger[0]<.45f)suppressTap=false;
    const bool eligible=gripOk[0] && sys.onSheath && squeeze[0]>=cfg.gripOff && !held && !slide.loose;
    const bool take=pickup.step(eligible,trigger[0]>.6f,GetTickCount64());
    if(pickup.pending){
        // The first press precedes detachment. Request the actual hip volume
        // now, so its first move can already have a measured scene to sweep.
        scabbard_scene_link::Snapshot unused;
        scabbard_contact_game::request(owner,contact_control::nowNs(),scabbard_contact::Path(native,native),
            cfg.bladeCm*.01f,cfg.hiltCm*.01f,std::max(0.f,sys.s*.01f),unused);
    }
    vrin::sheathTriggerReserved=eligible || (held && trigger[0]>.45f);
    if(held && gripOk[0] && squeeze[0]<cfg.gripOff)release();
    bladeM=cfg.bladeCm*.01f;hiltM=cfg.hiltCm*.01f;
    const auto left=fing::fromPose(gripM[0]);
    if(take) {
        fing::Aff socketInv;
        if(fing::inv(sf,socketInv)){
            const auto gripInSocket=capOk[0]?capShifted(0):(lockOn[0]?lockL[0]:fing::mul(socketInv,left));
            if(!scabbard_mount::guardInGrip(gripInSocket,sf,native,units,inHand)||!fing::inv(inHand,gripInGuard))return;
            fing::Aff fromGuard;
            if(!fing::inv(scabbard_mount::frame(native,units),fromGuard))return;
            socketAtGuard=fing::mul(fromGuard,sf);
            railTarget=sf;memcpy(socketMouth,pubML,sizeof socketMouth);
            for(int c=0;c<3;++c)socketAxis[c]=sf.R[c]*railAxis[0]+sf.R[c+3]*railAxis[1]+sf.R[c+6]*railAxis[2];
            if(++serial==0)++serial;
            held=true;suppressTap=true;manual=sys.onHilt;
            caseWeight.clear();
            inferredPoses=lostPoses=returningPoses=0;
            trackingClear=trackingBody=trackingOther=trackingMissing=0;maxGripError=0;trackingSince=GetTickCount64();lastMeasuredAt=0;worstTrackingAge=0;worstTrackingState="free";
            slide.seed(sys.s*.01f);pickupRest={};resolved=native;vrin::pulseGrab(0,.52f,35);
            notedWait=notedTravel=false;landedUntil=0;motion={};flickUntil=0;
            logf("CARRIED SHEATH: picked up at the native guard; rail %.1f cm, right hilt %d",sys.s,int(sys.onHilt));
        }
    }
    if(suspended || lastTurn!=vrin::turnSeq.load()){pickupRest={};slide.pauseRail();}
    if(suspended || rightGap || !gripOk[1] || !std::isfinite(squeeze[1]))rightHeld=true;
    rightPressed=gripOk[1] && !rightHeld && squeeze[1]>=cfg.gripOn;
    rightHeld=gripOk[1] && std::isfinite(squeeze[1]) && (rightHeld ? squeeze[1]>=cfg.gripOff : squeeze[1]>=cfg.gripOn);
    rightGap=!gripOk[1] || !std::isfinite(squeeze[1]);suspended=false;lastTurn=vrin::turnSeq.load();
    if(held && !placementReady()){
        caseWeight.clear();
        pickupRest={};
        slide.pauseRail();sf=railTarget;memcpy(railMouth,sf.t,12);
        for(int c=0;c<3;++c)railAxis[c]=resolved.out[c];
    }else if(held){
        const auto want=fing::mul(left,inHand);
        const float ax[]={want.R[2],want.R[5],want.R[8]};
        if(!scabbard_mount::railPose(want,ax,0,units,requested)){pause();railOk=false;return;}
        const bool railBlade=!slide.loose && sys.state!=sword::S_DRAWN;
        float exposed=sys.s*.01f;
        contact_feedback::ImpactSound impact{};
        const V anchor=rootValid&&anchorNative?vec(anchorNative,1.f/units):V{};
        const auto target=weightedPose(requested,vec(left.t,1.f/units),weightClock,
                                       railBlade,railBlade&&sys.onHilt,cbt::acfg);
        const bool measured=scabbard_contact_game::resolveHeld(owner,sys.onHilt,railBlade,native,target,bladeM,hiltM,exposed,resolved,&exposed,serial,&impact,contact_control::nowNs(),rootValid?&tickRoot:nullptr,false,turnDegrees,anchorNative?&anchor:nullptr);
        const auto coincides=[](V a,V b){const V d=scabbard_slide::sub(a,b);return scabbard_slide::dot(d,d)<1.e-6f;};
        const auto follows=[&](const Pose& p){return measured&&coincides(p.guard,resolved.guard)&&coincides(p.out,resolved.out)&&coincides(p.side,resolved.side);};
        freeCarry=follows(requested);
        const bool clear=follows(target);
        bodyMount=clear||(measured&&(scabbard_contact_game::held.playerBlocked||
                                        scabbard_contact_game::held.releasing));
        if(!measured)++trackingMissing;else if(clear)++trackingClear;else if(bodyMount)++trackingBody;else ++trackingOther;
        const auto stamp=GetTickCount64();
        const float error=scabbard_slide::length(scabbard_slide::sub(resolved.guard,target.guard));
        if(error>maxGripError){
            maxGripError=error;
            worstTrackingAge=stamp-(lastMeasuredAt?lastMeasuredAt:trackingSince);
            if(!measured)worstTrackingState="awaiting collision sweep";
            else if(clear)worstTrackingState="free";
            else if(scabbard_contact_game::held.worldBlocked)worstTrackingState="world contact";
            else if(bodyMount)worstTrackingState="body contact";
            else worstTrackingState="swept recovery";
        }
        if(measured)lastMeasuredAt=stamp;
        if(stamp-trackingSince>=2000){
            logf("SHEATH CARRY/2s: free %u body-held %u other constraint/recovery %u unavailable %u, peak grip-to-case %.1f cm (%s, %llu ms since previous accepted sweep), left grip inferred %u invalid %u returning %u",
                 trackingClear,trackingBody,trackingOther,trackingMissing,100.f*maxGripError,worstTrackingState,(unsigned long long)worstTrackingAge,
                 inferredPoses,lostPoses,returningPoses);
            logf("SHEATH FLICK/2s: eligible %u gated %u reset %u recognized %u expired %u, peak relative down/up %.1f/%.1f cm, horizontal while down/up %.1f/%.1f cm",
                 flickReport.samples,flickReport.blocked,flickReport.resets,flickReport.detected,flickReport.expired,
                 100.f*flickReport.down,100.f*flickReport.up,100.f*flickReport.reach,100.f*flickReport.back);
            flickReport={};
            inferredPoses=lostPoses=returningPoses=0;
            trackingClear=trackingBody=trackingOther=trackingMissing=0;maxGripError=0;trackingSince=stamp;worstTrackingState="free";worstTrackingAge=0;
        }
        if(measured&&impact.surface)contact_sound::publish(0,impact,GetTickCount64());
        if(!measured&&!notedWait){notedWait=true;logf("CARRIED SHEATH: retaining the previous rail while awaiting a valid collision sweep");}
        if(measured&&!notedTravel){
            const float travel=scabbard_slide::length(scabbard_slide::sub(resolved.guard,native.guard));
            if(travel>.03f){notedTravel=true;logf("CARRIED SHEATH: guard followed the left hand %.1f cm from the hip",100*travel);}
        }
        railTarget=fing::mul(scabbard_mount::frame(resolved,units),socketAtGuard);
        sf=railTarget;memcpy(railMouth,sf.t,12);
        for(int c=0;c<3;++c)railAxis[c]=resolved.out[c];
        if(railBlade && std::fabs(exposed-sys.s*.01f)>.0001f){
            sys.s=exposed*100;
            if(measured||!sys.onHilt){sys.s0=sys.s;sys.a0=sys.hAxLast;}
            slide.limitTo(exposed);
        }
    }
    if(slide.loose){
        slide.advance(dt,bladeM,hiltM,[](const Pose& a,const Pose& b,float length,float hilt,scabbard_slide::Contact &hit){
            return scabbard_contact_game::sweepLoose(owner,a,b,length,hilt,hit);
        });
    }
}
static void followLeftHand(float wrist[3],float finger[3],float thumb[3],float palm[3]) {
    const auto shown=fing::mul(scabbard_mount::frame(resolved,g_cfg.unitsPerM),gripInGuard);
    scabbard_mount::followGrip(fing::fromPose(gripM[0]),shown,wrist,finger,thumb,palm);
}
// Only the extension left after the contact sweep was actually rendered.
static void finishSlideHaptics(float dt){
    if(!passiveSample||!held||sys.onHilt||caughtThisFrame||returnedThisFrame){
        slideHap.clear();passiveSample=false;return;
    }
    passiveSample=false;
    const auto cue=slideHap.step(GetTickCount64(),sys.s*.01f,dt,passiveFlick,cfg.rumbleFullCmS,cfg.rumbleMax);
    if(cue.click.ms)vrin::pulseHeld(0,cue.click.amp,cue.click.ms);
    else if(cue.rasp.ms)vrin::pulse(0,cue.rasp.amp,cue.rasp.ms);
}
static void physics(const sword::In &in,const fing::Aff &nativeSf,float dt) {
    passiveSample=passiveFlick=false;
    if(!held&&!slide.loose)return;
    const float units=g_cfg.unitsPerM;
    if(slide.loose) {
        looseTargetOk=scabbard_mount::placed(native,slide.blade,nativeSf,units,looseTarget);
        const bool catchable=gripOk[1] && looseTargetOk && nativeBladeOnHand();
        if(slide.catchHilt(vec(grip[1],1.f/units),catchable,rightHeld,rightPressed,dt,hiltM,std::min(.095f,cfg.hiltGrabCm*.01f))){
            // Catch uses the normal calibrated right-hand pose on the next frame.
            // A catch is not a draw stroke and cannot trigger a mythical move.
            sys.state=sword::S_DRAWN;sys.s=cfg.bladeCm;sys.onHilt=true;sys.hiltT=sword::Sys::rightT(cfg);
            if(capOk[1]){drawLock=capShifted(1);drawLockOk=true;}
            else {fing::Aff inv;if(fing::inv(looseTarget,inv)){drawLock=fing::mul(inv,fing::fromPose(gripM[1]));drawLockOk=true;}}
            if(drawLockOk)for(int c=0;c<3;++c)bladeAxF[c]=nativeSf.R[c]*native.out.x+nativeSf.R[3+c]*native.out.y+nativeSf.R[6+c]*native.out.z;
            looseTargetOk=false;manual=true;caughtThisFrame=true;vrin::pulseGrab(1,.65f,35);
        }else if(slide.touchedFloor && !sys.onHilt){
            // A fresh real catch is tried first. Only the independent, unheld
            // sword is returned, preserving the left hand's casing ownership.
            const bool carried=held;sys.reset();sys.onSheath=carried;sys.pauseGeometry();
            slide={};pickupRest={};looseTargetOk=false;manual=false;drawLockOk=false;
            if(++floorReturn==0)++floorReturn;
            returnSocket=true;returnedThisFrame=true;landedUntil=carried ? GetTickCount64()+900 : 0;
            logf("CARRIED SHEATH: the loose sword landed on a supporting world surface and returned to %s",carried?"the held case":"the hip");
        }
        return;
    }
    if(sys.onHilt || sys.state==sword::S_DRAWN || sys.state==sword::S_SHEATHING){
        slide.seed(sys.s*.01f);flickUntil=0;manual=true;return;
    }
    if(!in.valid[0] || motionPaused || returningGrip){pickupRest={};motion={};flickUntil=0;slide.pauseRail();return;}
    if(manual){slide.seed(sys.s*.01f);pickupRest={};manual=false;}
    float hp[3];
    if(!mth::heroPos(hp)||dt<=0||dt>=.1f){pickupRest={};motion={};flickUntil=0;slide.pauseRail();return;}
    const V local=scabbard_slide::sub(requested.guard,vec(hp,1.f/units));
    if(!pickupRest.ready(local,requested,dt)){
        if(slide.presenting())slide.pauseRail();
        else slide.seed(sys.s*.01f);
        return;
    }
    // Give a returned blade a short catch window, then let gravity release it
    // again if the case is still inverted. Right-hand grabs take priority above.
    const bool pop=flickUntil && GetTickCount64()<=flickUntil;
    if(GetTickCount64()<landedUntil && resolved.out.z<-.48f && !pop)return;
    landedUntil=0;
    // Spend the presentation window only while the drawn hilt can actually be grabbed.
    const bool independent=nativeBladeOnHand();
    const float shown=independent && slide.presenting()?fp::placedPopCm(popSerial,GetTickCount64()):-1.f;
    const bool visible=shown*.01f>=.9f*scabbard_slide::State::presentationDepth(bladeM);
    // A rendered but partly blocked hilt retains its opportunity until it
    // reaches the same depth the slider uses to start a reachable window.
    const bool canCatch=in.valid[1] && !in.noGrab && !sys.requireGripRelease && (shown<0 || visible);
    const bool ejected=slide.railStep(resolved,local,dt,bladeM,hiltM,pop,
        visible,canCatch,scabbard_slide::State::mouthDown(requested.out));
    if(slide.acceptedFlick){
        newPlacement(independent?fp::katanaShared.entity.load():0);
        flickUntil=0;logf("CARRIED SHEATH: presenting the hilt after a %s flick, %.1f cm stroke, %.1f cm return",
                         motion.stroke>0?"up":"down",100.f*std::fabs(motion.stroke),100.f*std::fabs(motion.recoil));
    }
    sys.s=slide.extension*100.f;sys.state=sys.s>.5f?sword::S_DRAWING:sword::S_SHEATHED;sys.homing=false;
    passiveSample=true;passiveFlick=slide.acceptedFlick;
    if(ejected){
        if(!independent){
            // Keep the pending physical pull at the mouth while the existing
            // native draw attaches the independent sword to its proven socket.
            slide.seed(std::max(0.f,bladeM-.002f));sys.s=slide.extension*100;return;
        }
        sys.onHilt=false;looseTargetOk=scabbard_mount::placed(native,slide.blade,nativeSf,units,looseTarget);
    }
}
// Manual draw and passive ejection both move the steel *after* the hand-held
// casing has been resolved. Sweep the newly exposed length before publishing.
static void limitExposure(int before,float beforeCm,sword::Out &o) {
    if(!held || returnedThisFrame || before==sword::S_DRAWN || std::fabs(sys.s-beforeCm)<.01f)return;
    float allowedM=std::min(sys.s*.01f,bladeM);
    const bool measured=scabbard_contact_game::resolveExposure(owner,sys.onHilt,native,resolved,bladeM,hiltM,allowedM,rootValid?&tickRoot:nullptr,serial);
    if(std::fabs(allowedM-std::min(sys.s*.01f,bladeM))<=.0001f)return;
    if(slide.loose){slide.limitTo(allowedM);looseTargetOk=false;}
    sys.s=allowedM*100;
    // Losing a world publication for one frame only pauses the visible
    // sword. Preserve a held right hand's original axial grab reference,
    // so the physical pull can finish when the same pose is measured again.
    if(measured||!sys.onHilt){sys.s0=sys.s;sys.a0=sys.hAxLast;}
    if(!sys.onHilt)slide.limitTo(allowedM);
    if(sys.state==sword::S_DRAWN || sys.state==sword::S_DRAWING)sys.state=allowedM>.005f?sword::S_DRAWING:sword::S_SHEATHED;
    o={};
}
}
