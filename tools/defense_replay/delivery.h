// End-to-end checks of controller evidence, native defense receipts and
// late game-thread handoff. The engine and renderer are not launched.
#if RESOLVED && MOVING && LANDED_PROOF
// Compare a real, queued request replay against both delivery wrappers.
// Game animation, health and the AI verdict itself are not simulated here.
static void dispatchLifecycle(){
 for(int result:{9,10,11})for(int origin:{0,1,2,3})for(int other:{0,1})for(int path:{0,1,2}){
  for(int lag:{1,16,47,63,140,200,255}){
   const auto t=commitBeforeRenewal(result,result,0,16);
   const bool fresh=origin==1;
   const bool protectedAtTouch=origin==2;
   const int slot=other;
   const auto hit=t+(protectedAtTouch?(result==11?39:299):(result==11?109:323)),at=hit+lag;
   const u64 began=fresh?hit-64:t-100,seen=fresh?hit-23:t-22;
   const auto id=pass+origin;
   Req h{};h.i=slot;h.gen=regGen[slot];h.stroke=id;
   h.touchedAt=hit;h.physicalBegan=began;
   const combat_contact::DeferredTouch proof{reg[slot],key,start,id,hit,fp::rigEpoch.load(),false,began,seen,regGen[slot]};
   replayDefense=true;replayRefused=false;replayBonus=false;
   delivery::attempts=0;delivery::allowed=false;
   const bool clean=other||fresh;
   uptime=hit;
   if(origin==3){++gtr::ph[0].occurrence;query(hit-1,0,key+1);uptime=hit;}
   {
    const combat_contact::DeferredScope scope(releasedTouch,proof);
    if(path==0){
     const BladeDelivery context(id,hit);
     uptime=at;motion(hit+1,at);
     delivery::strike(slot,1.f,false,0,"katana");
    }else{
     delivery::save(h,path==2,lag);
     if(path==1){
      uptime=at-1;delivery::assistTick();check(!delivery::attempts,"assist waits for its deadline",lag);
     }
    }
   }
   if(path){
    uptime=at;motion(hit+1,at);
    if(path==1){delivery::assistTick();delivery::assistTick();}
    else{
     auto before=releasedCount;
     delivery::gdwHeldTick();delivery::gdwHeldTick();
     check(releasedCount==before+1,"guard replay dispatches once",lag);
     check(replaySeen.motionAt(reg[slot],id,hit,fp::rigEpoch.load(),regGen[slot]),"guard replay preserves measured onset",origin);
     check(replayRefused!=clean,"guard plan retains original protection",result*10+origin);
    }
   }
   if(path!=2){
    check(delivery::attempts==1&&delivery::calledAt==hit&&delivery::calledStroke==id,"strike sees original contact",lag);
    check(delivery::seen.motionAt(reg[slot],id,hit,fp::rigEpoch.load(),regGen[slot]),"strike sees measured onset",origin);
    check(delivery::allowed==clean,"direct and assisted protection agree",result*10+origin);
   }
   check(!releasedTouch.actor&&!deliveringStroke&&!deliveringTouch,"no leaked scopes",path);
  }
 }
 // A later attack can create combo protection but cannot steal a pending
 // first wind-up opening from another actor. Never replay into a new scene.
 for(int k:{0,1,2,3,4,5}){
  reset();query(start+21,1);auto &p=gtr::ph[k==1?1:0];
  const auto hit=start+43;
  Req h{};h.i=0;h.gen=regGen[0];h.stroke=pass;h.touchedAt=hit;h.physicalBegan=hit-72;
  const combat_contact::DeferredTouch proof{reg[0],key,start,pass,hit,fp::rigEpoch.load(),false,hit-72,hit-32,regGen[0]};
  {
   const combat_contact::DeferredScope scope(releasedTouch,proof);
   delivery::save(h,false,200);
  }
  p.combo=(k==1||k==2||k==3);
  if(k==3)p.st=3;
  if(k==4)++regGen[0];
  if(k==5)++fp::rigEpoch;
  delivery::allowed=false;delivery::attempts=0;uptime=hit+200;
  delivery::assistTick();
  check((delivery::attempts!=0)==(k<4),"assisted strike must not survive actor or scene reuse",k);
  check(delivery::allowed==(k==0||k==1||k==3),"assisted strike respects live combo on current enemy only",k);
  if(k==4)--regGen[0];
 }
 replayDefense=false;
}

