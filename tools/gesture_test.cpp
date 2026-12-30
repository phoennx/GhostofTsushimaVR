#include "../mod/src/wipe.h"
#include <cassert>
#include <cstdio>
#include <initializer_list>
int main(){assert(wipe::selfTest());assert(bowg::selfTest());
 for(unsigned dt:{11u,22u,33u}){
  wipe::Rig r;r.c.enterCm=14;r.c.leaveCm=22;r.in.crook[0]=100;
  r.blade(10,0);r.at(1000); // tip 18cm short
  r.blade(48,0);r.at(1000+dt); // tip crosses and ends 20cm past: old endpoint test missed it
  assert(r.o.entered&&r.o.onRail);
  r.blade(100,0);r.at(1000+2*dt);assert(r.o.done);
 }
 {wipe::Rig r;r.in.crook[0]=100;r.blade(24,0);r.at(1000);r.blade(40,0);r.at(1500);assert(!r.o.entered);}
 {wipe::Rig r;r.in.crook[0]=100;r.in.rightGrip=false;r.blade(24,0);r.at(1000);r.in.rightGrip=true;r.blade(30,0);r.at(1011);assert(!r.o.entered);}
 puts("PASS gestures: legacy safety cases, swept elbow entry across tick rates, no stale/dropout entry");}
