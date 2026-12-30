// Replay the actual hContact -> hOutc -> parryTry chain. The game may
// publish a contact before wind-up, skip strikeStart or stop polling and
// deliver damage later. These are synthetic trajectories, not headset logs.
namespace impact_replay {
using namespace parry_replay;
static unsigned cases;

static void receive(bool expected,int hz,int variant,int delay=0) {
    // One original damage record per new attack. No precommitted block.
    alignas(8) u8 rec[0x120]{};
    *(u8**)(rec+0x48)=hero;
    *(u8**)(rec+0x58)=reg[0];
    *(u64*)(rec+0x80)=++cases;
    *(float*)(rec+0x98)=120.f;
    *(float*)(rec+0xE0)=42.f;
    bladeHistAt=qpcMs();
    hybKind=0;
    adult_intercept::MissedGuard attempted;
    const bool defended=parryTry(rec);
    if(variant==974)check(attempted.swing.first && attempted.at==uptime && attempted.draw && attempted.chain,
        "live targeted guard miss reaches the scoped damage receiver");
    if(defended)check(!attempted.swing.first,"a successful guard cannot arm a failed guard");
    if(defended!=expected)
        std::fprintf(stderr,"Impact %u, %d Hz, case %d at +%d ms, yaw %.0f. ",
                     cases,hz,variant,delay,vrin::headYawNow.load());
    check(defended==expected,"impact target and blade evidence");
    check(rdF(rec+0xe0)==(expected?0.f:42.f),"the actual damage field follows the verdict");
    check(hybKind==(expected?4:0),"only a real block can request a native guard signal");
}

#ifdef TEST_SIGNAL_GUARD
// In two older runs a fall-back block made the game compose a real guard,
// yet the next body touch still used the previous defense clock. Feed the
// exact hit fields back to the game hook. An offer alone is never enough.
static void signals(int hz){
    enum Scenario { Guard, FinalHp, OtherThenGuard, GuardThenOther, Silent, WrongActor,
                    DamageFlag, MissingFlag, Damage, ChangedHp, BadHp, Ambiguous,
                    NewPointer, NewInstance, NewActor, NewScene, NewQuery, NewDamage,
                    NewVictim, NewAttacker, UnknownDamage, NewWindup, ExistingBlock,
                    ExistingPlain, ExistingPerfect, Training, Flat, Third, RoleOff,
                    WrongRecord, WrongMessage, WrongHero, WrongEnemy, NewKey, LegitDeath,
                    WrongScene, MixedAttack, Last=MixedAttack };
    static int scenario;
    static int calls;
    oHitProc=[](u8 *rec,void *){
        ++calls;
        if(scenario==FinalHp || scenario>=WrongRecord){
            alignas(8) u8 message[0xA8]{};
            *(u8**)(message+0x30)=scenario==WrongHero?reg[1]:hero;
            *(u8**)(message+0x48)=scenario==WrongEnemy?reg[1]:reg[0];
            *(u32*)(message+0x90)=scenario==MixedAttack?0x03c00001u:0x03800001u;
            *(float*)(message+0x94)=-3.402823466e+38f;
            check(activeSignal && rdF(rec+0xE0)==0 && rdF(rec+0xE4)==0 && rdF(rec+0xEC)==0,
                  "all channels of the one defended blow cleared");
            activeSignal->composedFor(scenario==WrongRecord?rec+8:rec,scenario==WrongMessage?message+8:message);
            if(scenario==NewKey)++*(u64*)(rec+0x80);
            if(scenario==WrongScene)++fp::rigEpoch;
            observeComposed(hero,message);
            const bool saved=rdF(message+0x94)==0 && *(u32*)(message+0x90)==0x03800000u;
            check(saved==(scenario==FinalHp),"only the matching guarded duel callback can lose its death flag");
            if(!saved)*(float*)(hero+0x1974)=0.f;
            return;
        }
        auto emit=[](u8 *actor,unsigned flags=0x03800000u,float delta=0.f){
            alignas(8) u8 message[0x98]{};
            *(u8**)(message+0x48)=actor;
            *(u32*)(message+0x90)=flags;
            *(float*)(message+0x94)=delta;
            observeComposed(hero,message);
        };
        switch(scenario){
            case Silent:return;
            case WrongActor:emit(reg[1]);return;
            case DamageFlag:emit(reg[0],0x03800041);return;
            case MissingFlag:emit(reg[0],0);return;
            case Damage:emit(reg[0],0x03800000,-.25f);return;
            case OtherThenGuard:emit(reg[1],0x41,-4.f);break;
            case GuardThenOther:emit(reg[0]);emit(reg[1]);return;
            case Ambiguous:emit(reg[0],0x41);break;
            case ChangedHp:*(float*)(hero+0x1974)-=3.f;break;
            case NewPointer:*(u8**)(ai[0]+0x570)=comps[1];break;
            case NewInstance:++*(u32*)(comps[0]+0x650);break;
            case NewActor:++regGen[0];break;
            case NewScene:++fp::rigEpoch;break;
            case NewQuery:queryAttack(reg[0],8,uptime,adultAttackOwner(reg[0],comps[0]));break;
            case NewDamage:++*(u64*)(rec+0x80);break;
            case NewVictim:*(u8**)(rec+0x48)=reg[1];break;
            case NewAttacker:*(u8**)(rec+0x58)=reg[1];break;
            case NewWindup:begin(0,1);break;
            case ExistingBlock:case ExistingPlain:case ExistingPerfect:
                nativeDefenseEvidence(reg[0],scenario-ExistingBlock+9,uptime,"offline");
                break;
            case Training:fp::rigKind=634;break;
            case Flat:g_playFlat=true;break;
            case Third:vrin::third=true;break;
            case RoleOff:pcMode=1;break;
        }
        emit(reg[0]);
    };
    for(int delay:{0,270})for(Path path:{Body,Down,Late})for(scenario=Guard;scenario<=Last;++scenario){
        Clip clip(hz,path,true,2,true);
        ph[0].strikeAt=uptime-115;
        expect(path==Body?9:path==Down?10:11,"initial proposal before signal");
        for(int k=1,t=0;t<delay;++k){
            t=int(llround(k*1000./hz));if(t>delay)t=delay;
            clip.sample(1000000ll*t,false);
        }
        if(delay){from.x-=20;to.x-=20;from.y=to.y=66;}
        alignas(8) u8 rec[0x120]{};
        *(u8**)(rec+0x48)=hero;
        *(u8**)(rec+0x58)=reg[0];
        *(u64*)(rec+0x80)=++cases;
        if(scenario==UnknownDamage)*(u64*)(rec+0x80)=0;
        *(float*)(rec+0x98)=120;
        *(float*)(rec+0xE0)=42;
        *(float*)(rec+0xE4)=7.f;
        *(float*)(rec+0xEC)=5.f;
        *(float*)(hero+0x1974)=scenario==BadHp?0.f:
            (scenario==FinalHp || (scenario>=WrongRecord && scenario!=LegitDeath))?1.f:75.f;
        bladeHistAt=qpcMs();hybKind=0;calls=0;
        const auto scene=fp::rigEpoch.load();
        const auto swing=incomingSwing(reg[0],7,uptime);
        const bool result=parryTry(rec);
        check(result && hybKind==4 && rdF(rec+0xe0)==0.f,"precise impact requests guard replay");
        auto &history=observedAttacks.committed;
        check(!history.head,"zeroed signal alone cannot produce a receipt");
        const auto n=nextNativeTurn;
        combat_contact::SignalGuard outer{reg[1]};
        activeSignal=&outer;
        submitGuardedRecord(rec);
        if(scenario==FinalHp)check(rdF(hero+0x1974)==1,"verified guard never killed or revived Jin");
        if(scenario>=WrongRecord)check(rdF(hero+0x1974)==0,"unrelated death left alone");
        check(calls==1 && !hybKind && activeSignal==&outer && !outer.seen && !outer.rejected,
              "exactly one replay and previous listener restored");
        activeSignal=nullptr;
        *(u8**)(ai[0]+0x570)=comps[0];
        const bool guarded=scenario<=GuardThenOther;
        const bool native=scenario>=ExistingBlock && scenario<=ExistingPerfect;
        const auto receipt=history.latest(reg[0],scene,swing.generation,regBornAt[0],uptime);
        const int expected=guarded?9:native?scenario-ExistingBlock+9:0;
        if(receipt.outcome!=expected || history.head!=(expected?1u:0u))
            std::fprintf(stderr,"Signal case %d at %d Hz +%d, expected %d got %d. ",
                         scenario,hz,delay,expected,receipt.outcome);
        check(receipt.outcome==expected && history.head==(expected?1u:0u),
              "signal requires an unambiguous composed guard for this event");
        if(native)continue;
        check(n==nextNativeTurn,"composed guard never grants a parry turn");
        if(!guarded)continue;
        check(receipt.at==uptime && receipt.first==swing.first && receipt.attack==7 &&
              receipt.instance==swing.instance && receipt.component==swing.component &&
              receipt.occurrence==swing.occurrence && !proof().impact,
              "guard receipt owns original event without reviving a live query");
        guardedSignal(reg[0],swing,scene,uptime+1);
        check(history.head==1,"a duplicate callback cannot restart the block");
        check(combat_policy::adultDroppedTouch(uptime+16,receipt.at,receipt.at,9,
              uptime-110,uptime-50,300,40,500,false,uptime-110,receipt.at,false),
              "guard protects against the same continuing blade");
        check(!combat_policy::adultDroppedTouch(uptime+301,receipt.at,receipt.at,9,
              uptime+90,uptime+180,300,40,500,false,uptime+90,receipt.at,false),
              "a fresh strike after the configured block window stays eligible");
    }
}
#endif

// A worker may encounter an ambiguous grip before the game thread has
// published the current equipment. Its provisional axis must not poison
// either direction of a same-pose retry at the actual damage callback.
static void workerGrip(int hz){
    for(bool provisional:{false,true})for(bool finalGuard:{false,true}){
        Clip clip(hz,Body,true,2,true);
        ph[0].strikeAt=uptime-115;
        clip.sample(llround(1.e9/hz),false);
        from={125,0,123};
        to=provisional?melee::V3{-5,0,123}:melee::V3{125,90,123};
        rolePending=true;
        expect(provisional?9:0,"worker's provisional geometry");
        rolePending=false;
        to=finalGuard?melee::V3{-5,0,123}:melee::V3{125,90,123};
        receive(finalGuard,hz,200+2*provisional+finalGuard);
    }
}

// A lateral allowance on live adult steel only. Keep the old timing, view,
// attack permissions, end caps, untracked poses and Young Jin out of it.
static void guardRadius(int hz){
    for(bool old:{false,true}){
        combat_style::useClassic=old;
        // A high guard keeps the separate Classic chest-line fallback clear.
        const auto high=[&](float gap,float side=0){
            reset();
            const u64 start=uptime;
            for(int i=1;i<=hz/3;++i){
                uptime=start+llround(1.e3*i/hz)-16;
                frame(180,side);
            }
            from.z=to.z=180+gap;
        };
        for(float initial:{19.f,21.f,23.f}){
            high(-initial);
            expect(initial==19?9:0,"only the established width can propose an early hold");
            const u64 polled=uptime;
            for(int i=1;i<=hz/10;++i){
                const int dt=int(llround(1.e3*i/hz));
                uptime=polled+dt-16;
                frame(180-.45f*dt);
            }
            from.z=to.z=g_bA[2];
            if(old){
                clashAt=uptime;clashAtt=reg[0];clashSpd=4.5;clashAng=90;
            }
            expect(initial==19?10:11,"a near hold never downgrades a later precise perfect");
        }
        high(21.9f);expect(0,"no speculative block for the extra width");
        check(!proof().impact,"a margin contact is not a receipt");
        high(21);fp::rigKind=634;expect(0,"training blade width unchanged");
        if(!old){
            high(21.9f);ask();ask();receive(true,hz,500);
            high(21.9f);ask();ask();from.z=to.z=230;receive(false,hz,502);
            high(21.9f);ask();ask();from.z=to.z=199;receive(true,hz,504);
            high(22.1f);ask();receive(false,hz,501);
            high(21);native.eligibility=1;ask();receive(false,hz,505);
            high(21);native.unblockable=native.unparryable=true;ask();receive(false,hz,506);
            high(21);vrin::headYawNow=46;ask();receive(false,hz,507);
            high(21);from={48,-45,201};to={48,45,201};ask();receive(false,hz,508);
            high(21,36);ask();receive(false,hz,509);
            high(21,-46);ask();receive(false,hz,510);
            high(21);native.support=1u<<9;ask();receive(true,hz,511);
            high(21);grd::armed=true;grd::lastAt=uptime;ask();receive(true,hz,512);
            high(21);weaponKnown=false;ask();receive(false,hz,513);
            high(21);uptime+=220;ask();receive(false,hz,514);
            high(11.9f,34);from.y=to.y=34;ask();ask();receive(true,hz,503);
            high(12.1f,34);from.y=to.y=34;ask();receive(false,hz,515);
            high(21);rolePending=true;ask();receive(false,hz,516);rolePending=false;
            high(21);ask();frame(180,100);receive(false,hz,517);
        }
        // Use the same measured local trajectory for direct, padded and
        // outside steel. No motion over the chest line can decide this case.
        const auto swing=[&](float gap,int duration,int permission=0){
            reset();
            const u64 start=uptime+400;
            for(int i=-hz/3;i<=0;++i){
                const int dt=int(llround(1.e3*i/hz));
                uptime=start+dt-16;
                frame(180+.45f*fminf(float(-dt),float(duration)));
            }
            from.z=to.z=180-gap;
            if(old && gap<clashCm){
                clashAt=oz::motionStart.load();
                clashAtt=reg[0];clashSpd=4.5f;clashAng=90;
            }
            if(permission==1 || permission==2)native.support=1u<<9;
            if(permission==2 || permission==3){grd::armed=true;grd::lastAt=uptime;}
            if(permission==4)native.eligibility=1;
            if(permission==5)native.unblockable=native.unparryable=true;
            return ask();
        };
        for(int duration:{95,170}){
            const int reference=swing(old?17.9f:9.f,duration);
            const int padded=swing(old?19.8f:11.8f,duration);
            const int beyond=swing(old?20.2f:12.2f,duration);
            if(reference!=padded || reference<10 || beyond!=(old?0:9))
                std::fprintf(stderr,"guard %dHz Classic %d duration %d: %d %d %d. ",hz,old,duration,reference,padded,beyond);
            check(reference==padded && reference>=10,"moving near crossing uses existing grade");
            check(beyond==(old?0:9),"no extra broad hold or parry on the query");
            const float edge=old?19.8f:11.8f;
            check(swing(edge,duration,1)==9,"moving margin covers a block-only attack");
            check(swing(edge,duration,2)==(old?0:9),"only Classic spends the guard on a block-only attack");
            check(swing(edge,duration,3)==reference,"spent guard permits a true timed parry");
            check(swing(edge,duration,4)==reference,"blue parries use existing grade");
            check(swing(edge,duration,5)==0,"moving margin cannot parry a red attack");
        }
    }
    combat_style::useClassic=false;
}


// Reconstruct the measured geometry of the second slash in the Dec 23
// combo. The angles, gaps, lengths and position are logged. The pose
// between them is synthetic. Test both directions, including an animation
// update between the last native Contact and damage on the same XR tick.
#include "adult_duel_guard_test.inc"
static void junctionGuard(int hz){
    enum Scenario { Live, SameTick, Repeat, Closer, Outside, NoHilt, LowLimit,
                    Parallel, Rear, Wide, Withdraw, Above, UnknownGrip, Lost,
                    Turn, Blue, Red, Spent, StaleBreak, SameBreak, UnknownBreak };
    const float saved=pcEnhHoldCm;
    for(float sign:{-1.f,1.f})for(int mode=Live;mode<=UnknownBreak;++mode){
        reset();
        pcEnhHoldCm=mode==LowLimit?15.f:20.f;
        const u64 start=uptime+350;
        const float x=mode==Rear?-11.f:63.5f, y=mode==Wide?55.f:sign*.5f, z=mode==Above?217.f:117.6f;
        const float s=sinf(84.1f*.01745329252f), c=cosf(84.1f*.01745329252f);
        const auto pose=[&](int dt){
            uptime=start+dt;
            const u64 tick=++g_simTicks;
            const blade_contact::Stamp stamp{{(uintptr_t)hero,fp::rigEpoch.load(),655},tick,tick,
                int64_t(uptime+7000)*1000000,g_renderEpoch.load(),g_consumedLocalOrigin.load(),0};
            const float datum[]={x,y,z},back[]={0,0,-1},tip[]={x,y,z+76.f};
            const auto chain=publishAdultBlade(stamp,datum,back,0,mode==NoHilt?0.f:28.907f);
            publishAdultParryMotion(stamp,{x,y,z-160},{x,y,z-84},chain);
            outcomeZoneStep(datum,tip);
        };
        const auto slash=[&](float blade,float grip){
            const float mid=z-sqrtf(blade*blade-grip*grip)/s;
            from={x+31.3f*s,y+sign*grip,mid-31.3f*c};
            to={x-31.3f*s,y+sign*grip,mid+31.3f*c};
        };
        for(int k=-hz/3;k<=0;++k)pose(int(llround(k*1.e3/hz)));
        slash(23.9f,20.3f);
        if(mode==UnknownGrip)rolePending=true;
        if(mode==Blue)native.eligibility=1;
        if(mode==Red)native.unblockable=native.unparryable=true;
        if(mode==Spent){grd::armed=true;grd::lastAt=uptime;}
        ask();if(mode==Repeat)ask();
        if(mode!=SameTick && mode!=Repeat)pose(int(llround(1.e3/hz)));
        slash(mode==Outside?20.5f:mode==Closer?11.7f:17.7f,mode==Closer?10.8f:12.8f);
        if(mode==Parallel){from={x,y+12.8f,z-32.f};to={x,y+12.8f,z+1.f};}
        if(mode==Withdraw)from.y=to.y=sign*60.f;
        if(mode==Lost)uptime+=115;
        if(mode==Turn)++vrin::turnSeq;
        if(mode>=StaleBreak){
            grd::brkAtt=reg[0];grd::brkAt=uptime;
            grd::brkAtk=mode==StaleBreak?6:mode==SameBreak?7:0;
        }
        const bool blocks=mode<=Closer || mode>=Spent;
        receive(blocks,hz,900+mode);
        if(blocks)check(!grd::n && (mode==Spent || !grd::lastAt),"Realism junction blocks never use charges");
        if(mode==Spent)check(!grd::brkAt,"stale strain cannot break a junction block");
        rolePending=false;grd::brkAtk=0;
    }
    pcEnhHoldCm=saved;
}

#ifdef TEST_MOUNTED_POLE
// Single sword combo links from the duel. The log contains timings,
// attack IDs and separations, not the enemy's full transform. Reconstruct
// the steel independently and keep the fallback arm line away from Jin.
static void duelGuardSequence(int hz){
    enum { Clear, Grip, AtLimit, Outside, Miss, Pulled, Blue, Red, AtPommel, NoGrip, Stale, FarSide, Late,
           EndArrival, EndSameHand, EndNear, EndStill, EndDeparting, EndPast, EndFar, EndBlue, EndRed, EndLast };
    const auto timing=g_parryImpact;g_parryImpact=1;
    struct Blow { u64 id,after;float x,y; };
    for(auto hit:{Blow{0xdbf00989836b4bbfull,391,13.8f,11.5f},
                  Blow{0xdbf00989836b4bbfull,468,27.5f,29.5f},
                  Blow{0x70651e10836d1841ull,579,49.f,23.6f}})
    for(float sign:{-1.f,1.f})for(int test=Clear;test<EndLast;++test){
        mounted::active=false;
        reset();
        const auto start=uptime+400;
        const float side=sign*(test==FarSide?44.f:hit.y);
        const bool nearEnd=test>=EndArrival;
        if(nearEnd && hit.after!=579)continue;
        const float hand=nearEnd?131.6f:134.f;
        const auto sample=[&](int ms,u64 key,float d,float z){
            uptime=start+ms;const u64 tick=++g_simTicks;
            const blade_contact::Stamp stamp{{(uintptr_t)hero,fp::rigEpoch.load(),655},tick,tick,
                int64_t(uptime+7000)*1000000,g_renderEpoch.load(),g_consumedLocalOrigin.load(),0};
            const float y=side+(test==Pulled && ms>0?sign*65:0);
            const float datum[]={hit.x,y,hand},back[]={0,0,-1},tip[]={hit.x,y,hand+76};
            const auto chain=publishAdultBlade(stamp,datum,back,0,ms>0 && test==NoGrip?0:28.907f);
            publishAdultParryMotion(stamp,{hit.x,y,hand-160},{hit.x,y,hand-84},chain);
            outcomeZoneStep(datum,tip);
            mounted::single(key,hit.x+62.f,side+sign*d,z);
        };
        for(int k=-hz/3;k<0;++k)sample(int(llround(k*1.e3/hz)),hit.id-1,55,hand+4);
        sample(0,hit.id-1,3.f,hand+4);
        expect(9,"stationary guard stops the first strike without a parry",0,hit.id-1);
        nativeDefenseEvidence(reg[0],9,uptime,"offline");
        grd::onBlock(reg[0],hit.id-1,"fixture");begin();
        if(nearEnd){
            // 32 ms between the last native poll and HP loss. Match the
            // logged 25.6 cm at 37.4 degrees, then 10.1 hilt and 32.2 blade
            // at 67.7 degrees. Poses are one possible reconstruction.
            auto katana=[&](bool first){
                const bool prior=first && test!=EndStill && test!=EndDeparting;
                const float degrees=prior?37.4f:67.7f;
                const float s=sinf(degrees*.01745329252f),c=cosf(degrees*.01745329252f);
                const float offset=test==EndPast?38.f:33.343f;
                const float lat=prior?25.457f:(test==EndDeparting && first?8.f:test==EndNear?7.f:test==EndFar?10.9f:9.2285f);
                const float x=hit.x+50*s,y=side+sign*lat,z=hand-offset+50*c;
                const float world[]={0,1,0,0,c,0,-s,0,-s,0,-c,0,x,y,z,1};
                mounted::put(comps[0]+0x150,world);
                auto *p=*(float**)(enemies[0]+0x278);
                p[649*16+12]=x;p[649*16+13]=y;p[649*16+14]=z;
                mounted::liveEquipment(0);
            };
            if(test==EndBlue)native.eligibility=1;
            if(test==EndRed)native.unblockable=native.unparryable=true;
            sample(hit.after-32,hit.id,35,hand);
            katana(true);ask(0,hit.id);
            if(test==EndSameHand)uptime=start+hit.after;
            else sample(hit.after,hit.id,35,hand);
            katana(false);
            if(test==EndArrival){
                const auto w=adultIntercept(reg[0],hit.id,uptime);
                check(fabsf(w.gapCm-32.2f)<.03f && fabsf(w.hiltGapCm-10.1f)<.03f &&
                      !w.stopsBlow() && !w.crossed,"reconstructed grip separation cannot claim parry contact");
            }
            receive(test==EndArrival || test==EndSameHand || test==EndNear,hz,970+test);
            continue;
        }
        const float gap=test==Outside?12.2f:test==AtLimit?11.99f:test==Miss?53.6f:10.1f;
        const float height=hand+(test==Clear?14.f:test==AtPommel?-33.f:-23.f);
        if(test==Blue)native.eligibility=1;
        if(test==Red)native.unblockable=native.unparryable=true;
        sample(hit.after-95,hit.id,58,hand-23);ask(0,hit.id);
        sample(hit.after-16,hit.id,35,height);ask(0,hit.id);
        if(test==Late){
            // Only the item pose advanced before the damage call.
            mounted::put(comps[0]+0x184,side+sign*gap);
            auto *palette=*(float**)(enemies[0]+0x278);
            palette[649*16+13]=side+sign*gap;
            uptime=start+hit.after;
        }else{
            sample(hit.after,hit.id,test==Clear?3.f:gap,height);
            const auto w=adultIntercept(reg[0],hit.id,uptime);
            if(test==Grip || test==AtLimit){
                check(w.junction && !w.crossed && !w.stopsBlow() && fabsf(w.hiltGapCm-gap)<.01f,
                      "a stationary near grip is eligible only at damage");
            }
            if(test==Clear)check(w.held && w.weaponKnown,"mounted blade reaches real steel");
            if(test==Stale)uptime+=120;
        }
        receive(test==Clear || test==Grip || test==AtLimit || test==Late,hz,970+test);
        check(!grd::n && !grd::armed,"no extra pressure charges in Realism");
    }
    mounted::active=false;g_parryImpact=timing;
    std::memset(enemies[0],0,sizeof enemies[0]);std::memset(ai[0],0,sizeof ai[0]);
    std::memset(comps[0],0,sizeof comps[0]);install();
}
// Replay the four attack IDs, gaps and delivery intervals of the last
// dual-sword combo. The prop transforms between polls are reconstructed.
// Supply the native receipt and run its normal block callback on the first
// slash. All following damage records go through HitProc.
static void pairedGuardSequence(int hz){
    constexpr u64 first=0x5aaff71d1cecac23ull;
    const int timing=g_parryImpact;g_parryImpact=1;
    for(float side:{-1.f,1.f})for(bool pull:{false,true}){
        mounted::active=false;
        reset();
        const u64 epoch=uptime+400;
        const float a=84.1f*.01745329252f,c=cosf(a),s=sinf(a);
        const float drop=sqrtf(17.7f*17.7f-12.8f*12.8f);
        // Tilt the player's blade 5.9 degrees so its crossing with the
        // fixture's horizontal mounted blade is 84.1 degrees.
        auto sample=[&](int ms,u64 key,float y,float z){
            uptime=epoch+ms;
            const u64 tick=++g_simTicks;
            const blade_contact::Stamp stamp{{(uintptr_t)hero,fp::rigEpoch.load(),655},tick,tick,
                int64_t(uptime+7000)*1000000,g_renderEpoch.load(),g_consumedLocalOrigin.load(),0};
            const float datum[]={63.5f,side*.5f,117.6f},back[]={-c,0,-s},tip[]={63.5f+76*c,side*.5f,117.6f+76*s};
            const auto chain=publishAdultBlade(stamp,datum,back,0,28.907f);
            publishAdultParryMotion(stamp,{datum[0],datum[1],datum[2]-160},{tip[0],tip[1],tip[2]-160},chain);
            outcomeZoneStep(datum,tip);
            mounted::equip(key,-64.f,side*(.5f+y),117.6f+z,true,175.f,148.f);
        };
        for(int k=-hz/3;k<0;++k)sample(int(llround(k*1.e3/hz)),first,30,0);
        sample(0,first,3.5f,-11);
        expect(9,"held guard intercepts first mounted slash",0,first);
        nativeDefenseEvidence(reg[0],9,uptime,"offline");
        grd::onBlock(reg[0],first,"fixture");
        check(!grd::n && !grd::armed,"no strain on the first defense");
        begin();const auto middle=first+1;
        sample(296,middle,41.1f,24);ask(0,middle);
        sample(343,middle,9.5f,21);expect(9,"early crossing is an offer only",0,middle);
        sample(375,middle,12.7f,18);ask(0,middle);
        sample(421,middle,33.f,15);ask(0,middle);
        sample(562,middle,86.4f,13);ask(0,middle);
        sample(625,middle,sqrtf(23.9f*23.9f-drop*drop),-drop);ask(0,middle);
        sample(640,middle,pull?50.f:12.8f,-drop);
        const auto live=adultIntercept(reg[0],middle,uptime);
        check(live.weaponKnown && fabsf(live.opposing.guard.x-98.f)<.01f,"mounted main weapon resolved");
        if(!pull)check(live.junction && fabsf(live.gapCm-17.7f)<.05f && fabsf(live.hiltGapCm-12.8f)<.05f,
                       "last slash gaps are represented by live mounted steel");
        receive(!pull,hz,950+int(pull));
        check(!grd::n && !grd::armed,"no strain after a covered or missed junction");
        begin();const auto third=first+2;
        sample(812,third,65.f,8);ask(0,third);
        sample(1187,third,9.3f,-8);
        expect(9,"Realism covers a third slash after either one or two valid blocks",0,third);
        if(pull){nativeDefenseEvidence(reg[0],9,uptime,"offline");grd::onBlock(reg[0],third,"fixture");}
        else receive(true,hz,952);
        begin();const auto fourth=first+3;
        sample(1375,fourth,65.f,10);ask(0,fourth);
        sample(1812,fourth,17.7f,19);ask(0,fourth);
        sample(1828,fourth,3.9f,19);ask(0,fourth);
        receive(true,hz,954+int(pull));
        check(!grd::brkAt && !grd::n && !grd::armed,"fourth covered slash never spends the guard in Realism");
    }
    mounted::active=false;g_parryImpact=timing;
    std::memset(enemies[0],0,sizeof enemies[0]);std::memset(ai[0],0,sizeof ai[0]);
    std::memset(comps[0],0,sizeof comps[0]);install();
}
#endif

// Only a known, transverse weapon at the physical grip can use the hilt.
// Keep ordinary, perfect, tagging, stance and HitProc behavior independent.
static void hiltGuard(int hz){
    enum Scenario { Held, Ordinary, Perfect, Blue, BlueStill, Red, Parallel, Missing,
                    Withdraw, Turn, Stale, Changed, Spent, Disabled, OffTarget, Past, LateSpent, Duplicate, Counted };
    for(int mode=Held;mode<=Counted;++mode){
        reset();
        const bool moving=mode==Ordinary || mode==Perfect || mode==Blue || mode==Red;
        const u64 center=uptime+400;
        const auto sample=[&](int k,float y=0.f){
            const int64_t ns=llround(k*1.e9/hz);
            uptime=center+llround(ns*1.e-6);
            const u64 tick=++g_simTicks;
            const blade_contact::Stamp stamp{{(uintptr_t)hero,fp::rigEpoch.load(),655},tick,tick,
                int64_t(center+7000)*1000000+ns,g_renderEpoch.load(),g_consumedLocalOrigin.load(),0};
            const float z=123+(moving?.45f*fminf(fmaxf(-ns*1.e-6f,0),mode==Perfect?95.f:170.f):0);
            // A 17.5 cm rail-to-guard offset, 9 cm wrist setback and
            // 24.9 cm hilt. The attack is 18 cm behind the guard.
            const float datum[]={48,y+35.5f,z},back[]={0,-1,0},tip[]={48,y+94,z};
            const float physical=mode==Disabled?0.f:24.9f+(k%2)*.001f;
            const auto chain=publishAdultBlade(stamp,datum,back,17.5f,physical);
            const float head[]={0,1.60f,0},grip[]={.48f,z*.01f,-(y+9)*.01f},q[]={0,0,0,1};
            publishAdultParryMotion(stamp,atk::relativeGrip(grip,head),
                                    atk::relativeTip(grip,q,head,85),chain);
            if(qpcMs()-xtAt>=8){
                xtAt=qpcMs();
                auto &point=xt[xtW];point.ms=xtAt;
                for(int i=0;i<3;++i)point.hp[i]=point.p[i]=grip[i];
                point.p[2]-=.85f;xtW=(xtW+1)%64;if(xtN<64)++xtN;
            }
            outcomeZoneStep(datum,tip);
        };
        for(int i=-hz/3;i<=0;++i)sample(i);
        if(mode==Missing)weaponKnown=false;
        if(mode==Turn)++vrin::turnSeq;
        if(mode==Stale)uptime+=110;
        if(mode==Changed)++g_renderEpoch;
        if(mode==Blue || mode==BlueStill)native.eligibility=1;
        if(mode==Red)native.unblockable=native.unparryable=true;
        if(mode==Parallel){from={48,-42,123};to={48,14,123};}
        if(mode==OffTarget)vrin::headYawNow=60;
        if(mode==Past)from.y=to.y=-12;
        if(mode==Spent || mode==LateSpent){grd::armed=true;grd::lastAt=uptime;}
        if(mode==LateSpent)from.z=to.z=194;
        const int timing=g_parryImpact;
        if(mode==Counted){
            g_parryImpact=0;
            grd::n=1;grd::lastAt=uptime-175;grd::lastAtt=reg[0];grd::lastAtk=632;
        }
        const int expected=mode==Ordinary || mode==Blue?10:mode==Perfect?11:
                          mode==Held || mode==Withdraw || mode==Duplicate || mode==Counted || mode==Spent?9:0;
        expect(expected,"physical hilt uses existing defense grades and eligibility");
        check(!proof().impact,"a hilt proposal is not a native receipt");
        if(mode==Duplicate)expect(9,"repeated hilt query is stable");
        if(mode==Withdraw)sample(1,60);
        if(mode==LateSpent)from.z=to.z=123;
        if(mode!=Ordinary && mode!=Perfect && mode!=Blue)
            receive(mode==Held || mode==Duplicate || mode==Counted || mode==Spent || mode==LateSpent,hz,600+mode);
        if(mode==Counted){
            check(!grd::armed && grd::n==1,"hilt block leaves an existing count untouched in Realism");
            begin(0,2);sample(1);
            expect(9,"a later held guard stays valid after the second block",0,8);
        }
        g_parryImpact=timing;
    }
}

// Native callbacks can stop between an outstretched intercept and the
// eventual damage record. This uses the real per-tick guard publication,
// ownership ledger, native outcome hook, and HitProc fallback.
static void lateralGuard(int hz){
    enum Scenario { Blade, Hilt, Level, Still, Behind, Flip, Changed, Other, Withdraw,
                    Unseen, Blue, Red, Missing, Expired, Broken, NewAttack, NoStroke };
    for(int sign:{-1,1})for(int mode=Blade;mode<=NoStroke;++mode){
        reset();
        const u64 start=uptime+900;
        const int duration=mode==Expired?565:325;
        bool offered=false;
        for(int k=0,t=-1;t<duration;++k){
            t=int(llround(1000.*k/hz));if(t>duration)t=duration;
            uptime=start+t;
            const u64 tick=++g_simTicks;
            const blade_contact::Stamp s{{(uintptr_t)hero,fp::rigEpoch.load(),655},tick,tick,
                int64_t(uptime+7000)*1000000,g_renderEpoch.load(),g_consumedLocalOrigin.load(),0};
            const float y=sign*(mode==Level?48.f:78.f),x=mode==Behind?-8.f:mode==Level?5.f:48.f;
            const float height=mode==Hilt?140.f:84.f;
            const float pull=mode==Withdraw && t>=150 && t<=225?30.f:0.f;
            const float datum[]={x,y+pull,height+17.5f},axis[]={0,0,-1},tip[]={x,y+pull,height+76};
            const auto chain=publishAdultBlade(s,datum,axis,17.5f,24.9f);
            publishAdultParryMotion(s,{x,y+pull,height-169},{x,y+pull,height-84},chain);
            outcomeZoneStep(datum,tip);
            const float edge=mode==Still?0:45-fminf(112,.5f*t);
            from={126,y+sign*edge,123};to={-18,y+sign*edge,123};
            if(mode==Blue)native.eligibility=1;
            if(mode==Red)native.unblockable=native.unparryable=true;
            if(t<=120){
                const int code=ask();
                check(!code || code==9,"held lateral crossing cannot earn a parry");
                offered|=code==9;
            }
        }
        if(mode==Flip)std::swap(from,to);
        if(mode==Changed)++g_consumedLocalOrigin;
        if(mode==NewAttack)begin(0,1);
        if(mode==Other){vrin::headYawNow=34;g_lastSwingAt=uptime-20;}
        if(mode==Unseen)vrin::headYawNow=46;
        if(mode==Missing)weaponKnown=false;
        if(mode==Broken){grd::brkAt=uptime;grd::brkAtt=reg[0];}
        if(mode==NoStroke)++*(u32*)(comps[0]+0x650);
        check(offered==(mode!=Still && mode!=Behind && mode!=Red && mode!=Blue),
              "lateral guard needs own moving weapon and valid attack");
        receive(mode<=Level || mode==Broken,hz,700+mode,duration);
    }
}

// The final 3 cm of visible steel can still cover the body. Keep the
// allowance out of parry grading and never extend either endpoint.
static void closeGuard(int hz) {
    enum Scenario { Hilt, Tip, Spear, Withdrawn, Gap, PastTip, Side, TooClose, Low, Parallel, AlongLine,
                    Other, View, Blue, Red, NoBlade, Last=NoBlade };
    for(int mode=Hilt;mode<=Last;++mode){
        reset();ready();
        const float side=(mode==Side?0.f:mode==Hilt?36.f:-36.f);
        const auto hold=[&](int n) {
            const u64 tick=++g_simTicks;
            uptime+=llround(1e3*n/hz)-llround(1e3*(n-1)/hz);
            const blade_contact::Stamp stamp{{(uintptr_t)hero,fp::rigEpoch.load(),655},tick,tick,
                int64_t(uptime+7000)*1000000,g_renderEpoch.load(),g_consumedLocalOrigin.load(),0};
            const float z=mode==Low?35.f:123.f;
            const float datum[]={mode==TooClose?7.f:48.f,side-38.f,z};
            const float back[]={0,-1,0},end[]={datum[0],side+38.f,z};
            const auto chain=publishAdultBlade(stamp,datum,back,0);
            publishAdultParryMotion(stamp,{48,side-38,z-160},{48,side+38,z-160},chain);
            outcomeZoneStep(datum,end);
            bladeHistAt=qpcMs();
        };
        for(int k=1;k<=hz/4+1;++k)hold(k);
        const float xx=mode==TooClose?7:48;
        const float yy=mode==PastTip?4:mode==Side?37:0;
        const float zz=mode==Gap?133:mode==Low?43:131;
        from={xx+64,yy,zz};to={xx-28,yy,zz};
        if(mode==AlongLine){
            frame(123,0,true);from={50,-48,131};to={50,44,131};
        }
        if(mode==Parallel){from={xx,42,zz};to={xx,-44,zz};}
        if(mode==Spear){from.x=xx+168;to.x=xx;}
        if(mode==Other){vrin::headYawNow=34;g_lastSwingAt=uptime-20;}
        if(mode==View)vrin::headYawNow=46;
        if(mode==Blue)native.eligibility=1;
        if(mode==Red)native.unblockable=native.unparryable=true;
        if(mode==NoBlade)weaponKnown=false;
        const bool held=mode<=Withdrawn;
        expect(held?9:0,"stationary close guard cannot grant a parry");
        if(mode==Withdrawn)frame(123,96);
        receive(held && mode!=Withdrawn,hz,300+mode);
    }
}


// A Classic grip hit can be far from its chest line and behind the
// short rail-to-tip segment used by its general clash and hold passes.
// Exercise the physical hilt without extending either legacy segment.
static void classicGrip(int hz){
    enum Scenario { Held, Ordinary, Perfect, Blue, BlueStill, Red, Parallel, Past,
                    Outside, Behind, Unknown, Turn, Epoch, Stale, Disabled, Lost,
                    Spent, SpentFallback, Rear, Other, Sheath, Young, Early, Radius };
    combat_style::useClassic=true;
    for(int sign:{-1,1})for(int mode=Held;mode<=Radius;++mode){
        reset();
        const bool moving=mode==Ordinary || mode==Perfect || mode==Blue ||
                          mode==SpentFallback || mode==Early;
        const u64 center=uptime+550;
        const float x=mode==Behind?-12.f:46.f,y=sign*(mode==Outside?115.f:59.f);
        const auto sample=[&](int k){
            const int64_t ns=llround(k*1.e9/hz);
            uptime=center+llround(ns*1.e-6);
            const u64 tick=++g_simTicks;
            const blade_contact::Stamp stamp{{(uintptr_t)hero,fp::rigEpoch.load(),655},tick,tick,
                int64_t(center+7000)*1000000+ns,g_renderEpoch.load(),g_consumedLocalOrigin.load(),0};
            const float lift=moving?.45f*fminf(fmaxf(-ns*1.e-6f,0),mode==Perfect?95.f:170.f):0;
            const float datum[]={x,y,158.5f+lift},axis[]={0,0,-1},tip[]={x,y,191.f+lift};
            for(int i=0;i<3;++i){g_bA[i]=datum[i];g_bB[i]=tip[i];}
            g_bAt=uptime;
            if(qpcMs()-bladeHistAt>=8){
                bladeHistAt=qpcMs();
                bladeHist.push({x,y,datum[2]-30.f},{x,y,tip[2]+12.f},bladeHistAt);
            }
            publishAdultBlade(stamp,datum,axis,17.5f,mode==Disabled?0.f:24.9f);
            if(qpcMs()-xtAt>=8){
                xtAt=qpcMs();auto &p=xt[xtW];p.ms=xtAt;
                p.hp[0]=p.p[0]=x*.01f;p.hp[1]=p.p[1]=y*.01f;
                p.hp[2]=(132.f+lift)*.01f;p.p[2]=(217.f+lift)*.01f;
                xtW=(xtW+1)%64;if(xtN<64)++xtN;
            }
            outcomeZoneStep(datum,tip);
        };
        for(int k=-hz/3;k<=0;++k)sample(k);
        from={112,y,123};to={20,y,123};
        if(mode==Blue || mode==BlueStill)native.eligibility=1;
        if(mode==Red)native.unblockable=native.unparryable=true;
        if(mode==Parallel){from={x,y,79};to={x,y,129};}
        if(mode==Past)from.z=to.z=111;
        if(mode==Behind)to.x=-18;
        if(mode==Unknown)weaponKnown=false;
        if(mode==Turn)++vrin::turnSeq;
        if(mode==Epoch)++g_renderEpoch;
        if(mode==Stale)uptime+=110;
        if(mode==Lost)publishAdultBlade({},nullptr,nullptr,0);
        if(mode==Spent || mode==SpentFallback){grd::armed=true;grd::lastAt=uptime;}
        if(mode==SpentFallback)native.support=1u<<9;
        if(mode==Rear)vrin::headYawNow=46;
        if(mode==Other){vrin::headYawNow=34;g_lastSwingAt=uptime-20;}
        if(mode==Sheath)g_vrKatanaDrawn=0;
        if(mode==Young)fp::rigKind=634;
        if(mode==Early){icpt::trk.moving=true;icpt::trk.moveStart=uptime-550;}
        if(mode==Radius)from.y=to.y=y+sign*10.5f;
        const int expected=mode==Ordinary || mode==Blue?10:mode==Perfect?11:
                           mode==Held || mode==Early?9:0;
        const int got=ask();
        if(got!=expected)std::fprintf(stderr,"Classic hilt %d Hz mode %d expected %d got %d. ",hz,mode,expected,got);
        check(got==expected,"lower hilt uses Classic grades, angle, target and eligibility");
        check(!proof().impact,"a Classic hilt proposal cannot mint a native receipt");
        if(mode==Held)expect(9,"repeated Classic guard remains a block");
        ++cases;
    }
    combat_style::useClassic=false;
}

// Same hand, newer enemy animation. The enemy enters and leaves the
// covered strip between a repeated poll and HitProc. Only a coherent,
// fast inward crossing while the arm stays extended can rescue the block.
static void heldSample(int hz){
    enum Scenario { Blade, Hilt, Short, Long, Faster, Next, Away, Behind, Outside, Past,
                    Jump, Clock, Spent, SpentNext, Epoch, Owner, Other, Rear, Flip, Unknown, Blue, Red };
    for(int sign:{-1,1})for(int mode=Blade;mode<=Red;++mode){
        reset();
        const int dt=int(llround(1000./hz));
        const float y=sign*(mode==Short?66.f:mode==Long?93.f:mode==Outside?101.f:78.f);
        const float x=mode==Behind?-8.f:mode==Short?22.f:mode==Long?70.f:46.f;
        const float z=mode==Hilt?141.f:86.f;
        const float datum[]={x,y,z+17.5f},axis[]={0,0,-1},tip[]={x,y,z+76};
        const auto publish=[&](){
            const u64 tick=++g_simTicks;
            const blade_contact::Stamp s{{(uintptr_t)hero,fp::rigEpoch.load(),655},tick,tick,
                int64_t(uptime+7000)*1000000,g_renderEpoch.load(),g_consumedLocalOrigin.load(),0};
            const auto chain=publishAdultBlade(s,datum,axis,17.5f,24.9f);
            publishAdultParryMotion(s,{x,y,z-169},{x,y,z-84},chain);
            outcomeZoneStep(datum,tip);
        };
        publish();
        const float v=mode==Away?-1.f:1.f;
        const float start=mode==Jump?62.f:mode==Faster?fminf(54.f,dt*1.55f):10.f;
        from={125,y+sign*v*start,123};to={mode==Past?x+10.f:-22.f,from.y,123};
        if(mode==Blue)native.eligibility=1;
        if(mode==Red)native.unblockable=native.unparryable=true;
        expect(0,"held flank must see the incoming weapon first");
        expect(0,"a repeated sample cannot create guard coverage");
        if(mode!=Clock)uptime+=mode==Jump?4:dt;
        if(mode==Next || mode==SpentNext)publish();
        from.y=to.y=y-sign*v*(mode==Faster?fminf(16.f,1.45f*dt):3.f);
        if(mode==Spent || mode==SpentNext){grd::armed=true;grd::lastAt=uptime;}
        if(mode==Epoch)++g_consumedLocalOrigin;
        if(mode==Owner)++*(u32*)(comps[0]+0x650);
        if(mode==Other){vrin::headYawNow=34;g_lastSwingAt=uptime-20;}
        if(mode==Rear)vrin::headYawNow=46;
        if(mode==Flip)std::swap(from,to);
        if(mode==Unknown)weaponKnown=false;
        receive(mode<=Next || mode==Spent || mode==SpentNext,hz,800+mode,dt);
    }
}

// Replay the curved approach through native outcomes in both styles.
// The legacy chest line and its independent live segment both miss.
static void gripArc(int hz){
    enum Scenario { Into, Reverse, Past, Blue, Red, Lost, Other, Sheath };
    for(bool old:{false,true})for(int sign:{-1,1})for(float reach:{32.f,74.f})
    for(int mode=Into;mode<=Sheath;++mode){
        reset();combat_style::useClassic=old;
        const u64 start=uptime+300;
        const float y=sign*78.f;
        const int contact=117+int(llround(470./hz));
        bool offered=false;
        for(int k=0,ms=0;ms<contact+25;++k){
            ms=int(llround(k*1000./hz));
            uptime=start+ms;
            const u64 tick=++g_simTicks;
            const blade_contact::Stamp s{{(uintptr_t)hero,fp::rigEpoch.load(),655},tick,tick,
                int64_t(uptime+7000)*1000000,g_renderEpoch.load(),g_consumedLocalOrigin.load(),0};
            const float datum[]={reach,y,158.5f},axis[]={0,0,-1},tip[]={reach,y,191};
            for(int i=0;i<3;++i){g_bA[i]=datum[i];g_bB[i]=tip[i];}
            g_bAt=uptime;
            if(qpcMs()-bladeHistAt>=8){
                bladeHistAt=qpcMs();
                bladeHist.push({reach,y,128.5f},{reach,y,203},bladeHistAt);
            }
            const auto chain=publishAdultBlade(s,datum,axis,17.5f,mode==Lost?0.f:24.9f);
            if(!old)publishAdultParryMotion(s,{reach,y,-28},{reach,y,57},chain);
            outcomeZoneStep(datum,tip);
            const float angle=atan2f(78,112-reach)+(contact-ms)*(mode==Reverse?-.005f:.005f);
            const float z=mode==Past?110.f:123.f;
            from={112,0,z};to={112-128*cosf(angle),sign*128*sinf(angle),z};
            if(mode==Blue)native.eligibility=1;
            if(mode==Red)native.unblockable=native.unparryable=true;
            if(mode==Other){vrin::headYawNow=34;g_lastSwingAt=uptime-20;}
            if(mode==Sheath)g_vrKatanaDrawn=0;
            const int code=ask();
            check(!code || code==9,"an intercepted arc on a stationary grip cannot earn a parry");
            offered|=code==9;
        }
        if(offered!=(mode==Into))std::fprintf(stderr,"Grip arc %d Hz classic %d reach %.0f mode %d. ",hz,old,reach,mode);
        check(offered==(mode==Into),"both styles require a real inward physical grip crossing");
        ++cases;
    }
    combat_style::useClassic=false;
}

// The game can resolve a weapon pose between several candidate queries
// and damage in one controller sample. Confirmation must see the current
// steel without bridging an old miss to a new one.
static void finalPose(int hz) {
    enum Scenario { Far, Retry, Near, Side, Yaw, Other, XRay, Stale, Tilt, Replaced, Spent, Unknown,
                    Sheathed, Blue, Red, Last=Red };
    for(int mode=Far;mode<=Last;++mode){
        Clip clip(hz,Body,true,2,true);
        ++g_renderEpoch;
        begin(0,2);
        clip.sample(llround(1.e9/hz),false);
        if(mode==Blue)native.eligibility=1;
        if(mode==Red)native.unblockable=native.unparryable=true;
        from.z=to.z=mode==Retry?152.f:169.f;
        expect(0,"miss before the enemy animation updates");
        expect(0,"repeated miss with the same tracker sample");
        from.z=to.z=123.f;
        if(mode==Near)from.z=to.z=131.f;
        if(mode==Side)from.y=to.y=35.f;
        if(mode==Yaw)vrin::headYawNow=46.f;
        if(mode==Other){vrin::headYawNow=34.f;g_lastSwingAt=uptime-20;from.z=to.z=131.f;}
        if(mode==XRay)from.z=to.z=77.f;
        if(mode==Stale)uptime+=66;
        if(mode==Tilt){from={48,-25,123};to={48,69,123};}
        if(mode==Replaced)++*(u32*)(comps[0]+0x650);
        if(mode==Spent){grd::brkAt=uptime;grd::brkAtt=reg[0];}
        if(mode==Unknown)weaponKnown=false;
        if(mode==Sheathed)g_vrKatanaDrawn=0;
        receive(mode<=Near || mode==Spent,hz,400+mode);
    }
}

// A second attacker enters while one actor already owns a confirmed
// block or parry. The final-pose guard cannot transfer that receipt.
static void competingReceipt(int hz) {
    enum Shape { Exact, Margin, Edge, Beside, Past };
    for(int receipt:{9,10,11})for(bool swinging:{false,true})
    for(float yaw:{0.f,16.f,34.f,45.f,46.f})for(int mode=Exact;mode<=Past;++mode){
        reset();
        const float side=mode==Edge?36.f:0.f;
        for(int n=0;n<15;++n)frame(123,side);
        begin(1,2);ask(1);commit(receipt,1);
        const auto previous=proof(1);
        const auto wasPlain=confirmedPlainAt(reg[1],uptime);
        const auto wasPerfect=perfectGuardAllowed(reg[1],uptime);
        const auto wasBonus=perfectDamageMultiplier(reg[1],uptime);
        const auto priorReceipt=[]{
            return observedAttacks.committed.latest(reg[1],fp::rigEpoch.load(),regGen[1],regBornAt[1],uptime);
        };
        const auto old=priorReceipt();
        check(previous.impact && old.outcome==receipt,"independent attack receipt must exist");
        // frame() adds 16 ms. Schedule its poll one real sample later.
        uptime=uptime-16+llround(1.e3/hz);
        frame(123,side);
        from.z=to.z=169;
        expect(0,"first miss before animation update");
        expect(0,"second miss on the same sample");
        vrin::headYawNow=yaw;
        if(swinging)g_lastSwingAt=uptime-20;
        from.z=to.z=(mode==Margin || mode==Edge)?131.f:123.f;
        if(mode==Beside)from.y=to.y=37;
        if(mode==Past)from.y=to.y=41;
        // At 34 and 45 degrees the other enemy (bearing 26.565) is
        // clearly nearer the player's gaze. At 46 we reject either fit.
        const bool contested=swinging && yaw>=34;
        const bool expected=yaw<=45 && (mode==Exact || (!contested && (mode==Margin || mode==Edge)));
        receive(expected,hz,500+mode);
        const auto after=proof(1);
        const auto other=priorReceipt();
        check(other.outcome==old.outcome && old.at==other.at && after.impact==previous.impact &&
              after.perfect==previous.perfect && after.plain==previous.plain,
              "guard must not overwrite the other enemy's post-parry protection");
        check(wasPlain==confirmedPlainAt(reg[1],uptime) && wasPerfect==perfectGuardAllowed(reg[1],uptime) &&
              wasBonus==perfectDamageMultiplier(reg[1],uptime),"ordinary/perfect ownership preserved");
        check(!proof(0).impact && !confirmedPlainAt(reg[0],uptime) && !perfectGuardAllowed(reg[0],uptime) &&
              perfectDamageMultiplier(reg[0],uptime)==1.f,"guard has not committed any parry or bonus");
    }
}

static void targets(int hz,bool competing,Path path){
    enum Scenario { Unknown, Windup, Strike, Margin, Side, Unseen, Blue, Red,
                    Sheathed, StalePose, MissingStart, OldStart, Proxy, Reused, NewAttack };
    for(int mode=Unknown;mode<=NewAttack;++mode){
        const int phase=mode==Unknown?0:mode==Windup?1:2;
        Clip clip(hz,path,true,phase,true);
        if(phase==2)ph[0].strikeAt=uptime-115;
        vrin::headYawNow=competing?34:0;
        g_lastSwingAt=uptime-20;
        switch(mode){
            case Margin:from.z=to.z=129;break;
            case Side:from.y=to.y=35;break;
            case Unseen:vrin::headYawNow=46;break;
            case Blue:native.eligibility=1;break;
            case Red:native.unblockable=native.unparryable=true;break;
            case Sheathed:g_vrKatanaDrawn=0;break;
            case MissingStart:ph[0].strikeAt=0;break;
            case OldStart:ph[0].strikeAt=uptime-401;break;
            case Proxy:weaponKnown=false;break;
        }
        clip.sample(llround(1.e9/hz),false);
        if(mode==StalePose)++g_renderEpoch;
        const int offer=ask();
        if(mode==Reused)++*(u32*)(comps[0]+0x650);
        if(mode==NewAttack)begin(0,1);
        const bool imprecise=mode==Margin || mode==Side || mode==Proxy;
        const bool untimed=mode==Unknown || mode==Windup || mode==MissingStart || mode==OldStart;
        if(competing && (untimed || imprecise || mode==Unseen))
            check(offer==0,"another apparent target requires a measured imminent intercept");
        // Damage proves arrival. It cannot resurrect a missing weapon in
        // the competing case or an invalid attack/pose for either case.
        receive(untimed || mode==Strike || (!competing && imprecise),hz,mode);
    }
}

static void delayed(int hz,bool competing,Path path){
    enum Scenario { Advance, Flat, Retreat, Stale, Recenter, NewAttack, Reused };
    for(bool vertical:{false,true})for(int delay:{0,16,27,44,64,88,100,101,130,250,319}){
        for(int mode=Advance;mode<=Reused;++mode){
            Clip clip(hz,path,true,2,true);
            ph[0].strikeAt=uptime-115;
            vrin::headYawNow=competing?34:0;
            g_lastSwingAt=uptime-20;
            expect(path==Body?9:path==Down?10:11,"held, moving and perfect grades before damage");
            for(int k=1,t=0;t<delay;++k){
                t=int(llround(k*1000./hz));
                if(t>delay)t=delay;
                clip.sample(1000000ll*t,false);
                if(t==delay && mode==Recenter)++g_consumedLocalOrigin;
            }
            if(delay){
                const float advance=mode==Flat?0:mode==Retreat?-20:20;
                from.x-=advance;to.x-=advance;
                if(vertical)from.z=to.z=151;
                else from.y=to.y=66;
            }
            if(mode==Stale)++g_renderEpoch;
            if(mode==NewAttack)begin(0,1);
            if(mode==Reused)++*(u32*)(comps[0]+0x650);
            // At <=100 ms the single-target blade sweep can independently
            // find the guard before a withdrawal. Keep that policy intact.
            // Above the guard, 10 cm of the 28 cm sweep is within
            // measured range. A 60 ms allowance lasts 84 ms with 7
            // samples (retreat), 90 ms with 6 (flat). Across the 76 cm
            // blade, part of the sweep remains close for the full 100.
            const int limit=!vertical?100:mode==Retreat?84:90;
            const bool sweep=(mode==Flat || mode==Retreat) &&
                             (!delay || (!competing && delay<=limit));
            receive(mode==Advance || sweep || (!delay && mode==Recenter),hz,mode,delay);
        }
    }
}


// The enemy's blade can slide over Jin's katana while following through.
// An intermediate side observation must not erase the earlier central
// collision or refresh it after loss of tracking, withdrawal or a new swing.
static void slide(int hz,bool competing,Path path){
    enum Scenario { Advance, Static, Retreat, BackOut, OffCenter, Interrupted,
                    Recenter, Reused, NewAttack, Blue, Red, Stale, Expired, Unseen,
                    WeaponFlip, Sheathed, Standoff, GuardBreak, Withdraw, SlowRetreat, Glance };
    for(int polls:{2,5,9})for(int mode=Advance;mode<=Glance;++mode){
        const int delay=mode==Expired?950:270;
        Clip clip(hz,path,true,2,true);
        ph[0].strikeAt=uptime-115;
        vrin::headYawNow=competing?34:0;
        g_lastSwingAt=uptime-20;
        if(mode==OffCenter){from.y=to.y=35.f;++g_renderEpoch;clip.sample(0,false);}
        if(mode==Blue)native.eligibility=1;
        if(mode==Red)native.unblockable=native.unparryable=true;
        const int initial=ask();
        if(mode==Advance)check(initial==(path==Body?9:path==Down?10:11),"grade at central steel");
        int polled=0;
        for(int k=1,t=0;t<delay;++k){
            t=int(llround(k*1000./hz));if(t>delay)t=delay;
            if(mode==Interrupted && t>=170 && t<=223){++g_simTicks;continue;}
            if(mode==Withdraw && t>=170 && t<=223){
                uptime=clip.center+t-16;
                frame(170);
            } else clip.sample(1000000ll*t,false);
            const float a=float(t)/delay;
            float advance=mode==Static?0:mode==Retreat?-20:20*a;
            if(mode==BackOut)advance=t<delay?32*a:4;
            if(mode==SlowRetreat)advance=a<=.62f?48.f*a:30.f-27.f*(a-.62f);
            from.x=112-advance;to.x=20-advance;
            from.y=to.y=mode==OffCenter?35+31*a:66*a;
            if(mode==Glance && t>=170 && t<=223){
                from={48,-35,123};to={48,56,123};
                ask();
            }
            if(t<delay && t>=delay*(polled+1)/(polls+1)){
                ++polled;
                ask();
            }
        }
        switch(mode){
            case Recenter:++g_consumedLocalOrigin;break;
            case Reused:++*(u32*)(comps[0]+0x650);break;
            case NewAttack:begin(0,1);break;
            case Stale:++g_renderEpoch;break;
            case Unseen:vrin::headYawNow=46;break;
            case WeaponFlip:std::swap(from,to);break;
            case Sheathed:g_vrKatanaDrawn=0;break;
            case Standoff:g_mythStandoff=1;break;
            case GuardBreak:grd::brkAt=uptime;grd::brkAtt=reg[0];break;
        }
        receive(mode==Advance || mode==GuardBreak,hz,100+mode,delay);
    }
}


// E004.2, 2:09.093 / .109 accepted two 11s, then the weighted hilt
// reset. Contact was still asking at .187. HitProc delivered 87.5 damage
// at .328. Use the observed times and gaps with synthetic trajectories.
// Query logging is capped, so test a final poll on the same pose too.
static void separatedImpact(int hz){
    const u64 key=0x106e482002d3befcull;
    const auto priorLead=icpt::leadMs;
    const auto priorGrace=guardPoseGraceMs;
    icpt::leadMs=245;guardPoseGraceMs=120;
    enum Scenario { Logged, ExtraPolls, Plain, RecentSwing, Held, Rejected, Revoked, NotPolled,
                    NoDraw, StalePose, NewActor, NewComponent, NewInstance, NewWindup, Other,
                    Recenter, Turn, OffAxis, Bystander, Expired, PhaseEnd, NoRole, NoDamage,
                    ChangedAttack, NoTracking, Broken, Spent, Reentered, Red, Blue,
                    SignedBlock, SignedPlain, SignedPerfect, Unknown, Declined, Replaced, Last=Replaced };
    for(int variant=Logged;variant<=Last;++variant){
        const int startErrors=errors;
        reset(1);
        Clip clip{};clip.rate=hz;clip.center=uptime+422;clip.zOffset=35;
        clip.path=variant==Held?Stop:Late;
        if(variant==Plain)native.support&=~(1u<<11);
        if(variant==Rejected)native.choice=4;
        for(int dt=-313;dt<-188;dt+=16)clip.sample(dt*1000000ll,false);
        for(int dt:{-188,-172,-156,-140,-125,-109,-94,-78,-63,-47,-31,-16,0}){
            clip.sample(dt*1000000ll,false);
            if(dt==-188)begin(0,1);
            from.x=110;to.x=18;
            from.z=to.z=dt==-16?154.6f:dt==0?154.f:90.f;
            if(dt==-188 || dt==-156 || dt==-78)ask(0,key);
            if(dt==-16 || dt==0)expect(variant==Plain?10:variant==Held?9:11,
                                        "native grade before the hilt reset",0,key);
        }
        const auto perfectAt=ppFirst.load();
        for(int dt:{16,31,47,62,78}){
            uptime=clip.center+dt-16;
            const float z=dt==78?65.6f:112.f;
            frame(z);
            from.z=to.z=z+(dt==16?62.5f:dt==31?86.f:dt==78?141.3f:83.9f);
            if(dt==47 && variant==RecentSwing)g_lastSwingAt=uptime;
            if(dt==78){
                if(variant==Revoked)native.choice=4;
                if(variant==Red)native.unparryable=native.unblockable=true;
                if(variant==Blue)native.eligibility=1;
                if(variant==Declined)native.eligibility=-1;
                if(variant==Unknown)native.support=0;
            }
            if(variant!=NotPolled && (dt==16 || dt==31 || dt==78 || (dt==47 && variant==ExtraPolls))){
                const int offer=ask(0,key);
                if(variant<=RecentSwing)check(offer==(variant==Plain?10:11),"same accepted separated defense");
            }
        }
        if(variant==Reentered){from.z=to.z=112;frame();ask(0,key);}
        const int due=variant==Expired?225:219;
        for(int elapsed=int(uptime-clip.center);elapsed<due;){
            elapsed=std::min(due,elapsed+int(llround(1.e3/hz)));
            uptime=clip.center+elapsed-16;frame(112);
            from.z=to.z=138.2f;
        }
        switch(variant){
            case ExtraPolls:expect(11,"late delivery on the same pose",0,key);break;
            case NoDraw:g_vrKatanaDrawn=0;break;
            case StalePose:uptime+=66;break;
            case NewActor:++regGen[0];break;
            case NewComponent:*(u8**)(ai[0]+0x570)=comps[1];break;
            case NewInstance:++*(u32*)(comps[0]+0x650);break;
            case NewWindup:begin(0,1);break;
            case Recenter:++ctx.theaterRecenter;break;
            case Turn:++vrin::turnSeq;break;
            case OffAxis:vrin::headYawNow=46;break;
            case Bystander:g_lastSwingAt=uptime;vrin::headYawNow=34;break;
            case PhaseEnd:ph[0].st=0;break;
            case NoRole:rolePending=true;break;
            case ChangedAttack:queryAttack(reg[0],key+1,uptime,adultAttackOwner(reg[0],comps[0]));break;
            case NoTracking:weaponKnown=false;break;
            case Broken:grd::brkAtt=reg[0];grd::brkAt=uptime;break;
            case Spent:grd::armed=true;grd::lastAt=uptime;break;
            case SignedBlock:case SignedPlain:case SignedPerfect:
                nativeDefenseEvidence(reg[0],9+variant-SignedBlock,uptime,"offline");break;
            case Replaced:++g_renderEpoch;break;
        }
        alignas(8) u8 rec[0x120]{};
        *(u8**)(rec+0x48)=hero;*(u8**)(rec+0x58)=reg[variant==Other?1:0];
        *(u64*)(rec+0x80)=variant==NoDamage?0:++cases;
        *(float*)(rec+0x98)=120;*(float*)(rec+0xe0)=87.5f;
        bladeHistAt=qpcMs();hybKind=0;
        const bool result=parryTry(rec);
        const bool allowed=variant<=RecentSwing || variant==Broken || variant==Spent;
        check(result==allowed && hybKind==(allowed?4:0) && rdF(rec+0xe0)==(allowed?0.f:87.5f),
              "only one same-attack separated normal guard at HitProc");
        if(variant==Spent)check(!grd::brkAt,"pending Realism delivery ignores stale guard strain");
        if(allowed){
            check(!grd::n && ppFirst.load()==perfectAt && !proof(0,key).impact &&
                !confirmedPerfect(reg[0],uptime) && !confirmedPlainAt(reg[0],uptime) &&
                !perfectGuardAllowed(reg[0],uptime) && perfectDamageMultiplier(reg[0],uptime)==1.f,
                "a guard request neither renews nor confirms a parry");
            *(u64*)(rec+0x80)=++cases;*(float*)(rec+0xe0)=87.5f;
            *(int*)(rec+0x40)=0;hybKind=0;
            check(!parryTry(rec) && !hybKind && !grd::n,"a second damage record cannot inherit the guard");
        }
        rolePending=false;*(u8**)(ai[0]+0x570)=comps[0];
        if(errors!=startErrors)std::fprintf(stderr,"Separated impact variant %d at %d Hz.\n",variant,hz);
    }
    icpt::leadMs=priorLead;guardPoseGraceMs=priorGrace;
}


// The fourth cut at 1:28.812. Match 6.8 cm @ 11 deg, then separated
// queries after 16 and 31 ms. Damage arrived at +47 ms with gap 102.8.
// No native receipt in this branch. Both clock origins are intentional.
static void generalImpact(int hz,float sweep=.45f,bool prior=false) {
    enum Variant { Complete, LastPoll, MidSwing, CastBlue, Red, Refused, NoAcceptance,
        Miss, Early, Recast, Retarget, Drop, Instance, Closed, NoGuard, Expired, Turn,
        Loss, Component, Broken, Other, Ended, Resolved, Frozen, NewRoom, Denied, Stale,
        FirstOnly, Untracked, NoId, Scene, WeaponChanged, NoReaction, Delayed, Combo, HiltReset, NewWeapon, DifferentPass, ShiftedDraw, Cold, NewRole, End };
    const u64 key=0x5aaff71d1cecac26ull;
    for(int v=0;v<End;++v){
        reset(2);
        const int err=errors;
        Clip c{};c.sweep=sweep;c.rate=hz;c.center=uptime+422;c.path=v==Frozen?Stop:Down;
        const float rad=11.f*.01745329252f;
        const float dx=46*sinf(rad),dy=46*cosf(rad);
        for(int k=-int(hz*.39f);k<=0;++k){
            const int64_t ns=llround(k*1.e9/hz);
            const float x=48.f+.08f*(-float(ns)*1.e-6f);
            const float z=123.f-(v==Miss?11.f:6.8f);
            from={x+dx,-dy,z};to={x-dx,dy,z};
            c.sample(ns,false);
            if(k){
                queryAttack(reg[0],key,uptime,adultAttackOwner(reg[0],comps[0]));
                adultIntercept(reg[0],key,uptime);
            }
        }
        if(v==CastBlue)native.eligibility=1;
        if(v==Red)native.unparryable=native.unblockable=true;
        if(v==Refused)native.eligibility=-1;
        if(v==NoAcceptance)native.choice=4;
        if(v==Early){icpt::trk.moving=true;icpt::trk.moveStart=uptime-300;}
        if(v==NoReaction)native.support=1u<<9;
        const int first=ask(0,key);
        if(v<=MidSwing || v==CastBlue)check(first==10,"the moving 11-degree crossing earns an ordinary offer");
        else if(v==Miss || v==Red || v==Early || v==Frozen)check(first!=10 && first!=11,"no unearned redirect");
        if(v==MidSwing)g_lastSwingAt=uptime;
        if(v==Closed)native.choice=4;
        if(v==WeaponChanged)rolePending=true;
        if(v==Denied)native.eligibility=-1;
        for(int dt:{16,31,47}){
            c.zOffset=-fminf(38.f,dt*1.15f);
            from.z=to.z=123.f+c.zOffset+(dt==16?47.6f:dt==31?84.2f:102.8f);
            c.sample(int64_t(dt)*1000000,false);
            if(v!=FirstOnly && (dt<47 || v==LastPoll)){
                const int code=ask(0,key);
                if(v<=MidSwing)check(code==10,"same accepted ordinary grade on separation");
            }
        }
        // The composed guard at 88.250 precedes 88.859 by 609 ms.
        if(prior && v!=NoGuard && v!=Broken){
            grd::n=1;grd::lastAt=uptime-609;grd::lastAtt=reg[0];
            grd::lastAtk=key-1;grd::armed=false;
        }
        if(v==Recast)begin(0,1);
        if(v==Retarget)vrin::headYawNow=49;
        if(v==Drop)g_vrKatanaDrawn=0;
        if(v==Instance)++*(u32*)(comps[0]+0x650);
        if(v==NoGuard){grd::armed=true;grd::lastAt=uptime;}
        if(v==Expired)uptime+=300;
        if(v==Turn)++vrin::turnSeq;
        if(v==Loss)weaponKnown=false;
        if(v==Component)*(u8**)(ai[0]+0x570)=comps[1];
        if(v==Broken){grd::brkAtt=reg[0];grd::brkAt=uptime;}
        if(v==Ended)ph[0].st=0;
        if(v==Resolved)nativeDefenseEvidence(reg[0],10,uptime,"offline");
        if(v==NewRoom)++ctx.theaterRecenter;
        if(v==Stale)uptime+=66;
        if(v==Untracked)publishAdultBlade({},nullptr,nullptr,0);
        if(v==Scene)++g_renderEpoch;
        if(v==Delayed)uptime+=124;
        if(v==HiltReset){frame(42.f);from.z=to.z=145.f;}
        if(v==NewWeapon){native.unparryable=true;native.unblockable=true;ask(0,key);}
        if(v==DifferentPass)++regGen[0];
        if(v==ShiftedDraw){publishAdultBlade({},nullptr,nullptr,0);frame(90.f);}
        if(v==Cold)uptime+=19;
        if(v==NewRole)++fp::rigEpoch;
        if(v==Combo)queryAttack(reg[0],key+1,uptime,adultAttackOwner(reg[0],comps[0]));
        alignas(8) u8 r[0x120]{};
        *(u8**)(r+0x48)=hero;*(u8**)(r+0x58)=reg[v==Other?1:0];
        *(u64*)(r+0x80)=v==NoId?0:++cases;
        *(float*)(r+0x98)=120;*(float*)(r+0xe0)=109.375f;
        bladeHistAt=qpcMs();hybKind=0;
        const bool got=parryTry(r),wanted=v<=MidSwing || v==NoGuard || v==Broken;
        const int savedCount=(prior && v!=NoGuard && v!=Broken)?1:0;
        check(got==wanted && hybKind==(wanted?4:0) && rdF(r+0xe0)==(wanted?0.f:109.375f),
           "only an accepted timed redirect twice on one normal attack can request guard");
        if(wanted){
            check(!proof(0,key).impact && !confirmedPlainAt(reg[0],uptime) &&
                !confirmedPerfect(reg[0],uptime) && perfectDamageMultiplier(reg[0],uptime)==1 &&
                grd::n==savedCount,"no native parry or automatic counter from HitProc");
            *(u64*)(r+0x80)=++cases;*(float*)(r+0xe0)=109.375f;*(int*)(r+0x40)=0;hybKind=0;
            check(!parryTry(r) && hybKind==0 && grd::n==savedCount,"one record only");
        }
        if(err!=errors)std::fprintf(stderr," GVAR %d Hz %d actual %d wanted %d\n",v,hz,got,wanted);
        rolePending=false;*(u8**)(ai[0]+0x570)=comps[0];
    }
}

// .289 owner run, 23420437..23420625: the game took PARRIED on four polls over
// 78 ms, the fast blade carried on through, and the same blow took health at
// +188 ms with the weapons 62 cm apart. 23438734..23438937 is the same with a
// blue attack (+203 ms). separatedImpact covers a parry whose weighted hilt was
// reset by the clash; here nothing resets - one clean, unbroken fast stroke.
// Only the times are logged. The blade here meets the weapon within 5 cm. That
// log polled 6.2 and 10.7 cm at the nearest, so it does not show whether these
// two blows did, and this is not a replay of them.
static void carriedStroke(int hz){
    const u64 key=0x5aaff71d1cecac24ull;
    const auto priorLead=icpt::leadMs;const auto priorGrace=guardPoseGraceMs;
    icpt::leadMs=245;guardPoseGraceMs=120;
    // Through: a faster hand. The blade meets the steel between two samples and
    // is 8 to 20 cm past it in the first one that shows it.
    // Short: the same stroke, 8 cm short of the end of the weapon.
    enum Scenario { Swing, Perfect, Blue, SlowPolls, Dropped, Through, LastAllowed=Through,
                    Short, TooLate, Held, Settled, Reentered, Red, Refused, Revoked, NewWindup, OtherActor, NewActor,
                    NewInstance, Sheathed, Recenter, Turn, OffAxis, NoTracking, StalePose, PhaseEnd, Miss, End };
    for(int v=Swing;v<End;++v){
        const int before=errors;
        reset(2);
        Clip c{};c.rate=hz;c.center=uptime+422;c.path=v==Held?Stop:v==Perfect?Late:Down;
        // Miss: beside the tip for the whole stroke, so the blade never crosses it.
        from.x=110;to.x=v==Short?56.f:18.f;from.y=to.y=v==Miss?75.f:0.f;
        const bool fast=v==Through || v==Short;
        if(fast)c.sweep=1.7f;
        // One sample spans too little above 144 Hz to pass the weapon by 8 cm.
        if(fast && hz>144)continue;
        const float past=fast?fmaxf(8.f,.7f*1.7f*1000.f/hz):0.f;
        // Tracked frames up to the crossing; the game asks from early on.
        for(int k=-int(hz*.39f);k<=0;++k){
            const int64_t ns=llround(k*1.e9/hz);
            from.z=to.z=fast?123.f+past:k<0?90.f:123.f;
            c.sample(ns,false);
            // As in the game, the weapon is followed from the wind-up on.
            if(k){queryAttack(reg[0],key,uptime,adultAttackOwner(reg[0],comps[0]));if(fast)adultIntercept(reg[0],key,uptime);}
        }
        if(fast)check(adultIntercept(reg[0],key,uptime).gapCm>7.f,"the fast blade is already past the weapon");
        if(v==Blue)native.eligibility=1;
        if(v==Red)native.unparryable=native.unblockable=true;
        const int grade=ask(0,key);
        // Beside the weapon the wide attack-line estimate may still grade the
        // moving blade. That is not steel and must not be carried.
        if(v!=Held && v!=Miss && v!=Red)check(grade==(v==Perfect?11:10),"the fast crossing is accepted by the game");
        else if(v!=Miss)check(grade<10,"no parry to carry");
        const auto met=adultIntercept(reg[0],key,uptime);
        const auto chain=met.chain;
        const auto perfectAt=ppFirst.load();
        const int due=v==TooLate?262:v==Blue || v==Perfect?203:188,poll=v==SlowPolls?47:21;
        int next=poll,last=grade;bool kept=true;
        for(int k=1;;++k){
            const int t=int(llround(k*1000./hz));if(t>=due-4)break;
            const bool rest=v==Held || v==Settled;
            // Down through the contact at 6 to 11 m/s, then the arm stops low.
            if(!rest)c.zOffset=-fminf(62.f,t*.75f);
            else if(v==Settled && t>120)c.zOffset=-fminf(62.f,(t-120)*.75f);
            if(v==Reentered && t>90)c.zOffset=0;
            // The incoming weapon keeps coming at Jin over the lowered blade.
            if(v!=Short){from.x=110.f-t*.06f;to.x=18.f-t*.06f;}
            if(v==Dropped && (k%3))  { uptime=c.center+t; continue; }   // two of three tracking samples never arrive
            c.sample(int64_t(t)*1000000,false);
            if(t<next)continue;
            next=t+poll;
            if(t>=40 && v==Revoked)native.choice=4;
            if(t>=40 && v==Refused)native.eligibility=-1;
            if(t>=60 && t<60+poll+1000/hz){
                if(v==NewWindup)begin(0,2);
                if(v==NewActor)++regGen[0];
                if(v==NewInstance)++*(u32*)(comps[0]+0x650);
                if(v==Sheathed)g_vrKatanaDrawn=0;
                if(v==Recenter)++ctx.theaterRecenter;
                if(v==Turn)++vrin::turnSeq;
                if(v==OffAxis)vrin::headYawNow=49;
                if(v==PhaseEnd)ph[0].st=0;
            }
            if(t>=60 && v==NoTracking)weaponKnown=false;
            last=ask(0,key);
            if(v<=LastAllowed)kept&=last==grade;
            if(v==Perfect)check(ppFirst.load()==perfectAt,"later polls never move the perfect clock");
        }
        if(v<=LastAllowed){
            check(kept,"every poll up to the blow keeps the accepted parry of one unbroken stroke");
            check(adultIntercept(reg[0],key,uptime).chain==chain,"the hilt was never reset in this take");
            check(adultIntercept(reg[0],key,uptime).gapCm>12.f,"the blades are apart when the blow resolves");
            check(!proof(0,key).impact && !confirmedPerfect(reg[0],uptime) && !confirmedPlainAt(reg[0],uptime) &&
                  perfectDamageMultiplier(reg[0],uptime)==1.f,"a kept answer is not a receipt and pays nothing");
        }else if(v!=OtherActor && v!=StalePose && v!=TooLate)
            check(last<10,"no parry without the same live, eligible, accepted stroke");
        if(v==StalePose)uptime+=66;
        if(v==TooLate){uptime=c.center+due;c.sample(int64_t(due)*1000000,false);check(ask(0,key)==0,"a parry a quarter second early is spent");}
        // The damage record itself, when the game stopped asking first.
        alignas(8) u8 r[0x120]{};
        *(u8**)(r+0x48)=hero;*(u8**)(r+0x58)=reg[v==OtherActor?1:0];
        *(u64*)(r+0x80)=++cases;*(float*)(r+0x98)=120;*(float*)(r+0xe0)=109.f;
        bladeHistAt=qpcMs();hybKind=0;
        // A blade still, or again, in the way is an ordinary block as before.
        const bool inTheWay=v==Held || v==Reentered;
        if(inTheWay)check(last==9,"steel in the way stays a block, never a parry");
        const bool got=parryTry(r),wanted=(v<=LastAllowed && v!=Blue) || inTheWay;
        check(got==wanted && hybKind==(wanted?4:0) && rdF(r+0xe0)==(wanted?0.f:109.f),
              "one ordinary guard for the accepted stroke; blue, red and unearned blows land");
        if(wanted && !inTheWay){
            *(u64*)(r+0x80)=++cases;*(float*)(r+0xe0)=109.f;*(int*)(r+0x40)=0;hybKind=0;
            check(!parryTry(r) && !hybKind,"a second damage record cannot reuse it");
        }
        vrin::headYawNow=0;weaponKnown=true;
        if(errors!=before)std::fprintf(stderr,"Carried stroke variant %d at %d Hz: grade %d last %d guard %d | met gap %.1f crossed %d measured %d paired %d continuous %d glanced %d hilt %d age %llu through %d\n",
            v,hz,grade,last,int(got),met.gapCm,int(met.crossed),int(met.measured),int(met.pairedWeapon),int(met.continuous),int(met.glanced),
            int(met.hilt),(unsigned long long)met.ageMs,int(adult_intercept::passedThrough(met,100.f,5.f,28)));
    }
    icpt::leadMs=priorLead;guardPoseGraceMs=priorGrace;
}

static void repeated(int hz,Path path){
    enum Scenario { Exact, Margin, Side, Drifted, Gap, NoStrike, Confirmed };
    for(int mode=Exact;mode<=Confirmed;++mode){
        Clip clip(hz,path,true,2,true);
        ph[0].strikeAt=uptime-125;
        const int grade=path==Down?10:11;
        expect(grade,"initial intercept");
        if(mode==Confirmed)commit(grade);
        if(mode==Margin)from.z=to.z=129;
        if(mode==Side)from.y=to.y=35;
        if(mode==Drifted)from.y=to.y=80;
        if(mode==Gap)from.z=to.z=160;
        if(mode==NoStrike)ph[0].strikeAt=0;
        if(mode==Confirmed)from.z=to.z=166;
        vrin::headYawNow=34;g_lastSwingAt=uptime-20;
        clip.sample(llround(1.e9/hz),false);
        expect(mode==Exact || mode==Confirmed?grade:0,"retention cannot bypass target refusal");
        ++cases;
    }
}
}

