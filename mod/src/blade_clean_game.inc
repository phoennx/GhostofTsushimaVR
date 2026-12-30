// Recognition may run before the current game tick's equipment lookup.
static blade_blood::Intent pendingBladeClean, pendingSleeveSlide;
static std::atomic<bool> pendingSleeveReady{false};
static u64 completedStrokeId=0, slideStrokeId=0; // Protected by pendingBladeCleanLock.
static std::atomic<bool> pendingBladeCleanReady{false};
static SRWLOCK pendingBladeCleanLock=SRWLOCK_INIT;
static void drainCosmeticBladeGesture(){
    if(GetCurrentThreadId()!=t_tick.load())return;
    // The second-eye tick has no new authoritative equipment lookup.
    if(g_freezeNow.load() || g_zPhase.load()>0)return;
    if(!pendingBladeCleanReady.load(std::memory_order_acquire) &&
       !pendingSleeveReady.load(std::memory_order_acquire))return;
    AcquireSRWLockExclusive(&pendingBladeCleanLock);
    // A wipe always wins over a tactile sample, including on a retry.
    const bool sliding=!pendingBladeCleanReady.load(std::memory_order_relaxed);
    auto request=sliding?pendingSleeveSlide:pendingBladeClean;
    const u64 stroke=sliding?slideStrokeId:completedStrokeId;
    pendingSleeveReady.store(false,std::memory_order_release);
    if(!sliding){pendingBladeClean={};pendingBladeCleanReady.store(false,std::memory_order_release);}
    ReleaseSRWLockExclusive(&pendingBladeCleanLock);
    if(sliding && (!request.at || GetTickCount64()-request.at>45))return;
    auto retry=[&](){
        if(sliding)return false;
        const auto now=GetTickCount64();
        if(now<request.at || now-request.at>=85)return false;
        AcquireSRWLockExclusive(&pendingBladeCleanLock);
        if(!pendingBladeCleanReady.load(std::memory_order_relaxed)){
            completedStrokeId=stroke;pendingBladeClean=request;pendingBladeCleanReady.store(true,std::memory_order_release);
        }
        ReleaseSRWLockExclusive(&pendingBladeCleanLock);
        return true;
    };
    namespace model=fp::frozen_render_pose;
    const auto hero=fp::heroPtr();
    constexpr const char* gesture="forearm wipe";
    auto declined=[&](const char* why){
        if(sliding)return;
        logf("BLADE: sample=%llu %s declined: %s", (unsigned long long)request.sample,gesture,why);
    };
    if(!game_layout::updated || g_playFlat || g_cfg.xr!=4 || !fp::activeNow || g_flatRender.load() ||
       vrin::manualThird() || !shade::gameplayNow() || activityBody() || fp::ridingNow.load()){
        declined("first-person gameplay ended");return;
    }
    if(fp::rigKind.load()!=655 || !hero || hero!=fp::node || hero!=model::katanaHero ||
       model::katanaEpoch!=fp::rigEpoch.load()){declined("equipped character changed");return;}
    if(request.drawStart!=g_drawnAt.load()){declined("katana released and drawn again");return;}
    if(model::katanaSeenTick!=g_simTicks.load() && retry())return;
    if(model::katanaSeenTick!=g_simTicks.load() || !model::katanaSeen.ok()){
        declined("no equipped katana observed this simulation tick");return;
    }
    const uintptr_t blade=model::katanaSeen.entity;
    if(!request.current((uintptr_t)hero,blade,model::katanaEpoch,g_renderEpoch.load(),GetTickCount64())){
        declined(request.blade!=blade?"equipped katana changed":
                 request.scene!=g_renderEpoch.load()?"scene changed":"gesture expired or changed owner");return;
    }
    fp::SwordPub publication{};
    if(fp::swordSnapshot(publication)<0 || !publication.owner.matches(fp::rigOwner(hero,655))){
        declined("no matching held-sword snapshot");return;
    }
    if(publication.state!=sword::S_DRAWN || !publication.onHilt || publication.looseBlade || publication.twoHand){
        declined("katana released, sheathed or held with two hands");return;
    }
    GvHand right{};u32 focused=0;int64_t inputTime=0;
    if(!S || !gvRead(&S->inSeq,[&]{right=S->hand[1];focused=S->inActive;inputTime=S->inTime;}) || !focused){
        declined("controller input unavailable or unfocused");return;
    }
    if(S->theaterRecenter!=request.trackingOrigin){declined("tracking origin changed");return;}
    if(inputTime<=0 || uint64_t(inputTime)<request.sample || uint64_t(inputTime)-request.sample>100000000u){
        declined("controller sample expired or went backwards");return;
    }
    if((right.poseValid&21u)!=21u || !std::isfinite(right.squeeze) || (cfg.releaseHome && right.squeeze<cfg.gripOff)){
        declined("sword hand released or lost tracking");return;
    }
    uintptr_t definition=0;
    int slot=-1;
    if(!model::katanaStill(blade,hero,katana_gadget::handJoint)){
        declined("katana no longer attached to the sword hand");return;
    }
    if(!model::katanaRead(blade+0x28,&definition,sizeof definition) || !definition || (definition&7) ||
       !model::katanaRead(definition+0x330,&slot,sizeof slot) || slot!=katana_gadget::katanaSlot){
        declined("equipped item has no valid katana slot");return;
    }
    // A duplicate delivery of this physical sample cannot clear a later hit.
    static blade_blood::Intent lastCompleted;
    if(lastCompleted.sample==request.sample && lastCompleted.blade==request.blade &&
       lastCompleted.actor==request.actor && lastCompleted.generation==request.generation &&
       lastCompleted.scene==request.scene && lastCompleted.drawStart==request.drawStart &&
       lastCompleted.trackingOrigin==request.trackingOrigin)return;
    // Right controller only. Renew a short, weak pulse while the steel is
    // sliding. A stronger combat pulse still wins in the existing mixer.
    static u64 wetStroke=0;
    if(sliding){
        const bool continuing=stroke && stroke==wetStroke && lastCompleted.blade==blade &&
            lastCompleted.actor==request.actor && lastCompleted.generation==request.generation &&
            lastCompleted.scene==request.scene && lastCompleted.drawStart==request.drawStart &&
            lastCompleted.trackingOrigin==request.trackingOrigin && request.at>=lastCompleted.at &&
            request.at-lastCompleted.at<=450;
        if(continuing || native_wipe::wet(blade))vrin::pulseHeld(1,.23f,54u);
        return;
    }
    const auto result=native_wipe::apply(blade,native_wipe::spawn);
    using R=native_wipe::Result;
    if(result.result==R::Unavailable && retry())return;
    lastCompleted=request;
    if(result.result==R::Unavailable){declined("native appearance group unavailable");return;}
    if(result.result==R::Unconfirmed){declined("native appearance removal not confirmed");return;}
    const bool changed=result.result==R::Changed;
    if(changed && result.enabled && !result.spray)emitWipeSpray(request.actor,blade);
    wetStroke=changed && result.enabled?stroke:0;
    if(changed && result.enabled)vrin::pulseHeld(1,.27f,54u);
    logf("BLADE: sample=%llu %s native wipe group=%s visibleBefore=%d dirtyBefore=%d flagReset=%d bloodEnabled=%d attachedSpray=%d",
         (unsigned long long)request.sample,gesture,changed?"removed":"already hidden",int(result.wasVisible),
         result.flagKnown?int(result.wasDirty):-1,int(result.flagCleared),changed?int(result.enabled):-1,int(result.spray));
}

