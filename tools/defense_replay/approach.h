// First-windup touches that preceded visible steel contact. The guard and
// travel distances are from traces. Evidence is varied independently, since
// a later crossing alone cannot tell us the identity of the physical pass.
#if APPROACH_WAIT
#if APPROACH_SPEED
static bool observedAdvance(const combat_contact::LateIntercept& pending,u64 hit,int hz,
                          float gap,int variant=0) {
    using namespace adult_intercept;
    const Rules rules{100,18,20,60,360,28};
    const auto& owner=pending.source;
    const unsigned dt=1000/hz;
    auto sample=[&](u64 when,u64 n,float distance){
        Observation o{};
        o.swing={(uintptr_t)pending.actor,pending.attack,pending.first,owner.occurrence,
                 owner.generation,owner.component,owner.instance};
        o.attacker={195,0,0};o.known=true;o.gripRole=1;
        o.hand.stamp={{1,owner.scene,655},n,n,int64_t(when)*1000000,owner.world,3,4};
        o.at=o.hand.trackedAt=o.hand.readAt=when;
        o.hand.blade={{45,0,84},{45,0,160}};
        o.enemy={{125+distance,0,120},{45+distance,0,120}};
        return o;
    };
    const auto before=sample(hit-dt,1,gap+.65f*dt);
    auto after=sample(hit,2,gap);auto q=pending;
    switch(variant){
    case 1:after.enemy=before.enemy;
        after.hand.blade.guard.x+=.65f*dt;after.hand.blade.tip.x+=.65f*dt;break;
    case 2:after.enemy=sample(hit,2,gap+.8f*dt).enemy;break;
    case 3:after.known=false;break;
    case 4:after.hand.stamp.origin++;break;
    case 5:after.swing.occurrence++;break;
    case 6:after.gripRole=-1;break;
    case 7:after.swing.delayed=true;break;
    case 8:q.actor=reg[1];break;
    case 9:q.source.generation++;break;
    case 10:q.source.component=comps[1];break;
    case 11:q.first++;break;
    case 12:q.source.instance++;break;
    case 13:q.attack++;break;
    case 14:q.source.occurrence++;break;
    case 15:after.enemy=sample(hit,2,gap+.50f*dt).enemy;break;
    case 16:after.hand.stamp.sample=before.hand.stamp.sample;break;
    case 17:after.enemy={{45+gap,0,84},{45+gap,0,160}};break;
    case 18:after.hand.stamp.tick=before.hand.stamp.tick;break;
    case 19:after.gripRole=2;break;
    case 20:after.hand.chain++;break;
    case 25:q.source.world++;break;
    case 26:q.source.scene++;break;
    case 27:after.attacker.x=290;break;
    case 28:after.attacker.x=-195;break;
    }
    auto& row=adultGuard.rows[0];row={};
    row.observe(before,rules);
    auto w=row.observe(after,rules);
    check((!after.known || !w.held) && !w.crossed && !w.closing,"motion alone cannot defend",variant);
    adultGuard.hand=after.hand;
    if(variant==21)++adultGuard.hand.chain;
    if(variant==22)adultGuard.hand.stamp.tick+=2;
    if(variant==23)++adultGuard.hand.stamp.epoch;
    if(variant==24)row.last.at-=51;
    uptime=hit;
    const bool result=fastIncomingSteel(q);
    uptime=hit;
    return result;
}
#endif
static bool movementTrial(unsigned dt,float gap,float radius,float speed,int age, int elapsed,unsigned D,
                      int response,int actor=0,bool repeated=false,int wrong=0,bool delayStart=false,
                      int hz=72, bool expectHold=true,int approach=-1){
  using L=combat_contact::LateIntercept;
  reset(false,D);replayDefense=true;replayRefused=false;replayBonus=false;
  const u64 hit=start+elapsed, at=hit+dt;
  for(u64 t=start+180;t<hit-5;t+=180)query(t);
  query(hit-5); const u64 rec=hit-age;
  motion(rec-67,rec);
  const auto id=age>400?hit-41+1979:rec-67+1979;
  auto &a=observedAttacks.forActor(reg[0]);
  combat_contact::BladePass p{};p.id=id;p.recognizedPass=age<=400;
  gtr::ak[0]={reg[0],key,0,0,hit-5};
  contact::Input h{1,id};
  bool brushed=false;
  auto queued=queuedContact(p,h,hit+1979,hit,id);
  auto wait=L::approaching(a,reg[0],key,hit,p,id,rec,radius,gap,speed,4,18,brushed);
#if APPROACH_SPEED
  if(approach>=0){
    wait.incomingFast=observedAdvance(wait,hit,hz,gap,approach);
    check(wait.incomingFast==(approach==0),"only live rapid enemy steel qualifies",approach);
  }
#endif
#if APPROACH_SPEED
  if(approach<0)adultGuard.rows[0]={};
#endif
  if(approach>=8 && approach<=14)adultGuard.rows[0]={};
  if(approach==25 || approach==26)adultGuard.rows[0]={};
  L selected{};
  h.target=melee::bodyOwnerId(0,regGen[0]);
  bool earlyRefusal=approachCaller(selected,h,p,hit,speed,radius,gap);
  check(!earlyRefusal && selected.actor==wait.actor && selected.attack==wait.attack &&
        selected.movingPass==wait.movingPass && selected.approachWait==wait.approachWait,
        "actual contact reaches the same moving gate",hz);
#if APPROACH_SPEED
  check(selected.incomingFast==wait.incomingFast,"measured speed transferred through caller",hz);
#endif
  selected.beganAtTouch=queued.intercept.beganAtTouch;
  selected.recognizedAtTouch=queued.intercept.recognizedAtTouch;
  queued.intercept=selected;
  const auto before=releasedCount;
  InterceptQueue q{};
  if(!delayStart){
    deliverQueued(q,&queued,hit);
    check((q.count>0)==expectHold,"matched scope at touch",int(dt));
  }
  for(unsigned int k=1;k<1024;++k){
    const auto t=hit+u64((1000*k)/hz);
    if(t>=at)break;
    query(t);if(!delayStart)q.drain(t);
  }
  if(wrong==1){++*(u32*)(comps[actor]+0x650);query(at,actor,key,2);}
  else if(wrong==2)query(at,actor,key+2);
  else if(wrong==3){++gtr::ph[actor].occurrence;queryAttack(reg[actor],key,at,adultAttackOwner(reg[actor],comps[actor]));}
  else if(wrong!=5)query(at,actor);
  const auto stroke=id+(wrong==4);
  auto &b=observedAttacks.forActor(reg[actor]);
  if(response==1){
    uptime=at;
    if(wrong==6)gtr::ph[actor].st=0;
    recordCrossing(actor,gap<50?28.1f:39.f,wrong==7?19.f:gap<50?30.f:71.f,stroke,at);
  }
  else if(response==2)b.offer(10,at,stroke);
  else if(response==3)b.offer(9,at);
  else if(response>=9)commit(response,at,actor);
  if(repeated&&response>=9){query(at+1,actor,key+1);}
  if(delayStart)deliverQueued(q,&queued,at+2);else q.drain(at+2);
  if(q.count)q.drain(hit+132);
  check(!q.count,"complete",dt);
  const bool defended=releasedCount==before||replayRefused;
  check(!replayBonus,"never synthesize bonus");
  replayDefense=false;return defended;
}
#endif
#if DEFENSIVE_LIFT
// A prior ordinary opening affects the opponent's ability to guard. It
// does not adjudicate their next incoming attack. Exercise both orderings
// of steel and body contact using the real gesture and queue branches.
static void openingProof(){
 enum Trial { Fresh, Lift, NoAllowance, Same, Perfect, PriorCut, OtherTarget,
              Still, WrongOwner, Reused, Red, Unclassified, Ended, OldPhase,
              NoPhase, Rearmed, Heavy, SeparateKey, Legacy, FirstBlock };
 enum Proof { NoProof, Cross, Side, Glance, Native, Before, Across, PriorOnly,
              PriorThenLate, NewStroke, AnotherOwner,
              AcrossThenLate, CrossThenTurn, AcrossThenTurn, AcrossThenMany,
              TurnThenLate, LastOnTime, LateOnly };
 for(int hz:{24,45,60,72,90,120,144,165,240})
 for(int trial=Fresh;trial<=FirstBlock;++trial)
 // Intent is captured first. The real contact path reads the same QPC
 // clock again, potentially several milliseconds later.
 for(int sampleAge:{0,1,8,50,51})
 for(int proof=NoProof;proof<=LateOnly;++proof){
    if(sampleAge && trial!=Fresh && trial!=PriorCut && trial!=Same && trial!=Perfect)continue;
    reset(false,509);replayFocus=guard_focus::Read::Hero;
    g_parOpen={};g_parOpenOld={};nativeTurnPending=false;
    gtr::parryViewDeg=90;gtr::viewAngle=0;
    replayDefense=true;replayRefused=false;replayBonus=false;replaySeen={};
    const bool same=trial==Same || trial==Perfect;
    const auto hit=start+(trial==Perfect?209:658),tracked=hit+2796;
    const auto wind=trial==PriorCut ? hit-32 : start+205;
    const int result=trial==Perfect?11:trial==FirstBlock?9:10;
    offer(start+87,result);commit(result,start+100);
    uptime=start+105;publishNativeParryTurn();
    if(trial==NoAllowance)g_parOpen={};
    if(trial==Legacy){g_parOpen={};gdg::parNote(g_parOpen,reg[0],key,start+100);}
    const u64 attack=trial==SeparateKey?key+2:key;
    auto& phase=gtr::ph[0];
    if(!same){
        phase.start=phase.at=phase.blowStart=wind;
        startAttackWindup(reg[0],wind);++phase.occurrence;
    }
    auto poll=[&](u64 t){
        uptime=t;
        queryAttack(reg[0],attack,t,adultAttackOwner(reg[0],comps[0]));
        gtr::ak[0]={reg[0],attack,0,trial==Red?2:trial==Unclassified?-1:0,t};
    };
    if(!same)for(int n=0;wind+1000*n/hz<hit-3;++n)poll(wind+1000*n/hz);
    poll(hit-3);
    if(trial==OtherTarget)replayFocus=guard_focus::Read::Other;
    if(trial==Ended)phase.st=0;
    if(trial==NoPhase)phase.occurrence=0;
    if(trial==OldPhase)phase.start=phase.blowStart=start+97;
    if(trial==WrongOwner)*(u8**)(ai[0]+0x570)=comps[1];
    if(trial==Reused)++*(u32*)(comps[0]+0x650);
    atk::Intent hand{};atk::V3 grips[2]{};
    atk::Cfg cfg{};cfg.minSpeed=1.8f;cfg.minTravelCm=14.f;
    combat_contact::BladePass p{};
    const int count=std::max(trial==Perfect?1:2,(int)std::round(hz*.060));
    for(int i=0;i<=count;++i){
       const auto at=tracked-int(std::round((count-i)*1000./hz));
       const float f=float(i)/count;
       grips[1]={trial==Lift?0:18*f,25,trial==Lift?-51+22*f:-28};
       const auto tip=atk::V3{trial==Lift?0:52*f,52,trial==Lift?-42+52*f:-28.f};
       const auto ev=hand.step(at,tip,grips,true,0,cfg,true,false,true);
       const bool recognized=(ev&atk::E_SWING)!=0;
       p.sample(at,hand.motionAt,hand.swingBeganAt,recognized,hand.armed,
                hand.lastSpeed<cfg.rearmSpeed,hand.turns,40);
       if(recognized)motion(hand.swingBeganAt-2796,at-2796,2796);
    }
    if(trial==Rearmed)p.rearmed=true;
    if(trial==Still){p.recognizedPass=false;hand.motionAt=0;motion(0,0);}
    contact::Input body{melee::bodyOwnerId(0,regGen[0]),p.id};
    combat_contact::LateIntercept pending{};
    auto queued=queuedContact(p,body,tracked,hit,hand.swingBeganAt);
    const auto before=releasedCount;
    const bool bracket=proof==AcrossThenLate || proof==AcrossThenTurn || proof==AcrossThenMany;
    const bool beforeSteel=bracket || proof==Across || proof==Before || proof==PriorOnly ||
                           proof==PriorThenLate || proof==TurnThenLate || proof==LastOnTime;
    if(beforeSteel)recordCrossing(0,28.1f,30.f,p.id,hit-3,p);
    uptime=hit;
    const bool open=gdg::parOpen(parOf(reg[0]),reg[0],hit,g_parOpenMs,g_parOpenHits);
    const int label=10000000*sampleAge+100000*trial+1000*proof+hz;
    check(open==(result==10 && trial!=NoAllowance),"opening assigned only by ordinary parry",label);
    check(!ordinaryParryProtected(0,hit,p.id,"contact") && !perfectFollowThrough(reg[0],hit),
          "fresh motion outside prior protection",label);
    const bool lift=approachCaller(pending,body,p,hit,trial==Still?0.f:6.f,33,
                                   beforeSteel?17.f:47.f,0,trial==Heavy,hand,sampleAge);
    check(lift==(trial==Lift),"lift reserved independently of older opening",label);
    const bool moving=(trial==Fresh && sampleAge<=50) || trial==NoAllowance || trial==SeparateKey || trial==FirstBlock;
    check(bool(pending.actor)==moving,"only a new, moving attack may wait",label);
    pending.beganAtTouch=queued.intercept.beganAtTouch;
    pending.recognizedAtTouch=queued.intercept.recognizedAtTouch;
    queued.intercept=pending;
    InterceptQueue q{};
    if(!lift)deliverQueued(q,&queued,hit);
    check(bool(q.count)==moving,"new occurrence gets proof interval",label);
    auto finalStrike=[&](){
       const combat_contact::DeferredScope saved(releasedTouch,replaySeen);
       const BladeDelivery ctx(p.id,hit);
       return delivery::strike(0,1,false,0,"katana");
    };
    const bool sentNow=releasedCount>before && !replayRefused;
    if(sentNow)check(finalStrike(),"immediate delivery preserved",label);
    const auto at=hit+(proof==PriorThenLate?64:proof==LastOnTime?63:47);
    poll(at);
    if(bracket || proof==CrossThenTurn || proof==LastOnTime || proof==Cross || proof==Across || proof==PriorThenLate)
        recordCrossing(0,28.1f,30.f,p.id,at,p);
    if(proof==NewStroke || proof==TurnThenLate)recordCrossing(0,28.1f,30.f,p.id+1,at,p);
    if(proof==Glance || proof==Before)recordCrossing(0,28.1f,19.f,p.id,at,p);
    if(proof==Native && moving)commit(10,at);
    if(proof==Side || proof==AnotherOwner){
        query(at,1);
        if(proof==Side)recordCrossing(1,28.1f,30.f,p.id,at,p);
        else commit(10,at,1);
    }
    // A delayed drain can see another sample beyond the proof limit,
    // possibly from a different pass. Preserve an actual on-time sample.
    // A pre-touch sample and a late one alone must never fill the gap.
    if(proof>=AcrossThenLate){
        const bool turn=proof==CrossThenTurn || proof==AcrossThenTurn;
        for(int dt:{64,80,96}){
            if(dt>64 && proof!=AcrossThenMany)break;
            poll(hit+dt);
            recordCrossing(0,28.1f,30.f,p.id+(turn?1:0),hit+dt,p);
        }
    }else q.drain(at);
    q.drain(hit+142);
    const bool defended=lift || (moving && (bracket || proof==CrossThenTurn || proof==LastOnTime ||
                                            proof==Cross || proof==Native || proof==Across));
    const bool sent=releasedCount>before && !replayRefused;
    check(sent!=defended && !q.count,"only proven later steel may stop a new cut",label);
    if(sent && !sentNow)check(finalStrike(),"deferred delivery preserved",label);
    check(replayBonus==(trial==Perfect),"preserve +109 perfect only",label);
 }
 replayDefense=false;reset();replayFocus=guard_focus::Read::Unknown;
}

