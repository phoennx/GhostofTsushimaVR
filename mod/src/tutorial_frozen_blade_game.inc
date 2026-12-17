// Included inside frozen_render_pose. Never mutate attachments from the palette
// hook or the pose job: everything here runs on the game tick thread, at the start of the tick.
// 22 Nov, third headset run (owner: "drawing my sword didn't draw it visually while time was frozen ... the sword STILL
// won't draw after"): the update written here on 21-22 Nov never ran in the game - its search for the katana gadget
// (prologue_target_blade::attached) stopped after 64 of Jin's child entities and every refusal was silent. Rewritten on
// katana_gadget.h: the gadget is found once per tick (up to 512 children), every refusal is logged once per lesson,
// and the same tick-start step hangs the katana on the hand joint when the game leaves a draw unanswered.
using SetLocal=void(*)(u8*,const float*,const float*);
static SetLocal bladeSetLocal=nullptr;
static katana_gadget::Policy katanaPolicy;
static katana_gadget::CasePolicy casePolicy;
static katana_gadget::BeltHandoff beltHandoff;
static katana_gadget::Seen katanaSeen;
static uint64_t katanaSeenTick=0,katanaEpoch=0;
static u8 *katanaHero=nullptr;
static bool katanaRead(uintptr_t address,void*out,size_t size){
    return address&&gv_safe_copy(out,(const void*)address,size)!=0;
}
// The gadget is ours to touch only while it is still what the search saw: the gadget class, Jin's child, on that joint.
static bool katanaStill(uintptr_t entity,u8 *hero,int joint){
    unsigned char raw[0xf8];
    return entity&&!(entity&7)&&katanaRead(entity,raw,sizeof raw)&&
        katana_gadget::field<uintptr_t>(raw,0)==(uintptr_t)g_base+katana_gadget::gadgetVtableRva&&
        katana_gadget::field<uintptr_t>(raw,0x38)==(uintptr_t)hero&&
        katana_gadget::field<int>(raw,0xf0)==joint&&raw[0xf4]!=0;
}
// Remake the gadget's world place from the joint it rides, now (the game's own setter: local place, then its update).
static bool katanaUpdate(uintptr_t entity){
    float local[8];uintptr_t update=0;
    if(!bladeSetLocal||!katanaRead(entity+0x110,local,sizeof local)||!katana_gadget::finiteLocal(local)||
       !katanaRead((uintptr_t)g_base+katana_gadget::gadgetVtableRva+0x160,&update,sizeof update)||
       update!=(uintptr_t)g_base+GV_RVA(0x592f50))return false;
    bladeSetLocal((u8*)entity,local+4,local);return true;
}
// The sheath is its own attached entity. Rebuilding Jin's skin palette
// doesn't recompute this entity's world transform after its socket moves.
static bool refreshCaseIfStale(uintptr_t casing,u8* hero,int expectedJoint=katana_gadget::hipJoint,bool precision=false,fing::Aff *nativeLocal=nullptr){
    if(!katanaStill(casing,hero,expectedJoint))return false;
    const auto e=(u8*)casing;
    fing::Aff parent;float local[12],world[16];u8 flags=0;
    if(!hlock::parentOf(e,parent)||!katanaRead(casing+0x100,local,sizeof local)||
       !katana_gadget::finiteLocal(local+4)||!katanaRead(casing+0x150,world,sizeof world)||
       !katanaRead(casing+0xe2,&flags,1)||!(flags&4))return false;
    // The native setter uses this mesh's scale, quaternion and translation.
    // Learn its actual local basis from one synchronous rebuild. Trying other
    // quaternion layouts can mistake an upside-down stale mesh for a match.
    struct NativeLocal { uintptr_t entity=0;u8* hero=nullptr;u64 epoch=0;int joint=-1;
        float fields[12]{};fing::Aff matrix{}; };
    static NativeLocal known[2];
    auto &last=known[casing==katanaSeen.entity];
    if(last.entity==casing&&last.hero==hero&&last.epoch==katanaEpoch&&last.joint==expectedJoint&&
       !memcmp(last.fields,local,sizeof local)){
        const auto want=fing::mul(parent,last.matrix),now=fing::fromPose(world);
        float error2=0;
        for(int i=0;i<3;++i){const float d=want.t[i]-now.t[i];error2+=d*d;}
        const float tol=(precision?.0004f:.0015f)*g_cfg.unitsPerM;
        bool fits=error2<=tol*tol;
        for(int axis=0;fits&&axis<3;++axis){
            float diff2=0,norm2=0;
            for(int row=0;row<3;++row){const int k=row*3+axis;
                const float d=want.R[k]-now.R[k];diff2+=d*d;norm2+=want.R[k]*want.R[k];}
            fits=diff2<=(precision?.00000305f:.0012184f)*norm2; // 0.1 deg for recoil, 2 deg for the case
        }
        if(fits){if(nativeLocal)*nativeLocal=last.matrix;return true;}
    }
    last.entity=0;
    if(!katanaUpdate(casing))return false;
    fing::Aff confirmed,inverse;
    if(hlock::parentOf(e,confirmed)&&!memcmp(&parent,&confirmed,sizeof parent)&&
       fing::inv(parent,inverse)&&katanaRead(casing+0x150,world,sizeof world)){
        const auto observed=fing::fromPose(world);
        if(hlock::finite(observed)){
            last.matrix=fing::mul(inverse,observed);
            // Native +0x120 is the local translation. Reuse it directly to
            // avoid subtracting two distant map coordinates in single precision.
            memcpy(last.matrix.t,local+8,sizeof last.matrix.t);
            memcpy(last.fields,local,sizeof local);
            last.entity=casing;last.hero=hero;last.epoch=katanaEpoch;last.joint=expectedJoint;
        }
    }
    if(nativeLocal){
        if(last.entity!=casing)return false;
        *nativeLocal=last.matrix;
    }
    return true;
}
static bool katanaMove(uintptr_t entity,u8 *hero,int from,int to,const float *local){
    if(!katanaStill(entity,hero,from))return false;
    *(int*)(entity+0xf0)=to;
    if(local)memcpy((void*)(entity+0x110),local,8*sizeof(float));
    return true;
}
static bool bindCase(const katana_gadget::Seen &seen,u8 *hero,const katana_gadget::CaseMount &from,const katana_gadget::CaseMount &to){
    unsigned char raw[0x130];int slot=-1;uintptr_t update=0;
    if(!bladeSetLocal || !katanaRead(seen.casing,raw,sizeof raw) ||
       katana_gadget::field<uintptr_t>(raw,0)!=(uintptr_t)g_base+katana_gadget::gadgetVtableRva ||
       katana_gadget::field<uintptr_t>(raw,0x38)!=(uintptr_t)hero ||
       katana_gadget::field<uintptr_t>(raw,0x28)!=seen.caseDefinition ||
       !katanaRead(seen.caseDefinition+0x330,&slot,sizeof slot) || slot!=katana_gadget::caseSlot ||
       katana_gadget::field<int>(raw,0xf0)!=from.joint || raw[0xf4]!=from.attached ||
       memcmp(raw+0x110,from.local,sizeof from.local) ||
       !katanaRead((uintptr_t)g_base+katana_gadget::gadgetVtableRva+0x160,&update,sizeof update) ||
       update!=(uintptr_t)g_base+GV_RVA(0x592f50))return false;
    u8 *entity=(u8*)seen.casing;
    memcpy(entity+0xf0,&to.joint,sizeof to.joint);
    entity[0xf4]=to.attached;
    bladeSetLocal(entity,to.local+4,to.local);
    return true;
}
static bool jointWorldOk(u8 *nd,int joint){
    uintptr_t worlds=0;float world[16];
    if(!katanaRead((uintptr_t)nd+0x278,&worlds,sizeof worlds)||!worlds||!katanaRead(worlds+size_t(joint+1)*64,world,sizeof world))return false;
    for(float value:world)if(!std::isfinite(value))return false;
    for(unsigned r=0;r<3;++r){const float*p=world+r*4;if(p[0]*p[0]+p[1]*p[1]+p[2]*p[2]<.0001f)return false;}
    return true;
}
// The pose worker writes Jin's world palette after the native attachment pass.
// Refresh the physical models at the game-thread view snapshot. The native
// setter also updates their children and preserves the equipped model's local.
static void refreshCarriedForView(){
    if(GetCurrentThreadId()!=t_tick.load()||katanaSeenTick!=g_simTicks.load()||
       !activeNow||g_playFlat||g_flatRender.load()||g_cineCur.load()||g_gameCamView.load()||
       g_mythStandoff.load()||vrin::manualThird()||activityBody())return;
    u8 *hero=heroPtr();
    if(!hero||hero!=node||hero!=katanaHero||katanaEpoch!=rigEpoch.load()||rigKind.load()!=655)return;
    SwordPub sp{};
    if(swordSnapshot(sp)<0||!sp.owner.matches(rigOwner(hero,655)))return;
    // Belt returns can also run after the native gadget pass. Refresh the
    // existing, verified attachments only while the tracked grip is returning.
    const bool belt=!sp.carrySheath && sp.state==sword::S_SHEATHING && sp.onHilt && !sp.looseBlade &&
        sp.joint==591 && sp.blade==592 && sp.gameBlade==katana_gadget::handJoint && sp.holdW[1]>=.99f;
    if(!sp.carrySheath&&!belt)return;
    const auto refresh=[&](uintptr_t entity,uintptr_t expected,int slot,int joint){
        uintptr_t def=0;int actual=-1;
        if(entity&&katanaRead(entity+0x28,&def,sizeof def)&&def&&(!expected||def==expected)&&
           katanaRead(def+0x330,&actual,sizeof actual)&&actual==slot&&(!belt||jointWorldOk(hero,joint)))
            refreshCaseIfStale(entity,hero,joint,belt);
    };
    refresh(katanaSeen.casing,katanaSeen.caseDefinition,katana_gadget::caseSlot,katana_gadget::hipJoint);
    // The same tick may have transferred the katana between its hip and hand
    // sockets after discovery. Read its actual mount before refreshing it.
    if(katanaSeen.ok()&&!sp.looseBlade&&(sp.state==sword::S_SHEATHED||
       sp.state==sword::S_DRAWING||sp.state==sword::S_SHEATHING)){
        int joint=-1;
        if(katanaRead(katanaSeen.entity+0xf0,&joint,sizeof joint)&&
           (joint==katana_gadget::hipJoint||joint==katana_gadget::handJoint))
            refresh(katanaSeen.entity,0,katana_gadget::katanaSlot,joint);
    }
}
// The sword is a separate attachment. The palette worker never calls a native
// setter. On the game thread keep its original mount and local transform and
// update only a stale world transform, including the return to the raw pose.
static bool refreshRecoilForView(int expectedJoint,fing::Aff *nativeLocal=nullptr){
    if(GetCurrentThreadId()!=t_tick.load()||katanaSeenTick!=g_simTicks.load()||
       !activeNow||g_playFlat||g_flatRender.load()||g_cineCur.load()||g_gameCamView.load()||
       g_mythStandoff.load()||vrin::manualThird()||activityBody()||!katanaSeen.ok()||
       (expectedJoint!=katana_gadget::handJoint&&expectedJoint!=katana_gadget::hipJoint))return false;
    u8 *hero=heroPtr();
    if(!hero||hero!=node||hero!=katanaHero||katanaEpoch!=rigEpoch.load()||rigKind.load()!=655)return false;
    SwordPub sp{};
    if(swordSnapshot(sp)<0||sp.state!=sword::S_DRAWN||sp.looseBlade||
       !sp.owner.matches(rigOwner(hero,655))||!jointWorldOk(hero,expectedJoint))return false;
    uintptr_t def=0;int slot=-1;
    if(!katanaRead(katanaSeen.entity+0x28,&def,sizeof def)||!def||
       !katanaRead(def+0x330,&slot,sizeof slot)||slot!=katana_gadget::katanaSlot)return false;
    return refreshCaseIfStale(katanaSeen.entity,hero,expectedJoint,true,nativeLocal);
}
// Never remount a sword or write a delayed matrix. A partner view or neutral
// frame always reads the CURRENT joint. Check the separate entity after IK.
static void syncRecoilForView(){
    defense_view::Attachment info;
    if(!defense_view::readAttachment(info,GetTickCount64(),g_renderEpoch.load())||
       !node||!info.owner.matches(rigOwner(node,655)))return;
    fing::Aff local{};
    const bool ready=refreshRecoilForView(info.root,&local);
    static u64 measured=0,missed=0;
    if(info.impact==measured||info.shownAt<info.impact+40||info.shownAt>info.impact+155)return;
    float matrix[16];
    if(!ready||!katanaRead(katanaSeen.entity+0x150,matrix,sizeof matrix)){
        if(missed!=info.impact){
            missed=info.impact;
            logf("RECOIL MESH: contact %llu socket=%d unavailable tick=%llu/%llu",info.impact,info.root,info.simulation,(u64)g_simTicks.load());
        }
        return;
    }
    const auto got=fing::fromPose(matrix),raw=fing::mul(info.raw,local),want=fing::mul(info.shown,local);
    if(!hlock::finite(got)||!hlock::finite(raw)||!hlock::finite(want))return;
    const auto distance=[&](const fing::Aff &a){
        float sum=0;
        for(unsigned i=0;i<3;++i){const float d=got.t[i]-a.t[i];sum+=d*d;}
        return sqrtf(sum)*100.f/g_cfg.unitsPerM;
    };
    const auto degrees=[&](const fing::Aff &a){
        float trace=0;
        for(int axis=0;axis<3;++axis){
            float d=0,u=0,v=0;
            for(int i=axis;i<9;i+=3){
                d+=got.R[i]*a.R[i];u+=got.R[i]*got.R[i];v+=a.R[i]*a.R[i];
            }
            if(u*v<1.e-12f)return 180.f;
            trace+=d/sqrtf(u*v);
        }
        return acosf(std::clamp(.5f*(trace-1.f),-1.f,1.f))*57.29578f;
    };
    const float error=distance(want),angleError=degrees(want);
    const bool match=error<.2f&&angleError<.3f;
    if(match)measured=info.impact;
    else if(missed==info.impact)return;
    else missed=info.impact;
    logf("RECOIL MESH: contact %llu +%llums socket=%d wrist=%.2fcm planned=%.2fdeg entity=%.2fcm/%.2fdeg error=%.2fcm/%.2fdeg %s",
         info.impact,info.shownAt-info.impact,info.root,info.wristCm,info.turnDeg,distance(raw),degrees(raw),error,angleError,match?"matched":"different pose");
}
// Every game tick, first thing: where the katana gadget is, and whether the mod hangs it on the hand joint or back.
static void katanaTick(bool caseOnly=false){
    if(GetCurrentThreadId()!=t_tick.load()||g_playFlat||g_cfg.xr!=4||g_freezeNow.load()||g_zPhase.load()>0)return;
    u8 *hero=heroPtr();const uint64_t tick=g_simTicks.load(),epoch=rigEpoch.load();
    static uint64_t returned=0;
    static bool caseWasHeld=false;
    if(hero!=katanaHero||epoch!=katanaEpoch){katanaHero=hero;katanaEpoch=epoch;katanaPolicy.reset();casePolicy={};beltHandoff={};returned=0;caseWasHeld=false;}
    katana_gadget::Seen seen;
    if(hero&&hero==node&&rigKind.load()==655)seen=katana_gadget::find((uintptr_t)g_base,(uintptr_t)hero,katanaRead);
    katanaSeen=seen;katanaSeenTick=tick;
    {   // 30 Nov 13:57: never silent (it was, for 112 s of his run) - once per Jin and reason
        static u8 *toldHero=nullptr;static int toldWhy=-9;static unsigned told=0;
        const int why=!hero?-1:(hero!=node||rigKind.load()!=655)?-2:(int)seen.why;
        if(hero&&(hero!=toldHero||why!=toldWhy)){
            const bool was=toldHero==hero&&toldWhy>0;toldHero=hero;toldWhy=why;
            if(why>0&&told++<40)logf("KATANA GADGET: NOT found for this Jin - %s (%u child entities walked). Until it is, the mod cannot show the blade itself: the katana appears only when the game has its own sword out",katana_gadget::text(seen.why),seen.children);
            else if(why==0&&was)logf("KATANA GADGET: found again (%u child entities walked)",seen.children);
        }
    }
    SwordPub sword{};
    const bool have=hero&&swordSnapshot(sword)>=0&&sword.owner.matches(rigOwner(hero,655));
    const bool caseView=activeNow && !activityBody() && !g_flatRender.load() && !g_cineCur.load() &&
                        !g_gameCamView.load() && !g_mythStandoff.load() && !vrin::manualThird();
    const bool caseDemand=have && (sword.carrySheath || GetTickCount64()<maskUntil.load());
    const bool returningToBelt=caseWasHeld && have && !sword.carrySheath;
    const bool endingPresentation=!caseView && (caseWasHeld || casePolicy.presentation || casePolicy.overridden);
    const bool hipBefore=seen.casing && seen.caseMount.attached && seen.caseMount.joint==katana_gadget::hipJoint;
    if(endingPresentation || returningToBelt)beltHandoff.arm(casePolicy,tick);
    const bool recheck=beltHandoff.check(seen,tick,caseView && have && sword.carrySheath);
    if(casePolicy.step(seen,caseView,caseDemand,[&](const katana_gadget::CaseMount &from,const katana_gadget::CaseMount &to){
        return (!to.attached || jointWorldOk(hero,to.joint)) && bindCase(seen,hero,from,to);
    }) && hipBefore && (caseDemand || returningToBelt || casePolicy.overridden)){
        refreshCaseIfStale(seen.casing,hero);
    }else if(recheck && hipBefore && hero==node && hero==heroPtr() && rigKind.load()==655 &&
             epoch==rigEpoch.load() && jointWorldOk(hero,katana_gadget::hipJoint)){
        // Re-read slot identity and mount after the child scan. A cinematic
        // may own a different instance or direct a different prop socket.
        uintptr_t def=0;int slot=-1;float local[8];
        if(katanaRead(seen.casing+0x28,&def,sizeof def) && def==seen.caseDefinition &&
           katanaRead(def+0x330,&slot,sizeof slot) && slot==katana_gadget::caseSlot &&
           katanaRead(seen.casing+0x110,local,sizeof local) &&
           !memcmp(local,seen.caseMount.local,sizeof local))
            refreshCaseIfStale(seen.casing,hero);
    }
    if(!caseView)caseWasHeld=false;
    else if(have)caseWasHeld=sword.carrySheath;
    if(caseOnly)return;
    katana_gadget::Policy::In in;
    in.found=seen.ok();in.joint=seen.joint;in.local=seen.local;
    in.bladeOut=have&&sword.state!=sword::S_SHEATHED&&activeNow&&!activityBody()&&!g_flatRender.load();
    in.canPlace=have&&sword.gameBlade==katana_gadget::handJoint&&homeOk.load()&&parState.load()>0&&!hideGameBlade.load();
    in.gameOut=gameDrawn.load()!=0;in.nowMs=GetTickCount64();in.tick=tick;
    const bool hadHand=katanaPolicy.handKnown,hadHip=katanaPolicy.hipKnown;
    auto act=katanaPolicy.step(in);
    const bool landed=have&&sword.floorReturn&&sword.floorReturn!=returned&&!in.bladeOut&&!sword.onHilt;
    if(landed&&in.found){
        if(in.joint==katana_gadget::hipJoint)returned=sword.floorReturn;
        else if(in.joint==katana_gadget::handJoint&&katanaPolicy.hipKnown&&jointWorldOk(hero,katana_gadget::hipJoint))
            act=katana_gadget::Policy::ToHip;
    }
    {   // 30 Nov 13:57: found on the hip with your blade out, and not hung on the hand - say why (once per Jin)
        static u8 *toldHero=nullptr;
        if(in.found&&in.joint==katana_gadget::hipJoint&&in.bladeOut&&!in.canPlace&&hero!=toldHero){toldHero=hero;
            logf("KATANA GADGET: your blade is out and the katana is on the hip, but it is not hung on the hand - joint 637 cannot be placed yet (blade state known %d, game blade joint %d, its home known %d, parked place known %d, hidden by the mod %d)",have?1:0,have?sword.gameBlade:-1,homeOk.load()?1:0,parState.load(),hideGameBlade.load()?1:0);}
    }
    if(katanaPolicy.handKnown&&!hadHand){const float*l=katanaPolicy.handLocal;
        logf("KATANA GADGET: on the hand joint 637 the game keeps it at rotation %.4f %.4f %.4f %.4f, position %.3f %.3f %.3f (learned from the game's own draw)",l[0],l[1],l[2],l[3],l[4],l[5],l[6]);}
    if(katanaPolicy.hipKnown&&!hadHip){const float*l=katanaPolicy.hipLocal;
        logf("KATANA GADGET: on the hip joint 592 the game keeps it at rotation %.4f %.4f %.4f %.4f, position %.3f %.3f %.3f (%u child entities walked)",l[0],l[1],l[2],l[3],l[4],l[5],l[6],seen.children);}
    int joint=seen.joint;
    if(act==katana_gadget::Policy::ToHand){
        const bool world=jointWorldOk(hero,katana_gadget::handJoint);
        if(world&&katanaMove(seen.entity,hero,katana_gadget::hipJoint,katana_gadget::handJoint,katanaPolicy.handKnown?katanaPolicy.handLocal:nullptr)){
            joint=katana_gadget::handJoint;katanaPolicy.wroteLocal=katanaPolicy.handKnown;
            const bool updated=katanaUpdate(seen.entity);
            static unsigned told=0;if(told++<30)
                logf("KATANA GADGET: your katana is out and the game left its own on the hip - the katana (gadget %p) is hung on the hand joint 637 by the mod%s; the scabbard stays on the hip (%s)",
                     (void*)seen.entity,katanaPolicy.handKnown?"":", its place on that joint not yet seen from the game (the hip's is kept)",updated?"updated at once":"the game's next update shows it");
        }else{
            katanaPolicy.forced=false;
            static unsigned told=0;if(told++<10)
                logf("KATANA GADGET: not hung on the hand joint - %s",world?"the gadget changed while it was looked at":"joint 637 has no usable place yet");
        }
    }else if(act==katana_gadget::Policy::ToHip){
        if(katanaMove(seen.entity,hero,katana_gadget::handJoint,katana_gadget::hipJoint,(landed||katanaPolicy.wroteLocal)&&katanaPolicy.hipKnown?katanaPolicy.hipLocal:nullptr)){
            joint=katana_gadget::hipJoint;katanaPolicy.wroteLocal=false;
            if(landed){returned=sword.floorReturn;katanaPolicy.forced=false;}
            const bool updated=katanaUpdate(seen.entity);
            static unsigned told=0;if(told++<30)
                logf("KATANA GADGET: your katana is home - the katana (gadget %p) is hung back on the hip joint 592 (%s)",(void*)seen.entity,updated?"updated at once":"the game's next update shows it");
        }else{
            static unsigned told=0;if(told++<10)logf("KATANA GADGET: not hung back on the hip - the gadget changed while it was looked at");
        }
    }
    katanaShared.publish(seen,joint,katanaPolicy.armed(),katanaPolicy.forced,tick);
}
// The frozen lesson: nothing remakes the katana's place from joint 637 while game time stands still, so it is remade
// here each tick from the pose the body refresh has just written. No refusal is silent (once per reason per lesson).
static uint64_t bladeWhyGeneration=0,bladeToldGeneration=0;static int bladeWhyLast=-1,bladeWhyLines=0;
static void bladeRefused(uint64_t generation,int why,const char *text,int value=0){
    if(bladeWhyGeneration!=generation){bladeWhyGeneration=generation;bladeWhyLast=-1;bladeWhyLines=0;}
    if(bladeWhyLast!=why&&bladeWhyLines<12){bladeWhyLast=why;++bladeWhyLines;
        logf("PROLOGUE TARGETING BLADE: generation %llu katana not refreshed - %s (%d)",(unsigned long long)generation,text,value);}
}
static void lessonBlade(bool applied){
    if(!applied||GetCurrentThreadId()!=t_tick.load())return;   // refreshTick has said why the body was left alone
    const uint64_t generation=prologue_targeting_game::generation();if(!generation)return;
    u8 *nd=node;const uint64_t tick=g_simTicks.load();
    if(!bladeSetLocal){bladeRefused(generation,20,"the game's attachment setter was not found at start-up");return;}
    if(katanaSeenTick!=tick||katanaHero!=nd){bladeRefused(generation,21,"the katana gadget was not looked for this tick");return;}
    if(!katanaSeen.ok()){bladeRefused(generation,30+int(katanaSeen.why),katana_gadget::text(katanaSeen.why),int(katanaSeen.children));return;}
    const int joint=katanaShared.joint.load();
    if(joint!=katana_gadget::handJoint){bladeRefused(generation,22,"the katana gadget rides this joint, not the hand joint 637",joint);return;}
    if(!(katanaSeen.flags&4)){bladeRefused(generation,23,"the katana gadget is switched off for updates (+0xE2)",int(katanaSeen.flags));return;}
    if(!jointWorldOk(nd,katana_gadget::handJoint)){bladeRefused(generation,24,"joint 637 has no usable place in Jin's joint array");return;}
    if(!katanaStill(katanaSeen.entity,nd,katana_gadget::handJoint)){bladeRefused(generation,25,"the katana gadget changed since it was found this tick");return;}
    if(!katanaUpdate(katanaSeen.entity)){bladeRefused(generation,26,"the gadget's local place or its update routine is not as expected");return;}
    if(bladeToldGeneration!=generation){bladeToldGeneration=generation;
        logf("PROLOGUE TARGETING BLADE: generation %llu - the katana (gadget %p on the hand joint 637, %u child entities walked) is placed from the refreshed pose at the start of each tick",
             (unsigned long long)generation,(void*)katanaSeen.entity,katanaSeen.children);}
}
static void installBladeSetter(){
    const u8 signature[]={0x0f,0x10,0x02,0x0f,0x11,0x81,0x20,0x01,0x00,0x00,
        0x41,0x0f,0x10,0x08,0x0f,0x11,0x89,0x10,0x01,0x00,0x00,
        0x48,0x8b,0x01,0x48,0xff,0xa0,0x60,0x01,0x00,0x00};   // 93EE58 is 48 FF A0 (REX.W jmp): the 22 Nov build left the 48 out and the setter was refused
    if(readable(g_base+GV_RVA(0x93ee40),sizeof signature)&&!memcmp(g_base+GV_RVA(0x93ee40),signature,sizeof signature))
        bladeSetLocal=(SetLocal)(g_base+GV_RVA(0x93ee40));
    else logf("TARGETING VRIK: native attachment setter signature mismatch; unchanged");
}
