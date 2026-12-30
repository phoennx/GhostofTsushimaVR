#if GUARD_PROBE && BLUE_PASS
// Rebuild the order of the three .260 blue polearm contacts. The local
// tip path is reconstructed from the logged displacement, not a recording.
static void poleTradeReplay(){
 using namespace combat_contact;
 using F=guard_focus::Read;
 const bool saved=combat_style::classic();const auto map=g_renderEpoch.load();
 // Production recognizer must retain initial speed as the hand accelerates.
 for(bool two:{false,true})for(int hz:{24,30,45,60,72,80,90,120,144,240}) {
    atk::Intent hand{};atk::V3 grip[2]{};
    atk::Cfg cfg{};cfg.minSpeed=1.8f;cfg.minTravelCm=14.f;
    float on=0;int starts=0;
    for(int i=0;i<=hz/3;++i){
       const int dt=int(std::round(i*1000./hz));
       const float x=dt*.21f+std::max(dt-169,0)*.59f;
       grip[1]={x*.5f,35.f,-15.f};
       if(hand.step(start+dt,{x,68.f,-8.f},grip,two,0,cfg,true,false,true)&atk::E_SWING){
          ++starts;on=hand.lastSpeed;
       }
    }
    check(starts==1 && on>0.f && hand.lastSpeed>4.f && hand.recognizedSpeed==on,
          "first recognition survives later pose changes",hz);
 }
 enum Variant { Injury, Steel, Native, OtherNative, CrossGap, SameTick, NextPass, None, OtherPass, OtherMove, OtherActor, OtherComponent,
    WrongOccurrence, Replaced, Counter, EarlyCut, HardCut, Flat, NPC, NoGrip, Plate,
    Heavy, Normal, Red, Young, Stale, Late, NoMotion, ChangedWorld, NoRearm, OldStart, Last };
 for(bool classic:{false,true})for(int hz:{24,30,45,60,72,80,90,120,144,240})
 for(int mirror:{-1,1})for(int delta:{31,94,95})for(int duration:{734,1143,1344,1950})
 for(int which=0;which<Last;++which) {
    combat_style::useClassic=classic;g_renderEpoch=1;reset(false,duration);
    replayDefense=true;replayRefused=false;replayBonus=false;g_parOpen={};g_parOpenOld={};
    replayFocus=which==NPC?F::Other:F::Hero;gtr::viewAngle=0;g_atkInvuln=1;
    const int label=100000000*classic+10000000*(duration/500)+100000*delta+100*hz+which;
    const u64 hit=start+(which==EarlyCut?515:1250),offset=mirror<0?7308:134;
    const u64 t0=hit+offset, stroke=t0-408, motionAt=t0-112;
    for(auto t=start+160;t<hit-15;t+=160)query(t);
    query(hit-15);
    auto& ph=gtr::ph[0];ph.blowStart=ph.start=ph.at=start;
    gtr::ak[0]={reg[0],key,0,which==Normal?0:which==Red?2:1,hit-15};
    if(which==Young)fp::rigKind=634;
    if(which==Counter){offer(hit-221,11);commit(11,hit-210);query(hit-15);}
    if(which==Replaced)*(u8**)(ai[0]+0x570)=comps[1];
    atk::Intent hand{};hand.lastNow=t0;hand.motionAt=which==NoMotion?0:motionAt;
    hand.swingBeganAt=motionAt;
    hand.recognizedSpeed=which==HardCut?8.2f:1.97f;
    const int n=std::max(2,int(std::round(hz*.112))),first=std::max(0,n-atk::HN+1);
    for(int i=first;i<=n;++i){
       const float f=float(i)/n;
       const int k=i-first;
       hand.tms[k]=motionAt+(i*112+n/2)/n;
       hand.grip[k]={mirror*(9+24.3f*f),26.f,-30.f+(which==NoGrip?0:10.f)*f};
       hand.tp[k]={mirror*(12+52.3f*f),68.f,-66.f+(which==Flat?0:27.f)*f};
    }
    hand.n=n-first+1;
    BladePass p{};p.id=stroke;p.recognizedPass=true;p.rearmed=which==NoRearm;
    motion(hit-112,hit-(which==OldStart?79:47),int(offset));
    contact::Input body{melee::bodyOwnerId(0,regGen[0]),stroke};body.speed=8.57f;
    if(which==Plate)body.shieldSlot=1;
    LateIntercept selected{};
    const bool early=approachCaller(selected,body,p,hit,9.9f,84.5f,which==CrossGap?23.f:75.6f,
        0,which==Heavy,hand,which==Stale?55:0,-4.7f);
    check(!early,"diagonal guard cannot cancel a touch by itself",label);
    const bool eligible=!classic && duration!=1950 && (which<=WrongOccurrence || which==Late || which==ChangedWorld);
    check((selected.guardProbe && selected.proofLimit()==95)==eligible,"blue diagonal waits only on this late lifted pass",label);
    if(!eligible)continue;
    auto queued=queuedContact(p,body,t0,hit,hand.swingBeganAt);
    selected.beganAtTouch=queued.intercept.beganAtTouch;
    selected.recognizedAtTouch=queued.intercept.recognizedAtTouch;
    queued.intercept=selected;
    InterceptQueue q{};const auto sent=releasedCount;
    deliverQueued(q,&queued,hit);
    check(q.count==1 && releasedCount==sent,"late polearm must await proof",label);
    if(which==SameTick)q.drain(hit+delta);
    const int actor=which==OtherActor;
    const u64 at=hit+(which==Late?96:delta);
    if(which==OtherComponent)++*(u32*)(comps[actor]+0x650);
    if(which==ChangedWorld)++g_renderEpoch;
    if(which==WrongOccurrence)++gtr::ph[actor].occurrence;
    if(which!=None){
       uptime=at;
       queryAttack(reg[actor],key+(which==OtherMove),at,adultAttackOwner(reg[actor],comps[actor]));
       if(which==Native || which==OtherNative){
          physicalStroke.store(stroke+(which==OtherNative));
          recordedQuery(reg[0],key,10,physicalStroke.load());commit(10,at);
       }else if(which==Steel || which==CrossGap)recordCrossing(actor,19.f,65.f,stroke,at);
       else {gtr::ph[actor].st=0;noteIncomingDamage(reg[actor],at,stroke+(which==OtherPass));}
    }
    const bool quick=which==NextPass;
    if(quick){
       // A player can snap back into a deliberate cut before a previous
       // ambiguous touch clears. Use a live owner with the phase ended.
       const u64 next=at+23;
       gtr::ph[0].st=0;
       BladePass newPass{};newPass.id=next+offset-22;newPass.recognizedPass=true;
       atk::Intent follow{};follow.lastNow=next+offset;follow.swingBeganAt=newPass.id;
       follow.motionAt=follow.swingBeganAt;follow.recognizedSpeed=1.95f;
       motion(next-22,next-8,int(offset));
       contact::Input cut{body.target,newPass.id};cut.speed=8.f;
       LateIntercept fresh{};
       check(!approachCaller(fresh,cut,newPass,next,8.4f,64.f,49.f,0,false,follow) &&
             !fresh.guardProbe && !fresh.actor,"previous trade must not claim a new cut",label);
       auto freshHit=queuedContact(newPass,cut,next+offset,next,follow.swingBeganAt);
       const auto count=releasedCount;
       deliverQueued(q,&freshHit,next);
       check(q.count==1 && !replayRefused && releasedCount==count+1 && releasedPass==newPass.id &&
             releasedAt==next,"new cut delivers exactly once at its own clock",label);
    }
    q.drain(hit+130);
    const bool defended=which==Injury || which==Steel || which==Native ||
                        which==CrossGap || which==SameTick || quick;
    check(sent+quick+(!defended)==releasedCount && !replayRefused && !replayBonus && !q.count,
          "wait resolves once on this exact pass or returns the original hit",label);
    if(!defended && (which==None || which==OtherNative || which==Late)){
       check(releasedPass==stroke && releasedAt==hit,"preserve original cut clock",label);
       const DeferredScope savedMotion(releasedTouch,replaySeen);
       const BladeDelivery deliveryCtx(releasedPass,releasedAt);
       check(delivery::strike(0,1.f,false,0,"katana"),"unproven touch survives final gate",label);
    }
 }
 // The other polearm struck Jin 31 ms after recognition. The same blade
 // pass reached the body 31 ms after that, after attack phase had ended.
 enum After { Weak, StoppedHand, Unproven, Distant, OtherSteel, Slip, Prior, Miss, WrongPass, Turnover, Swapped, Renewed, Scene, Different,
      BigHit, Hard, Far, NotBlue, Unblockable, Child, Retimed, TooLate, Settled, AfterHeavy, Shield, Old, StalePose, End };
 for(bool classic:{false,true})for(int offset:{130,7307})for(int which=0;which<End;++which){
    combat_style::useClassic=classic;g_renderEpoch=1;reset(false,938);
    g_parOpen={};g_parOpenOld={};replayDefense=true;replayFocus=F::Hero;gtr::viewAngle=0;
    const u64 hurt=start+234,hit=hurt+(which==TooLate?64:31);
    const u64 t0=hit+offset, stroke=offset+start-(which==Prior?89:24);
    auto& ph=gtr::ph[0];ph.st=0;ph.at=hurt;
    gtr::ak[0]={reg[0],key,0,which==NotBlue?0:which==Unblockable?2:1,hurt-47};
    query(hurt-47);uptime=hurt;
    if(which==Child)fp::rigKind=634;
    if(which==Retimed)++ph.occurrence;
    if(which!=Miss)noteIncomingDamage(reg[0],hurt,stroke+(which==WrongPass));
    if(which==Turnover)query(hit,0,key+1);
    if(which==Swapped)query(hit,0,key,2);
    if(which==Scene)++g_renderEpoch;
    if(which==Renewed)++ph.occurrence;
    atk::Intent hand{};hand.lastNow=t0;hand.swingBeganAt=stroke;
    hand.motionAt=which==StoppedHand?0:hand.swingBeganAt;
    hand.recognizedSpeed=which==Hard?8.0f:1.86f;
    BladePass p{};p.id=stroke;p.recognizedPass=true;p.rearmed=which==Settled;
    motion(hand.swingBeganAt-offset,hurt-(which==Old?80:31),int(offset));
    const int actor=which==Different;
    contact::Input body{melee::bodyOwnerId(actor,regGen[actor]),stroke};
    if(which==Shield)body.shieldSlot=1;
    body.speed=5.67f;
    LateIntercept q{};
    const bool stopped=approachCaller(q,body,p,hit,which==BigHit?10.f:5.3f,67.f,
        which==Far?119.f:38.f,actor,which==AfterHeavy,hand,which==StalePose?56:0);
    const bool expect=!classic && which<=Slip;
    check(!stopped && q.requireSteel==expect,"blue injury first cannot cancel a deliberate cut alone",1000*classic+which);
    if(!expect)continue;
    auto queued=queuedContact(p,body,t0,hit,hand.swingBeganAt);
    q.beganAtTouch=queued.intercept.beganAtTouch;
    q.recognizedAtTouch=queued.intercept.recognizedAtTouch;
    queued.intercept=q;
    InterceptQueue pending{};
    const auto oldCount=releasedCount;
    replayRefused=replayBonus=false;deliverQueued(pending,&queued,hit);
    check(pending.count==1 && releasedCount==oldCount,"injury first awaits the same passing steel",which);
    if(which!=Unproven){
       uptime=hit+(which==Distant?67:16);
       recordCrossing(0,13.1f,which==Slip?5.f:48.f,stroke+(which==OtherSteel),uptime);
    }
    uptime=hit+89;pending.drain(uptime);
    check(!pending.count && !replayRefused && !replayBonus &&
          oldCount+(which!=Weak && which!=StoppedHand)==releasedCount,
          "only the actual subsequent same-pass weapon meeting can consume the cut",which);
 }
 // Another pass had a decisive weapon crossing and a blue injury at
 // the same tick. A later body contact accelerated to over 10 m/s.
 enum Meet { Aligned, PhaseLeft, Before, AtLimit, WrongEnemy, WrongKey, WrongComponent,
   WrongInstance, WrongSwing, Next, NoInjury, NoCross, LightContact, Parallel, Behind,
   NewCut, HurtLate, RedHit, PlainHit, NewAttack, Unowned, Charged, HardTrade, OldPose, Count };
 for(bool classic:{false,true})for(int which=0;which<Count;which++){
    combat_style::useClassic=classic;g_renderEpoch=1;reset(false,1143);
    g_parOpen={};g_parOpenOld={};replayDefense=true;replayFocus=F::Hero;gtr::viewAngle=0;
    const u64 hurt=start+1156,hit=hurt+(which==HurtLate?64:which==AtLimit?63:47);
    const u64 offset=7306,t0=hit+offset,stroke=hurt+offset-251;
    for(auto t=start+150;t<hurt-31;t+=150)query(t);
    query(hurt-31);uptime=hurt;
    gtr::ak[0]={reg[0],key,0,which==RedHit?2:which==PlainHit?0:1,hurt-31};
    if(which==Before || which==Behind){
       query(hurt-16);
       recordCrossing(0,13.5f,73.f,stroke,hurt-16);
       uptime=hurt;
    }
    if(which!=NoInjury)noteIncomingDamage(reg[0],hurt,stroke+(which==WrongSwing));
    if(which==WrongKey)query(hurt,0,key+1);
    if(which==WrongInstance)query(hurt,0,key,2);
    if(which==NewAttack)++gtr::ph[0].occurrence;
    if(which==WrongComponent)observedAttacks.forActor(reg[0]).owner.component=comps[1];
    if(which!=Aligned)gtr::ph[0].st=0;
    if(which!=Before && which!=NoCross && which!=Behind)
       recordCrossing(which==WrongEnemy,which==LightContact?1.5f:13.5f,which==Parallel?5.f:73.f,
                      stroke+(which==Next),hurt);
    gtr::ph[0].st=0;
    BladePass p{};p.id=stroke;p.recognizedPass=which!=Unowned;
    motion(stroke-offset,which==NewCut?hurt+16:which==Behind?hurt-120:hurt-16,int(offset));
    atk::Intent hand{};hand.lastNow=t0;hand.swingBeganAt=stroke;hand.recognizedSpeed=which==HardTrade?8.01f:2.53f;
    contact::Input body{melee::bodyOwnerId(0,regGen[0]),stroke};body.speed=9.76f;
    LateIntercept q{};
    const bool stopped=approachCaller(q,body,p,hit,10.6f,29.f,31.f,0,which==Charged,hand,which==OldPose?55:0);
    check(stopped==(!classic && which<=AtLimit),"only this polearm injury and moving crossing own the contact",which);
 }
 replayDefense=false;combat_style::useClassic=saved;g_renderEpoch=map;
 replayFocus=F::Unknown;reset();gtr::viewAngle=0;gtr::parryViewDeg=90;
}
#endif

