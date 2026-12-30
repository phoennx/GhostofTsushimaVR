static void extraEffects(){
#if MOVING
 using L=combat_contact::LateIntercept;
 replayDefense=true;
 for(int pos:{100,535,566,970})for(int type:{0,1,2,3})for(int newActor:{0,1})for(int dt:{35,49,62,63,64}){
  const u64 hit=start+pos, offerAt=hit+dt, drainAt=hit+72;
  reset();
  for(u64 t=start+180;t<hit-4;t+=180)query(t);
  query(hit-4);
  const u64 recognized=hit-45;
  motion(recognized-40,recognized);
  auto &a=observedAttacks.forActor(reg[0]);
  combat_contact::BladePass p{};p.id=pass;p.recognizedPass=true;
  bool brushed=false;
  Req touch{};touch.stroke=pass;touch.touchedAt=hit;touch.gen=1;
  touch.intercept=L::approaching(a,reg[0],key,hit,p,pass,recognized,66,13,8,4,18,brushed);
  InterceptQueue q{};uptime=hit;
  const bool delayedTick=type==2||type==3;
  if(!delayedTick)check(q.hold(touch,hit)&&q.count,"moving pending",pos);
  const auto released=releasedCount;
  const u64 attack=type==1||type==3?key+1:key;
  query(offerAt,newActor,attack);recordedQuery(reg[newActor],attack,11,pass+1);
  uptime=drainAt;replayRefused=false;replayBonus=false;
  if(delayedTick){
   if(!q.hold(touch,drainAt))request(0,1,false,0,"katana",nullptr,pass,hit,0);
  } else q.drain(drainAt);
  const bool canceled=releasedCount==released||replayRefused;
  check(!replayBonus,"new incoming candidate must not confer bonus");
  if(newActor)check(!canceled,"different actor's late 11 cannot retroactively own previous contact",type);
  else if(pos!=566)observe(!canceled, "separate 11 after non-due contact cannot retroactively cancel it on drain or delayed first hold");
 }
 replayDefense=false;
#endif
}
static void nativeGameThread(){
 auto penalty=[](int i,u64 now){return gdg::parOpen(parOf(reg[i]),reg[i],now,g_parOpenMs,g_parOpenHits);};
 auto clean=[](){reset(true);g_parOpen={};g_parOpenOld={};nativeTurnPending=false;parAtt=nullptr;parAt=0;ripAtt=nullptr;};
 clean();commit(10,start+23);uptime=start+28;publishNativeParryTurn();
 check(parAtt.load()==reg[0],"plain turn on actual parry");
 observe(penalty(0,uptime),"native-only receipt not reconciled on game thread before first offer");
 gdg::parHit(parOf(reg[0]),reg[0],pass);
 commit(10,start+38);uptime=start+53;publishNativeParryTurn();
 if(penalty(0,uptime))check(parOf(reg[0]).hits==1,"duplicate callback cannot refresh opening");
 clean();commit(10,start+23);query(start+27,0,key+1);gtr::ph[0].combo=true;gtr::ph[0].occurrence++;
 uptime=start+55;publishNativeParryTurn();
 observe(penalty(0,uptime),"native-only first parry lost on next query before game-thread reconciliation");
 check(comboBlocksDelivery(reg[0]),"new combo must stay protected on native-only receipt reconciliation");
 clean();commit(11,start+27);uptime=start+38;publishNativeParryTurn();
 check(!penalty(0,uptime)&&ripAtt.load()==reg[0]&&!parAtt.load(),"perfect does not force turn or normal opening");
 clean();commit(10,start+24);commit(11,start+28);uptime=start+36;publishNativeParryTurn();
 check(!penalty(0,uptime)&&ripAtt.load()==reg[0],"resolved perfect supersedes any normal");
 clean();query(start+15,1);commit(10,start+23);commit(10,start+27,1);uptime=start+33;publishNativeParryTurn();
 check(!parAtt.load(),"never face two incoming attackers");
 observe(penalty(0,uptime)&&penalty(1,uptime),"simultaneous plain results lose opening under single-turn gate");
 clean();commit(10,start+17);++regGen[0];regBornAt[0]=start+21;uptime=start+28;
 publishNativeParryTurn();check(!penalty(0,uptime),"recycled target no ordinary opening");--regGen[0];
 clean();commit(10,start+23);++fp::rigEpoch;uptime=start+28;
 publishNativeParryTurn();check(!penalty(0,uptime),"reloaded scene no ordinary opening");
}
static void lateCommitAndRepeat(){
#if MOVING
 using L=combat_contact::LateIntercept;
 replayDefense=true;
 for(const int hz:{24,36,45,60,72,80,90,100,120,144,165,240}){
  for(const int phase:{0,1})for(int result:{9,10,11}){
   reset();query(start+260);query(start+412);const u64 hit=start+539;
   const auto offerAt=hit+35;
   const auto frame=std::max<unsigned>(1,1000/hz);
   const auto drain=hit+((64+frame-1)/frame)*frame;
   query(hit-5);motion(hit-115,hit-73);
   auto &a=observedAttacks.forActor(reg[0]);
   combat_contact::BladePass p{};p.id=pass;p.recognizedPass=true;
   Req touch{};touch.stroke=pass;touch.touchedAt=hit;touch.gen=1;
   bool brush=false;
   touch.intercept=L::approaching(a,reg[0],key,hit,p,pass,hit-73,66,13,8,4,18,brush);
   InterceptQueue q{};uptime=hit;
   check(q.hold(touch,hit)&&q.count,"delayed second review",hz);
   query(offerAt);recordedQuery(reg[0],key,result,phase?pass+1:pass);
   if(!phase)commit(result,offerAt);
   uptime=drain;replayRefused=false;replayBonus=false;
   const auto released=releasedCount;
   q.drain(drain);
   if(!phase){
    check(released==releasedCount,"all native results inside window veto the pending contact",hz);
    continue;
   }
   const bool delivered=releasedCount==released+1 && replaySeen.matches(reg[0],pass,hit,fp::rigEpoch.load());
   observe(delivered,"released contact must preserve its original proof");
   if(!delivered)continue;
   check(releasedCount==released+1 && !replayRefused,"later offer alone cannot retroactively suppress early touch",hz);
   const auto proof=replaySeen;
   check(!releasedTouch.actor,"DeferredScope must restore owner",hz);
   // Simulate pass through guard plan / native assist queue.
   auto send=[&](const combat_contact::DeferredTouch& d,u64 t,u64 p,u64 original){
    const auto scene=fp::rigEpoch.load();uptime=t;
    combat_contact::DeferredScope scope(releasedTouch,d.forPass(reg[0],p,original,scene));
    deliveringStroke=p;deliveringTouch=original;
    return ordinaryParryProtected(0,original,p,"pre-strike")||adultDefenseBlocks(reg[0],uptime);
   };
   check(!send(proof,drain+5,pass,hit),"same touch keeps early classification in held delivery",hz);
   check(send(proof,drain+5,pass+1,hit+50),"separate pass obeys current protection",hz);
   check(send(proof,drain+5,pass,hit+51),"second impact on same pass obeys current protection",hz);
   commit(result,drain+6);
   check(send(proof,drain+10,pass,hit),"actual receipt survives repeated queued checks",hz);
   check(!releasedTouch.actor,"no stale ordinary scope",hz);
  }
 }
 replayDefense=false;
#endif
}
static void postPublication(){
#if RESOLVED
 auto clean=[](){reset(true);g_parOpen={};g_parOpenOld={};nativeTurnPending=false;parAtt=nullptr;parAt=0;ripAtt=nullptr;};
 auto open=[](int i){return gdg::parOpen(parOf(reg[i]),reg[i],uptime,g_parOpenMs,g_parOpenHits);};
 auto issue=[&](){clean();commit(10,start+23);uptime=start+28;publishNativeParryTurn();check(open(0),"initial normal opening");};
 issue();++regGen[0];regBornAt[0]=start+31;uptime=start+42;
 publishNativeParryTurn();Flurry::reconcile(0,uptime);
 observe(!open(0),"published normal opening carried to recycled enemy");
 --regGen[0];
 issue();++fp::rigEpoch;uptime=start+42;
 publishNativeParryTurn();Flurry::reconcile(0,uptime);
 observe(!open(0),"published normal opening carried after scene change");
 issue();commit(11,start+36);uptime=start+42;
 publishNativeParryTurn();Flurry::reconcile(0,uptime);
 observe(!open(0),"published normal opening survived later 11 on same attack");
 check(!ordinaryWindowAt(0,uptime,uptime,300),"published 11 reclassifies 10");
 issue();query(start+39,0,key+1);commit(11,start+44);uptime=start+47;
 publishNativeParryTurn();Flurry::reconcile(0,uptime);
 check(open(0),"later unrelated perfect must not erase earlier opening");
 issue();query(start+39,0,key+1);commit(9,start+44);uptime=start+49;
 publishNativeParryTurn();Flurry::reconcile(0,uptime);
 check(open(0),"later block cannot erase earlier opening");
#endif
}
static void relaunchChecks(){
#if RESOLVED
 auto owner=[](int i){return adultAttackOwner(reg[i],comps[i]);};
 auto open=[](int i){return gdg::parOpen(parOf(reg[i]),reg[i],uptime,g_parOpenMs,g_parOpenHits);};
 auto clean=[](){reset(true);g_parOpen={};g_parOpenOld={};nativeTurnPending=false;parAtt=nullptr;parAt=0;ripAtt=nullptr;};
 // Confirm two different actors keep their own tracked openings independent.
 clean();query(start+8,1);commit(10,start+25,0);commit(10,start+29,1);uptime=start+42;publishNativeParryTurn();
 check(open(0)&&open(1),"two ordinary openings published");
 ++regGen[1];regBornAt[1]=start+48;uptime=start+60;
 check(open(0)&&!open(1),"recycled other address cannot close first opening");
 --regGen[1];
 clean();commit(10,start+25);uptime=start+42;publishNativeParryTurn();
 check(gdg::parHit(parOf(reg[0]),reg[0],pass),"opening spent one real hit");
 ++gtr::ph[0].occurrence;
 queryAttack(reg[0],key,start+100,owner(0));commit(10,start+110);uptime=start+115;publishNativeParryTurn();
 check(open(0) && parOf(reg[0]).hits==0 && parOf(reg[0]).at==start+110,"same authored attack with next occurrence is independent");
 // Leave untagged legacy/training openings unchanged.
 clean();uptime=start+45;
 gdg::parNote(g_parOpen,reg[0],key,start+13,2);
 check(open(0),"legacy opening not force-cleared");
 clean();
 auto source=owner(0);
 check(source.accepts(source),"owner self");
 ++g_renderEpoch;check(!source.accepts(owner(0)),"world swap");--g_renderEpoch;
 ++gtr::ph[0].occurrence;check(!source.accepts(owner(0)),"new attack occurrence");--gtr::ph[0].occurrence;
 ++regGen[0];check(!source.accepts(owner(0)),"registry recycle");--regGen[0];
 ++fp::rigEpoch;check(!source.accepts(owner(0)),"new scene");--fp::rigEpoch;
 ++*(u32*)(comps[0]+0x650);check(!source.accepts(owner(0)),"new native instance");--*(u32*)(comps[0]+0x650);
 check(!source.accepts(owner(1)),"different native component");
 // Same scene, recycled actor and result memory. The next active query
 // carries a new generation even with identical instance and attack IDs.
 clean();*(u8**)(heroBody+0x9c8)=defense;*(int*)(defense+0x10b0)=1;
 *(u8**)(defense+0x10b8)=reg[0];*(u32*)(defense+0x1644)=1;
 *(u8**)(comps[0]+0x678)=nativeResult;*(int*)(nativeResult+0x28)=10;
 uptime=start+25;readCommittedDefense(reg[0],uptime);
 check(confirmedPlainAt(reg[0],uptime)==uptime,"first raw receipt");
 ++regGen[0];regBornAt[0]=start+78;
 queryAttack(reg[0],key,start+85,owner(0));uptime=start+91;readCommittedDefense(reg[0],uptime);
 observe(confirmedPlainAt(reg[0],uptime)==uptime,"fresh generation with same scene and reused result dropped");
 --regGen[0];
#endif
}
static void blueLegacy(){
#if RESOLVED
 contact::Input body{1,pass};
 auto prepare=[](){
  reset();gtr::ak[0]={reg[0],key,0,1,start+78};
  motion(start+28,start+63);query(start+78);
  recordedQuery(reg[0],key,10,0);
  combat_contact::BladePass p{};p.id=pass;p.recognizedPass=true;return p;
 };
 const auto touch=start+125;
 auto p=prepare();
 check(caller(body,p,touch,0),"legacy blue offer can follow same guard window");
 ++regGen[0];
 observe(!caller(body,p,touch,0),"legacy zero-pass blue applied on recycled generation");--regGen[0];
 ++fp::rigEpoch;
 observe(!caller(body,p,touch,0),"legacy zero-pass blue applied after reloading");--fp::rigEpoch;
 ++g_renderEpoch;
 observe(!caller(body,p,touch,0),"legacy zero-pass blue applied on a new world");--g_renderEpoch;
 ++gtr::ph[0].occurrence;
 observe(!caller(body,p,touch,0),"legacy zero-pass blue applied on a new occurrence");--gtr::ph[0].occurrence;
 *(u8**)(ai[0]+0x570)=comps[1];check(!caller(body,p,touch,0),"blue different live component");
 p=prepare();++*(u32*)(comps[0]+0x650);check(!caller(body,p,touch,0),"blue different live instance");
 p=prepare();observedAttacks.forActor(reg[0]).owner={};check(caller(body,p,touch,0),"legacy blue preserved for untagged owner");
 p=prepare();p.rearmed=true;check(!caller(body,p,touch,0),"blue rearmed contact");
 p=prepare();gtr::ak[0].atk=key+1;check(!caller(body,p,touch,0),"blue different authored attack");
#endif
}
#include "lifetime.h"
#include "approach.h"
#include "guard_movement.h"
#include "delayed_lift.h"
static void perfectReplayMatrix(){
 defenseLifetime();
 approachWindow();
#if GUARD_PROBE
 guardMovementReplay();
 delayedLiftReplay();
#endif
 blueLegacy();
 relaunchChecks();
 postPublication();
 lateCommitAndRepeat();
 nativeGameThread();
 extraEffects();
#if MOVING
 using L=combat_contact::LateIntercept;
 replayDefense=true;
 for(int pos:{100,535,566,970})for(int type:{0,1,2,3,4,5})for(int dt:{0,15,32,50,62,63,64}){
  const u64 hit=start+pos, offerAt=hit+dt, drainAt=hit+72;
  reset();
  for(u64 t=start+180;t<hit-4;t+=180)query(t);
  query(hit-4);
  const u64 recognized=type==5?start-45:hit-45;
  motion(recognized-40,recognized);
  auto &a=observedAttacks.forActor(reg[0]);
  combat_contact::BladePass p{};p.id=pass;p.recognizedPass=true;
  bool brushed=false;
  Req touch{};touch.stroke=pass;touch.touchedAt=hit;touch.gen=1;
  touch.intercept=L::approaching(a,reg[0],key,hit,p,pass,recognized,66,13,8,4,18,brushed);
  InterceptQueue q{};uptime=hit;
  check(q.hold(touch,hit)&&q.count,"moving perfect queue eligible",pos);
  const auto released=releasedCount;
  const bool distinct=type==1 || type==2;
  if(type==4){query(offerAt,0,key+1);recordedQuery(reg[0],key+1,11,pass+1);}
  else {query(offerAt);recordedQuery(reg[0],key,11,distinct?pass+1:pass);}
  if(distinct)motion(offerAt+41,offerAt+65);
  if(type==2||type==3||type==4)commit(11,offerAt);
  uptime=drainAt;replayRefused=false;replayBonus=false;
  q.drain(uptime);
  const bool hasClaim=(type==0||type==2||type==3||(type==5&&pos>350)) && dt<=63;
  const bool canceled=releasedCount==released||replayRefused;
  if(hasClaim){
   check(canceled,"simultaneous 11 must protect prior contact",type*100+dt);
   if(dt<=63)check(releasedCount==released,"matched 11 does not return prior contact for judgment",dt);
  }
  if(type==1 && dt>0 && pos!=566)observe(!canceled,"moving contact canceled by later uncommitted 11 on different pass");
  if(type==5 && pos==100 && dt>0)observe(!canceled,"precommitted offense covered by later 11 proposal only");
  if(type==4 && canceled)check(!replayBonus,"fresh perfect protection cannot produce a free counter");
  if(type==0 && dt==64&&pos==100)observe(!canceled,"moving pass 11 after 63ms deadline still swallows touch");
  if(type==2 && dt>0 && dt<=63)check(!replayBonus,"after-hit defense cannot confer 2.5x",dt);
  if(releasedCount>released && replaySeen.actor){
   check(replaySeen.matches(reg[0],pass,hit,fp::rigEpoch.load()),"release matches original ID");
   check(!replaySeen.matches(reg[0],pass+1,hit,fp::rigEpoch.load()),"no transfer to next pass");
   check(!replaySeen.matches(reg[1],pass,hit,fp::rigEpoch.load()),"no transfer to other enemy");
   check(!replaySeen.matches(reg[0],pass,hit+1,fp::rigEpoch.load()),"no transfer to another contact");
   check(!replaySeen.matches(reg[0],pass,hit,fp::rigEpoch.load()+1),"no transfer across scene");
  }
 }
 replayDefense=false;
#endif
}