// These are synthetic proofs for isolated production gates. No hit rate or
// headset outcome is inferred from the records outside explicit log examples.
static unsigned checks,errors,disagreements;
static void check(bool ok,const char *label,int value=-1){
 ++checks;
 if(!ok){++errors;if(errors<=8)std::printf("FAIL %s %s %d\n",TAG,label,value);}
}
static void observe(bool ok,const char *label){
 ++checks;
 if(!ok){++disagreements;std::printf("GAP %s %s\n",TAG,label);}
}
static const u64 key=0xabcde123ULL, start=100000, pass=start+1974;
static void query(u64 when,int actor=0,u64 attack=key,int epoch=1){
 uptime=when;
#if OWNER
 combat_contact::AttackOwner owner{comps[actor],fp::rigEpoch.load(),1,1,regGen[actor],(u32)epoch};
 queryAttack(reg[actor],attack,when,owner);
#else
 queryAttack(reg[actor],attack,when);
#endif
}
static void reset(bool combo=false,u32 length=752){
 uptime=start;windupMs=length;fp::rigKind=655;vrin::third=false;g_playFlat=false;pcMode=3;
 ++fp::rigEpoch;
 g_lastSwingBeganAt=0;g_lastSwingBeganTick=0;g_lastSwingAt=0;g_mode16At=0;
 ppAtt=nullptr;ppAt=0;ppFirst=0;parriedAtt=nullptr;parriedAt=0;
 deliveringTouch=0;deliveringStroke=0;releasedTouch={};observedAttacks={};
 for(auto &r:ctTab)r={};
 for(auto &e:nativeTurns)e={};
 nextNativeTurn=0;
 for(auto &r:gtr::ph)r={};
 for(int i=0;i<2;i++){
  *(u8**)(reg[i]+0x9c8)=ai[i];
  *(u8**)(ai[i]+0x570)=comps[i];
  *(u32*)(comps[i]+0x650)=1;
  regBornAt[i]=start-1000;
  auto &p=gtr::ph[i];
  p.own=reg[i];p.st=1;p.at=p.start=p.blowStart=uptime;p.occurrence=1;p.combo=combo;p.def=key;
 }
 query(start);
}
static void motion(u64 began,u64 recognized,int offset=1979){
 g_lastSwingBeganTick=began;g_lastSwingBeganAt=began+offset;g_lastSwingAt=recognized;
}
static void offer(u64 when,int got,u64 stroke=pass,int index=0,int epoch=1){
 query(when,index,key,epoch);
 auto &a=observedAttacks.forActor(reg[index]);
#if NEW
 a.offer(got,when,stroke);
#else
 a.offer(got,when);
#endif
 ctNote(reg[index],when,key,got,1,false,0);
 if(got==11){ppFirst=ctRec(reg[index])->first;ppAtt=reg[index];ppAt=when;}
}
static void commit(int take,u64 at,int index=0){
 uptime=at;nativeDefenseEvidence(reg[index],take,at,"offline");
}
static bool defender(u64 when,int index=0){
 uptime=when;deliveringTouch=when;deliveringStroke=pass;
 return adultDefenseBlocks(reg[index],when);
}
static bool samePass(u64 at,u64 stroke=pass,bool blue=false){
 auto &a=observedAttacks.forActor(reg[0]);
#if NEW
 return a.matchesIntercept(stroke,at,gtr::icpt::leadMs);
#else
 combat_contact::BladePass p{};p.id=stroke;p.recognizedPass=true;
 auto x=combat_contact::LateIntercept::overlap(a,reg[0],key,start,a.latestPlain,at,stroke);
 return blue && x.sameDefensivePass(a,p,stroke,g_lastSwingAt.load(),at,gtr::icpt::leadMs);
#endif
}
static void windup(){
 for(unsigned ms:{35,140,250,480,752,800,900,947,1121,1650,2300}){
  for(unsigned d=0;d<ms+225;d++){
   const bool expected=(4*d>=3*ms || d+200>=ms) && d<=ms+200;
   check(combat_policy::blowDue(start+d,start,ms,200,4)==expected,"windup clock",d);
   for(int kind:{9,10}){
    reset(false,ms);for(int poll=200;poll<d;poll+=200)query(start+poll);offer(start+d,kind);motion(start+(d/2),start+d);check(defender(start+d)==expected,"live offer due gate",d);
    check(!defender(start+d,1),"a different actor is free",d);
   }
  }
 }
 for(int kind:{9,10})for(unsigned age:{0,1,16,63,65,149,150,151,200,400}){
  reset();query(start+200);offer(start+620-age,kind);
  check(defender(start+620)==(age<150),"last offer freshness",age);
 }
 reset();offer(start+125,10);motion(start+12,start+63);
 check(!defender(start+125),"genuine early cut");
 reset();offer(start+555,10);motion(start+390,start+513);
 check(defender(start+555),"still offering at +555");
 releasedTouch={reg[0],key,start,pass,start+538,fp::rigEpoch.load(),true};
 deliveringStroke=pass;deliveringTouch=start+538;
 check(!adultDefenseBlocks(reg[0],start+555),"released early cut keeps contact time");
 deliveringStroke=pass+1;
 check(adultDefenseBlocks(reg[0],start+555),"released early cut not inherited by different pass");
}
static void combo(){
 for(int phase:{0,1,2,3,4,5}){
  reset(true);gtr::ph[0].st=phase;
  check(comboBlocksDelivery(reg[0])==(phase==1||phase==2),"combo phase",phase);
  gtr::blowLanded(reg[0],start);check(!comboBlocksDelivery(reg[0]),"combo ends at impact",phase);
  reset(false);gtr::ph[0].st=phase;check(!comboBlocksDelivery(reg[0]),"first attack not blanket invulnerability",phase);
 }
 reset(true);gtr::ph[0].at=start-3000;
 check(!comboBlocksDelivery(reg[0]),"stale combo expires");
 for(int phase:{1,2}){
  gdg::ProtIn p{};p.melee=true;p.imminentOnly=true;p.phase=phase;p.leadMs=120;p.reachMs=950;p.combo=true;
  for(unsigned d=0;d<=1200;++d){
   p.strikeAgeMs=d;p.wuMs=d;
   check((gdg::protect(p)!=gdg::P_NONE)==(phase==1?d>=830 && d<1070:d<120),"duel-specific guard",d);
  }
 }
 for(int kind:{10,11}){
  reset(true);offer(start+72,kind);motion(start+130,start+160);uptime=start+180;
  // Query effects on parriedAtt/parriedAt and comboEndByParry happen in hContact,
  // deliberately excluded here. Test even without them.
  observe(comboBlocksDelivery(reg[0]),kind==10?"plain candidate cannot waive delivery combo":"perfect candidate cannot waive delivery combo even if ppCutOk would be true");
  check(!perfectGuardAllowed(reg[0],uptime),"uncommitted proposal cannot waive native guard");
  check(perfectDamageMultiplier(reg[0],uptime)==1.f,"uncommitted proposal cannot multiply damage");
 }
}
static void confirmed(){
 for(int asked:{0,9,10,11})for(int took:{9,10,11}){
  const u64 hit=start+91;
  reset();
  if(asked)offer(start+78,asked);
  commit(took,hit);
  check(!ordinaryWindowAt(0,hit-1,hit+50,300),"later parry cannot retroactively own old cut");
  for(int delta=0;delta<=600;++delta){
   uptime=hit+delta;
   const bool normal=took==10 && delta<300;
   check(ordinaryParryProtected(0,uptime,pass,"touch")==normal,"normal window on original touch",delta);
   const u64 original=uptime;uptime+=97;
   check(ordinaryParryProtected(0,original,pass+1,"delivery")==normal,"queued reversal keeps original timestamp",delta);
   check(!ordinaryParryProtected(1,original,pass,"delivery"),"different attacker",delta);
   if(asked==10 && took==10){
    motion(hit-75,hit-50);
    check(defender(original)==(delta<500),"plain follow-through",delta);
    motion(hit+1,hit+48);check(defender(original)==(delta<300),"new plain counter",delta);
   }
   if(asked==11 && took==11){
    motion(hit-75,hit-31);check(defender(original)==(delta<200),"perfect follow-through",delta);
    motion(hit+41,hit+72);if(delta>=72)check(!defender(original),"fast perfect riposte unchanged",delta);
    if(delta>80)check(perfectDamageMultiplier(reg[0],original)==2.5f,"confirmed multiplier",delta);
   }
  }
  if(asked==11&&took==10){
   motion(hit-8,hit-2);
   observe(defender(hit+351),"predicted 11 committed 10 needs 500ms fresh-swing guard, even at 351ms");
  }
  if(asked==10&&took==11){
   motion(hit+43,hit+99);
   observe(!defender(hit+109),"confirmed perfect opens fast counter if offer was plain");
  }
  if(asked==11&&took==9){
   motion(hit+12,hit+63);
   observe(defender(hit+102),"predicted perfect actually blocked must not bypass 300ms");
  }
  if(asked==0&&took==10){
   motion(hit-49,hit-8);
   observe(defender(hit+389),"plain without query must not lose same-stroke freshness after 300ms");
  }
 }
 reset();offer(start+10,10);commit(10,start+30);++fp::rigEpoch;
 check(!ordinaryParryProtected(0,start+35,pass,"delivery"),"different scene");
 reset();offer(start+10,10);commit(10,start+30);regBornAt[0]=start+31;
 check(!ordinaryParryProtected(0,start+35,pass,"delivery"),"recycled target");
 reset();offer(start+10,10);commit(10,start+30);
 query(start+31,0,key+1);commit(11,start+35);
 check(!ordinaryWindowAt(0,start+36,start+36,300),"new perfect supersedes old plain");
 check(ordinaryWindowAt(0,start+31,start+36,300)==start+30,"older touch preserves proper order");
}
static void nativeQueries(){
 for(int k:{9,10,11}){
  reset(true);
  motion(start+27,start+63);
  query(start+78);recordedQuery(reg[0],key,k,pass);
  observe(gtr::inCombo(reg[0]), k==9?"block offer changed combo":k==10?"plain query cleared active combo":"perfect query cleared active combo");
  observe(comboBlocksDelivery(reg[0]), k==9?"block candidate waived combo":k==10?"plain query waived combo delivery":"perfect query waived combo delivery");
  check(!perfectGuardAllowed(reg[0],uptime),"proposal waived native guard");
  check(ordinaryWindowAt(0,uptime,uptime,300)==0,"proposal triggered post parry timing");
  check(!confirmedPlainAt(reg[0],uptime),"proposal count as actual parry");
 }
 reset(true);
 commit(10,start+25);
 observe(!gtr::inCombo(reg[0]),"native-only plain does not close combo at callback");
 reset(true);commit(11,start+25);
 observe(!gtr::inCombo(reg[0]),"native-only perfect does not close combo at callback");
}
static void traces(){
 // Relative timing of the same-pass defense reproduced by the controller mock.
 // No native receipt. A separate swing before impact remains eligible.
 reset();motion(start+27,start+63);for(int d:{78,94,109})offer(start+d,10);
 check(!defender(start+125),"ordinary attempt no clock immunity 427ms before due");
 check(samePass(start+125,pass,true),"ordinary attempt same pass already worked for blue attack");
 observe(samePass(start+125),"ordinary attempt same defense must not land on normal attack");
 check(!samePass(start+125,pass+1),"different pass");
 check(!samePass(start+381),"stale moving intercept");
 auto &a=observedAttacks.forActor(reg[0]);a.startWindup(start+383);a.query(key,start+384);
 check(!samePass(start+385),"next windup same authored key");
 // prior offense: timing case, offense already recognized 62 ms before attack.
 // Actual combo veto is legitimate. A non-combo cut must not inherit it.
 reset(false,947);motion(start-117,start-62);offer(start,10);offer(start+16,10);
 check(!defender(start+32),"prior offense non-combo offensive first still early");
 // new pass: new pass after previous candidate. No active attack no immunity.
 reset(false,900);offer(start+47,10);motion(start+265,start+329);
 check(!samePass(start+469,pass+1) && !defender(start+469),"new pass new attack no blanket immunity");
 // No movement pass for a passive block. No pending attack means no immunity.
 reset();offer(start+16,9,0);
 check(!samePass(start+32),"no pass from posed guard");check(!defender(start+32),"posed guard no early immunity");
#if OWNER
 reset();offer(start+16,11);offer(start+32,10,pass+1,0,2);
 observe(ctRec(reg[0])->outcome==10 && ctRec(reg[0])->first==start+32,"recycled instance cannot carry older perfect CT outcome");
#endif
}
static void queueTests(){
 constexpr u64 d=start+535; // 17 ms to the due portion for 752ms
 using L=combat_contact::LateIntercept;
 for(int rate:{45,60,72,80,90,100,120,144,165}){
  const int tick=(int)(1000./rate+.5);
  for(int event:{-1,9,10,11,12}){
   reset();motion(start+488,start+510);offer(d-5,10);
   auto &a=observedAttacks.forActor(reg[0]);
   InterceptQueue queue{};
   Req q{};q.stroke=pass;q.gen=1;q.touchedAt=d;
   q.intercept=L::overlap(a,reg[0],key,start,d-5,d,pass);
   const u64 rejects=refusedCount,before=releasedCount;
   uptime=d;
   check(queue.hold(q,d) && queue.count==1,"eligible regular light touch waits");
   check(queue.hold(q,d) && queue.count==1,"one hold per target and pass");
   // An unanswered native poll is not proof.
   const u64 stamp=d+31;
   if(event==-1) query(stamp);
   else if(event==12)offer(stamp,10);
   else commit(event,stamp);
   for(int t=32;t<=150;t+=tick)queue.drain(d+t);
   const bool canceled=event==10||event==12;
   check(!queue.count,"ordinary pending released");
   check(refusedCount==rejects+canceled && releasedCount==before+!canceled,"return only unresolved cuts",event);
   if(!canceled)check(releasedAt==d && releasedPass==pass,"release does not remap original contact");
  }
 }
 // Offensive separate stroke too early for a pending hold.
 reset();motion(start-117,start-62);offer(start+16,10);
 auto &a=observedAttacks.forActor(reg[0]);
 Req e{};e.stroke=pass;e.gen=1;e.touchedAt=start+32;
 e.intercept=L::overlap(a,reg[0],key,start,start+16,start+32,pass);
 InterceptQueue noHold{};
 check(!noHold.hold(e,start+32),"offensive cut cannot be delayed by overlap alone");
#if MOVING
 // Same attempted defense vs fresh separate swing arriving while the
 // earlier body contact is pending. Distinct motion should not retroactively
 // cancel an independent attack. This is a diagnostic policy check.
 for(int event:{0,1,2,3,4,5}){
  reset();
  const u64 t=start+92;
  query(t-5);
  motion(t-105,t-52);
  auto &row=observedAttacks.forActor(reg[0]);
  combat_contact::BladePass p{};p.id=pass;p.recognizedPass=true;
  bool brushed=false;Req hit{};hit.gen=1;hit.stroke=pass;hit.touchedAt=t;
  hit.intercept=L::approaching(row,reg[0],key,t,p,pass,t-52,64,14,6.3,3.5,18,brushed);
  check(hit.intercept.actor==reg[0],"eligible moving contact in queue ledger",event);
  check(!brushed,"a moving blade is not a missed heel brush");
  const u64 rejects=refusedCount,before=releasedCount;
  InterceptQueue q{};
  check(q.hold(hit,t) && q.count==1,"eligible moving contact must wait",event);
  switch(event){
   case 0: offer(t+24,10,pass);break;
   case 1: offer(t+24,10,pass+1);break;
   case 2: offer(t+24,9,0);break;
   case 3: query(t+24,0,key+2);break;
   case 4: commit(10,t+64);break;
   case 5: commit(11,t+63);break;
  }
  q.drain(t+84);
  if(event==0 || event==5)check(refusedCount>rejects && !q.count,"matching response cancels overlap",event);
  if(event==3 || event==4)check(releasedCount>before && !q.count,"expired or unrelated receipt not borrowed",event);
  if(event==1)observe(releasedCount>before,"moving queue borrowed a later stroke's different parry");
  if(event==2)observe(releasedCount>before,"moving queue canceled an offense on a passive block proposal");
 }
#endif
}
static void reconcile(){
 for(int offered:{0,9,10,11}) for(int taken:{9,10,11}){
  reset();g_parOpen={};g_parOpenOld={};
  const u64 hit=start+120;
  if(offered)offer(hit-9,offered);
  commit(taken,hit);
  Flurry::reconcile(0,hit+2);
  const auto open=[&](u64 when){return gdg::parOpen(parOf(reg[0]),reg[0],when,g_parOpenMs,g_parOpenHits);};
  if(taken==10 && !offered)observe(open(hit+5),"normal result no initial offer should open flurry");
  else if(taken==10 && offered==9)observe(open(hit+5),"normal result after proposed block should open flurry");
  else check(open(hit+5)==(taken==10),"only normal opens flurry");
  if(!open(hit+5))continue;
  check(!open(hit+4000) && open(hit+3999),"ordinary 4s counter opening");
  auto &o=parOf(reg[0]);gdg::parHit(o,reg[0],pass);
  Flurry::reconcile(0,hit+350);
  check(open(hit+350)&&o.hits==1,"duplicate ordinary confirmation does not refill opening");
  check(!gdg::parHit(o,reg[0],pass),"same stroke cannot count twice");
  gdg::parHit(o,reg[0],pass+1);Flurry::reconcile(0,hit+550);
  check(!open(hit+550)&&o.hits==2,"two hits spend normal opening");
  check(!gdg::parOpen(parOf(reg[1]),reg[1],hit+550,g_parOpenMs,g_parOpenHits),"different actor opening");
 }
}
static void otherBoundaries(){
 // If a block's timing changes based on the origin of the performance
 // counter, it's comparing two clocks. This is a diagnostic-only risk.
 const u64 hit=start+270;
 reset();offer(hit-16,9);commit(9,hit);
 motion(hit-90,hit-32,1979);const bool lag=defender(hit+350);
 motion(hit-90,hit-32,-25000);const bool lead=defender(hit+350);
 observe(lag==lead,"block same strike classified differently on QPC offset at 350ms");
 reset();offer(hit-16,9);commit(9,hit);
 motion(hit+125,hit+200,1979);const bool fLag=defender(hit+350);
 motion(hit+125,hit+200,-25000);const bool fLead=defender(hit+350);
 observe(fLag==fLead,"block fresh cut classified differently on QPC offset at 350ms");
 // A new stream from the same enemy and a new physical pass should
 // not reuse an earlier unresolved offer in a duplicate-key query.
 reset();offer(hit-110,10);
 query(hit+500,0,key);
 observe(!defender(hit+500),"unanswered later poll cannot revive stale 10");
#if NEW
 // A delayed response should not bind to the next swing.
 reset();offer(start+38,10);offer(start+56,10,pass+1);
 check(samePass(start+67,pass),"old defensive motion retained for same attack");
 check(!samePass(start+67,pass+1),"later motion cannot be borrowed");
 reset();offer(start+38,11,pass);offer(start+70,11,0);
 check(!samePass(start+76,pass+1),"latched 11 does not tag a different swing");
 reset();offer(start+38,10);query(start+54,0,key+1);
 check(!samePass(start+61,pass),"new attack ID cannot inherit previous pass");
 reset();offer(start+38,10);query(start+54,0,key,2);
 check(!samePass(start+61,pass),"new instance cannot inherit previous pass");
 reset();offer(start+38,10);query(start+54);
 observe(samePass(start+61,pass),"unanswered poll drops real intercept before follow-through within 23 ms");
#endif
}
static void offenseFirst(){
#if NEW
 for(int hz:{24,30,36,45,60,72,80,90,100,120,144,165,240}){
  for(int dir:{-1,1}){
   const int frame=int(1000./hz+.5);
   for(int separation:{-62,-47,0,16,63}){
    for(int age:{0,1,2,3,4,5,6}){
     const u64 first=start;
     const u64 recognized=start+separation;
     const u64 stamp=separation<0?start+frame:start+separation+frame;
     const u64 touched=stamp+age*frame;
     const bool same=separation>=0 && touched-stamp<=63;
     reset();motion(recognized-75,recognized,dir>0?1979:-25000);
     offer(stamp,10);auto &a=observedAttacks.forActor(reg[0]);
     check(a.interceptsLight(pass,touched,245,true,recognized)==same,"timed ordinary vs precommitted offense",hz);
     check(!a.interceptsLight(pass+1,touched,245,true,recognized),"different pass must not borrow ordinary proposal",hz);
     check(a.interceptsLight(pass,touched,245,false,0)==(touched-stamp<=63),"not-yet-recognized defense",hz);
     a.crossed(stamp,pass+1);
     check(a.interceptsLight(pass,touched,245,true,recognized)==same,"unrelated cross cannot own original cut",hz);
     a.crossed(stamp,pass);
     check(a.interceptsLight(pass,touched,245,true,recognized)==(touched-stamp<=63),"an actual same-pass crossing takes precedence",hz);
     a.nativeParry=stamp;check(!a.interceptsLight(pass,touched,245,true,recognized),"receipt supersedes provisional veto",hz);
    }
   }
  }
 }
 reset();motion(start+27,start+63);for(int d:{78,94,109})offer(start+d,10);
 auto& a=observedAttacks.forActor(reg[0]);
 check(a.interceptsLight(pass,start+125,245,true,start+63),"ordinary attempt defense timing replay");
 reset();motion(start-117,start-62);offer(start,10);offer(start+16,10);
 check(a.interceptsLight(pass,start+32,245,true,start-62)==false,"prior offense ordinary non-combo preserves offense");
 reset();motion(start-97,start-47);offer(start+15,10);
 check(!a.interceptsLight(pass,start+15,245,true,start-47),"prior first true cut");
 reset();motion(start+18,start+47);offer(start+60,10);
 // The same long-running native attack can solicit an early offer then a real
 // second intercept. Distinguish this case from a held answer with pass 0.
 query(start+245);motion(start+270,start+310);offer(start+326,10,pass+1);
 observe(a.interceptsLight(pass+1,start+343,245,true,start+310),"second actively measured intercept after old motion expired was ignored");
#endif
}
static void committedRead(){
 for(int kind:{8,9,10,11,12}){
  reset();const u64 tick=start+75;
  auto table=[&](){return attackProof(reg[0],key,start,0);};
  *(u8**)(heroBody+0x9c8)=defense;
  *(int*)(defense+0x10b0)=1;
  *(u8**)(defense+0x10b8)=reg[0];
  *(u32*)(comps[0]+0x650)=1;
  *(u32*)(defense+0x1644)=1;
  *(u8**)(comps[0]+0x678)=nativeResult;
  *(int*)(nativeResult+0x28)=kind;
  readCommittedDefense(reg[1],tick-5);check(!table().impact,"other actor has no receipt",kind);
  *(u32*)(defense+0x1644)=2;
  readCommittedDefense(reg[0],tick-4);check(!table().impact,"wrong instance has no receipt",kind);
  *(u32*)(defense+0x1644)=1;
  *(int*)(defense+0x10b0)=-1;
  readCommittedDefense(reg[0],tick-3);check(!table().impact,"cleared state has no receipt",kind);
  *(int*)(defense+0x10b0)=1;
  *(u8**)(comps[0]+0x678)=nullptr;
  readCommittedDefense(reg[0],tick-2);check(!table().impact,"null result has no receipt",kind);
  *(u8**)(comps[0]+0x678)=nativeResult;
  uptime=tick;
  readCommittedDefense(reg[0],tick);
  const bool expected=kind>=9 && kind<=11;
  check(table().impact==(expected?tick:0),"matched native receipt",kind);
  readCommittedDefense(reg[0],tick+50);
  check(table().impact==(expected?tick:0),"duplicate receipt cannot rebase timing",kind);
  check(table().plain==(kind==10?tick:0),"ordinary raw result",kind);
  check(table().perfect==(kind==11),"perfect raw result",kind);
  if(kind==10){
   // Same actor/component/taken/address/instance across scene transitions
   // should not make duplicate suppression drop a genuinely new parry.
   reset();
   readCommittedDefense(reg[0],tick+1);
   observe(table().plain==tick+1,"new scene same raw pointer/instance was deduped as old receipt");
  }
 }
 // Active query owner tracks a different attack instance than the result
 // branch. This should not allow a stale event to rewrite that live query.
#if OWNER
 reset();query(start+15,0,key,3);
 *(u32*)(comps[0]+0x650)=4;*(u32*)(defense+0x1644)=4;*(int*)(nativeResult+0x28)=11;
 uptime=start+36;readCommittedDefense(reg[0],uptime);
 observe(!attackProof(reg[0],key,start+15,0).perfect,"different native instance credited the live query");
 *(u32*)(comps[0]+0x650)=1;
#endif
}
static void dodgeCounter(){
 for(auto special:{dodge_recovery::sidestepId,dodge_recovery::rollId}){
  for(auto recovery:{300,400,425,780,1050}){
   reset();
   g_dodgeAt=start;
   g_dodgeCycle.launch(heroBody,fp::rigEpoch.load(),special,start,start+16);
   g_dodgeCycle.mode(heroBody,fp::rigEpoch.load(),1,16,start+25);
   g_dodgeCycle.mode(heroBody,fp::rigEpoch.load(),16,1,start+recovery);
   query(start+346);commit(10,start+375);
   for(int dt=0;dt<1350;++dt){
    u64 t=start+dt;
    uptime=t;
    const bool expected=dt<std::max(400,recovery);
    check(dodgeProtected(t)==expected,"active roll or press protection",dt);
    // A separate normal parry at +375 still protects the same enemy for 300 ms.
    const bool parry=dt>=375 && dt<675;
    check((ordinaryParryProtected(0,t,pass,"contact")||dodgeProtected(t))==(expected||parry),"independent dodge and parry protection",dt);
    uptime=t+95;
    check(dodgeProtected(t)==expected,"dodge survives queued contact",dt);
   }
   ++fp::rigEpoch;uptime=start+75;check(!dodgeProtected(uptime),"new scene does not inherit dodge");
   g_dodgeAt=0;g_dodgeCycle={};
  }
 }
}
static void coexist(){
 reset(true);query(start+35,1);offer(start+39,10,pass,0);offer(start+45,11,pass+1,1);
 commit(10,start+52,0);commit(11,start+58,1);
 uptime=start+80;
 check(ordinaryParryProtected(0,uptime,pass,"contact"),"A ordinary not cleared by B perfect");
 check(!ordinaryParryProtected(1,uptime,pass+1,"contact"),"B perfect not forced to ordinary");
 check(perfectDamageMultiplier(reg[1],uptime)==2.5f,"B native perfect keeps multiplier");
 check(perfectDamageMultiplier(reg[0],uptime)==1.f,"B native perfect cannot transfer to A");
#if RESOLVED
 check(!comboBlocksDelivery(reg[0]) && !comboBlocksDelivery(reg[1]),"both parry openings independent");
 check(resolvedParryOpen(reg[0],start+1000)&&resolvedParryOpen(reg[1],start+1000),"both openings persist");
 check(!resolvedParryOpen(reg[0],start+1552)&&resolvedParryOpen(reg[1],start+1552),"per-enemy expiration");
 ++gtr::ph[0].occurrence;gtr::ph[0].combo=true;
 check(!resolvedParryOpen(reg[0],uptime),"new occurrence cannot inherit old tentative/committed parry");
 check(comboBlocksDelivery(reg[0]),"new occurrence restored combo protection");
 check(!comboBlocksDelivery(reg[1]),"new attack on A does not affect B");
 ++regGen[1];check(!resolvedParryOpen(reg[1],uptime),"new generation no parry exemption");--regGen[1];
 reset(true);query(start+15);recordedQuery(reg[0],key,10,pass);
 ++gtr::ph[0].occurrence;commit(10,start+25);
 check(comboBlocksDelivery(reg[0]),"delayed commitment must not erase newer combo");
 reset(true);commit(9,start+19);
 check(comboBlocksDelivery(reg[0]),"block never erases live combo");
 reset(true);commit(10,start+19);
 check(!comboBlocksDelivery(reg[0]),"ordinary confirmation ends current combo");
 query(start+20,0,key+1);
 check(!resolvedParryOpen(reg[0],start+21),"new authored attack cannot inherit a committed exemption");
#endif
}
static void delayedDefense(){
#if MOVING
 using L=combat_contact::LateIntercept;
 for(int early:{0,1})for(int claim:{0,1,2,3,4,5})for(int dt:{0,1,8,22,43,62,63,64,70}){
  reset();
  const u64 hit=start+78;
  query(hit-16);
  auto& row=observedAttacks.forActor(reg[0]);
  const u64 recognized=early?start-47:start+47;
  motion(recognized-62,recognized);
  combat_contact::BladePass blade{};blade.id=pass;blade.recognizedPass=true;
  bool brushed=false;
  Req touch{};touch.gen=1;touch.stroke=pass;touch.touchedAt=hit;
  touch.intercept=L::approaching(row,reg[0],key,hit,blade,pass,recognized,64,12,7,4,18,brushed);
  check(touch.intercept.actor==reg[0],"eligible moving response in time matrix",dt);
  InterceptQueue q{};const u64 dropped=refusedCount,sent=releasedCount;
  check(q.hold(touch,hit)&&q.count==1,"eligible moving response must wait",dt);
  const u64 at=hit+dt;
  switch(claim){
   case 0: offer(at,10,pass);break;
   case 1: offer(at,11,pass);break;
   case 2: offer(at,10,pass+1);break;
   case 3: query(at);row.crossed(at,pass);break;
   case 4: commit(10,at);break;
   case 5: query(at);row.crossed(at,pass+1);break;
  }
  q.drain(hit+95);
  const bool veto=dt<=63 && ((claim<=1 && !early)||claim==3||claim==4);
  const bool correct=refusedCount==dropped+veto && releasedCount==sent+!veto && q.count==0;
  if(early && claim<=1 && dt<=63){
   observe(correct,claim?"later perfect proposal consumed precommitted attack before weapon crossing":"later normal proposal consumed precommitted attack before weapon crossing");
   continue;
  }
  if(claim==2 || claim==5) {
   observe(correct,claim==2?"different defensePass consumed delayed swing":"different crossPass consumed delayed swing");
   continue;
  }
  check(correct,"63ms defense response boundary",claim*100+dt);
 }
#endif
}
static void testCaller(){
 contact::Input body{1,pass},shield{2,pass};
 const u64 touch=start+125;
 for(int route:{0,1,2})for(int phase:{0,1,2})for(int spoken:{10,11}){
  auto makeSample=[&](bool committedFirst){
   reset();
   gtr::ak[0]={reg[0],key,0,route,start+78};
   motion(committedFirst?start-84:start+27,committedFirst?start-29:start+63);
   for(const int dt:{78,94,109}){
    query(start+dt);recordedQuery(reg[0],key,spoken,pass);
   }
   combat_contact::BladePass p{};p.id=pass;p.recognizedPass=true;
   return p;
  };
  auto p=makeSample(false);
  if(spoken==10 && route==1)check(caller(body,p,touch,phase),"blue caller pass",phase);
  if(route==2)check(!caller(body,p,touch,phase),"red cannot parry",phase);
  if(route==0 && phase==0 && spoken==10)observe(caller(body,p,touch,phase),"ordinary attempt actual caller leaked same motion");
#if RESOLVED
  if(route<=1){
   check(caller(body,p,touch,phase),"ordinary selected pass",phase);
   check(caller(shield,p,touch,phase),"same defense via shield",phase);
   check(!caller(body,p,touch,phase,true),"heavy cut unaffected",phase);
   check(!caller(body,p,touch,phase,false,true),"training untouched",phase);
   fixtureDodge=true;check(!caller(body,p,touch,phase),"completed flank exemption",phase);fixtureDodge=false;
   p.id=pass+1;check(!caller(body,p,touch,phase),"unmatched ID",phase);
   p.id=pass;p.rearmed=true;check(!caller(body,p,touch,phase),"rearmed",phase);p.rearmed=false;
   ++g_renderEpoch;check(!caller(body,p,touch,phase),"different world",phase);--g_renderEpoch;
   ++regGen[0];check(!caller(body,p,touch,phase),"different generation",phase);--regGen[0];
   gtr::ak[0].atk=key+1;check(!caller(body,p,touch,phase),"different current key",phase);
   p=makeSample(true);
   check(!caller(body,p,touch,phase),"actual precommitted offense",phase);
   auto &r=observedAttacks.forActor(reg[0]);r.crossed(touch,pass);
   check(caller(body,p,touch,phase),"actual crossed precommitted offense",phase);
   p=makeSample(false);p.recognizedPass=false;
   check(caller(body,p,touch,phase),"not-yet-recognized defense",phase);
  }
#endif
 }
}
static void actorRecycle(){
#if RESOLVED
 const u64 impact=start+105;
 for(int kind:{9,10,11}){
  reset();offer(impact-10,kind);commit(kind,impact);
  motion(impact-54,impact-33);
  ++regGen[0];regBornAt[0]=impact+5;
  observe(!defender(impact+12),kind==9?"recycled actor inherited block":kind==10?"recycled actor inherited ordinary defense":"recycled actor inherited perfect defense");
  if(kind==10){
   observe(!confirmedPlainAt(reg[0],impact+12),"recycled actor inherited ordinary receipt");
   g_parOpen={};g_parOpenOld={};Flurry::reconcile(0,impact+12);
   observe(!gdg::parOpen(parOf(reg[0]),reg[0],impact+12,g_parOpenMs,g_parOpenHits),"recycled actor inherited ordinary counter");
  }
  if(kind==11){
   observe(!perfectGuardAllowed(reg[0],impact+12),"recycled actor inherited 2.5x guard exception");
   observe(!perfectFollowThrough(reg[0],impact+12),"recycled actor inherited blocked follow-through");
  }
  --regGen[0];
 }
 reset();offer(impact-10,10);commit(10,impact);++fp::rigEpoch;
 check(!defender(impact+12),"reloaded scene inherited defense");
 reset();offer(impact-10,11);commit(11,impact);++fp::rigEpoch;
 observe(!perfectGuardAllowed(reg[0],impact+12),"reloaded scene inherited a perfect counter");
#endif
}
static void lateOffer(){
#if MOVING
 const u64 hit=start+535;
 using L=combat_contact::LateIntercept;
 replayDefense=true;
 for(int kind:{0,9,10,11})for(int phase:{0,1,2}){
  reset();query(start+200);query(start+360);query(hit-10);
  const u64 motionAt=hit-55;
  motion(motionAt-40,motionAt);
  auto &a=observedAttacks.forActor(reg[0]);
  combat_contact::BladePass p{};p.id=pass;p.recognizedPass=true;
  bool brushed=false;
  Req touch{};touch.stroke=pass;touch.touchedAt=hit;touch.gen=1;
  touch.intercept=L::approaching(a,reg[0],key,hit,p,pass,motionAt,66,13,8,4,18,brushed);
  InterceptQueue q{};uptime=hit;
  check(q.hold(touch,hit)&&q.count,"moving early touch eligible");
  const auto released=releasedCount;
  if(kind){
   const auto stroke=phase==0?0:phase==1?pass:pass+1;
   if(phase==2)motion(hit+12,hit+23);
   offer(hit+31,kind,stroke);
  } else query(hit+31);
  uptime=hit+80;replayRefused=false;
  q.drain(uptime);
  const bool canceled=kind>9 && phase==1;
  check(q.count==0,"no extra frame waited");
  if(canceled){check(releasedCount==released,"late same defense consumed");continue;}
  if(!kind)check(!replayRefused&&releasedCount==released+1,"no candidate issued");
  else if(phase==2||phase==0){
   if(replayRefused || releasedCount!=released+1)std::printf("CTX %s kind %d phase %d at=%llu actual=%llu wasReleased=%d hasDeferred=%d\n",TAG,kind,phase,(unsigned long long)hit,(unsigned long long)uptime,int(releasedCount-released),!!replaySeen.actor);
   observe(!replayRefused&&releasedCount==released+1,"later separate motion/held proposal stole an early contact after queue release");
  }
 }
 replayDefense=false;
#endif
}
static void perfectReplayMatrix();
int main(){
 perfectReplayMatrix();
 lateOffer();
 actorRecycle();
 testCaller();
 delayedDefense();
 dodgeCounter();coexist();
 committedRead();
 windup();combo();confirmed();traces();nativeQueries();queueTests();reconcile();otherBoundaries();offenseFirst();
 std::printf("%s: %u checks, %u hard failures, %u diagnostic gaps\n",TAG,checks,errors,disagreements);
 return errors || (STRICT && disagreements) ? 1 : 0;
}
