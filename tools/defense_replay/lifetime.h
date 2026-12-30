// Regression tests for the separate lifetimes of a native defense receipt,
// an active wind-up query, and a queued physical blade contact.
#if RESOLVED && MOVING
// Actual request defense gate + final direct-delivery checks.
// The original controller pass is held constant except for deliberate fresh counters.
static bool blockedAfter(u64 t,u64 at,u64 id=pass,int slot=0){
 uptime=at;replayDefense=true;replayRefused=false;replayBonus=false;
 request(slot,1,false,0,"katana",nullptr,id,t,0);
 if(replayRefused)return true;
 const BladeDelivery d(id,t);
 return ordinaryParryProtected(slot,t,id,"deliver")||adultDefenseBlocks(reg[slot],at);
}

static u64 commitBeforeRenewal(int outcome,int ask,int next,int gap){
 reset();g_parOpen={};g_parOpenOld={};parAtt=nullptr;ripAtt=nullptr;nativeTurnPending=false;
 const u64 stamp=start+20, at=stamp+gap;
 if(ask)offer(stamp,ask,pass);else query(stamp);
 motion(start-9,start+8);
 commit(outcome,at);publishNativeParryTurn();
 if(next==1)startAttackWindup(reg[0],at+1);
 if(next==2)query(at+1,0,key+1);
 if(next==3){query(at+1,0,key+1);recordedQuery(reg[0],key+1,9,0);}
 if(next==4)offer(at+1,11,pass+1,1);
 if(next==5){query(at+1,0,key+1);recordedQuery(reg[0],key+1,9,0);offer(at+2,11,pass+1,1);}
 return at;
}

