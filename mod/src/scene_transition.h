#pragma once
#include <cstdint>
#include <algorithm>
#include <cmath>
#include <atomic>
namespace scene_transition {
// Owner's beach recording: this live native action waits on the sand for A,
// in controller mode 7, then hands off to mode 6. Ordinary mode-7 activities
// (including sword clashes) must not acquire a cinematic camera.
constexpr uint64_t beachGetUp=0x0ebdf766ebbdca76ULL;
inline bool interactiveScene(int mode,uint64_t action,bool live) {
 return mode==7&&live&&action==beachGetUp;
}
// A close-up (mode 11) can continue a scripted scene after mode 6 ends.
// Bars may establish that ownership, but their visibility is head dependent:
// losing them is not a scene exit. Release on a real mode change, retaining
// only the already-observed short inter-shot mode 1/0/2 bridges.
struct CinematicMode {
 std::atomic<uint64_t> lastScene{0}, lastCloseup{0};
 bool step(int mode,bool bars,uint64_t now,bool interactive=false) {
  const auto scene=lastScene.load(),closeup=lastCloseup.load();
  const bool recent=scene&&now>=scene&&now-scene<400;
  if(mode==6||interactive){lastScene=now;lastCloseup=0;return true;}
  if(mode==11&&(bars||closeup||recent)){lastScene=now;lastCloseup=now;return true;}
  if(mode==1&&closeup&&now>=closeup&&now-closeup<120)return true;
  if((mode==0||mode==2)&&recent)return true;
  lastScene=0;lastCloseup=0;return false;
 }
};
// Cinematic camera yaw belongs to the native shot. Gameplay turn compensation
// must not rotate that shot. Head motion remains relative to cinematic entry.
struct CinematicYaw {
 bool active=false,owned=false; float entry=0; uint32_t reference=0;uint64_t shot=0;
 uintptr_t registration=0;
 void commit(bool scene,uintptr_t verifiedRegistration) {
  if(!scene){owned=false;registration=0;return;}
  // Two distinct registered scenes can meet without a gameplay frame.
  // A missing/torn observation or a second classifier joining one scene
  // does not constitute another entry.
  if(!owned || (registration && verifiedRegistration && registration!=verifiedRegistration))active=false;
  if(verifiedRegistration)registration=verifiedRegistration;
  owned=true;
 }
 float step(bool cinematic,bool valid,float headRelative,float gameplayHold,uint32_t referenceRevision=0,uint64_t shotRevision=0) {
  if(!cinematic){active=false;return gameplayHold;}
  // Entry is expressed in the recenter reference's coordinates. A yaw
  // recenter invalidates it; position-only recentering does not.
  if(reference!=referenceRevision||shot!=shotRevision)active=false;
  if(!active&&valid&&std::isfinite(headRelative)){entry=headRelative;reference=referenceRevision;shot=shotRevision;active=true;}
  return active?-entry:0.f;
 }
};
// A letterboxed conversation can stay in first person while the detached
// camera looks back at Jin. Arm on the native rect edge, never on HUD pixels.
// UI and the primary camera step this on the game thread. Once consumed or
// cancelled, the same rect cannot rearm it (including after a pause).
struct FirstPersonShot {
 bool seen=false, exitDue=false;
 uint64_t owner=0, started=0, sample=0, still=0, outgoingRig=0;
 uintptr_t incomingHero=0;
 uint64_t incomingRig=0;
 uint32_t center=0;
 float previous=0;

 bool inWindow(uint64_t now)const{return now>=started && now-started<=900;}
 bool pending()const{return (owner || incomingHero) && !outgoingRig;}

