// Based on a field report with a 70-degree blade, 440 cm/s at 19 degrees into
// the mouth, 4.7 cm off line, +9 cm along. The log recorded only the closest
// point per rail. Reconstruct both a translating return and a grip-only pivot.
#include "sword.h"
#include <cmath>
#include <cstdio>
#include <initializer_list>
namespace {
struct Pt{
 float x,y,z;
 Pt operator+(Pt b) const{return{x+b.x,y+b.y,z+b.z};}
 Pt operator-(Pt b) const{return{x-b.x,y-b.y,z-b.z};}
 Pt operator*(float k) const{return{x*k,y*k,z*k};}
 void put(float* p) const{p[0]=x;p[1]=y;p[2]=z;}
};
constexpr float rad=.01745329252f;
const Pt along={cosf(25*rad),0,sinf(25*rad)},side={0,1,0},up={-along.z,0,along.x};
Pt blade(float deg){return along*cosf(deg*rad)+up*sinf(deg*rad);}
enum Action { insert,pivot,strafe,flame,combat,dual,walking,recenter };
bool check(int hz,bool alt,float spin,Action action) {
 sword::Sys s{};s.state=sword::S_DRAWN;s.onHilt=true;s.s=72;s.hiltT=26.5f;
 sword::In q{};sword::Out o{};sword::Cfg c{};
 c.sheathDeg=80;c.sheathOutCm=24;c.sheathTipCm=24;c.sheathInWinCm=40;
 c.guardCm=17.5f;c.rightCm=9;c.mouthAx=c.leftAx=11.5f;c.tipLenCm=32;c.releaseHome=1;
 q.dt=1.f/hz;q.valid[0]=q.valid[1]=q.bladeOk=true;q.unitsPerCm=1;q.grip[1]=1;
 q.unassistedTipCm=12;q.alt=alt;q.outOk=q.outOk2=true;
 q.movingReturn=action!=flame&&action!=dual;
 q.noSheath=action==flame;q.noSwingSheath=action==combat;q.leftBusy=action==flame||action==dual;
 q.grip[0]=q.leftBusy?1.f:0.f;
 q.guide.scene=1;q.guide.ok=true;q.guide.origin=2;q.guide.center=3;
 for(int i=-hz/4;i<=hz/25;++i) {
   float t=q.dt*i,yaw=spin*t*rad,co=cosf(yaw),si=sinf(yaw);
   auto rot=[&](Pt p){return Pt{co*p.x-si*p.y,si*p.x+co*p.y,p.z};};
   const Pt anchor=action==strafe?Pt{0,430*t,0}:Pt{430*t,0,0};
   auto world=[&](Pt p){return anchor+rot(p);};
   q.guide.yaw=yaw;anchor.put(q.guide.anchor);
   q.returnSample=1000000000LL+(long long)std::llround(1.e9*t);
   if(action==recenter)q.guide.center++;
   const Pt m={0,24,-72};
   world(m-side*(alt?80.f:0.f)).put(q.mouth);
   world(m).put(q.mouth2);
   rot(along).put(q.axis);rot(along).put(q.axis2);
   rot(side).put(q.outDir);rot(side).put(q.outDir2);
   for(auto& b:q.returnLeft){b[0]=-si;b[1]=co;}
   const Pt near=m+along*20.5f+side*3.8f+up*2.766f;
   const float t0=fmaxf(-.12f,t);
   const Pt delta=along*(-416*t0)+up*(143*t0);
   Pt h=near+blade(70)*58.5f;
   if(action!=pivot&&action!=walking)h=h+delta;
   const Pt d=blade(action==pivot ? 70-431*t0 : 70);
   world({0,35,-8}).put(q.hand[0]);world(h).put(q.hand[1]);
   world(h-d*58.5f).put(q.tip);rot(d).put(q.dir);
   s.step(q,c,o);
   if(s.state!=sword::S_DRAWN){
      // Reject a catch on either rail for all negative controls.
      if(action!=insert&&action!=strafe)return true;
      return s.state==sword::S_SHEATHING&&s.caughtBy==(alt?2:1);
   }
 }
 return false;
}
}
int main(){
 int failed=0,total=0;
 for(int hz:{20,24,30,36,40,45,48,50,60,72,80,90,100,120,144,165,180,240})for(bool alt:{false,true})for(float turn:{-120.f,0.f,120.f})
 for(Action a:{insert,pivot,strafe,flame,combat,dual,walking,recenter}){
    ++total;
    if(check(hz,alt,turn,a)!=(a==insert||a==strafe)){
      if(++failed<7)std::printf("FAIL %d Hz rail %c turn %.0f action %d\n",hz,alt?'B':'A',turn,(int)a);
    }
 }
 std::printf("moving-return checks %d/%d passed\n",total-failed,total);
 return failed?1:0;
}