static void commitmentReplay(){
 // A later attack may replace the current attack entry or another foe may
 // take the global pointer. Neither authorizes the previous defensive pass.
 constexpr int rates[]={20,24,27,30,33,36,40,45,48,50,59,60,65,71,72,75,80,85,89,90,96,100,110,119,120,125,138,144,165,180,200,240};
 for(int out:{9,10,11})for(int offerCode:{0,out}){
  int lost[6]={}, denied[6]={}, delayed[6]={};
  const int duration=out==9?600:out==10?500:200;
  const int freshLimit=out==11?40:300;
  for(int mode=0;mode<=5;mode++){
   for(int gap:{16,150,151,199,275,352}){
    const u64 t=commitBeforeRenewal(out,offerCode,mode,gap);
    for(int hz:rates){
     const int dt=(1000+hz-1)/hz;
     for(int age:{dt,dt*2,freshLimit-1,freshLimit,duration-1,duration}){
      const u64 touch=t+age;
      if(age>=duration)continue;
      motion(t-29,t-12);
      const bool refused=blockedAfter(touch,touch);
      ++checks;
      if(!refused)++lost[mode];
      // Floor contacts must retain their original touch on eventual delivery.
      if(age==freshLimit-1){
       ++checks;
       if(!blockedAfter(touch,touch+dt))++delayed[mode];
      }
     }
     // A genuinely fresh counter must still pass, including a +109 ms perfect.
     motion(t+freshLimit,t+freshLimit+dt);
     const u64 touch=t+(out==11?109:325+dt);
     ++checks;if(blockedAfter(touch,touch,pass+2))++denied[mode];
     if(mode<4)check(!blockedAfter(t+dt,t+dt,pass,1),"other actor cannot inherit a defense",hz);
    }
    motion(t-25,t-6);
    check(!blockedAfter(t+duration,t+duration),"old defense expires",out);
   }
   if(lost[mode]||denied[mode]||delayed[mode]){
    ++disagreements;
    std::printf("GAP %s confirmed %d ask %d mode %d stale leaks=%d delayed leaks=%d fresh denied=%d\n",TAG,out,offerCode,mode,lost[mode],delayed[mode],denied[mode]);
   }
  }
 }
 replayDefense=false;
}
static void queuedDefenseLifetime(){
 for(const int result:{9,10,11}) {
  int late=0,leaked=0,denied=0;
  for(const int mode:{0,1,2,3,4,5}){
   const auto t=commitBeforeRenewal(result,result,mode,16);
   const int floor=result==11?40:300;
   const int limit=result==11?200:result==10?500:600;
   for(int age:{3,floor-2,floor-1,floor,floor+1,limit-47,limit-1}){
    for(int lag:{6,18,39,48,63,90,117}){
     const auto orig=t+age;
     const auto delivery=orig+lag;
     // A newer stroke in flight cannot authorize the older queued touch.
     motion(orig+1,delivery-1);
     ++checks;if(!blockedAfter(orig,delivery))++late;
     // Nor can aging out at delivery authorize a protected touch.
     motion(t-9,t-2);
     ++checks;if(!blockedAfter(orig,delivery))++leaked;
     const u64 fresh=t+(result==11?109:326);
     motion(t+floor,fresh-1);
     ++checks;if(blockedAfter(fresh,fresh+lag,pass+2))++denied;
    }
   }
  }
  if(late||leaked||denied){
   ++disagreements;
   std::printf("GAP %s delayed %d newer motion leaks=%d age-out leaks=%d fresh denied=%d\n",TAG,result,late,leaked,denied);
  }
 }
 replayDefense=false;
}
static void separateDefenseLifetime(){
 for(int first:{9,10,11})for(int second:{9,10,11}){
  int leaked=0,denied=0,wrongBonus=0;
  for(int gap:{1,16,33,47}) {
   const auto a=commitBeforeRenewal(first,first,0,20);
   const auto b=a+gap;
   offer(b,second,pass+1,1);
   commit(second,b,1);publishNativeParryTurn();
   const auto fresh=b+109;
   motion(b+41,b+96);
   for(int i:{0,1}){
    const int result=i?second:first;
    const bool veto=blockedAfter(fresh,fresh,pass+2,i);
    ++checks;
    if(result==11&&veto)++denied;
    if(result!=11&&!veto)++leaked;
    // Only require the last eligible perfect bonus. A superseded bonus must not
    // become attached to a different ordinary attacker.
    ++checks;if(result!=11&&perfectGuardAllowed(reg[i],fresh))++wrongBonus;
    ++checks;if(!blockedAfter((i?b:a)+4,fresh+15,i?pass+1:pass,i))++leaked;
   }
  }
  if(leaked||denied||wrongBonus){
   ++disagreements;
   std::printf("GAP %s pair %d/%d leaks=%d fresh denied=%d wrong bonus=%d\n",TAG,first,second,leaked,denied,wrongBonus);
  }
 }
 replayDefense=false;
}
static void nextDefenseLifetime(){
 for(int first:{9,10,11})for(int second:{9,10,11}){
  int leaked=0,denied=0,wrongBonus=0;
  for(int gap:{1,15,33,58,157}){
   const auto a=commitBeforeRenewal(first,first,0,9);
   const auto b=a+gap;
   ++gtr::ph[0].occurrence;
   ++*(u32*)(comps[0]+0x650);
   queryAttack(reg[0],key+1,b,adultAttackOwner(reg[0],comps[0]));
   uptime=b;
   recordedQuery(reg[0],key+1,second,pass+1);
   commit(second,b);publishNativeParryTurn();
   motion(b+40,b+95);
   // New receipt governs new contacts, the older receipt governs old ones.
   const bool veto=blockedAfter(b+109,b+109,pass+2);
   ++checks;
   if(second==11&&veto)++denied;
   if(second!=11&&!veto)++leaked;
   ++checks;if(second!=11&&perfectGuardAllowed(reg[0],b+109))++wrongBonus;
   ++checks;if(!blockedAfter(a+gap/2,b+110))++leaked;
  }
  if(leaked||denied||wrongBonus){
   ++disagreements;
   std::printf("GAP %s chain %d->%d leaks=%d fresh denied=%d wrong bonus=%d\n",TAG,first,second,leaked,denied,wrongBonus);
  }
 }
 replayDefense=false;
}

