#include "melee.h"
#include "combat_contact_identity.h"
#include "strike_motion.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>

// A light cut stopped before delivery, current weapon across the torso.
// Only a fresh swing can be considered without first withdrawing.
enum class Result { Protected, Clash, Delivered };
enum class Move { Cut, Hold, Drift, ShortReturn, Turn, Waiting, SamePass, FittedShift, Moved, Untracked, Protected, Wall };
struct Trial { int before=0, after=0, first=-1,second=-1,turn=0; uint64_t initial=0,other=0; };
static Trial replay(int hz,bool two,int skew,Result result,Move action,bool original=false) {
  using namespace melee;
  Core core{};
  Cfg c{};
  atk::Cfg a{};
  c.minSpeed=a.minSpeed=1.8f;
  c.minTravelCm=a.minTravelCm=14.f;
  c.oneTarget=0;c.contactCm=10;c.rearmMs=40;
  c.rigidArc=true;c.sweepMs=1;
  atk::Intent intent{};
  combat_contact::BladePass pass{};
  uint64_t recognized=0;
  Trial trial{};
  auto T=melee::Target{};
  T.id=bodyOwnerId(5,2); T.a={0,0,25};T.b={0,0,170};T.r=26;
  T.review=[](const Target&,MotionRetry&,uint64_t,float){return MotionReview::Cancel;};
  for(int i=-hz/3;i<=hz;++i){
    int t=int(std::lround(1000.*i/hz));
    uint64_t now=3000+t;
    if(t>(action==Move::SamePass?190:149)) break;
    const float start=-85.f;
    float x=t<0?fmaxf(start,-35.f+float(t)*.75f):fminf(12.f,-35.f+float(t)*.95f);
    float after=fmaxf(float(t)-65.f,0.f);
    float speed=action==Move::Hold ? 0.f:action==Move::Drift?.035f:.95f;
    float run=action==Move::ShortReturn ? 11.f:47.f;
    float delta=fminf(run,after*speed);
    // A continuous motion lasting beyond 150 ms without rearming.
    if(action==Move::SamePass && t>=0)x=-35.f+float(t)*.28f;
    else x-=delta;
    float tracked=x;
    if(action==Move::Turn || action==Move::Moved || action==Move::FittedShift)tracked+=delta;
    if(action==Move::FittedShift)x=tracked;
    atk::V3 hands[]={{tracked,-45,115},{tracked,-40,115}};
    const auto ev=intent.step(now,{tracked,30,115},hands,two,0.f,a);
    const bool swung=(ev&atk::E_SWING)!=0;
    if(swung)recognized=now;
    auto id=pass.sample(now,intent.motionAt,intent.swingBeganAt,swung,intent.armed,
                    intent.lastSpeed<a.rearmSpeed,intent.turns,c.rearmMs);
    T.stroke=id;
    T.swingClockNow=now+skew;
    T.swingAt=recognized ? recognized+skew : 0;
    T.reevalPass=recognized && now-recognized<400;
    T.reeval=T.reevalPass && action!=Move::Protected;
    T.awaitMotion=action==Move::Waiting && t>50;
    c.measuredPass=(pass.recognizedPass && !pass.rearmed && intent.n>=2 &&
                    intent.motionAt && intent.motionAt==id && intent.swingBeganAt==id &&
                    intent.lastSpeed>=c.minSpeed) ? id : 0;
    const auto e=strike_motion::measure(intent,now,id);
    c.cutFrom=pass.rearmed ? 0 : strike_motion::cutStart(intent,now,id,e,a);
    c.cutPass=c.cutFrom ? id : 0;
    if(action==Move::Untracked && t>50)c.cutPass=c.cutFrom=0;

    V3 body{action==Move::Moved?-delta:0.f,0,0};
    V3 guard{x,-40,115},tip{x,30,115};
    Edge edge{guard,tip};edge.source=Edge::Fitted;
    if(action==Move::FittedShift && t>50){edge.guard.x-=delta;edge.tip.x-=delta;}
    edge.limited=(action==Move::Wall && t>50);
    Hit hit[2]{};
    const int n=core.step(now,guard,tip,&T,1,c,hit,2,{},&body,0,&edge);
    if(!n)continue;
    if(t<50){
      trial.first=t;trial.before+=n;trial.initial=hit[0].stroke;
      if(result==Result::Protected || result==Result::Clash){
        if(original){
          if(result==Result::Protected)core.unhit(T.id,now,150);
        } else core.stopCut(T.id,hit[0].stroke,now,result==Result::Protected?150:c.cooldownMs);
      }
    } else{
      if (trial.second<0)trial.second=t;
      trial.after+=n;trial.other=hit[0].stroke;
    }
    trial.turn=intent.turns;
  }
  return trial;
}