// Reconstructed player contacts from the .251 log. The log provides the
// displacements, not every sample between them. Vary hand sampling, timing,
// phase, actor identity, blade orientation and the result independently.
#if GUARD_PROBE
static void guardMovementReplay(){
#if BLUE_PASS
 poleTradeReplay();
#endif
 using namespace combat_contact;
 using F=guard_focus::Read;
 const bool savedStyle=combat_style::classic();
 const auto map=g_renderEpoch.load();
 enum Variant { Steel, None, NoAngle, DifferentActor, DifferentStroke, DifferentMove, NewAttack,
                DifferentComponent, JustLate, PostHit, Heavy, NPC, Preempt, TipLed, Blue, Red,
                WrongMap, PriorMotion, NoMotion, HeroReceipt, CollisionOnly, NextPass, ArmContact, PhysicalPlate };
 for(bool classic:{false,true})for(int hz:{24,30,36,40,45,60,72,80,90,100,120,144,165,240})
 for(int mirror:{1,-1})for(int id:{0,1})for(int which=Steel;which<=PhysicalPlate;which++) {
    combat_style::useClassic=classic;
    g_renderEpoch=1;reset(false,id?736:602);
    replayDefense=true;replayRefused=false;replayBonus=false;g_parOpen={};g_parOpenOld={};
    replayFocus=which==NPC?F::Other:F::Hero;gtr::viewAngle=0;
    for(auto& a:gtr::ak)a={};
    gtr::parryViewDeg=45;g_atkInvuln=1;
    const u64 epoch=mirror<0?2800:123;
    // The first ask for the shield fighter preceded its committed windup.
    const u64 hit=start+(id?438:1265);
    for(auto t=start+175;t<hit;t+=175)query(t);
    query(hit);
    auto& ph=gtr::ph[0];ph.blowStart=ph.start=ph.at=hit-453;
    gtr::ak[0]={reg[0],key,0,which==Blue?1:which==Red?2:0,hit};
    const u64 t0=hit+epoch, stroke=t0-(which==Preempt?480:id?112:404);
    const int span=id?100:106;
    atk::Intent hand{};
    hand.lastNow=t0;
    hand.motionAt=which==NoMotion?0:stroke;
    hand.swingBeganAt=stroke;
    // A downward point carried in front of Jin, or an upward blade with
    // its point rotating down a few cm as the grip comes across.
    const int count=std::min(atk::HN-1,std::max(2,int(std::round(hz*span*.001))));
    for(int i=0;i<=count;++i) {
       const float f=float(i)/count;
       hand.tms[i]=t0-span+(i*span+count/2)/count;
       hand.grip[i]={mirror*(8.f+f*(id?23.2f:26.4f)),22.f,-35.f+f*(id?8.9f:11.8f)};
       hand.tp[i]={mirror*(8.f+f*(which==TipLed?65.f:id?13.9f:21.9f)),55.f,
                   (id?16.f:-71.f)+f*(id?-3.8f:5.7f)};
    }
    hand.n=count+1;
    BladePass p{};p.id=stroke;p.recognizedPass=!id || which==PriorMotion;
    if(p.recognizedPass)motion(stroke-epoch,hit-(which==PriorMotion?80:0),int(epoch));
    contact::Input body{melee::bodyOwnerId(0,regGen[0]),stroke};body.speed=id?6.91f:9.42f;
    if(which==ArmContact)body.target=shieldId(0);
    if(which==PhysicalPlate)body.shieldSlot=1;
    LateIntercept selected{};
    const bool early=approachCaller(selected,body,p,hit,id?4.2f:4.8f,id?43.9f:84.5f,
        id?57.1f:41.3f,0,which==Heavy,hand,0,id?19.69f:-20.3f);
    const int label=10000*classic+id*1000+which;
    check(!early,"carried wrist is not automatic defense",label);
    const bool eligible=which!=Heavy && which!=NPC && which!=Preempt && which!=Red &&
        which!=TipLed && which!=NoMotion && which!=PriorMotion && which!=PhysicalPlate &&
        (which!=ArmContact || classic);
    check(selected.guardProbe==eligible,"live wrist selected narrowly",label);
    auto queued=queuedContact(p,body,t0,hit,stroke);
    selected.beganAtTouch=queued.intercept.beganAtTouch;
    selected.recognizedAtTouch=queued.intercept.recognizedAtTouch;
    queued.intercept=selected;
    InterceptQueue q{};
    auto called=releasedCount;
    if(which!=PostHit)deliverQueued(q,&queued,hit);
    if(which!=PostHit && eligible)check(q.count==1 && called==releasedCount,"wait for impact",label);
    const int actor=which==DifferentActor;
    const u64 at=hit+(which==JustLate?64:id?47:32);
    if(which==NewAttack)++gtr::ph[actor].occurrence;
    if(which==DifferentComponent)++*(u32*)(comps[actor]+0x650);
    if(which==WrongMap)++g_renderEpoch;
    uptime=at;
    if(which!=CollisionOnly)
       queryAttack(reg[actor],key+(which==DifferentMove),at,adultAttackOwner(reg[actor],comps[actor],true));
    if(which==HeroReceipt){
       gtr::ph[actor].st=0;
       noteIncomingDamage(reg[actor],at,stroke);
    }else if(which!=None && eligible)
       recordCrossing(actor,19.f,which==NoAngle?16:id?66:81,stroke+(which==DifferentStroke),at);
    if(which==NextPass)motion(at+1,at+4);
    if(which==PostHit)deliverQueued(q,&queued,at+2);else q.drain(at+2);
    q.drain(hit+115);
    const bool defend=which==Steel || which==Blue || which==PostHit || which==NextPass ||
                      which==HeroReceipt || which==CollisionOnly || (which==ArmContact && classic);
    check(called+(!defend)==releasedCount && !replayRefused && !replayBonus && !q.count,
          "steel must match same movement, attack and actor",label);
 }
 for(bool classic:{false,true})for(int id:{0,1})for(int delta:{0,1,15,31,62,63,64,211})
 for(int sample:{30,45,60,72,80,90,120,144,240})for(int wrong=0;wrong<21;wrong++){
    combat_style::useClassic=classic;g_renderEpoch=1;reset();
    g_parOpen={};g_parOpenOld={};replayFocus=F::Hero;gtr::viewAngle=0;
    const u64 t=start+500, hit=t+delta, synced=hit+(sample%2?400:2800);
    const u64 stroke=synced-(hit-t)-(wrong==2?0:id?60:358);
    auto &ph=gtr::ph[0];ph.st=0;ph.at=t;
    gtr::ak[0]={reg[0],key,0,wrong==5?2:0,t-30};
    query(t-15);uptime=t;
    if(wrong==3)ph.def=0;
    if(wrong==6)++ph.occurrence;
    if(wrong==7)fp::rigKind=634;
    if(wrong==8)observedAttacks.forActor(reg[0]).nextWindup=true;
    if(wrong==12)observedAttacks.forActor(reg[0]).nativePerfect=t-5;
    if(wrong!=14)noteIncomingDamage(reg[0],t,stroke+(wrong==1));
    if(wrong==9)++g_renderEpoch;
    if(wrong==10)++ph.occurrence;
    if(wrong==11)++fp::rigEpoch;
    if(wrong==16)query(hit,0,key+1);
    if(wrong==17)query(hit,0,key,2);
    if(wrong==18)observedAttacks.forActor(reg[0]).nextWindup=true;
    fp::rigKind=655;
    atk::Intent hand{};hand.lastNow=synced;hand.motionAt=stroke;
    BladePass p{};p.id=stroke;p.recognizedPass=id || wrong==4 || wrong==13;
    if(p.recognizedPass)motion(t-60,(wrong==4 || wrong==13)?t-16:t);
    const int actor=wrong==15;
    contact::Input body{melee::bodyOwnerId(actor,regGen[actor]),stroke};
    if(wrong==19)body.target=shieldId(actor);
    if(wrong==20)body.shieldSlot=1;
    body.speed=wrong==4?15.5f:id?5.32f:3.94f;
    LateIntercept q{};
    const bool stopped=approachCaller(q,body,p,hit,wrong==4?16.3f:id?4.3f:7.3f,
        wrong==4?55:id?52:17,id?49:64,actor,false,hand);
    check(stopped==(delta<=63 && (!wrong || (classic && wrong==19))),"interrupt only same uncommitted trade",100*id+wrong);
 }
#if GUARD_EXIT
 // .266 passes 519349897 and 519433449: +16/+94 ms and -16/+47 ms,
 // respectively (recognition and first body contact relative to Jin losing
 // HP). Pose sequences are synthetic, not inferred headset trajectories.
 for(bool classic:{false,true})for(int id:{0,1})for(int hz:{20,30,45,60,72,80,90,120,144,165,240})
 for(int wrong=0;wrong<26;wrong++){
    combat_style::useClassic=classic;g_renderEpoch=1;reset(false,720);
    replayDefense=true;g_parOpen={};g_parOpenOld={};replayFocus=F::Hero;gtr::viewAngle=0;
    const u64 hurt=start+500,hit=hurt+(wrong==8?96:id?47:94);
    const u64 offset=wrong>=23?0:hz%2?441:7710,stroke=hurt+offset-(wrong>=23?16:93);
    auto& ph=gtr::ph[0];ph.st=0;ph.at=hurt;
    gtr::ak[0]={reg[0],key,0,wrong==12?1:0,hurt-32};
    query(hurt-16);uptime=hurt;
    for(auto& r:adultGuard.rows)r={};
    auto& row=adultGuard.rows[0];
    auto& o=row.last;
    o.swing={uintptr_t(reg[0]),key,observedAttacks.forActor(reg[0]).first,1,regGen[0],comps[0],1};
    o.at=hurt;o.gripRole=3;o.known=true;
    o.hand.stamp={{1,fp::rigEpoch.load(),655},40,40,int64_t(hurt)*1000000,1,3,4};
    o.hand.trackedAt=o.hand.readAt=hurt;o.hand.chain=19;o.hand.draw=18;
    o.hand.blade={{62,0,102},{62,0,178}};
    adultGuard.hand=o.hand;adultGuard.cursor=0;
    for(int k=0;k<10;k++){
        auto& pose=adultGuard.trail[(10-k)%10];pose=o.hand;
        pose.stamp.sample-=int64_t(k)*1000000000/hz;
        pose.stamp.tick-=k;pose.stamp.serial-=k;
        if(wrong==9 && k)pose.chain++;
        if(wrong==10 && k)pose.blade.tip={140,0,102};
        if(wrong==11 && k)pose.blade.tip.x+=76;
    }
    auto& w=row.result;
    w.valid=w.continuous=w.weaponKnown=true;
    w.previousPlayer=o.hand.blade;w.absoluteCos=id?.02f:.48f;
    w.aheadCm=id?92.5f:74.9f;w.sideCm=id?-30.4f:-24.6f;w.heightCm=id?134.2f:166.1f;
    if(wrong==1)w.continuous=false;
    if(wrong==2)w.previousPlayer.tip.z=40;
    if(wrong==3)w.absoluteCos=1;
    if(wrong==4)w.aheadCm=-20;
    if(wrong==5)o.hand.draw++;
    if(wrong==6)o.swing.actor=uintptr_t(reg[1]);
    if(wrong==7)o.swing.occurrence++;
    if(wrong>=23){
        const u64 controller=hurt-16;
        auto& r=adultGuard.rows[0];
        r.last.hand.readAt=controller;uptime=hurt;
        noteIncomingDamage(reg[0],hurt,stroke-213,controller+(wrong==24)-(wrong==25));
    }
    else if(wrong!=13)noteIncomingDamage(reg[0],hurt,stroke+(wrong==14));
    if(wrong==15)++adultGuard.hand.draw;
    if(wrong==16)++ph.occurrence;
    if(wrong==17)++g_renderEpoch;
    if(wrong==18)query(hit,0,key+1);
    const u64 rec=wrong==19?hurt-47:id?hurt-16:hurt+16;
    motion(stroke-offset,rec,int(offset));
    atk::Intent hand{};hand.lastNow=hit+offset;hand.motionAt=hand.swingBeganAt=stroke;
    hand.recognizedSpeed=wrong==20 || !id?8.21f:1.94f;
    hand.thrustStroke=wrong==21;
    BladePass p{};p.id=stroke;p.recognizedPass=true;
    contact::Input body{melee::bodyOwnerId(0,regGen[0]),stroke};body.speed=id?7.03f:9.97f;
    LateIntercept q{};
    const bool stopped=approachCaller(q,body,p,hit,id?4.9f:20.3f,id?44.f:51.f,
        wrong==20||id?95.f:25.f,0,wrong==22,hand);
    check(stopped==(!classic && (!wrong || (wrong==23 && !id))),
          "actual guard on this pass required after injury",100*id+wrong);
 }
 for(auto& r:adultGuard.rows)r={};
 adultGuard.hand={};
 for(auto& p:adultGuard.trail)p={};
#endif
 replayDefense=false;combat_style::useClassic=savedStyle;g_renderEpoch=map;
 replayFocus=F::Unknown;reset();gtr::viewAngle=0;gtr::parryViewDeg=90;
}
#endif