static void nearbyGuard(){
 for(int result:{9,10,11})for(int phase:{0,1,2})for(int active:{0,1})for(int before:{0,1})for(int crossing:{0,1}){
  for(int tick:{4,7,11,14,16,22,31,42,50}){
   reset();const u64 stamp=start+79,hit=stamp+tick;
   gtr::ak[0]={reg[0],key,0,0,stamp};
   gtr::ak[1]={reg[1],key,0,0,stamp};
   motion(before?start-120:start+7,before?start-30:start+48);
   combat_contact::BladePass p{};p.id=pass;p.recognizedPass=true;
   query(stamp);recordedQuery(reg[0],key,result,active?pass:0);
   if(crossing)observedAttacks.forActor(reg[0]).crossed(stamp,pass);
   query(stamp,1);recordedQuery(reg[1],key,9,0);
   contact::Input body{melee::bodyOwnerId(0,regGen[0]),pass};
   contact::Input second{melee::bodyOwnerId(1,regGen[1]),pass};
   combat_contact::LateIntercept candidate{};
   const auto same=caller(body,p,hit,phase,false,false,7.f,0,&candidate);
   check(same==(active&&(!before||crossing)),"first attack is closed only for a matching moving intercept",result);
   check(!comboBlocksDelivery(reg[0]),"first query cannot start a combo",phase);
   check(!caller(second,p,hit,phase,false,false,7.f,1,&candidate),"same pass on another actor is eligible",result);
   check(!blockedAfter(hit,hit,pass,1),"guard answer cannot suppress unrelated early attack",result);
   // No weapon crossing or measured moving intercept on this other attack.
   p.id=pass+1;second.stroke=p.id;
   check(!caller(second,p,hit,phase,false,false,7.f,1),"unrelated fresh motion remains eligible",result);
  }
 }
 replayDefense=false;
}

#if SIGNAL_GUARD
static void fallbackGuard(){
 using Signal=combat_contact::SignalGuard;
 for(int invalid:{0,1,2,3,4,5,6,7,8,9}){
  reset();Signal guard{reg[0]};
  guard.observe(reg[1],0,8.f);
  if(invalid!=1)guard.observe(invalid==2?reg[1]:reg[0],invalid==3?0x03800001u:0x03800000u,invalid==4?1.f:0.f);
  if(invalid==5)guard.observe(reg[0],0,0.f);
  if(invalid==6)guard.observe(reg[0],0x03800000u,1.f);
  const float hp=invalid==7?0.f:invalid==8?1.e9f:100.f;
  check(guard.confirms(hp,invalid==9?75.f:hp)==(invalid==0),"only confirmed zero-damage guard",invalid);
 }
 for(int delay:{1,16,63,149,150,151,180,199,251,299,350,360,361})for(int invalid:{0,1,2,3,4,5,6,7,8,9,10}){
  reset(true);g_parOpen={};g_parOpenOld={};nativeTurnPending=false;
  const auto scene=fp::rigEpoch.load();
  const auto t=start+63,at=t+delay;
  motion(t-30,t-12);
  query(t);recordedQuery(reg[0],key,9,0);
  const auto who=reg[0];
  auto signal=incomingSwing(who,key,at);
  check(bool(signal.first)==(delay<=360),"guard follow duration obeyed",delay);
  if(invalid==1)++signal.instance;
  if(invalid==2)++signal.occurrence;
  if(invalid==3)++signal.first;
  if(invalid==4)signal.component=comps[1];
  if(invalid==5)++signal.attack;
  if(invalid==6)++signal.generation;
  if(invalid==7)++fp::rigEpoch;
  if(invalid==8)++g_renderEpoch;
  if(invalid==9)++gtr::ph[0].occurrence;
  if(invalid==10)++*(u32*)(comps[0]+0x650);
  uptime=at;
  guardedSignal(who,signal,scene,at);
  guardedSignal(who,signal,scene,at);
  const auto &history=observedAttacks.committed;
  const bool good=!invalid&&delay<=360;
  check(history.head==(good?1u:0u),"no false guard and no repeated same-instance guard",invalid);
  if(good){
   check(!nativeTurnPending.load()&&comboBlocksDelivery(who),"guard does not cause a turn or release a combo",delay);
   check(!gdg::parOpen(parOf(who),who,at,g_parOpenMs,g_parOpenHits),"no opening from a guard",delay);
   query(at+1,0,key+1);
   check(blockedAfter(at+47,at+47),"confirmed guard survives new attack",delay);
   check(!blockedAfter(at+47,at+47,pass,1),"other enemy not protected by guard",delay);
   motion(at+64,at+117);
   check(!blockedAfter(at+322,at+322,pass+1),"fresh attack after guard",delay);
  }
  if(invalid==8)--g_renderEpoch;
 }
 replayDefense=false;
}

