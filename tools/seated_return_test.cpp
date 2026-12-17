// After a guided return, running with the original grip still closed
// must not reopen the scabbard. A new pull gets its full travel.
#include "sword.h"
#include <cmath>
#include <cstdio>
#include <initializer_list>
using namespace sword;
struct Test {
 Sys s;In i{};Cfg c;Out o{};
 bool B=false,anchored=true;
 float hand=95,mouth=0,yaw=0,left=0,side=0;
 int id=0, hz;
 Test(int h,bool b): B(b),hz(h) {
   c.sheathTipCm=24;c.sheathOutCm=24;c.sheathInWinCm=40;c.sheathDeg=80;
   c.hiltCm=28.9;c.guardCm=17.5;c.rightCm=9;c.leftAx=c.mouthAx=11.5;c.tipLenCm=32;
   c.releaseHome=1;c.autoHome=1;i.dt=1.f/h;i.unitsPerCm=1;
   i.valid[1]=i.valid[0]=i.bladeOk=true;i.grip[1]=1;
   s.state=S_DRAWN;s.onHilt=true;s.hiltT=26.5;s.s=c.bladeCm;
 }
 void step(){
   i.alt=B&&!i.carrySheath;
   i.guide.ok=anchored&&!i.carrySheath;
   i.guide.yaw=yaw;
   i.guide.anchor[0]=410.f*id/hz;i.guide.anchor[1]=72.f*id/hz;i.guide.anchor[2]=163.f;
   i.returnSample=1000000000LL+(1000000000LL*id++)/hz;
   i.movingReturn=i.guide.ok&&!i.carrySheath&&!s.onSheath&&i.grip[0]<.3f;
   float cs=cosf(yaw),sn=sinf(yaw);
   auto set=[&](float *p,float x,float y=0){
      p[0]=i.guide.anchor[0]+cs*x-sn*y;p[1]=i.guide.anchor[1]+sn*x+cs*y;p[2]=90.f;
   };
   set(i.mouth,mouth,B&&!i.carrySheath?-90:0);set(i.mouth2,0);
   set(i.hand[0],left,B&&!i.carrySheath?-90:0);
   set(i.hand[1],hand,side);set(i.tip,hand-58.5f,side);
   i.axis[0]=i.axis2[0]=i.dir[0]=cs;i.axis[1]=i.axis2[1]=i.dir[1]=sn;i.axis[2]=i.axis2[2]=i.dir[2]=0;
   s.step(i,c,o);
 }
 bool catchHip(){
    hand=79+120.f/hz;step();hand=79;step();
    return s.state==S_SHEATHING&&s.caughtBy==(B?2:1);
 }
 bool hold(float depth)const{return s.state==S_SHEATHING&&fabsf(s.s-depth)<.025f;}
 bool home(){hand=35;step();return s.state==S_SHEATHED && s.onHilt && s.caughtBy==1 && s.s==0;}
};

enum Mode{holdWobble,sideDrift,smallPull,hold,triggerPull,realDraw,pickupSheath,otherGrip,releaseHome,lose,stepOff,ordinary,modeCount};
static bool probe(int hz,int mode,bool alt){
 Test t(hz,alt);auto&s=t.s;auto&i=t.i;auto&c=t.c;
 // Keep hips close enough to keep the captured grip after home.
 if(!t.catchHip())return false;
 t.B=false;
 if(!t.home())return false;
 const float seat=t.hand;
 float drift=mode==ordinary?0.f:-8.f;
 for(int j=1;j<=hz;j++){
   float when=float(j)/hz;
   t.mouth=drift*fminf(1,2*when);
   if(mode==stepOff)t.yaw+=.1f;
   if(mode==holdWobble)t.hand=seat+.44f*sinf(25*when);
   if(mode==smallPull)t.hand=seat+.8f*sinf(25*when);
   if(mode==sideDrift)t.side=3.f*sinf(7.f*when);
   if(j==hz/3)t.yaw+=1.57079633f;
   t.step();
   if(!s.onHilt || s.s>.02f || s.state!=S_SHEATHED)return false;
 }
 if(mode==triggerPull||mode==ordinary){
   // Slow starting draw. The first .91 cm should reset nothing and must
   // reach the stock 1.5 cm threshold without having to subtract .6 cm.
   t.hand=seat;
   for(int j=1;j<=42;j++){
     t.hand=seat+j*.1f;t.step();
     if((j>=10)!=(s.state==S_DRAWING))return false;
     if(j>=10 && fabsf(s.s-j*.1f*c.gain())>.035f)return false;
   }
 }else if(mode==pickupSheath){
   t.left=t.mouth+c.leftAx;i.grip[0]=1;t.hand=seat+14;
   t.step();if(!s.onSheath||s.state!=S_DRAWING||fabsf(s.s-14*c.gain())>.04f)return false;
 }else if(mode==otherGrip){
   i.grip[0]=1;i.leftBusy=true;t.hand=seat+14;t.step();
   if(s.onSheath||s.state!=S_DRAWING||fabsf(s.s-14*c.gain())>.04f)return false;
 }else if(mode==releaseHome){
   i.grip[1]=0;t.step();if(s.onHilt||s.state!=S_SHEATHED)return false;
   t.hand=t.mouth+c.guardCm+c.rightCm;i.grip[1]=1;t.step();
   if(!s.onHilt)return false;
   t.hand+=3;t.step();return s.state==S_DRAWING&&fabsf(s.s-3*c.gain())<.035f;
 }else if(mode==lose){
   i.valid[1]=false;t.hand+=12;t.step();if(s.s!=0)return false;
   i.valid[1]=true;t.step();if(s.state!=S_SHEATHED)return false;
   t.hand+=4;t.step();return s.state==S_DRAWING&&fabsf(s.s-4*c.gain())<.035f;
 }else if(mode==realDraw){
   t.hand+=4;t.mouth-=11;t.step();
   if(s.state!=S_DRAWING||fabsf(s.s-4*c.gain())>.035f)return false;
 }
 t.hand+=47;t.step();return s.state==S_DRAWN;
}
int main(){
 int cases=0;
 for(int alt:{0,1})for(int m=0;m<modeCount;m++){
  int n=0;
  for(int hz:{20,24,30,36,40,45,48,50,60,72,80,90,100,120,144,165,180,240})
     if(probe(hz,m,alt))++n;
  cases+=n;if(n!=18)printf("%c mode %d %d/18\n",alt?'B':'A',m,n);
 }
 printf("%d/%d post-home passes\n",cases,36*modeCount);
 return cases!=36*modeCount;
}
