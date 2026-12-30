// .257 E009.3 (ordinary receipt at +78 ms) and E031.1 (weapon
// crossing at +63 ms, stroke identity not logged). Only the stated
// displacements, distances and timestamps are measured. Vary proof
// and stroke identity instead of inferring them from the animation.
#if GUARD_PROBE
// Delayed native callbacks must not move an already measured defense
// onto the next swing. Exercise each body touch independently too.
static void delayedReversalReplay(){
 using namespace combat_contact;
 const bool original=combat_style::classic();
 const auto map=g_renderEpoch.load();
 enum Case { PreviousSteel, LaterSteel, Refreshed, NewOffer, NewSteel, DifferentActor,
             NoSteel, NoOffer, Held, Early, TooOld, After, WrongScene, WrongGeneration,
             WrongWorld, WrongMove, WrongFirst, WrongOccurrence, WrongInstance,
             WrongComponent, Hurt, LateReceipt, Last };
 for(bool classic:{false,true})for(int body:{1,2,3})for(int test=0;test<Last;++test)
 for(int delay:{78,95}){
   combat_style::useClassic=classic;g_renderEpoch=1;reset(false,823);
   replayDefense=true;replayRefused=false;replayBonus=false;replaySeen={};
   g_parOpen={};g_parOpenOld={};nativeTurnPending=false;
   const u64 t=start+1109,epoch=7207,A=t+epoch-90,B=t+epoch+47;
   const u64 cross=test==LaterSteel?t+31:test==Early?t-47:test==TooOld?t-48:t-15;
   const u64 offerAt=t+16,at=test==LateReceipt?offerAt+96:t+delay;
   const int label=1000000*classic+100000*body+1000*test+delay;
   for(auto u=start+150;u<t-80;u+=150)query(u);
   auto steel=[&](u64 time,u64 stroke){
      query(time);
      recordCrossing(0,23.1f,42.f,stroke,time);
   };
   const auto sent=releasedCount;
   InterceptQueue q{};
   auto touch=[&](u64 when,u64 stroke){
      query(when);
      Req hit{};hit.i=0;hit.gen=regGen[0];hit.stroke=stroke;hit.touchedAt=when;
      auto& l=hit.intercept;l={reg[0],key,start};
      l.source=adultAttackOwner(reg[0],comps[0],true);
      l.movingPass=stroke;l.risingProbe=true;l.beganAtTouch=stroke-epoch;l.recognizedAtTouch=when;
      check(q.hold(hit,when),"admitted an identified rising contact",label);
   };
   physicalStroke.store(A);motion(A-epoch,A-epoch,int(epoch));
   if(test!=NoSteel && cross<t)steel(cross,A);
   if(body&1)touch(t,A);
   if(test!=NoOffer){
      query(offerAt);recordedQuery(reg[0],key,9,test==Held?0:A);
      if(test==Held){physicalStroke.store(A);acceptedAttack(reg[0],key,9,offerAt);}
      if(test==Refreshed){query(offerAt+1);recordedQuery(reg[0],key,9,A);}
   }
   if(test==LaterSteel)steel(cross,A);
   auto& history=observedAttacks.contact;
   if(test!=NoSteel){
      auto& e=history.recent[(history.next-1)%32];
      check(e.at==cross && e.stroke==A && e.actor==reg[0],"original crossing exists",label);
      switch(test){
         case DifferentActor:e.actor=reg[1];break;
         case WrongScene:++e.scene;break;
         case WrongGeneration:++e.generation;break;
         case WrongWorld:++e.world;break;
         case WrongMove:++e.attack;break;
         case WrongFirst:++e.first;break;
         case WrongOccurrence:++e.occurrence;break;
         case WrongInstance:++e.instance;break;
         case WrongComponent:e.component=comps[1];break;
         case Hurt:e.hurt=true;break;
         case After:e.at=at+1;break;
      }
   }
   physicalStroke.store(B);motion(B-epoch,B-epoch,int(epoch));
   if(body&2)touch(t+63,B);
   query(at);
   if(test==NewOffer)recordedQuery(reg[0],key,9,B);
   if(test==NewSteel)steel(at,B);
   commit(9,at);
   const auto& log=observedAttacks.liftResults;
   const auto& receipt=log.recent[(log.next-1)%32];
   const bool proven=test==PreviousSteel || test==LaterSteel || test==Refreshed || test==Early;
   check(receipt.at==at && receipt.stroke==(proven?A:B),"only a live matching offer and measured crossing own a reversal",label);
   uptime=t+124;q.drain(uptime);
   uptime=t+166;q.drain(uptime);
   if(!proven && test!=After)
      check(!q.count && !replayRefused && !replayBonus && releasedCount==sent+bool(body&1) &&
            (!(body&1) || (releasedPass==A && releasedAt==t)),
            "unrelated evidence leaves the genuine prior cut intact",label);
   if(proven){
      check(!q.count && !replayRefused && !replayBonus && releasedCount==sent+bool(body&2) &&
            (!(body&2) || (releasedPass==B && releasedAt==t+63)),
            "later cut survives and the actual earlier interception deals no damage",label);
      if((body&2) && releasedCount>sent){
          const DeferredScope restore(releasedTouch,replaySeen);
          const BladeDelivery originalPass(B,t+63);
          check(delivery::strike(0,1.f,false,0,"katana"),"later cut survives the final gate",label);
      }
   }
 }
 g_renderEpoch=map;combat_style::useClassic=original;replayDefense=false;reset();
}
static void delayedLiftReplay(){
 delayedReversalReplay();
 using namespace combat_contact;
 using F=guard_focus::Read;
 const bool original=combat_style::classic();
 const auto map=g_renderEpoch.load();
 enum Test { Confirmed, Steel, None, OtherActor, OtherStroke, OtherMove, Later, Exact,
             NextInstance, NextOccurrence, NextWorld, Mistimed, DelayedTick, OfferOnly,
             DamageOnly, NewMotion, NoArm, NoMotion, Preempt, Across, Down, Red,
             WrongPlate, WrongEnemy, Rearmed, Heavy, NoQuery, Inactive, BeforeAttack,
             StaleSample, OlderCut, NoOwner, Tilt, Charged, NoDelay, NoLiveComponent,
             NextBlock, NextParry, NextPerfect, NextActor, NextTurnover, SameTurnover,
             TiedSteel, TiedBlock, TiedParry, TiedPerfect, TiedDifferent, NextMillisecond };
 for(bool classic:{false,true})for(int hz:{24,30,36,45,60,72,80,90,100,120,144,165,240})
 for(int side:{-1,1})for(int id:{0,1})for(int mode=Confirmed;mode<=NextMillisecond;mode++)
 for(int prior:{0,1,9,10,11}){
   if(prior && mode!=NextBlock &&
      !(prior==1 && (mode==Confirmed || mode==Steel || mode==None)))continue;
   combat_style::useClassic=classic;g_renderEpoch=1;
   reset(false,mode==NoDelay?1450:id?642:823);
   replayDefense=true;replayRefused=false;replayBonus=false;replaySeen={};
   g_parOpen={};g_parOpenOld={};nativeTurnPending=false;
   replayFocus=mode==WrongEnemy?F::Other:F::Hero;gtr::viewAngle=0;gtr::parryViewDeg=90;
   for(auto& row:gtr::ak)row={};
   adultGuard.rows[0]={};
   const u64 hit=start+1109,epoch=side<0?7207:312,tracked=hit+epoch;
   const u64 wind=mode==BeforeAttack?hit-3:hit-453;
   for(auto tm=start+160;tm<wind;tm+=160)query(tm);
   auto& ph=gtr::ph[0];ph.blowStart=ph.start=ph.at=wind;
   startAttackWindup(reg[0],wind);
   const u64 last=hit-(mode==NoQuery?89:mode==BeforeAttack?0:id?0:16);
   for(auto tm=wind;tm<last;tm+=95)query(tm);
   query(last);
   if(mode==Inactive)ph.st=0;
   if(mode==NoOwner)++*(u32*)(comps[0]+0x650);
   if(mode==NoLiveComponent)*(u8**)(ai[0]+0x570)=nullptr;
   gtr::ak[0]={reg[0],key,0,mode==Red?2:0,last};
   const u64 pass=tracked-(mode==Preempt?505:mode==OlderCut?144:id?15:138);
   const u64 rec=hit-(mode==OlderCut?100:id?15:31);
   // Repeated 9 proposals keep their first timestamp. The old held
   // answer cannot own a later block, but an earlier receipt still can.
   if(prior){
      const int earlier=prior==1?9:prior;
      recordedQuery(reg[0],key,earlier,0);
      if(prior>1)commit(earlier,last);
      uptime=hit;
   }
   physicalStroke.store(pass);
   motion(pass-epoch,rec,int(epoch));
   atk::Intent hand{};hand.n=0;hand.lastNow=tracked;
   hand.motionAt=mode==NoMotion?0:pass;hand.swingBeganAt=pass;
   if(mode==Charged)hand.charge=1;
   const int span=id?15:96;
   const int n=std::min(atk::HN-1,std::max(1,int(std::round(hz*.001*span))));
   for(int i=0;i<=n;i++){
      const float f=float(i)/n,sign=mode==Across?0.f:mode==Down?-1.f:1.f;
      hand.tms[i]=tracked-span+(i*span+n/2)/n;
      hand.grip[i]={side*(10+f*(id?12.6f:11.4f)),25,-35+f*sign*(id?3.2f:6.3f)};
      hand.tp[i]={side*(17+f*(id?29.5f:18.1f)),54,-20+f*sign*(id?9.2f:8.1f)};
      ++hand.n;
   }
   BladePass p{};p.id=pass;p.recognizedPass=mode!=NoArm;p.rearmed=mode==Rearmed;
   contact::Input h{melee::bodyOwnerId(0,regGen[0]),pass};h.speed=id?10.6f:9.71f;
   if(mode==WrongPlate)h.shieldSlot=1;
   LateIntercept pending{};
   const auto label=prior*10000000+1000000*classic+id*100000+mode*1000+hz;
   const bool stopped=approachCaller(pending,h,p,hit,id?15.1f:9.7f,id?53.6f:42.4f,
       id?29.4f:59.f,0,mode==Heavy,hand,mode==StaleSample?51:0,mode==Tilt?-14.f:id?13.87f:5.32f);
   check(!stopped,"a diagonal is not an automatic defense",label);
   const bool receiptCase=mode>=NextBlock && mode<=SameTurnover;
   const bool tied=mode>=TiedSteel;
   const bool eligible=mode<=NewMotion || receiptCase || tied;
   if(classic && !eligible)check(!pending.actor,"ordinary classic impact feedback stays immediate",label);
   auto request=queuedContact(p,h,tracked,hit,pass);
   pending.beganAtTouch=request.intercept.beganAtTouch;
   pending.recognizedAtTouch=request.intercept.recognizedAtTouch;
   request.intercept=pending;
   InterceptQueue q{};
   const auto sent=releasedCount;
   deliverQueued(q,&request,hit);
   if(prior>1){
      check(!q.count && replayRefused && !replayBonus,
            "earlier committed defense at or before touch retains protection",label);
      continue;
   }
   const bool waited=q.count==1 && q.entries[0].hit.intercept.proofLimit()==95 &&
      q.entries[0].hit.intercept.requireCrossing;
   check(waited==eligible,"only a current rising interception waits on a late query",label);
   const u64 at=hit+(mode==Mistimed || mode==NextMillisecond?96:mode==Exact || tied?95:id?63:78);
   for(int n=1;;++n){
      const u64 when=hit+1000*n/hz;
      if(when>=at || (tied && when>=hit+95))break;
      if(eligible)query(when);
      if(mode!=DelayedTick)q.drain(when);
   }
   const int j=mode==OtherActor || mode==NextActor;
   if(mode==NextOccurrence)++gtr::ph[j].occurrence;
   if(mode==NextWorld)++g_renderEpoch;
   if(mode==NextInstance)++*(u32*)(comps[j]+0x650);
   if(mode==NewMotion)motion(at-9,at-6);
   // The queue can run first at the same GetTickCount64 timestamp.
   if(tied){
     uptime=hit+95;
     q.drain(uptime);
   }
   if(eligible){
     uptime=at;
     queryAttack(reg[j],key+(mode==OtherMove),at,adultAttackOwner(reg[j],comps[j],true));
     if(tied){
       if(mode==TiedSteel)recordCrossing(j,23.1f,42.f,pass,at,p);
       else{
         if(mode==TiedDifferent){
           physicalStroke.store(at-9+epoch);
           motion(at-9,at-6,int(epoch));
         }
         commit(mode==TiedBlock?9:mode==TiedPerfect?11:10,at,j);
       }
       uptime=at+2;
     }else if(receiptCase){
       // Keep the enemy attack fixed. A second, measured stroke B can
       // earn its own defense before the queue settles the original A.
       auto blade=p;
       if(mode!=SameTurnover){
         motion(at-9,at-6,int(epoch));
         blade.id=at-9+epoch;
       }
       const int result=mode==NextBlock?9:mode==NextPerfect?11:10;
       recordCrossing(j,23.1f,42.f,blade.id,at,blade);
       const auto& history=observedAttacks.contact;
       const auto& crossing=history.recent[(history.next-1)%32];
       check(crossing.actor==reg[j] && crossing.at==at && crossing.stroke==blade.id && !crossing.hurt,
             "recorded the expected stroke and actor before commitment",label);
       recordedQuery(reg[j],key,result,blade.id);
       commit(result,at,j);
       if(mode==NextTurnover || mode==SameTurnover)query(at+1,0,key+2);
     }else if(mode==Confirmed || mode==DelayedTick || mode==OtherActor)commit(10,at,j);
     else if(mode==OfferOnly)observedAttacks.forActor(reg[j]).offer(10,at,pass);
     else if(mode==DamageOnly)noteIncomingDamage(reg[j],at,pass);
     else if(mode!=None)recordCrossing(j,23.1f,42.f,pass+(mode==OtherStroke || mode==NewMotion),at,p);
     if(mode==Later)query(at+1,0,key+2);
   }
   q.drain(mode==DelayedTick?hit+124:at+2);
   if(q.count)q.drain(hit+143);
   const bool proof=mode==Confirmed||mode==Steel||mode==Later||mode==Exact||mode==DelayedTick||
        mode==SameTurnover||(tied && mode<=TiedPerfect);
   if((receiptCase || tied) && !proof){
      check(releasedCount==sent+1 && releasedPass==pass && releasedAt==hit &&
            replaySeen.matches(reg[0],pass,hit,fp::rigEpoch.load()),
            "later defense preserves the original contact for feedback",label);
      if(releasedCount==sent+1){
         const DeferredScope restore(releasedTouch,replaySeen);
         const BladeDelivery originalPass(pass,hit);
         check(delivery::strike(0,1.f,false,0,"katana"),"later defense cannot reclaim a released hit at delivery",label);
      }
   }
   check(!q.count && !replayRefused && !replayBonus && releasedCount==sent+!proof,
         "only the original movement or committed defense consumes the touch",label);
 }
 g_renderEpoch=map;combat_style::useClassic=original;replayDefense=false;replayFocus=F::Unknown;reset();
}
#endif