static void runAdultImpactCases(){
    using namespace impact_replay;
    const int before=checks,prior=errors;
    for(int hz:{20,24,30,36,40,45,48,60,72,80,90,100,120,144,240}){
        for(bool competing:{false,true})for(Path path:{Body,Down,Late}){
            targets(hz,competing,path);
            delayed(hz,competing,path);
            slide(hz,competing,path);
        }
        for(Path path:{Down,Late})repeated(hz,path);
#ifdef TEST_SIGNAL_GUARD
        workerGrip(hz);
        guardRadius(hz);
        closeGuard(hz);
        junctionGuard(hz);
        duelSupplement(hz);
#ifdef TEST_MOUNTED_POLE
        duelGuardSequence(hz);
        pairedGuardSequence(hz);
#endif
        hiltGuard(hz);
        lateralGuard(hz);
        classicGrip(hz);
        heldSample(hz);
        gripArc(hz);
        finalPose(hz);
        competingReceipt(hz);
        signals(hz);
        separatedImpact(hz);
        if(hz>=60)carriedStroke(hz);
        generalImpact(hz);
        generalImpact(hz,.30f,true);  // exact 3 m/s with a previous guard
#endif
    }
    if(errors==prior)std::printf("PASS %u combined impact cases, %d checks at 15 rates (20-240 Hz)\n",
                                 cases,checks-before);
}