// One rollup per eight seconds of drawn-sword time, plus the final partial window.
struct BladeGestureTrace {
    enum Gate { Ready, OtherMode, OtherItem, NoTracking, NoKatana, Defense, UnavailableBlade,
                LeftTracking, ArmPose, NoArm, Disabled, Count };
    static const char* name(Gate gate){
        static constexpr const char* names[]={"ready","mode","other-item","right-tracking","katana","action",
            "blade-geometry","left-tracking","arm-pose","arm-sample","disabled"};
        static_assert(sizeof(names)/sizeof(*names)==Count);
        return names[gate];
    }
    unsigned elbow[Count]{}, samples=0, ec=0,er=0;
    const char* elbowWhy="no candidate";
    float maxRub=0, surfaceTravel=0, preTravel=0;
    const char* surfaceWhy="none";const char* preWhy="none";
    float closestRub=1.e6f,rawNear=1.e6f,shownNear=1.e6f;
    const char *rawWhy="unavailable",*shownWhy="unavailable";
    unsigned rawCandidates=0,rawRejected=0,repeatArms=0;
    unsigned heldBoth=0,heldSteel=0,heldOther=0;
    u64 since=0;
    void write(){
        if(!samples)return;
        auto top=[&](const unsigned* counts){
            int k=0;for(int i=1;i<Count;++i)if(counts[i] && (!k || counts[i]>counts[k]))k=i;
            return k?name(Gate(k)):"none";
        };
        logf("BLADE: observations=%u elbow ready=%u candidates=%u rejected=%u travel=%.1fcm last=%s blocked_by=%s",
             samples,elbow[Ready],ec,er,maxRub,elbowWhy,top(elbow));
        if(heldBoth || heldSteel || heldOther || closestRub<1.e6f)
            logf("BLADE: forearm nearest eligible axis=%.1fcm (-1 unavailable), both grips=%u steel grip=%u other held=%u",
                 closestRub<1.e6f?closestRub:-1.f,heldBoth,heldSteel,heldOther);
        if(rawNear<1.e6f || shownNear<1.e6f || repeatArms)
            logf("BLADE: elbow before filters pre=%.1fcm drawn=%.1fcm preStarts=%u preRejected=%u repeated=%u closestPre=%s closestDrawn=%s",
                 rawNear<1.e6f?rawNear:-1.f,shownNear<1.e6f?shownNear:-1.f,rawCandidates,rawRejected,repeatArms,
                 rawWhy,shownWhy);
        if (surfaceTravel>0 || preTravel>0)
            logf("BLADE: surface travel drawn=%.1fcm (%s) pre=%.1fcm (%s)",surfaceTravel,surfaceWhy,preTravel,preWhy);
        *this={};
    }
};