// Run the extracted light-contact conditions. Simulated hand positions use
// the same relative units, tracking timestamps and turn counter as Intent.
// Simulate repeated checks on the same weapon across the change
// from pre-attack polling to a fresh windup. Vary the poll age
// independently of the display and the tracked hand sample clock.
static void traceFresh(int hz,int example,int age,int kind,int issue,int which,bool firstEver=false) {
    reset(false,710);
    replayFocus=guard_focus::Read::Unknown;
    g_parOpen={};g_parOpenOld={};nativeTurnPending=false;
    gtr::parryViewDeg=90;gtr::viewAngle=0;
    const int lead=example>1?360:672;
    const int dt=(example==1 || example==2)?437:453;
    const float gap=example==0?62:example==1?61:47;
    const float guard=example==0?17:example==1?34:33;
    const float speed=example==0?9:example==1?5.9f:4.9f;
    const int rec=example==0?31:example==1?3843:example==2?0:16;
    const u64 key0=example>1?0x12345678ull:0x76543210ull;
    const auto wind=start+lead, touch=wind+dt, tracked=touch+2796;
    observedAttacks={};for(auto& a:gtr::ak)a={};
    auto& ph=gtr::ph[0];ph.def=key;ph.st=0;
    if(firstEver)ph.occurrence=0;
    auto poll=[&](u64 ts){
        uptime=ts;
        queryAttack(reg[0],key0,ts,adultAttackOwner(reg[0],comps[0]));
        gtr::ak[0]={reg[0],key0,0,kind,ts};
    };
    for(int n=0;n<1024;++n){
        const u64 ts=start+u64(1000*n/hz);
        if(ts>=wind)break;
        poll(ts);
    }
    uptime=wind;startAttackWindup(reg[0],wind);
    ++ph.occurrence;ph.st=1;ph.start=ph.at=ph.blowStart=wind;
    if(age!=9999){
      const u64 latest=age<0 ? touch+1 : touch-u64(age);
      poll(wind);
      for(int n=1;n<1024;++n){
        const u64 ts=wind+u64(1000*n/hz);
        if(ts>=latest)break;
        poll(ts);
      }
      poll(latest);
    }
    if(issue==1)gtr::ak[0].atk=key0+1;
    if(issue==2)gtr::ak[0].at=touch-4000;
    if(issue==3)++ph.occurrence;
    if(issue==4)queryAttack(reg[0],key0+1,touch,adultAttackOwner(reg[0],comps[0]));
    if(issue==5)++*(u32*)(comps[0]+0x650);
    if(issue==6)replayFocus=guard_focus::Read::Other;
    if(issue==7)replayFocus=guard_focus::Read::Hero;
    const bool lift=which==0;
    atk::Intent hand{};atk::V3 grips[2]{};
    atk::Cfg cfg{};cfg.minSpeed=1.8f;cfg.minTravelCm=14.f;
    combat_contact::BladePass p{};
    const int count=std::max(2,(int)std::round(hz*.072));
    for(int i=0;i<=count;++i){
       const auto at=tracked-int(std::round((count-i)*1000./hz));
       const float f=float(i)/count;
       grips[1]={0,25,-51+22*f};
       const auto tip=atk::V3{lift?0:52*f,52,lift?-42+52*f:-28.f};
       const auto ev=hand.step(at,tip,grips,true,0,cfg,true,false,true);
       const bool recognized=(ev&atk::E_SWING)!=0;
       p.sample(at,hand.motionAt,hand.swingBeganAt,recognized,hand.armed,
                hand.lastSpeed<cfg.rearmSpeed,hand.turns,40);
       if(recognized)motion(hand.swingBeganAt-2796,at-2796,2796);
    }
    if(!lift) {p.recognizedPass=rec<=400;motion(touch-rec-72,touch-rec,2796);}
    contact::Input body{melee::bodyOwnerId(0,regGen[0]),p.id};
    combat_contact::LateIntercept pending{};
    bool blocked=approachCaller(pending,body,p,touch,speed,guard,gap,0,false,hand);
    const bool valid=(kind==0||kind==1) && (issue==0 || issue==7) && age>=0;
    const int label=hz*1000000+example*100000+(kind+1)*10000+issue*1000+age;
    check(blocked==bool(valid&&lift&&age<=150),"live query on lift",label);
    check(bool(pending.actor)==bool(valid&&!lift&&age<=65),"live query on lateral",label);
    auto& row=observedAttacks.forActor(reg[0]);
    if(valid && age<1000)check(row.first==(firstEver?start:wind) && row.attack==key0 &&
        row.owner.occurrence==ph.occurrence,"prequery owner and authored windup",label);
}
static void firstAttackPolls(){
    for(int hz:{16,18,24,37,45,60,72,75,80,90,120,144,165,240})
    for(int e:{0,1,2,3})
    for(int age:{-1,0,1,4,8,16,25,30,33,49,53,63,65,66,80,90,118,149,150,151,152,232,300,400,9999})
    for(int kind:{-1,0,1,2})
    for(int issue=0;issue<=7;++issue)
    for(int which=0;which<2;++which){
        traceFresh(hz,e,age,kind,issue,which);
        if(issue==0 && kind==0 && (age==0 || age==65 || age==150))
            traceFresh(hz,e,age,kind,issue,which,true);
    }
    reset();replayFocus=guard_focus::Read::Unknown;gtr::viewAngle=0;
}
#if REDIRECT_TEST
// Exercise a real continuous body overlap. Intent has no prior strike
// direction until its first E_SWING. The setup and the slash then share an ID.
static void liftRechecks(){
    enum Case {Overhand, Reverse, Continue, Slow, Halt, Guard, Claim, Clash,
               Perfect, Block, Parried, Shield, Another, Weapon, Scene, Miss,
               ChangedPass, Missing, Stopped, NoFocus, Lost, ChangedBlade, Collision, Draw, NewBody, NewWorld, ChangedAttack,
               Swap, NewParry, NewPerfect, Combo, OtherActor, Recenter};
    for(bool classic:{false,true})for(int hz:{20,30,45,60,72,80,90,120,144,165,240})
    for(bool two:{false,true})for(int c=Overhand;c<=Recenter;++c) {
        combat_style::useClassic=classic;
        reset(false,800);
        replayFocus=guard_focus::Read::Hero;
        auto& p=redirect::physicalPass;auto& m=redirect::intent;
        auto& core=redirect::core;
        p={};m={};core={};
        redirect::already=false;redirect::clashAtt=nullptr;
        redirect::g_consumedLocalOrigin=1;
        fixtureDodge=false;
        g_dodgeAt=0;
        ++redirect::g_simTicks;
        const u64 at=start+390,when=at+2796;
        query(start+200);query(at);
        atk::Cfg& cfg=redirect::acfg;cfg={};cfg.minSpeed=1.8f;cfg.minTravelCm=14.f;
        atk::V3 grip[2]{};
        melee::Cfg mc{};mc.rigidArc=true;mc.sweepMs=1;
        mc.minSpeed=cfg.minSpeed;mc.minTravelCm=cfg.minTravelCm;
        melee::Hit h{};
        melee::Target t{};t.id=melee::bodyOwnerId(0,regGen[0]);
        t.a={70,0,25};t.b={70,0,170};t.r=32;
        const melee::V3 origin={0,0,0};
        auto sample=[&](u64 qpc,float handX,float handZ,float tipX,float tipZ) {
            grip[1]={handX,25,handZ};
            const bool recog=m.step(qpc,{tipX,50,tipZ},grip,two,0,cfg,true,false,!classic)&atk::E_SWING;
            t.stroke=p.sample(qpc,m.motionAt,m.swingBeganAt,recog,m.armed,
                              m.lastSpeed<cfg.rearmSpeed,m.turns,40);
            if(recog){t.swingAt=uptime;motion(m.swingBeganAt-2796,uptime,2796);}
            t.reevalPass=p.recognizedPass && !p.rearmed;t.swingClockNow=uptime;
        };
        auto step=[&](u64 qpc,float x,float z){
            melee::Edge e{{x,0,z},{x,10,z+86.f}};
            if(c==ChangedBlade && qpc>when)e.source=melee::Edge::Fitted;
            if(c==Collision && qpc>when)e.limited=true;
            return core.step(qpc,e.guard,e.tip,&t,1,mc,&h,1,{},&origin,0,&e);
        };
        sample(when-12,12,-35,12,12);
        step(when-12,18,95);
        sample(when,9.1f,-33.8f,9.4f,12.9f);
        const auto initial=p.id;
        const int label=c*1000+hz;
        check(step(when,36,96)==1 && h.endedInside && initial && !p.recognizedPass,
              "unrecognized lift reaches real body",label);
        auto& a=observedAttacks.forActor(reg[0]);
        auto active=a;
        if(classic)active.owner=a.liftOwner;
        const auto lift=defensive_raise::measure(m,when,p.id);
        redirect::stopLifting(0,h,&t,1,active,lift,true,when,at);
        check(core.pendingMotion[0].redirect && !core.lastHit && !core.needExit[0] &&
              core.refusedPass[0]==initial,"only an undelivered short lift may change direction",label);
        int sent=0;bool recognized=false;
        for(int k=1;k<=48;++k){
            const int d=(1000*k+hz/2)/hz;
            if(d>120)break;
            uptime=at+d;
            ++redirect::g_simTicks;
            query(uptime);
            if(c==Guard)a.offer(10,uptime,p.id);
            if(c==Claim)redirect::already=true;
            if(c==Clash)redirect::clashAtt=reg[0],redirect::clashAt=uptime;
            if(c==Perfect)a.nativePerfect=uptime;
            if(c==Block)a.nativeBlock=uptime;
            if(c==Parried)a.nativeParry=uptime;
            if(c==Shield)t.shieldPending=true;
            if(c==Another && k==1)++regGen[0];
            if(c==Weapon && k==1)++*(u32*)(comps[0]+0x650);
            if(c==Scene && k==1)++fp::rigEpoch;
            if(c==Miss && k==1)t.a.x=t.b.x=220;
            if(c==NoFocus)replayFocus=guard_focus::Read::Other;
            if(c==Recenter)++redirect::g_consumedLocalOrigin;
            if(c==Draw)m.n=0;
            if(c==NewBody)fp::rigKind=634;
            if(c==NewWorld && k==1)++g_renderEpoch;
            if(c==ChangedAttack && k==1)++gtr::ph[0].occurrence;
            if(c==Swap)*(u8**)(ai[0]+0x570)=comps[1];
            if(c==NewParry && k==1)commit(10,uptime);
            if(c==NewPerfect && k==1)commit(11,uptime);
            if(c==Combo)gtr::ph[0].combo=true;
            if(c==OtherActor && k==1){query(uptime,1);commit(11,uptime,1);}
            const float s=c==Slow?.07f:.65f;
            const bool reverse=c==Reverse,up=c==Continue;
            const float z=reverse?0:up?.25f*d:-s*d;
            const float x=reverse?s*d:up?-s*d:0;
            sample(when+d,9.1f+x*.4f,-33.8f+z*.4f,9.4f+x,12.9f+z);
            if(c==Halt || c==Draw)m.motionAt=0;
            if(c==ChangedPass)t.stroke=0;
            if(c==Missing && k==1)continue;
            if(c==Stopped)p.rearmed=true;
            if(c==Lost)gtr::ph[0].st=0;
            if(t.stroke!=initial)break;
            recognized|=p.recognizedPass;
            sent+=step(when+d,36.f+x*.5f,96+z);
            t.a.x=t.b.x=70;
        }
        const bool wanted=c==Overhand || c==Reverse || c==OtherActor;
        check(sent==int(wanted) && (!wanted || recognized),"same overlap needs independently measured new direction",label);
        if(c==Another)--regGen[0];
        if(c==NewWorld)--g_renderEpoch;
    }
    redirect::already=false;redirect::clashAtt=nullptr;fixtureDodge=false;
    combat_style::useClassic=false;reset();
    replayFocus=guard_focus::Read::Unknown;
}