 // Modes 0/16 can precede the restored first-person pose. An adult shot
 // can also start during a mode-7 use. Wait for it to release the view.
 static bool eligible(int rig,int mode) {
  return (rig==634 || rig==655) &&
         (mode==0 || mode==1 || mode==9 || mode==16 || (rig==655 && mode==7));
 }
 // The next first-person rect can arrive before the previous native
 // camera has faded out. Let UI recheck that exact edge at commit so
 // gameplay alignment cannot turn to a reverse shot first.
 bool deferExit() {
  exitDue=outgoingRig!=0;
  return exitDue;
 }
 bool observe(bool rect,uint64_t rig,uint64_t now,uint32_t recenter,bool outgoing=false) {
  const bool committed=exitDue;
  exitDue=false;
  const bool fallback=committed && (!rect || rig!=outgoingRig || !inWindow(now));
  if(!rect){if(seen)*this={};return fallback;}
  if(!seen){
   seen=true;owner=rig;started=now;center=recenter;
   outgoingRig=outgoing?rig:0;
  }
  // A native camera taking over an existing rect cannot turn this into
  // a second entry. Only its observed, committed exit can release a wait.
  if((outgoing && !outgoingRig) || (outgoingRig && !outgoing && !committed))owner=0;
  if(!outgoing || rig!=outgoingRig || !inWindow(now))outgoingRig=0;
  current(rig,now,recenter,0);
  return fallback;
 }
 bool current(uint64_t rig,uint64_t now,uint32_t recenter,uint64_t turnAt) {
  if(owner!=rig || center!=recenter || !inWindow(now) ||
     (turnAt && turnAt>=started))owner=0;
  return owner!=0;
 }
 void interrupt(){sample=still=0;}
 // Only independent fresh observations of the authored node establish
 // settling. A frozen pose or a long interruption cannot count as stillness.
 bool settled(uint64_t now,uint64_t at,float yaw,float speed) {
  // On approach the node follows the stride, even while backing up.
  // Wait for the same standing-speed boundary as the body follow.
  if(!owner || !at || at<started || at>now || now-at>150 ||
     !(speed>=0.f && speed<.6f) || !std::isfinite(yaw)){
   interrupt();return false;
  }
  if(!sample || at<sample || at-sample>150){
   previous=yaw;sample=at;still=0;return false;
  }
  if(at-sample>=10){
   const float rate=std::fabs(std::remainder(yaw-previous,360.f))*1000.f/float(at-sample);
   if(rate>=40.f)still=0;
   else if(!still)still=sample;
   previous=yaw;sample=at;
  }
  return still && sample-still>=150;
 }
 // The tracked centre already includes retained camera compensation, any
 // earlier player turn and the tracking reference. Consume even a small
 // difference so a later deliberate look cannot trigger a second decision.
 bool take(uint64_t rig,float forwardX,float forwardY,float actorYaw,float threshold,float& delta) {
  delta=0.f;
  if(!rig || owner!=rig || !std::isfinite(forwardX) || !std::isfinite(forwardY) ||
     !std::isfinite(actorYaw) || forwardX*forwardX+forwardY*forwardY<0.04f)return false;
  owner=0;
  const float view=std::atan2(forwardY,forwardX)*57.2957795f;
  const float diff=std::remainder(actorYaw-view,360.f);
  if(std::fabs(diff)<threshold)return false;
  delta=diff;
  return true;
 }
};
// Game waits for the host's submitted opaque frame before changing ownership.
struct Game {
 bool initialized=false,current=false,wanted=false;uint32_t request=0;uint64_t since=0;
 bool step(bool target,uint32_t black,uint64_t now,bool host,bool allowFade=true) {
  if(!allowFade || !initialized){initialized=true;current=wanted=target;return current;}
  if(target!=wanted){wanted=target;if(++request==0)++request;since=now;}
  if(current!=wanted&&(black==request||!host||now-since>=1000))current=wanted;
  return current;
 }
};
// Several game-side transitions share one host receipt. Zero cancels any
// visible fade. The serial survives cancellation, so an old black-frame
// receipt cannot acknowledge the next first-person transition.
struct Requests {
 uint32_t serial=0, active=0;
 void observe(uint32_t value,uint32_t& seen,bool enabled) {
  if(!enabled)active=0;
  if(value==seen)return;
  seen=value;
  if(enabled){if(++serial==0)++serial;active=serial;}
 }
};
struct Host {
 uint32_t request=0;float alpha=0;uint64_t last=0,appliedAt=0;bool appliedSeen=false;
 float step(uint32_t req,uint32_t applied,uint64_t now){
  const float dt=last&&now>=last?std::min(.05f,(now-last)*.001f):0;last=now;
  if(req!=request){request=req;appliedAt=0;appliedSeen=false;}
  if(!req){alpha=0;return alpha;}
  if(applied==req&&!appliedSeen){appliedSeen=true;appliedAt=now;}
  const bool dark=!appliedSeen||now-appliedAt<150;
  alpha=std::clamp(alpha+(dark?dt/.15f:-dt/.20f),0.f,1.f);return alpha;
 }
};
}