#endif
#if SETTLED_OFFER
// A candidate 10 is returned to ordinary judgment when its final result is
// a block or a perfect. Changing attack rows between the receipt and the drain
// must not turn the same previously refused defensive touch into a hit.
static void ordinaryHoldLifecycle(){
 using Late=combat_contact::LateIntercept;
 for(int result:{9,10,11})for(int lag:{0,1,16,31,47,63,64}){
  for(int pos:{539,567,613})for(int other:{0,1})for(int delayed:{0,1}){
   reset();replayDefense=true;replayBonus=false;replayRefused=false;
   const auto hit=start+pos,t=hit+lag,drain=hit+79;
   query(start+225);query(start+372);
   const auto rec=hit-42;
   motion(rec-55,rec);
   const auto id=rec-55+1979;
   gtr::ak[0]={reg[0],key,0,0,hit-4};
   query(hit-4);recordedQuery(reg[0],key,10,0);
   combat_contact::BladePass p{};p.id=id;p.recognizedPass=true;
   contact::Input body{1,id};
   Late candidate{};
   check(!caller(body,p,hit,1,false,false,7.f,0,&candidate),"ordinary held offer alone is not a veto",result);
   check(candidate.actor==reg[0]&&candidate.ordinaryOffer,"ordinary candidate reached queue",result);
   auto h=queuedContact(p,body,hit+1979,hit,id);
   candidate.beganAtTouch=h.intercept.beganAtTouch;
   candidate.recognizedAtTouch=h.intercept.recognizedAtTouch;
   h.intercept=candidate;
   InterceptQueue q{};uptime=hit;
   if(!delayed)check(q.hold(h,hit)&&q.count,"hold ordinary at near-due boundary",result);
   const auto before=releasedCount;
   if(other){query(hit,1);recordedQuery(reg[1],key,result,id);}
   commit(result,t,other);publishNativeParryTurn();
   ++gtr::ph[0].occurrence;
   ++*(u32*)(comps[0]+0x650);
   queryAttack(reg[0],key+1,t+1,adultAttackOwner(reg[0],comps[0]));
   uptime=drain;
   if(delayed)deliverQueued(q,&h,drain);else q.drain(drain);
   const bool refused=releasedCount==before||replayRefused;
   check(!q.count&&!replayBonus,"ordinary queue neither leaks nor promotes",result);
   check(refused==(!other&&lag<=63),"matching ordinary candidate preserves confirmed result across turnover",1000*result+100*delayed+lag);
  }
 }
 replayDefense=false;
}

// Same-tick query turnover can preserve attack keys and timestamps. Test
// both the returned 9/11 judgment and ordinary 10 transport against stale IDs.
static void ordinaryIdentity(){
 using L=combat_contact::LateIntercept;
 for(int result:{9,10,11})for(int dt:{0,1,31,63,64}){
  reset();const auto contact=start+539,at=contact+dt,drain=contact+89;
  query(start+201);query(start+357);query(contact-3);
  recordedQuery(reg[0],key,10,0);
  auto &a=observedAttacks.forActor(reg[0]);
  auto candidate=L::overlap(a,reg[0],key,start,contact-3,contact,pass);
  candidate.early=true;
  check(candidate.source.accepts(a.owner),"ordinary offer captures attack identity",result);
  query(contact+17);recordedQuery(reg[0],key,10,0);
  for(int n:{0,1,2,3,4,5,6,7,8}){
   auto r=candidate;
   if(n==1)++r.first;
   if(n==2)++r.attack;
   if(n==3)++r.source.instance;
   if(n==4)++r.source.occurrence;
   if(n==5)r.source.component=comps[1];
   if(n==6)++r.source.scene;
   if(n==7)++r.source.world;
   if(n==8)++r.source.generation;
   check(bool(r.refreshed(a,contact,drain))==(n==0),"fresh proposal retains original owner",n);
  }
  // Deliberately write the receipt directly to exercise future and expired
  // timestamps independently of the live attack book and the other actor.
  auto &history=observedAttacks.committed;
  const auto &s=candidate.source;
  history.record({reg[0],s.component,s.scene,key,start,at,s.occurrence,s.generation,s.instance,result});
  combat_contact::DeferredTouch d{reg[0],key,start,pass,contact,s.scene,true,contact-100,contact-43,s.generation,s};
  check(!history.settledOffer(d,at-1),"future receipt cannot be observed",result);
  for(int n:{0,1,2,3,4,5,6,7,8,9,10,11,12}){
   auto p=d;
   if(n==1)++p.first;
   if(n==2)++p.attack;
   if(n==3)++p.source.instance;
   if(n==4)++p.source.occurrence;
   if(n==5)p.source.component=comps[1];
   if(n==6)++p.source.scene;
   if(n==7)++p.source.generation;
   if(n==8)++p.generation;
   if(n==9)p.actor=reg[1];
   if(n==10)++p.epoch;
   if(n==11)p.stroke=0;
   if(n==12)p.touched=at+1;
   check(history.settledOffer(p,drain)==(!n&&dt<=63&&result!=10),"exact post-touch 9/11 only",n);
  }
  // A second test uses a live result and its NativeTurn rather than history.
  history={};
  commit(result,std::max(at,contact+17));
  Req h{};h.gen=regGen[0];h.stroke=pass;h.touchedAt=contact;
  for(int n:{0,1,2,3,4,5}){
   h.intercept=candidate;
   if(n==1)++h.intercept.first;
   if(n==2)++h.intercept.attack;
   if(n==3)++h.intercept.source.instance;
   if(n==4)++h.intercept.source.occurrence;
   if(n==5)h.intercept.source.component=comps[1];
   check((InterceptQueue::decision(h,drain)==L::Decision::Defended)==(!n&&result==10&&dt<=63),"normal offer decision uses owner",n);
  }
 }
}

#endif
#endif