#endif
// Both styles, same sword charge in three .250 traces. Only signed vertical
// and horizontal lengths were recorded. Exercise both lateral directions and
// multiple controller rates without assuming the XR pose clock equals uptime.
static void risingIntercepts(){
#if REDIRECT_TEST
    liftRechecks();
#endif
 struct Trace {int age,span,queryAge; float gripZ,gripR,tipZ,tipR,radius,gap,tracked,closing;};
 const Trace traces[]={{406,12,16,1.2f,2.9f,.9f,2.6f,27,60.2f,2.8f,7.85f},
                       {422,41,0,5.9f,7.8f,4.8f,7.6f,27,58.1f,2.7f,6.02f},
                       {406,27,0,5.f,8.6f,3.6f,8.2f,19.6f,62.8f,3.99f,8.06f}};
 enum Trial { Plain,Blue,EarlierPass,Other,StartedFirst,Recognized,Outboard,Driven,Horizontal,
              Falling,OlderPose,Stale,ChangedOwner,ChangedTurn,Parried,Counter,OtherMotion,
              OpposedTip,FlatGuard,NoOwner,NewScene,OtherTarget,HighSpeed,Heavy,Red,NoTarget,SecondActor,TipCut,Young,Rearmed,Ended,Glance };
 for(bool classic:{false,true})for(int id:{0,1,2})for(int hz:{20,30,45,60,72,80,90,120,144,165,240})
 for(int side:{1,-1})for(bool two:{false,true})for(int trial=Plain;trial<=Glance;++trial){
    combat_style::useClassic=classic;
    reset(false,710);replayFocus=guard_focus::Read::Hero;
    g_parOpen={};g_parOpenOld={};nativeTurnPending=false;
    gtr::parryViewDeg=90;gtr::viewAngle=0;
    auto t=traces[id];
    const u64 hit=start+t.age,tracked=hit+2796;
    // Supply actual query samples before the touch in the chosen clock.
    const auto last=hit-(trial==Stale?66:t.queryAge);
    query(start+150);query(start+300);query(last);
    auto &a=observedAttacks.forActor(reg[0]);
    gtr::ak[0]={reg[0],key,0,trial==Red?2:trial==Blue?1:0,last};
    if(trial==Other)replayFocus=guard_focus::Read::Other;
    if(trial==NoTarget)replayFocus=guard_focus::Read::Unknown;
    if(trial==ChangedOwner)++*(u32*)(comps[0]+0x650);
    if(trial==ChangedTurn)++gtr::ph[0].occurrence;
    if(trial==Ended)gtr::ph[0].st=0;
    if(trial==StartedFirst)gtr::ph[0].start=gtr::ph[0].blowStart=hit-t.span+2;
    if(trial==Young)fp::rigKind=634;
    if(trial==Parried)a.nativeParry=hit-1;
    if(trial==Counter)gdg::parNote(g_parOpen,reg[0],key,hit-80);
    if(trial==Driven)t.closing=2.3f;
    if(trial==Outboard)t.radius=66.f;
    if(trial==OpposedTip)t.tipR*=-1;
    if(trial==NoOwner)*(u8**)(ai[0]+0x570)=nullptr;
    if(trial==NewScene)++fp::rigEpoch;
    if(trial==Falling){t.gripZ=-t.gripZ;t.tipZ=-t.tipZ;}
    if(trial==Horizontal)t.gripZ=t.tipZ=0;
    if(trial==Glance)t.gripZ=0;
    if(trial==TipCut)t.tipR=1.5f*t.gripR;
    if(trial==HighSpeed){t.tipR=64;t.gripR=16;t.tracked=26;t.closing=17.43f;t.radius=84;}
    if(trial==SecondActor){
        query(last,1);gtr::ak[1]={reg[1],key,0,0,last};gtr::ph[0].st=0;
    }
    atk::Intent hand{};atk::V3 grips[2]{};
    atk::Cfg cfg{};cfg.minSpeed=1.8f;cfg.minTravelCm=14.f;
    combat_contact::BladePass p{};
    const int count=std::max(1,(int)std::round(hz*t.span*.001));
    for(int i=0;i<=count;++i){
       const auto at=tracked-int(std::round((count-i)*double(t.span)/count));
       const float f=float(i)/count;
       grips[1]={12+side*t.gripR*f,25,-35+t.gripZ*f};
       const auto tip=atk::V3{12+side*t.tipR*f,52,12+t.tipZ*f};
       const auto ev=hand.step(at,tip,grips,two,0,cfg,true,false,!classic);
       const bool recognized=(ev&atk::E_SWING)!=0;
       p.sample(at,hand.motionAt,hand.swingBeganAt,recognized,hand.armed,
                hand.lastSpeed<cfg.rearmSpeed,hand.turns,40);
       if(recognized)motion(hand.swingBeganAt-2796,at-2796,2796);
    }
    if(trial==EarlierPass)p.id=tracked-145;
    if(trial==Recognized){p.recognizedPass=true;motion(hit-100,hit-10,2796);}
    if(trial==Rearmed)p.rearmed=true;
    if(trial==OtherMotion)hand.motionAt=0;
    contact::Input body{melee::bodyOwnerId(0,regGen[0]),p.id};
    body.speed=t.closing;
    combat_contact::LateIntercept pending{};
    const bool blocked=approachCaller(pending,body,p,hit,t.tracked,t.radius,t.gap,trial==OtherTarget ? 1:0,
                                    trial==Heavy,hand,trial==OlderPose?51:0,trial==FlatGuard?0.f:72.f);
    combat_style::useClassic=false;
    const bool want=trial==Plain || trial==Blue || trial==EarlierPass;
    const int label=10000000*classic+1000000*id+1000*trial+hz;
    // The preexisting 23 cm heel guard can independently veto the third case.
    if(id!=2 || want || trial==HighSpeed || classic)
      check(blocked==want,"short diagonal defense vs intentional attacks and counters",label);
    if(want)check(!pending.actor,"lift blocks this touch before the pending queue",label);
 }
 reset();replayFocus=guard_focus::Read::Unknown;gtr::viewAngle=0;
}
static void liftCallerCases() {
 using Focus=guard_focus::Read;
 for(int hz:{24,37,45,60,72,75,80,90,120,144,165,240}){
  for(int scenario=0;scenario<=23;++scenario){
    reset(false,710);replayFocus=Focus::Unknown;
    g_parOpen={};g_parOpenOld={};nativeTurnPending=false;
    gtr::parryViewDeg=90;gtr::viewAngle=0;
    const bool perfect=scenario==3;
    const auto hit=start+(perfect?209:453),tracked=hit+2796;
    if(scenario==1 || scenario==2 || perfect || scenario==17){
     query(start+87);commit(perfect?11:10,start+100);
     uptime=start+105;publishNativeParryTurn();
     if(!perfect)check(gdg::parOpen(parOf(reg[0]),reg[0],uptime,g_parOpenMs,g_parOpenHits),
                       "fixture has an unspent ordinary opening",scenario);
     if(scenario==2 || scenario==17){
        auto& p=gtr::ph[0];p.start=p.at=p.blowStart=start+205;++p.occurrence;
        startAttackWindup(reg[0],p.start);
        queryAttack(reg[0],key,p.start+1,adultAttackOwner(reg[0],comps[0]));
        queryAttack(reg[0],key,hit-8,adultAttackOwner(reg[0],comps[0]));
        check(!resolvedParryOpen(reg[0],hit),"counter cannot borrow a new windup",scenario);
     }
    }else if(scenario!=11){query(start+160);query(start+320);query(hit-8);}
    if(scenario==4)replayFocus=Focus::Other;
    if(scenario==5)replayFocus=Focus::Hero;
    if(scenario==6)gtr::viewAngle=121;
    if(scenario==7)gtr::ph[0].def=0;
    if(scenario==8)gtr::ph[0].st=0;
    if(scenario==9)++gtr::ph[0].occurrence;
    if(scenario==10)++*(u32*)(comps[0]+0x650);
    if(scenario==12)gtr::ph[0].start=gtr::ph[0].blowStart=hit-12;
    if(scenario==14)fp::rigKind=634;
    if(scenario==15)++regGen[0];
    if(scenario==16 || scenario==17 || scenario==20)replayFocus=Focus::Hero;
    const int kind=scenario==13?2:scenario==5?1:0;
    gtr::ak[0]={reg[0],key,0,kind,hit-8};
    atk::Intent hand{};atk::V3 grips[2]{};
    atk::Cfg cfg{};cfg.minSpeed=1.8f;cfg.minTravelCm=14.f;
    combat_contact::BladePass p{};
    const int count=std::min(scenario==23?10:32,std::max(2,(int)std::round(hz*.072)));
    for(int i=0;i<=count;++i){
      int back=(int)std::round((count-i)*1000./hz);
      const auto at=tracked-back;
      const float fraction=float(i)/count;
      const bool lateral=scenario==16||scenario==17||scenario==22;
      grips[1]={0,25,-51+(scenario==23?9.f:22.f)*fraction};
      const auto tip=atk::V3{lateral?52*fraction:0,52,lateral?-28.f:-42+(scenario==23?13.f:52.f)*fraction};
      const auto ev=hand.step(at,tip,grips,true,0,cfg,true,false,true);
      const bool recognized=(ev&atk::E_SWING)!=0;
      p.sample(at,hand.motionAt,hand.swingBeganAt,recognized,hand.armed,
               hand.lastSpeed<cfg.rearmSpeed,hand.turns,40);
      if(recognized)motion(hand.swingBeganAt-2796,at-2796,2796);
    }
    if(scenario==20){
        gtr::ph[0].start=gtr::ph[0].blowStart=hit-140;
        p.id=hand.motionAt=tracked-170;
    }
    if(scenario==18)p.rearmed=true;
    if(scenario==21 || scenario==22)*(u8**)(ai[0]+0x570)=comps[1];
    if(scenario==23)check(!p.recognizedPass && !g_lastSwingAt.load(),"live pre-recognition",hz);
    contact::Input body{melee::bodyOwnerId(0,regGen[0]),p.id};
    combat_contact::LateIntercept pending{};
    bool blocked=approachCaller(pending,body,p,hit,6.f,17,62,0,scenario==19,hand);
    bool expected=scenario==0 || scenario==2 || scenario==5 || scenario==23;
    check(blocked==expected,"lift same actor, old vs new windup and counters",scenario*1000+hz);
    if(blocked || scenario==1 || perfect || scenario==4)
        check(!pending.actor,"no duplicate queued defense or stolen counter",scenario);
    if(scenario==21 || scenario==22)check(!pending.actor,"component changed, no steal",scenario);
    if(scenario==15)--regGen[0];
  }
 }
 reset();replayFocus=Focus::Unknown;gtr::viewAngle=0;
}
#endif
#if APPROACH_SPEED
// Two close-body recognition events 47 ms apart do not imply two cuts.
// Reproduce the observed times in the detector, then feed actual crossing
// angles to the production branch. Vary the unrecorded player trajectory.
static void closeReversals(){
 for(int scenario=0;scenario<=10;++scenario){
    reset(false,710);replayDefense=true;replayRefused=false;replayBonus=false;
    const u64 hit=start+453,tick=hit+2796;
    for(u64 t=start+179;t<hit-5;t+=179)query(t);
    query(hit-5);
    atk::Cfg cfg{};cfg.minTravelCm=14;cfg.minSpeed=1.8f;cfg.rearmSpeed=.8f;cfg.turnCm=10;
    atk::Intent m{};atk::V3 hs[2]{};
    combat_contact::BladePass p{};
    int events=0;u64 stroke=0,second=0;
    auto sample=[&](int dt,float x){
        const u64 now=tick+dt;
        auto ev=m.step(now,{x,30,0},hs,true,0,cfg,true,false,true);
        stroke=p.sample(now,m.motionAt,m.swingBeganAt,ev&atk::E_SWING,m.armed,
                        m.lastSpeed<cfg.rearmSpeed,m.turns,40);
        if(ev&atk::E_SWING){
            if(++events==2)second=hit+dt;
            motion(m.swingBeganAt-2796,hit+dt,2796);
        }
    };
    sample(-45,0);sample(-31,20);sample(-16,32);sample(0,44);
    const auto hitPass=stroke;
    check(events==1 && g_lastSwingAt.load()==hit-31,"recorded fast approach onset",scenario);
    gtr::ak[0]={reg[0],key,0,0,hit-5};
    contact::Input h{melee::bodyOwnerId(0,regGen[0]),stroke};
    auto queued=queuedContact(p,h,tick,hit,stroke);
    combat_contact::LateIntercept pending{};
    auto& a=observedAttacks.forActor(reg[0]);
    pending.actor=reg[0];pending.attack=key;pending.first=a.first;pending.source=a.owner;
    observedAdvance(pending,hit,72,62,scenario==5?1:0);
    bool stopped=approachCaller(pending,h,p,hit,9,17,62,0,false,m);
    check(!stopped && pending.movingPass==stroke,"horizontal cut waits at the heel",scenario);
    pending.beganAtTouch=queued.intercept.beganAtTouch;
    pending.recognizedAtTouch=queued.intercept.recognizedAtTouch;
    queued.intercept=pending;
    const auto before=releasedCount;
    InterceptQueue q{};deliverQueued(q,&queued,hit);
    check(q.count==1,"hold body before steel",scenario);
    for(int n=1;n<=6;++n){
        int t=(n*94+3)/6;u64 at=hit+t;
        if(scenario==0)sample(t,44.f+13*n);
        else if(scenario==2)sample(t,n<=2?44.f+13*n:70.f-16*(n-2));
        else if(scenario==3)sample(t,n<=3?44.f-16*n:-4.f+16*(n-3));
        else if(scenario==4)sample(t,n<=3?44.f:44.f-16*(n-3));
        else sample(t,44.f-16*n);
        if(scenario!=6)query(at);else uptime=at;
        if(n==6){
            if(scenario==7)gtr::ph[0].st=0;
            if(scenario==8)gtr::ph[0].occurrence++;
            if(scenario==10)++regGen[0];
            recordCrossing(0,39,scenario==9?19.f:71.f,stroke,at,p);
            if(scenario==10)--regGen[0];
        }
        q.drain(at);
    }
    q.drain(hit+102);
    if(scenario==1)check(second==hit+16 && stroke!=hitPass,"real recognition changed pass");
    const bool defended=before==releasedCount||replayRefused;
    check(defended==(scenario==0 || (TURN_BRIDGE && scenario==1)),
          "allow only a proven continuous defense, preserve separate cuts",scenario);
    check(!q.count&&!replayBonus,"no stale queue or perfect bonus");
    replayDefense=false;
 }
}
#endif
static void approachWindow(){
#if APPROACH_SPEED
 closeReversals();
#endif
#if DEFENSIVE_LIFT
 openingProof();
 firstAttackPolls();
 liftCallerCases();
 risingIntercepts();
#endif
#if APPROACH_WAIT
 for(int hz:{24,37,45,60,72,75,80,90,120,144,165,240}){
  const int elapsed[]={437,453,453,469,437},age[]={0,16,31,16,3843},dt[]={63,47,94,63,63};
  const float gap[]={47,47,62,58,61},rad[]={33,33,17,17,34},speed[]={4.9f,4.9f,9.f,5.8f,5.9f};
  for(int i:{0,1,2,3,4}){
   for(int scenario:{1,2,3,4,6,7})
     check(!movementTrial(dt[i],gap[i],rad[i],speed[i],age[i],elapsed[i],i<2?509:710,
                          1,0,false,scenario,false,hz),
           "a different weapon, pass or ended attack cannot cancel this hit",1000*i+scenario);
   for(int response:{0,1,2,3,9,10,11})for(int other:{0,1})for(int late:{0,1})for(int repeat:{0,1}){
     bool want=!other && response!=0 && response!=3;
     bool veto=movementTrial(dt[i],gap[i],rad[i],speed[i],age[i],elapsed[i],i<2?509:710,
                             response,other,repeat,0,late,hz);
     check(veto==want,"wait only for a matching response",1000*i+10*response+other);
#if APPROACH_SPEED
     veto=movementTrial(dt[i],gap[i],rad[i],speed[i],age[i],elapsed[i],i<2?812:1453,
                        response,other,repeat,0,late,hz,true,0);
     check(veto==want,"early measured approach requires the same proof",1000*i+10*response+other);
#endif
   }
  }
#if APPROACH_SPEED
  for(int j=1;j<=28;j++){
    bool blocked=movementTrial(47,47,33,4.9f,16,453,812,0,0,false,0,false,hz,false,j);
    check(!blocked,"unqualified early attack stays immediate",j);
  }
#endif
 }
#endif
}