// An enemy crosses the held blade before there is a stroke. The rejected
// contact can never land. A fresh, recognized cut inside the actor must
// still get through to the normal room, guard and defense checks.
enum class Approach { Swing, Hold, IdleTimer, InterveningDefense, Charge,
                      Limited, Break, LostEnemy, Plate, Canceled, NoReview,
                      Owed, Unmeasured, Shift, FittedMotion, Count };
static bool allowProof=true,weakWindow=false;
static melee::MotionReview review(const melee::Target&,melee::MotionRetry& r,
                                  uint64_t now,float) {
    if (!allowProof)return melee::MotionReview::Cancel;
    r.at=now;
    r.weak=weakWindow;
    return melee::MotionReview::Wait;
}
static bool approach(int hz,bool two,Approach mode) {
    using namespace melee;
    Cfg c{};Core core{};atk::Cfg a{};atk::Intent intent{};
    combat_contact::BladePass pass{};
    c.minSpeed=a.minSpeed=1.8f;c.minTravelCm=a.minTravelCm=14.f;
    a.rearmSpeed=.8f;a.turnCm=10;
    c.bladeSkipCm=15;c.contactCm=10;c.rigidArc=true;c.sweepMs=1;c.oneTarget=0;
    Target t{};t.id=bodyOwnerId(3,9);t.r=26;
    allowProof=mode!=Approach::Canceled;
    weakWindow=false;
    uint64_t swing=0,first=0;
    int hits=0;
    for(int i=-hz/3;i<=hz/6;++i) {
        int ms=int(std::lround(1000.*i/hz));
        uint64_t now=3000+ms;
        if(first && now-first>=150)break;
        float actor=fmaxf(0.f,-.58f*float(ms));
        float cut=fmaxf(0.f,float(ms)-4)*.46f;
        const bool idle=mode==Approach::Hold || mode==Approach::Shift || mode==Approach::FittedMotion;
        float x=-26.f+(idle?0.f:cut);
        const atk::V3 grips[]={{x,-40,115},{x,-45,115}};
        const auto event=intent.step(now,{x,45,115},grips,two,0.f,a);
        bool recognized=(event&atk::E_SWING)!=0;
        if(recognized)swing=now;
        uint64_t id=pass.sample(now,intent.motionAt,intent.swingBeganAt,recognized,
                                intent.armed,intent.lastSpeed<a.rearmSpeed,intent.turns,c.rearmMs);
        t.stroke=id;t.swingClockNow=now-1979;t.swingAt=swing?swing-1979:0;
        t.reeval=t.reevalPass=swing && now-swing<400;
        t.a={actor,0,25};t.b={actor,0,170};
        const bool change=first && ms>0;
        t.review=change && (mode==Approach::InterveningDefense || mode==Approach::NoReview) ? nullptr:review;
        t.awaitMotion=change && mode==Approach::Owed;
        t.shieldPending=change && mode==Approach::Plate;
        c.measuredPass=(pass.recognizedPass && !pass.rearmed && intent.motionAt==id &&
                        intent.swingBeganAt==id && intent.lastSpeed>=c.minSpeed) ? id:0;
        const auto evidence=strike_motion::measure(intent,now,id);
        c.cutFrom=pass.rearmed?0:strike_motion::cutStart(intent,now,id,evidence,a);
        c.cutPass=c.cutFrom && mode!=Approach::Unmeasured?id:0;
        V3 body{mode==Approach::Shift?cut:0.f,0,0};
        Edge edge{{x+body.x,-40,115},{x+body.x,45,115}};
        V3 guard=edge.guard,tip=edge.tip;
        if(mode==Approach::FittedMotion)edge.guard.x=edge.tip.x=x+cut;
        edge.source=Edge::Fitted;
        edge.limited=change && mode==Approach::Limited;
        if(change && mode==Approach::Break)core.breakPath();
        Hit hit[2]{};
        int n=core.step(now,guard,tip,&t,change && mode==Approach::LostEnemy?0:1,
                        c,hit,2,{},&body,change && mode==Approach::Charge?first:0,&edge);
        if(!n)continue;
        if(!first){
            if(id || !hit[0].endedInside)return false;
            first=now;
            core.rejectStroke(t.id,0,now,{},mode!=Approach::IdleTimer);
        }else {
            if(!swing || !hit[0].cutFrom || hit[0].cutFrom<first ||
               !hit[0].stroke || hit[0].stroke!=id || n!=1)return false;
            ++hits;
        }
    }
    return first && hits==int(mode==Approach::Swing);
}
// At 144 Hz, a stopped blade going to 5 m/s in 40 ms has traveled
// 14.5 cm by 49 ms. Its 150 ms average still measures below 1 m/s.
// Check only the room window changes and only for a qualifying contact.
static bool roomWindow(bool weak,bool valid,bool two) {
    using namespace melee;
    allowProof=valid;weakWindow=weak;
    Cfg c{};Core core{};atk::Cfg a{};atk::Intent intent{};
    combat_contact::BladePass pass{};
    c.minSpeed=a.minSpeed=1.8f;c.minTravelCm=a.minTravelCm=14.f;
    c.bladeSkipCm=15;c.contactCm=10;c.rigidArc=true;c.sweepMs=1;c.oneTarget=0;
    a.rearmSpeed=.8f;a.turnCm=10;
    Target t{};t.id=bodyOwnerId(3,9);t.r=26;t.a={0,17,25};t.b={0,17,170};
    t.review=review;
    uint64_t swing=0;
    for(int i=-72;i<=7;++i) {
        int ms=int(std::lround(1000.*i/144));
        uint64_t now=3000+ms;
        float x=ms<0?0.f:(ms<=40?.00625f*ms*ms:.5f*(ms-20));
        const atk::V3 grips[]={{x,0,100},{x,0,100}};
        const bool recognized=(intent.step(now,{x,85,100},grips,two,0.f,a)&atk::E_SWING)!=0;
        if(recognized)swing=now;
        auto id=pass.sample(now,intent.motionAt,intent.swingBeganAt,recognized,intent.armed,
                            intent.lastSpeed<a.rearmSpeed,intent.turns,c.rearmMs);
        t.stroke=id;t.swingAt=swing;t.swingClockNow=now;
        t.reeval=t.reevalPass=swing && now-swing<400;
        c.measuredPass=pass.recognizedPass && !pass.rearmed && intent.motionAt==id &&
                       intent.swingBeganAt==id && intent.lastSpeed>=c.minSpeed?id:0;
        const auto evidence=strike_motion::measure(intent,now,id);
        c.cutFrom=pass.rearmed?0:strike_motion::cutStart(intent,now,id,evidence,a);
        c.cutPass=c.cutFrom?id:0;
        Edge edge{{x,0,100},{x,105,100}};
        edge.source=Edge::Fitted;
        V3 body{};Hit h[2]{};
        int n=core.step(now,edge.guard,edge.tip,&t,1,c,h,2,{},&body,0,&edge);
        if(n)return ms==49 && n==1 && h[0].stroke==id &&
                    fabsf(h[0].speed-2.36735f)<.01f && fabsf(h[0].travel-14.5f)<.01f &&
                    h[0].cutFrom==(valid && weak ? uint64_t(3007) : 0);
    }
    return false;
}
// Exercise the pre-fix core result alongside the actual rejection call.
// Neither removal of the timer nor an indiscriminate hit cooldown works.
// At 240 Hz a 3 m/s cut cannot fit 14 cm in the 11 latest intervals.
// Compare with the legacy, shared 12-sample path. No change to charge,
// younger Jin, interrupted/truncated or slow strokes, or standard rates.
static bool highRateLight(int hz,bool two){
    atk::Cfg c{}; c.minTravelCm=14; c.minSpeed=1.8f;
    for(int k=0;k<7;++k){
        atk::Intent old{},candidate{};
        for (int i=-hz/2;i<hz/5;++i) {
            int ms=int(std::lround(1000.*i/hz));
            auto now=uint64_t(4000+ms);
            float scale=k==1?.12f:k==2?.9f:.3f;
            float x=fmaxf(0.f,scale*ms);
            if(k==3)x=fminf(x,13.5f);
            if(k==4)x=fminf(x,9.f)-fminf(9.f,fmaxf(0.f,x-9.f));
            auto tip=atk::v3(x,85,110);
            atk::V3 hands[]={{x,0,110},{x,5,110}};
            const float trigger=k==5?1.f:0.f;
            bool allow=k!=6 || ms%25>=6;
            auto a=old.step(now,tip,hands,two,trigger,c,allow,false);
            auto b=candidate.step(now,tip,hands,two,trigger,c,allow,false,true);
            if ((hz<=144 || k) && (a!=b || old.lastSpeed!=candidate.lastSpeed ||
                old.charge!=candidate.charge || old.turns!=candidate.turns ||
                old.heavyUntil!=candidate.heavyUntil || old.swings!=candidate.swings))return false;
            if(!k && (candidate.swings>1 || (candidate.swings && x<14.f)))return false;
        }
        if(!k && (candidate.swings!=1 || (hz==240 && old.swings)))return false;
    }
    return true;
}
int main(){
 int fails[12]{},total=0;
 for(int hz=24;hz<=240;++hz)
 for(bool two:{false,true})for(int skew:{-1979,0,1204})
 for(auto result:{Result::Protected,Result::Clash,Result::Delivered})
 for(int k=0;k<12;++k){
    Move action=Move(k);
    auto tr=replay(hz,two,skew,result,action);
    if(action==Move::SamePass && result==Result::Protected){
       auto old=replay(hz,two,skew,result,action,true);
       if(old.before!=1 || old.after!=1 || old.initial!=old.other) {
          std::printf("Timer baseline at %d Hz: before=%d after=%d same=%d\n",hz,old.before,old.after,old.initial==old.other);
          return 1;
       }
    }
    if (action==Move::Cut && result!=Result::Delivered) {
       const auto old=replay(hz,two,skew,result,action,true);
       if(old.before!=1 || old.after!=0) {
          std::printf("Expected unreturned contact to swallow the close second cut at %d Hz\n",hz);
          return 1;
       }
    }
    bool valid=(result==Result::Protected || result==Result::Clash) && action==Move::Cut;
    if (tr.before!=1 || tr.after!=int(valid) ||
         (valid && (!tr.initial || !tr.other || tr.initial==tr.other || tr.second>=150))){
     if(++fails[k]<=2)std::printf("FAIL: hz%d %d %d %d %d %d %d %d %d %llu %llu %d\n",hz,two,skew,(int)result,k,tr.before,tr.first,tr.after,tr.second,(unsigned long long)tr.initial,(unsigned long long)tr.other,tr.turn);
    }
    ++total;
 }
 int errors=0;
 for(int i=0;i<12;++i)errors+=fails[i];

 for(bool two:{false,true}){
     for(int hz=24;hz<=240;++hz){
         if(!highRateLight(hz,two) && ++errors<=15)
             std::printf("Adult light cut failed, rate=%d two=%d\n",hz,two);
         ++total;
     }
     for(bool weak:{false,true})for(bool valid:{false,true}){
         if(!roomWindow(weak,valid,two)){
             std::printf("High-rate room window failed, weak=%d valid=%d two=%d\n",weak,valid,two);
             ++errors;
         }
         ++total;
     }
     for(int hz=24;hz<=240;++hz)for(int k=0;k<int(Approach::Count);++k){
         if(!approach(hz,two,Approach(k)) && ++errors<=15)
             std::printf("Approach failed, rate=%d two=%d mode=%d\n",hz,two,k);
         ++total;
     }
 }
 std::printf("Stopped and delivered blade contacts: %d traces, %d failures\n",total,errors);
 return errors!=0;
}