static void cosmeticBladeGesture(const fp::ArmPub& pose,float unitsPerCm,const float guard[3],const float tip[3],
                                 bool bladeGeometry,bool holdingBlade){
    // The second eye can call the controller producer again with the same
    // physical sample. It must not clear a partial gesture or queue a second one.
    if(g_freezeNow.load() || g_zPhase.load()>0)return;
    static wipe::Sys elbow;
    static wipe::Rub rub,approach;
    static wipe::SurfaceStroke surface,preSurface;
    static bool contactUsed=false;
    // Keep measuring the same physical pass after the wipe recognizer
    // latches. This copy cannot trigger another wipe.
    static wipe::SurfaceStroke sleeveTail;
    static u64 sleeveId=0,lastBuzz=0;
    static float buzzDistance=0;
    static u64 lastArm=0;
    auto resetElbow=[&](){sleeveId=lastBuzz=0;buzzDistance=0;sleeveTail={};elbow={};rub={};approach={};surface={};preSurface={};lastArm=0;contactUsed=false;};
    static BladeGestureTrace trace;
    using Gate=BladeGestureTrace;
    static u64 epoch=0,scene=0,last=0,lastSample=0;
    static LONG origin=0;
    static uintptr_t previousBlade=0;
    const u64 now=GetTickCount64(),rig=fp::rigEpoch.load();
    const uintptr_t blade=fp::katanaShared.onHand(g_simTicks.load())?fp::katanaShared.entity.load():0;
    const bool drawn=sys.state==sword::S_DRAWN;
    Gate::Gate common=Gate::Ready;
    if(!drawn || fp::rigKind.load()!=655 || g_playFlat || g_cfg.xr!=4 || !shade::gameplayNow() ||
       vrin::manualThird() || activityBody() || fp::ridingNow.load())common=Gate::OtherMode;
    else if(carry::slide.loose || twoHand || holdingBlade || vrin::bowHeld.load() ||
            vrin::thrHeld[0].load() || vrin::thrHeld[1].load())common=Gate::OtherItem;
    else if(!gripOk[1] || !intentValid || pose.sourceTime<=0 || !(pose.sourceGripMask&2))common=Gate::NoTracking;
    else if(!blade)common=Gate::NoKatana;
    else if(now<g_stnBusyUntil.load() || now<g_mythAnimUntil.load())common=Gate::Defense;
    const bool inputFocused=S && S->inActive;
    if(!inputFocused && common==Gate::Ready)common=Gate::NoTracking;
    const bool reset=rig!=epoch || scene!=sceneSerial || previousBlade!=blade ||
                     origin!=pose.sourceRecenter || now-last>100;
    if(common!=Gate::Ready || reset){
        resetElbow();lastSample=0;
    }
    epoch=rig;scene=sceneSerial;origin=pose.sourceRecenter;last=now;previousBlade=blade;
    fp::wipeArmThrough.store(common==Gate::Ready && wipeOn?now+100:0,std::memory_order_relaxed);
    if(!drawn){trace.write();return;}
    if(!trace.since){
        trace.since=now;
        static bool announced=false;
        if(!announced){logf("BLADE: monitoring drawn sword for contact with the left sleeve");announced=true;}
    }
    if(common!=Gate::Ready){
        if(common==Gate::OtherItem){
            if(twoHand)++trace.heldBoth;
            else if(holdingBlade)++trace.heldSteel;
            else ++trace.heldOther;
        }
        ++trace.samples;++trace.elbow[common];
        if(now-trace.since>=8000)trace.write();
        return;
    }
    if(u64(pose.sourceTime)<=lastSample)return;
    // Rendering can tick normally while the host repeats the last pose.
    // A rail engaged before that tracking gap cannot finish on one new pose.
    if(lastSample && u64(pose.sourceTime)-lastSample>100000000u)resetElbow();
    lastSample=u64(pose.sourceTime);
    ++trace.samples;
    // Only a stroke across the sleeve can queue cleaning. Free-air rotation has no effect.
    bool elbowDone=false,slidePulse=false;
    auto elbowGate=Gate::Ready;
    if(!wipeOn)elbowGate=Gate::Disabled;
    else if(!(unitsPerCm>0))elbowGate=Gate::UnavailableBlade;
    else if(!gripOk[0])elbowGate=Gate::LeftTracking;
    if(elbowGate==Gate::Ready){
        fp::WipeArmSample arm;
        AcquireSRWLockShared(&fp::wipeArmLock);arm=fp::wipeArm;ReleaseSRWLockShared(&fp::wipeArmLock);
        if(arm.node==fp::node && arm.rig==rig && arm.sourceRecenter==pose.sourceRecenter && arm.time && now>=arm.time && now-arm.time<=100 &&
           arm.epoch==g_renderEpoch.load() && wipe::currentArm(arm.simulation,g_simTicks.load(),arm.handTime,lastSample) &&
           (arm.steelValid || bladeGeometry)){
            const u64 armSample=arm.handTime>0 ? u64(arm.handTime) : lastSample;
            if(armSample<=lastArm){++trace.repeatArms;}
            else {
            lastArm=armSample;
            float upper[3],fore[3];
            for(int k=0;k<3;++k){upper[k]=arm.elbow[k]-arm.shoulder[k];fore[k]=arm.wrist[k]-arm.elbow[k];}
            const float u=fbik::len3f(upper),f=fbik::len3f(fore);
            wipe::In in{};in.t=armSample/1000000u;in.rightGrip=true;
            if(f>1e-3f && u>1e-3f){
                for(int k=0;k<3;++k){
                    in.foreDir[k]=fore[k]/f;in.crook[k]=arm.elbow[k]/unitsPerCm;
                    in.guard[k]=arm.steelValid?arm.steelGuard[k]/unitsPerCm:guard[k];
                    in.tip[k]=arm.steelValid?arm.steelTip[k]/unitsPerCm:tip[k];
                }
                in.armAngles(fbik::dot3(fore,upper)/(f*u),(arm.wrist[2]-arm.shoulder[2])/unitsPerCm);
            }
            if(!in.rubPose())elbowGate=Gate::ArmPose;
            wipe::Cfg config;config.enterCm=g_wipeEnterCm;config.leaveCm=g_wipeLeaveCm;config.crossDeg=g_wipeCrossDeg;
            wipe::Out out;elbow.step(in,config,out);
            const unsigned ec=rub.candidates,er=rub.rejects;
            const bool rubbed=rub.step(in,config,f/unitsPerCm);
            trace.ec+=rub.candidates-ec;trace.er+=rub.rejects-er;
            if(rub.contact || er!=rub.rejects)trace.maxRub=fmaxf(trace.maxRub,rub.travelCm);
            if(in.rubPose() && rub.gapCm>=0)trace.closestRub=fminf(trace.closestRub,rub.gapCm);
            if(ec!=rub.candidates || er!=rub.rejects || rubbed || !trace.ec)trace.elbowWhy=rub.reason;
            const float shown=wipe::segmentGap(in,f/unitsPerCm);
            // The last verdict can be seconds after the closest approach.
            // Keep the verdict that actually belonged to each measured gap.
            if(shown>=0 && shown<trace.shownNear){trace.shownNear=shown;trace.shownWhy=rub.reason;}
            // Independent histories. A contact-constrained pose must never
            // supply the first half of an unconstrained pull, or vice versa.
            bool pulled=false,preWiped=false;
            const bool wiped=surface.step(in,config,f/unitsPerCm);
            if(surface.travel>trace.surfaceTravel){trace.surfaceTravel=surface.travel;trace.surfaceWhy=surface.verdict;}
            if(arm.approach.foreCm>0){
                auto raw=arm.approach.pose;raw.t=in.t;
                const float gap=wipe::segmentGap(raw,arm.approach.foreCm);
                const unsigned starts=approach.candidates,rejected=approach.rejects;
                if(shown>=0 && shown<=config.leaveCm)
                    pulled=approach.step(raw,config,arm.approach.foreCm);
                else approach.leave("separated in view");
                // A constrained hand can stop moving at the surface. Accept
                // tracked travel only with contemporaneous visual contact.
                if(shown>=0 && shown<=std::fmin(config.enterCm,11.f))
                    preWiped=preSurface.step(raw,config,arm.approach.foreCm);
                else preSurface.clear("separated in view");
                if(preSurface.travel>trace.preTravel){trace.preTravel=preSurface.travel;trace.preWhy=preSurface.verdict;}
                if(gap>=0 && gap<trace.rawNear){trace.rawNear=gap;trace.rawWhy=approach.reason;}
                trace.rawCandidates+=approach.candidates-starts;trace.rawRejected+=approach.rejects-rejected;
            }else {approach={};preSurface={};}
            if(surface.active || preSurface.active)elbowGate=Gate::Ready;
            if(shown>config.leaveCm)contactUsed=false;
            elbowDone=!contactUsed && (out.done || rubbed || pulled || wiped || preWiped);
            const bool nearSleeve=shown>=0 && shown<=std::fmin(config.leaveCm,11.f);
            if(!nearSleeve){
                sleeveId=lastBuzz=0;buzzDistance=0;sleeveTail={};
            }else{
                if(!sleeveId)sleeveId=lastSample;
                if(contactUsed && sleeveTail.active){
                    sleeveTail.used=false;sleeveTail.step(in,config,f/unitsPerCm);
                }
                float travel=contactUsed?(sleeveTail.active?sleeveTail.travel:0.f):
                    std::fmax(surface.active?surface.travel:0.f,preSurface.active?preSurface.travel:0.f);
                if(!contactUsed){
                    if(rub.contact)travel=std::fmax(travel,rub.travelCm);
                    if(approach.contact)travel=std::fmax(travel,approach.travelCm);
                    if(out.onRail)travel=std::fmax(travel,out.p);
                }
                if(travel<buzzDistance-.5f)buzzDistance=travel;
                if(elbowDone || (travel>=1.25f && travel>=buzzDistance+.55f && in.t-lastBuzz>=32)){
                    slidePulse=!elbowDone;buzzDistance=travel;lastBuzz=in.t;
                }
                if(elbowDone)sleeveTail=surface;
            }
            if(elbowDone){
                contactUsed=true;rub.used=approach.used=surface.used=preSurface.used=true;elbow.st=2;
                trace.elbowWhy=out.done?"tip-first":rubbed?"drawn pull":pulled?"tracked pull":wiped?surface.verdict:preSurface.verdict;
                logf("BLADE: elbow accepted by %s (drawn %.1fcm tracked %.1fcm)",trace.elbowWhy,surface.travel,preSurface.travel);
            }
            }
        }else elbowGate=(!arm.steelValid && !bladeGeometry)?Gate::UnavailableBlade:Gate::NoArm;
    }
    if(elbowGate!=Gate::Ready && elbowGate!=Gate::ArmPose)resetElbow();
    ++trace.elbow[elbowGate];
    if(elbowDone || slidePulse){
        blade_blood::Intent request{(uintptr_t)fp::heroPtr(),blade,rig,lastSample,now,g_renderEpoch.load(),pose.sourceRecenter,g_drawnAt.load()};
        if(elbowDone)logf("BLADE: sample=%llu recognized forearm wipe; queued for equipped katana",(unsigned long long)lastSample);
        AcquireSRWLockExclusive(&pendingBladeCleanLock);
        if(elbowDone){
            completedStrokeId=sleeveId;pendingBladeClean=request;
            pendingBladeCleanReady.store(true,std::memory_order_release);
        }else{
            slideStrokeId=sleeveId;pendingSleeveSlide=request;
            pendingSleeveReady.store(true,std::memory_order_release);
        }
        ReleaseSRWLockExclusive(&pendingBladeCleanLock);
    }
    if(now-trace.since>=8000)trace.write();
}
