#include "../mod/src/render_policy.h"
#include <initializer_list>
#include <cassert>
#include <cstdio>
int main(){
 for(unsigned hz:{60u,72u,75u,80u,90u,100u,120u,144u,165u,180u,240u}){
    render_policy::PairTally t;
    for(unsigned i=0;i<2*hz;++i)t.observe(1,1,i/2,1+i/2,2+i/2);
    assert(t.fresh==hz && t.submissions==2*hz);
    t.resetWindow();t.observe(1,1,hz-1,hz,hz+1);
    assert(t.fresh==0 && t.submissions==1);
    t.observe(1,2,hz-1,hz,hz+1);t.observe(2,2,hz-1,hz,hz+1);
    t.observe(2,2,hz-1,0,hz+1);
    assert(t.fresh==2 && t.submissions==3);
 }
 render_policy::HudStamp lastHud{88,3,4,20,1,2,false,true,{12,25,330,155}};
 auto checkHud=[&](auto change){auto next=lastHud;change(next);assert(!next.matches(lastHud));};
 assert(lastHud.matches(lastHud));
 checkHud([](auto& h){++h.fence;});checkHud([](auto& h){++h.generation;});
 checkHud([](auto& h){++h.epoch;});checkHud([](auto& h){++h.frame;});
 checkHud([](auto& h){++h.tex;});checkHud([](auto& h){h.flags|=32;});
 checkHud([](auto& h){h.hurt=true;});checkHud([](auto& h){h.cut=false;});
 checkHud([](auto& h){++h.wrist[2];});
 assert(!render_policy::HudStamp{}.matches({}));
 // 6 Dec intro log. Carry resources only, with guide output off.
 for(auto ms:{1625u,1688u,2047u,2704u,4984u,5016u,7078u,8672u,23516u,25719u,37422u,109172u}){
    uint64_t since=0;
    const auto hold=render_policy::nativeHoldMs(-1,true);
    assert(render_policy::fgKeepOn(since,false,true,true,100,hold));
    assert(render_policy::fgKeepOn(since,false,true,true,100+ms,hold)==(ms<10000));
    assert(!render_policy::nativeFg(true,false,false,true,true));
    assert(render_policy::fgKeepOn(since,true,true,true,101+ms,hold)&&since==0);
 }
 assert(render_policy::nativeHoldMs(-1,false)==1500);
 for(bool quad:{false,true})for(int ms:{0,500,1500,7500,10000})
    assert(render_policy::nativeHoldMs(ms,quad)==unsigned(ms));
 assert(render_policy::guidedPaceMode(true,true,false)==2);
 assert(render_policy::guidedPaceMode(true,true,true)==1); // no 2x assumption for 3x
 assert(!render_policy::guidedPaceMode(false,true,false));
 assert(!render_policy::guidedPaceMode(true,false,false)); // optical unchanged
 render_policy::NativePairClock clock;
 assert(!clock.early(1000,2,72000));clock.started(1000);
 assert(clock.early(14889,2,72000));
 assert(!clock.early(30000,2,90000)); // refresh transition resets cadence
 clock.started(30000);assert(clock.early(31000,2,90000));
 assert(!clock.early(31000,1,90000)); // ticket-only / 3x
 assert(!clock.early(31000,2,0)); // unavailable real refresh
 assert(!clock.early(31000,2,72000)); // resume without old debt
 // Actual rejected-run candidate set: previous2875, expected2877 absent,
 // BOTH2879 and2881 GPU-complete. Do not throw away2879 as well.
 const uint64_t priorPair=(uint64_t(7)<<32)|100;
 assert(render_policy::nativePairAcknowledged(true,7,100,100,false,priorPair)==priorPair); // no newer XR image was acquired
 assert(render_policy::nativePairAcknowledged(true,7,102,102,true,priorPair)==priorPair+2);
 assert(!render_policy::nativePairAcknowledged(true,8,100,100,false,priorPair)); // new scene
 assert(!render_policy::nativePairAcknowledged(true,7,102,100,false,priorPair)); // one new eye cannot acknowledge the pair
 assert(!render_policy::nativePairAcknowledged(true,7,0,0,false,priorPair)); // guides retired
 assert(!render_policy::nativePairAcknowledged(false,7,100,100,true,priorPair)); // theatre, stale or inactive
 assert(render_policy::preferGuidedPair(2879,2881,2875,2875));
 assert(!render_policy::preferGuidedPair(2881,2879,2875,2875));
 assert(render_policy::preferGuidedPair(2877,2879,2875,2875));
 assert(!render_policy::preferGuidedPair(2873,2879,2875,2875));
 assert(!render_policy::preferGuidedPair(2877,2881,2875,2879)); // never rewind shown output
 assert(render_policy::preferGuidedPair(1,3,0xffffffffu,0xffffffffu)); // wrap
 for(int pairing=0;pairing<=3;++pairing)for(int state=0;state<=2;++state){
  assert(render_policy::clearProjectionJitter(true,true,false,pairing,state));
  assert(!render_policy::clearProjectionJitter(false,true,false,pairing,state)); // raster jitter stays
  assert(!render_policy::clearProjectionJitter(true,false,false,pairing,state)); // explicit opt-out
  assert(render_policy::clearProjectionJitter(true,true,true,pairing,state)==(pairing!=0&&pairing!=3&&state==1));
 }
 for(int mode=-1;mode<=4;++mode){
  const bool guided=render_policy::guidedFrameGen(mode);
  assert(guided==(mode==2||mode==3));
  assert(render_policy::bridgeGenerator(mode)==(mode==2?2:mode==3?1:0));
  // Guided data never admits alternating, AFW, flat, or stale images.
  assert(!render_policy::nativeFg(guided,false,false,false,true));
  assert(!render_policy::nativeFg(guided,true,true,false,true));
  assert(!render_policy::nativeFg(guided,true,false,true,true));
  assert(!render_policy::nativeFg(guided,true,false,false,false));
  assert(render_policy::nativeFg(guided,true,false,false,true)==guided);
 }
 // The observed loop rate is not an input: a 24-Hz dip cannot select 3x.
 assert(render_policy::opticalPairCap(2,72.f,72)==37);
 assert(render_policy::opticalPairCap(2,90.f,90)==46);
 assert(render_policy::opticalPairCap(2,120.f,120)==61);
 assert(render_policy::opticalPairCap(2,72.f,30)==30); // explicit cap respected
 assert(!render_policy::opticalPairCap(0,72.f,72)); // unavailable/disabled bridge
 assert(!render_policy::opticalPairCap(1,72.f,72)); // active optical with unknown configured factor
 assert(!render_policy::opticalPairCap(3,72.f,72)); // separate 3x compatibility policy
 assert(!render_policy::opticalPairCap(4,72.f,72)); // configured4x never takes the2x-only cap
 assert(!render_policy::opticalPairCap(2,NAN,72));
 assert(!render_policy::opticalPairCap(2,0,72));
 // 22 Nov: a short break keeps the generator; a long one, AFW, or a generator that is already off do not.
 { uint64_t since=0;
   assert(render_policy::fgKeepOn(since,true,true,true,1000,1500) && since==0);       // allowed: on
   assert(render_policy::fgKeepOn(since,false,true,true,1047,1500) && since==1047);   // the owner's log: a 47 ms flat break begins - kept
   assert(render_policy::fgKeepOn(since,false,true,true,2500,1500));                  // 1.45 s in: still kept
   assert(!render_policy::fgKeepOn(since,false,true,true,2547,1500) && since==1047);  // 1.5 s: asked off
   assert(!render_policy::fgKeepOn(since,false,true,false,2600,1500) && since==0);    // it is off now: nothing to hold
   assert(!render_policy::fgKeepOn(since,false,true,false,2700,1500) && since==0);    // a break that begins while it is off: stays off
   assert(render_policy::fgKeepOn(since,true,true,false,2800,1500) && since==0);      // allowed again: on
   assert(render_policy::fgKeepOn(since,false,true,true,2900,1500));                  // a new break: held from its own start
   assert(render_policy::fgKeepOn(since,true,true,true,2950,1500) && since==0);       // back within 50 ms: never switched
   assert(!render_policy::fgKeepOn(since,false,false,true,3000,1500) && since==0);    // AFW on / not requested: off at once
   assert(!render_policy::fgKeepOn(since,false,true,true,3100,0) && since==0); }      // ofxr_off_hold_ms 0: as before, off at once
 assert(render_policy::guideHistoryReset(13994,13998,true)); // one missing render: vectors do not span this gap
 assert(!render_policy::guideHistoryReset(13994,13996,true));
 assert(render_policy::guideHistoryReset(13994,14000,true));
 assert(render_policy::guideHistoryReset(13994,13996,false));
 assert(render_policy::guideHistoryReset(0,4,true));
 assert(render_policy::guideHistoryReset(13998,13994,true));
 assert(!render_policy::guideHistoryReset(0xffffffffu,1,true));
 std::puts("OFXR producer target and exact native motion endpoint resets PASS");
}
