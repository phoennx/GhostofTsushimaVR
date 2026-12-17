#include "../mod/src/scene_transition.h"
#include <cassert>
#include <cstdio>
int main(){
 assert(scene_transition::interactiveScene(7,scene_transition::beachGetUp,true));
 assert(!scene_transition::interactiveScene(7,scene_transition::beachGetUp,false));
 assert(!scene_transition::interactiveScene(1,scene_transition::beachGetUp,true));
 assert(!scene_transition::interactiveScene(7,0xa9ab2a9dfdfa1978ULL,true)); // clash
 scene_transition::CinematicMode beach;
 assert(beach.step(6,false,1000));assert(!beach.step(1,false,2000));
 for(uint64_t t=7000;t<23000;t+=20)assert(beach.step(7,false,t,true));
 assert(beach.step(0,false,23000));assert(beach.step(6,false,23020));
 assert(!beach.step(1,false,24000));assert(!beach.step(7,true,25000));
 // Owner run: mode 6 -> 0 -> 2 -> 11, then head turns make bars vanish
 // for seconds. The old bars-gated mode 11 generated ten false exits.
 scene_transition::CinematicMode modes;
 assert(!modes.step(11,false,1000)); // unrelated mode 11 is not a scene
 assert(modes.step(6,false,2000));
 assert(modes.step(0,false,2030));
 assert(modes.step(2,false,2060));
 assert(modes.step(11,false,2090)); // native scene continuity, not visible bars
 scene_transition::Game scene;
 assert(scene.step(true,0,2090,false));
 for(uint64_t t=2120;t<20000;t+=30){
  assert(scene.step(modes.step(11,(t/900)%2,t),0,t,false));
  assert(scene.request==0); // head movement cannot request black
 }
 assert(modes.step(1,false,20000)); // transient inter-shot mode
 assert(modes.step(11,false,20030));
 assert(!modes.step(1,false,20200)); // sustained gameplay releases ownership
 assert(!scene.step(false,0,20200,false));assert(scene.request==1);
 assert(!modes.step(11,false,20300)); // no stale close-up ownership
 assert(modes.step(11,true,20400)); // standalone established close-up
 assert(!modes.step(15,false,20500)); // mount/other modes do not inherit it
 assert(!modes.step(11,false,20530));
 assert(modes.step(6,false,21000));
 assert(!modes.step(2,false,21400)); // bounded bridge cannot trap ownership
 assert(!modes.step(11,false,21430));
 scene_transition::CinematicYaw yaw;
 scene_transition::FirstPersonShot entry;
 entry.observe(true,4,1000,1);
 assert(!entry.settled(1000,0,0,0)); // bars precede first person
 entry.observe(true,4,1200,1);
 assert(entry.current(4,1200,1,0));
 assert(!entry.settled(1200,1200,20,0));
 assert(!entry.settled(1300,1300,20,0));
 assert(entry.settled(1350,1350,20,0));
 float once=0;
 assert(entry.take(4,0,1,20,25,once));
 entry.observe(true,4,1400,1);
 assert(!entry.current(4,1400,1,0)); // same shot, even if the player looks away
 entry.observe(false,0,2000,1);
 entry.observe(true,4,2010,1);
 entry.observe(true,5,2050,1); // changed rig before body readiness
 entry.observe(true,4,2060,1);
 assert(!entry.current(4,2060,1,0));
 entry.observe(false,0,3000,1);
 entry.observe(true,0,3010,1); // native camera owns this shot
 entry.observe(true,4,3060,1);
 assert(!entry.current(4,3060,1,0));
 entry.observe(false,0,4000,1);
 entry.observe(true,4,4010,1);
 assert(!entry.current(4,4940,1,0)); // late tracking cannot turn the view
 entry.observe(false,0,5000,1);
 entry.observe(true,4,5020,1);
 assert(entry.current(4,5020,1,0)); // subsequent real conversation
 scene_transition::FirstPersonShot training;
 float adjustment=0;
 const auto cue=[&](uint64_t rig,float head,float actor){
  const float a=head*.01745329252f;
  return training.take(rig,cosf(a),sinf(a),actor,25.f,adjustment);
 };
 // The third-person camera was 96/179 degrees off in these training takes.
 // Young Jin himself was facing -133.7/-14.1 degrees respectively.
 training.owner=4;assert(!cue(4,-124.9f,-133.7f)&&!training.owner);
 training.owner=5;assert(!cue(4,-61.7f,-14.1f)&&training.owner==5);
 assert(!training.take(5,.01f,.01f,-14.1f,25.f,adjustment)&&training.owner==5);
 assert(cue(5,-61.7f,-14.1f)&&fabsf(adjustment-47.6f)<.001f);
 assert(!cue(5,10.f,-14.1f)); // looking around afterwards never recentres a second time
 training.owner=6;assert(cue(6,165.f,-155.f)&&fabsf(adjustment-40.f)<.001f);
 training.owner=0;assert(!cue(6,90.f,0.f)); // exit before an eligible render
 assert(yaw.step(false,true,30,90)==90);
 assert(yaw.step(true,true,30,90)==-30); // native shot, not the gameplay snap turn
 assert(yaw.step(true,true,45,-80)==-30); // free head motion, stable entry reference
 assert(yaw.step(false,true,45,-80)==-80); // gameplay compensation is preserved
 assert(yaw.step(true,false,NAN,90)==0); // no invalid reference is latched
 assert(yaw.step(true,true,-70,90)==70);
 // Recentring while a shot is active changes the coordinates of headRelative.
 // The shot must face the new forward, then permit relative head motion again.
 scene_transition::CinematicYaw recentered;
 assert(recentered.step(true,true,35,90,1)+35==0);
 assert(recentered.step(true,true,50,-80,1)+50==15);
 const float afterRecenter=recentered.step(true,true,0,-80,2);
 if(afterRecenter!=0){std::printf("FAIL cinematic recenter: stale heading %.1f degrees\n",afterRecenter);return 1;}
 assert(recentered.step(true,true,20,-80,2)+20==20);
 assert(recentered.step(true,false,NAN,-80,3)==0);
 assert(recentered.step(true,true,-25,-80,3)-25==0);
 assert(recentered.step(false,true,-25,70,3)==70);
 // A native camera cut can be a close shot (<3 m / <25 deg). Rebase once
 // from the engine's cut serial, even when the geometry heuristic misses it.
 scene_transition::CinematicYaw shots;
 assert(shots.step(true,true,10,90,1,1)==-10);
 assert(shots.step(true,true,65,90,1,1)==-10); // looking around, same shot
 assert(shots.step(true,true,65,90,1,2)==-65); // next authored shot faces front
 assert(shots.step(true,true,70,90,1,2)==-65); // head freedom remains
 scene_transition::Game g;scene_transition::Host h;assert(!g.step(false,0,1000,true));assert(!g.step(true,0,1010,true));auto r=g.request;assert(r);
 float a=0;for(int i=0;i<20;i++)a=h.step(r,0,1010+i*10);assert(a==1);assert(!g.step(true,r-1,1210,true));assert(g.step(true,r,1220,true));
 for(int i=0;i<60;i++)a=h.step(r,r,1220+i*10);assert(a==0);
 assert(g.step(false,r,1900,true));assert(!g.step(false,g.request,2100,true));
 assert(!g.step(true,0,2200,true));assert(g.step(true,0,3200,true)); // missing compositor never traps ownership forever
 // A short scene that reverses during fade-out must not apply its stale receipt.
 scene_transition::Game reverse;
 assert(!reverse.step(false,0,1000,true));
 assert(!reverse.step(true,0,1010,true));const auto first=reverse.request;
 assert(!reverse.step(false,first,1020,true));assert(reverse.request!=first);
 assert(!reverse.step(true,first,1030,true));
 assert(reverse.step(true,reverse.request,1040,true));
 // Zero is reserved for no transition, including after the sequence wraps.
 reverse.request=UINT32_MAX;
 assert(reverse.step(false,0,1050,true));assert(reverse.request==1);
 assert(!reverse.step(false,1,1060,true));
 // A manual camera can be selected during a partially applied blackout.
 scene_transition::Game camera;
 scene_transition::Host headset;
 scene_transition::Requests publication;
 uint32_t cutSeen=0,mountSeen=0,crawlSeen=0;
 camera.step(false,0,0,true);
 assert(!camera.step(true,0,100,true));
 publication.observe(camera.request,cutSeen,true);
 const auto stale=publication.active;assert(stale);
 headset.step(stale,0,100);assert(headset.step(stale,0,150)>0);
 assert(camera.step(true,0,160,true,false));
 publication.observe(camera.request,cutSeen,false);
 publication.observe(7,mountSeen,false);
 publication.observe(9,crawlSeen,false);
 assert(publication.active==0 && headset.step(publication.active,stale,160)==0);
 assert(!camera.step(false,0,180,true,false));
 assert(camera.step(true,0,220,true,false));
 assert(!camera.step(false,0,260,true,false));
 assert(!camera.step(false,stale,300,true));
 publication.observe(camera.request,cutSeen,true);publication.observe(7,mountSeen,true);
 publication.observe(9,crawlSeen,true);assert(publication.active==0);
 assert(!camera.step(true,0,400,true));publication.observe(camera.request,cutSeen,true);
 assert(publication.active && publication.active!=stale);
 assert(!camera.step(true,0,420,true));assert(camera.step(true,camera.request,430,true));
 publication.serial=UINT32_MAX;publication.observe(10,crawlSeen,true);assert(publication.active==1);
 scene_transition::Game absent;assert(!absent.step(false,0,1000,false));
 assert(absent.step(true,0,1010,false));
 puts("PASS scene fade: matching black receipt, stale/reversed receipt refusal, sequence wrap, settling, timeout and absent host");}