static void precommitLifetime(){
 for(int result:{9,10,11})for(int phase:{0,1}){
  int ignored=0,wrong=0,bonus=0;
  for(int hz:{20,24,36,45,47,59,60,72,80,90,100,110,120,144,165,240}){
   for(int dt:{1,16,31,62,63}){
    reset();replayDefense=true;
    const u64 hit=start+115,at=hit+dt;
    const int step=(1000+hz-1)/hz;
    const auto drain=hit+((64+step-1)/step)*step;
    query(hit-3);motion(hit-85,hit-42);
    combat_contact::BladePass p{};p.id=pass;p.recognizedPass=true;
    bool brushed=false;
    Req h{};h.stroke=pass;h.touchedAt=hit;h.gen=regGen[0];
    h.intercept=combat_contact::LateIntercept::approaching(observedAttacks.forActor(reg[0]),reg[0],key,hit,p,pass,hit-42,66,13,8,4,18,brushed);
    InterceptQueue q{};uptime=hit;
    check(q.hold(h,hit)&&q.count,"ambiguous early first pass",hz);
    query(at);recordedQuery(reg[0],key,result,pass);
    commit(result,at);
    // The attack ledger may be replaced in the next callback before the game thread drains.
    if(phase){
     ++gtr::ph[0].occurrence;
     ++*(u32*)(comps[0]+0x650);
     queryAttack(reg[0],key+1,at+1,adultAttackOwner(reg[0],comps[0]));
    }
    const auto released=releasedCount;
    uptime=drain;replayRefused=false;replayBonus=false;
    q.drain(drain);
    ++checks;if(releasedCount>released&&!replayRefused)++ignored;
    ++checks;if(q.count)++wrong;
    ++checks;if(replayBonus)++bonus;
   }
  }
  if(ignored||wrong||bonus){
   ++disagreements;std::printf("GAP %s pre-contact receipt %d newAttack=%d leak=%d not drained=%d bonus=%d\n",TAG,result,phase,ignored,wrong,bonus);
  }
 }
 replayDefense=false;
}
// Recorded outcomes are answers to the game's candidate query. A moving
// intercept can be answered with a block if that is the only supported code.
static void measuredFallback(){
 for(int answer:{9,10,11})for(int measured:{0,1}){
  reset();motion(start+27,start+63);
  gtr::ak[0]={reg[0],key,0,0,start+78};
  for(int dt:{78,94,109}){query(start+dt);recordedQuery(reg[0],key,answer,measured?pass:0);}
  combat_contact::BladePass p{};p.id=pass;p.recognizedPass=true;
  contact::Input body{1,pass},shield{2,pass};
  const u64 hit=start+125;
  check(caller(body,p,hit,0)==bool(measured),"same moving intercept even when only a block is supported",answer);
  check(caller(shield,p,hit,0)==bool(measured),"same intercept cannot hit via shield",answer);
  check(!caller(body,p,hit,1,true),"charged cut not a measured light intercept",answer);
  p.id=pass+1;body.stroke=pass+1;
  check(!caller(body,p,hit,0),"unrelated swing cannot inherit held answer",answer);
  check(!perfectGuardAllowed(reg[0],hit),"proposal alone does not grant bonus",answer);
 }
}
// A second defense is possible during one long stream of held queries.
// Requiring fresh measured motion and an actual crossing avoids punishing
// the first independently recognized cut following a stale guard.
static void replacementIntercept(){
 for(int held:{9,10,11})for(int answer:{9,10,11}){
  int missed=0,denied=0;
  for(int order:{0,1})for(int measured:{0,1})for(int crossing:{0,1,2}) {
   reset(false,1650);
   motion(start-50,start-20);offer(start+47,10,pass);
   const u64 latest=start+377,touch=latest+16;
   for(u64 now=start+63;now<latest;now+=16){
    query(now);recordedQuery(reg[0],key,held,0);
   }
   motion(start+250,start+315);
   gtr::ak[0]={reg[0],key,0,0,latest};
   auto& a=observedAttacks.forActor(reg[0]);
   const auto meet=[&](){if(crossing)a.crossed(latest,pass+crossing);};
   query(latest);
   if(!order)meet();
   recordedQuery(reg[0],key,answer,measured?pass+1:0);
   if(order)meet();
   combat_contact::BladePass p{};p.id=pass+1;p.recognizedPass=true;
   contact::Input body{1,pass+1};
   const bool claim=caller(body,p,touch,1);
   const bool expected=measured && crossing==1;
   ++checks;
   if(expected&&!claim)++missed;
   if(!expected&&claim)++denied;
   check(!a.matchesIntercept(pass,touch,gtr::icpt::leadMs),"expired initial pass stays expired",answer);
   p.id=pass+3;body.stroke=p.id;
   check(!caller(body,p,touch,1),"independent swing cannot be claimed by prior crossing",answer);
  }
  if(missed||denied){
   ++disagreements;
   std::printf("GAP %s held %d replacement %d missed=%d other swing suppressed=%d\n",TAG,held,answer,missed,denied);
  }
 }
}
// The native result may arrive after the last poll's 150 ms lifetime.
// Retaining that result must not revive the old query, turn the player,
// or promote a late block to an ordinary or perfect counter.
static void expiredQueryBlock(){
 for(int gap:{151,199,275,352})for(int ask:{0,9,10,11}){
  const auto at=commitBeforeRenewal(9,ask,0,gap);
  const auto &a=observedAttacks.forActor(reg[0]);
  check(!a.activeAt(at),"expired query not live",gap);
  check(!a.nativeBlock,"a delayed receipt must not revive expired attack ownership",gap);
  check(!parAtt.load()&&!ripAtt.load(),"block cannot trigger a parry turn or a riposte",gap);
  check(!perfectGuardAllowed(reg[0],at+7)&&!confirmedPlainAt(reg[0],at+7),"confirmed block cannot promote old query",gap);
  query(at+2,0,key+1);
  motion(at-62,at-12);
  check(blockedAfter(at+16,at+16),"delayed guard protects same victim",gap);
  check(!blockedAfter(at+16,at+16,pass,1),"unrelated enemy remains vulnerable",gap);
  motion(at+80,at+135);
  check(blockedAfter(at+299,at+339,pass+1),"recent block retains precise original contact time",gap);
  check(!blockedAfter(at+301,at+301,pass+1),"after block fresh counter allowed",gap);
  ++regGen[0];regBornAt[0]=at+8;
  check(!blockedAfter(at+18,at+20),"delayed block must not follow actor recycle",gap);
  --regGen[0];
 }
 replayDefense=false;
}
#if HISTORY
static void sameMillisecondReceipt(){
 for(int result:{9,10,11}){
  for(int mismatch:{0,1,2}){
   reset();
   // The first-query clock can repeat in a single Windows clock quantum.
   const auto touch=start,receipt=touch+15;
   motion(start-55,start-10);
   combat_contact::BladePass p{};p.id=pass;p.recognizedPass=true;
   bool brushed=false;
   Req h{};h.stroke=pass;h.touchedAt=touch;h.gen=regGen[0];
   h.intercept=combat_contact::LateIntercept::approaching(observedAttacks.forActor(reg[0]),reg[0],key,touch,p,pass,start-10,66,13,8,4,18,brushed);
   InterceptQueue q{};uptime=touch;
   check(q.hold(h,touch)&&q.count,"held on current swing",result);
   if(mismatch==1)++*(u32*)(comps[0]+0x650);
   if(mismatch==2)++gtr::ph[0].occurrence;
   queryAttack(reg[0],key,touch,adultAttackOwner(reg[0],comps[0]));
   commit(result,receipt);
   const auto before=releasedCount;
   uptime=touch+87;q.drain(uptime);
   check(!q.count,"early decision drained",result);
   check((before==releasedCount)==(mismatch==0),"same milliseconds still require matching instance and occurrence",result*10+mismatch);
  }
 }
}
// Relative clocks from two historical attacks. The final receipt has to
// override a higher proposal even if the next attack has already started.
static void historicalDecisions(){
 for(bool turnover:{false,true})for(bool blue:{false,true}){
  reset(false,blue?1245:947);
  const u64 hit=start+(blue?1219:969);
  const u64 first=start+(blue?766:188),last=start+(blue?1062:656);
  auto poll=[&](u64 t,int answer){query(t);recordedQuery(reg[0],key,answer,0);};
  for(u64 t=start+63;t<first;t+=63)query(t);
  motion(first-71,first-30);
  for(u64 t=first;t<last;t+=15)poll(t,blue?11:10);
  poll(last,blue?11:10);
  for(u64 t=last+16;t<hit;t+=16)poll(t,blue?10:9);
  const auto *proposal=ctRec(reg[0]);
  check(proposal&&proposal->outcome==(blue?11:10),"strongest proposal retained before final result");
  commit(blue?10:9,hit);publishNativeParryTurn();
  if(turnover)query(hit+1,0,key+1);
  motion(hit+47,hit+89);
  check(blockedAfter(hit+109,hit+109,pass+1),"actual defense denied false perfect counter");
  check(!perfectGuardAllowed(reg[0],hit+109),"no bonus from an old proposal");
  check(!blockedAfter(hit+327,hit+327,pass+1),"eligible post-defense follow-up remains legal");
  motion(hit-81,hit-24);
  check(blockedAfter(hit+465,hit+465,pass),"stale attack cannot evade final result");
  check(blockedAfter(hit+551,hit+551,pass)!=blue,"600 ms block and 500 ms ordinary stay different");
  check(!blockedAfter(hit+601,hit+601,pass),"post-impact timer expires normally");
 }
 replayDefense=false;
}
// Hooks can report a single contact repeatedly, including a promotion.
// A promotion should apply from its own time, without moving the first
// result or allowing a later downgrade to restart either timer.
static void defenseHistory(){
 for(int first:{9,10,11})for(int next:{9,10,11})for(int age:{1,39,141,180,240}){
  reset();
  constexpr u64 at=start+20;
  motion(start-10,start+10);
  offer(start+15,first);commit(first,at);
  commit(next,at+age);
  auto &hist=observedAttacks.committed;
  auto old=hist.latest(reg[0],fp::rigEpoch.load(),1,start,at);
  auto current=hist.latest(reg[0],fp::rigEpoch.load(),1,start,at+age);
  check(old.outcome==first&&old.at==at,"later callback cannot change earlier history",age);
  check(current.outcome==std::max(first,next)&&current.at==at+(next>first?age:0),"only promotion starts a new timer",age);
 }
 for(unsigned lane=0;lane<2;++lane){
  reset();
  auto &hist=observedAttacks.committed;
  for(unsigned n=0;n<133;++n){
   const unsigned i=(n+lane)%2;
   const auto first=start+n*170,at=first+135;
   ++gtr::ph[i].occurrence;
   ++*(u32*)(comps[i]+0x650);
   queryAttack(reg[i],key,first,adultAttackOwner(reg[i],comps[i]));
   commit(9+n%3,at,i);
   const auto current=hist.latest(reg[i],fp::rigEpoch.load(),1,start,at);
   check(current.at==at&&current.outcome==int(9+n%3),"ring wrap keeps newest matching defense",n);
   check(!hist.latest(reg[i],fp::rigEpoch.load(),2,start,at).actor,"ring wrap cannot affect reused actor",n);
   check(!hist.latest(reg[i],fp::rigEpoch.load()+1,1,start,at).actor,"ring wrap cannot cross scene",n);
  }
 }
}
#endif
#if MOTION_PROOF
// A real counter can be waiting on the native guard plan while the player
// begins another swing. Neither that later motion nor the lack of a live
// tracker sample can authorize or invalidate the original queued contact.
// Exercise the same request capture and immediate delivery as the game tick,
// not just a manually populated DeferredTouch. The blade clock deliberately
// differs from tick uptime so cross-clock errors do not pass by accident.
static void deliveryMotion(){
 for(int result:{9,10,11})for(int live:{0,1,2,3}){
  for(int lag:{0,1,16,31,47,63,90,140})for(int send:{0,1}){
   const auto t=commitBeforeRenewal(result,result,0,16);
   const auto hit=t+(result==11?109:331),arrival=hit+lag;
   const auto actor=reg[0];
   const u64 scene=fp::rigEpoch.load();
   const u32 gen=regGen[0];
   const u64 began=hit-62,recognized=hit-25;
   // The tracker can revise the start but must retain the physical pass.
   const int offset=result==9?-370:1979;
   const u64 onset=began+offset;
   combat_contact::BladePass p{};
   const auto id=p.sample(onset+18,onset-7,0,false,false,false,1,220);
   p.sample(recognized+offset,onset,onset,true,false,false,1,220);
   contact::Input body{1,id};
   motion(began,recognized,offset);
   auto h=queuedContact(p,body,hit+offset,hit,onset);
   check(h.intercept.beganAtTouch==began&&h.intercept.recognizedAtTouch==recognized,"direct queue stamps correct proof",result);
   check(h.physicalBegan==began-7&&h.stroke==id,"revised motion does not change stroke identity",result);
   if(!lag&&!send&&!live){
    for(int invalid:{1,2,3,4,5,6,7,8,9,10}){
     auto changed=p;
     motion(began,recognized,offset);
     if(invalid==1)++changed.id;
     if(invalid==2)changed.recognizedPass=false;
     if(invalid==3)changed.rearmed=true;
     if(invalid==4)++g_lastSwingBeganAt;
     if(invalid==5)g_lastSwingAt=hit+1;
     if(invalid==6)g_lastSwingBeganTick=recognized+1;
     if(invalid==7)g_lastSwingBeganTick=0;
     if(invalid==8)fp::rigKind=634;
     if(invalid==9)g_playFlat=true;
     const auto bad=queuedContact(changed,body,hit+offset,hit,onset,invalid==10);
     check(!bad.intercept.recognizedAtTouch&&!bad.intercept.beganAtTouch,"no proof on ineligible contact",invalid);
     fp::rigKind=655;g_playFlat=false;
    }
   }
   motion(began,recognized,offset);
   if(lag){
    if(live==0)motion(hit+1,arrival);
    if(live==1)motion(t-75,t-40);
    if(live==2)motion(0,0);
    if(live==3)motion(0,arrival);
   }
   replayDefense=true;replayRefused=false;replayBonus=false;
   const auto calls=releasedCount;
   InterceptQueue q{};
   if(send){
    h.intercept.actor=actor;
    uptime=arrival;
    InterceptQueue::deliver(h,scene,arrival);
   }else deliverQueued(q,&h,arrival);
   check(releasedCount==calls+1,"queued contact delivered exactly once",result);
   check(replaySeen.motionAt(actor,id,hit,scene,gen),"queue preserves motion evidence",result);
   check(!replayRefused,"original counter remains eligible after live motion changes",result);
   check(replayBonus==(result==11),"only original perfect counter earns bonus",result);
   check(!releasedTouch.actor,"delivery restores previous motion scope",result);
#if LANDED_PROOF
   {
    const combat_contact::DeferredScope replay(releasedTouch,replaySeen);
    const auto src=result==11?"katana (perfect-parry counter)":"katana";
    check(landedCut(0,src,id,hit,false)==(result==11),"prepare optional finish only for a confirmed counter",result);
    check(!eg::landedStamp,"no ordinary counter consumed on guarded hit",result);
    check(landedCut(0,src,id,hit,true)==(result==11),"perfect finish remains eligible after reversal",result);
    check(eg::landedStamp==(result==10?recognized:0),"ordinary opening charged to actual stroke",result);
   }
#endif
   // Changing the current swing to a credible fresh reversal cannot rescue
   // the original unqualified contact in either route.
   h.intercept.beganAtTouch=t-70;
   h.intercept.recognizedAtTouch=t-35;
   motion(began,recognized,offset);
   replayRefused=false;replayBonus=false;
   if(send)InterceptQueue::deliver(h,scene,arrival);else deliverQueued(q,&h,arrival);
   check(replayRefused&&!replayBonus,"no fresh counter by borrowing a later motion",result);
  }
 }
 replayDefense=false;
}
static void motionAtContact(){
 using Deferred=combat_contact::DeferredTouch;
 for(int result:{9,10,11}){
  int missed=0,stale=0,badOwner=0,bonus=0;
  for(int mode:{0,1,2,3,4,5})for(int lag:{16,31,47,63,78,90,140}){
   const auto t=commitBeforeRenewal(result,result,mode,16);
   const auto hit=t+(result==11?109:331),arrival=hit+lag;
   const auto actor=reg[0];
   const u64 scene=fp::rigEpoch.load(),id=pass+2;
   const u32 gen=regGen[0];
   Deferred original{actor,key,start,id,hit,scene,false};
   original.began=hit-62;original.recognized=hit-25;original.generation=gen;
   const auto matches=[&](const Deferred &p){return p.motionAt(actor,id,hit,scene,gen);};
   check(matches(original),"fresh original recognition belongs to contact",result);
   motion(original.began,original.recognized);
   check(!blockedAfter(hit,hit,id),"fresh initial counter",result);
   // Recognition by a new controller pass cannot revoke old authorization.
   motion(hit+1,arrival-1);
   for(int invalid:{0,1,2,3,4,5,6,7,8,9,10}){
    auto p=original;
    switch(invalid){
     case 1:p.actor=reg[1];break;
     case 2:++p.stroke;break;
     case 3:--p.touched;break;
     case 4:++p.epoch;break;
     case 5:++p.generation;break;
     case 6:p.recognized=hit+1;break;
     case 7:p.began=p.recognized+1;break;
     case 8:p.began=0;break;
     case 9:p.recognized=0;break;
     case 10:p.generation=0;break;
    }
    ++checks;if(bool(matches(p))!=(invalid==0))++badOwner;
    const combat_contact::DeferredScope scope(releasedTouch,p);
    const bool veto=blockedAfter(hit,arrival,id);
    ++checks;
    if(invalid==0){
     if(veto)++missed;
     if(!mode&&result==11&&!replayBonus)++bonus;
    } else if(!veto)++badOwner;
   }
   check(!releasedTouch.actor,"motion snapshot scope restored");
   // An originally stale sweep remains stale despite an eligible reversal.
   auto old=original;old.began=t-70;old.recognized=t-21;
   motion(hit+1,arrival-1);
   {
    const combat_contact::DeferredScope scope(releasedTouch,old);
    ++checks;if(!blockedAfter(hit,arrival,id))++stale;
   }
   // Nor should a reversal after a protected touch give a counter bonus.
   auto early=original;early.touched=t+9;early.began=t-45;early.recognized=t-15;
   motion(original.began,original.recognized);
   {
    const combat_contact::DeferredScope scope(releasedTouch,early);
    ++checks;if(!blockedAfter(early.touched,hit,id))++stale;
   }
  }
  if(missed||stale||badOwner||bonus){
   ++disagreements;
   std::printf("GAP %s original motion %d counter revoked=%d stale leaked=%d bad identity=%d bonus lost=%d\n",TAG,result,missed,stale,badOwner,bonus);
  }
 }
 replayDefense=false;
}
#endif
#endif

#include "delivery.h"
static void defenseLifetime(){
#if RESOLVED && MOVING
#if HISTORY
 defenseHistory();
 sameMillisecondReceipt();
 historicalDecisions();
#endif
 commitmentReplay();
 expiredQueryBlock();
 queuedDefenseLifetime();
 separateDefenseLifetime();
 nextDefenseLifetime();
 precommitLifetime();
 measuredFallback();
 replacementIntercept();
#if MOTION_PROOF
 motionAtContact();
 deliveryMotion();
#endif
#if LANDED_PROOF
 dispatchLifecycle();
 nearbyGuard();
#if SIGNAL_GUARD
 fallbackGuard();
#endif
#if SETTLED_OFFER
 ordinaryHoldLifecycle();
 ordinaryIdentity();
#endif
#endif
#endif
}
