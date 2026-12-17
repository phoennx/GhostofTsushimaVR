// c++ -std=c++17 -I mod/src tools/guided_hip_test.cpp
// Synthetic hand paths at the insertion angles and durations seen on .228.
// A controller riding the moving player should change depth only by deliberate travel.
#include "sword.h"
#include <cmath>
#include <cstdio>
#include <initializer_list>

using namespace sword;
enum Trial {walk, snap, lean, socketLost, gripLost, bothLost, recenter, fallback,
            withdraw, sideways, pushWide, leaveWide, freezeWide, count};
static bool run(int hz,float u,Trial mode,int plane=0){
    Sys s; In in{}; Cfg c; Out o{};
    c.sheathTipCm=24; c.sheathInWinCm=40; c.sheathOutCm=24; c.sheathDeg=80;
    c.hiltCm=28.907f; c.guardCm=17.5f; c.rightCm=9; c.mouthAx=c.leftAx=11.5f;
    c.tipLenCm=32; c.releaseHome=1;
    s.state=S_DRAWN; s.onHilt=true; s.hiltT=c.guardCm+c.rightCm; s.s=c.bladeCm;
    in.dt=1.f/hz; in.unitsPerCm=u; in.valid[0]=in.valid[1]=true;
    in.bladeOk=true; in.grip[1]=1; in.unassistedTipCm=12;
    in.movingReturn=mode!=fallback;
    const bool wide=mode>=pushWide;
    const float dx=cosf(.4363323f),dz=sinf(.4363323f); // socket elevation 25 degrees
    const float phi=plane*.78539816f,l=cosf(phi),v=sinf(phi);
    const float tilt=wide?1.3788101f:0.f; // 79 degrees
    const float bx=dx*cosf(tilt)-dz*v*sinf(tilt);
    const float by=l*sinf(tilt),bz=dz*cosf(tilt)+dx*v*sinf(tilt);
    auto tick=[&](int n,float travel,float lateral){
        in.returnSample=1000000000LL+1000000000LL*n/hz;
        const float t=float(n)/hz;
        const float a=3.1f+1.7f*t+(n>0 && mode==snap?1.57079633f:0.f);
        const float co=cosf(a),si=sinf(a);
        in.guide.ok=mode!=fallback;
        in.guide.yaw=remainderf(a,6.28318531f);
        in.guide.anchor[0]=u*(15000.f+410.f*t);
        in.guide.anchor[1]=u*(-34000.f-138.f*t);
        in.guide.anchor[2]=u*(7000.f+40.f*t);
        auto dir=[&](float *p,float x,float y,float z){
            p[0]=co*x-si*y; p[1]=si*x+co*y; p[2]=z;
        };
        auto point=[&](float *p,float x,float y,float z){
            dir(p,x,y,z);for(int k=0;k<3;k++)p[k]=in.guide.anchor[k]+p[k]*u;
        };
        // The animated model moves separately and by more than the 6 cm backout threshold.
        const float lag=-9.f*fminf(1.f,fmaxf(0.f,5*(n-2)*in.dt));
        point(in.mouth,lag,-30,-70);
        point(in.mouth2,0,24+(mode==lean && n>0 ? 60.f : 0.f),-70);
        in.alt=n<=0 || (mode!=socketLost && mode!=bothLost);
        in.valid[1]=n!=1 || (mode!=gripLost && mode!=bothLost);
        if(mode==recenter && n>0){in.guide.center=42;travel-=12;}
        dir(in.axis,dx,0,dz);dir(in.axis2,dx,0,dz);
        const float along=(wide?35.f:20.5f)-travel;
        const float side=wide?34.f:24.f;
        const float length=c.tipLenCm+s.hiltT;
        dir(in.dir,bx,by,bz);
        point(in.tip,dx*along,side,-70+dz*along);
        point(in.hand[1],dx*along+length*bx-lateral*dz*v,side+length*by+lateral*l,
              -70+dz*along+length*bz+lateral*dx*v);
        s.step(in,c,o);
    };
    tick(-1,-120.f/hz,0); tick(0,0,0);
    if(s.state!=S_SHEATHING||s.caughtBy!=2)return false;
    const float entry=s.s;
    const int wait=hz/3;
    for(int n=1; n<=wait && s.state==S_SHEATHING; n++){
        const float t=float(n)/hz;
        if(mode==pushWide)tick(n,entry/c.gain()*fminf(1.f,t/.329f),0);
        else if(mode==leaveWide)tick(n,20*t,18*fminf(1.f,5*t));
        else if(mode==sideways)tick(n,0,85);
        else if(mode==withdraw)tick(n,-8,0);
        else {
            tick(n,0,0);
            if(mode!=freezeWide && (s.state!=S_SHEATHING||fabsf(s.s-entry)>.05f))return false;
        }
    }
    if(mode==leaveWide||mode==sideways||mode==withdraw||mode==freezeWide)
        return s.state==S_DRAWN;
    for(int n=1;n<=hz && s.state==S_SHEATHING;n++)
        tick(wait+n,(mode==pushWide?entry/c.gain():0.f)+100.f*n/hz,0);
    return s.state==S_SHEATHED && s.caughtBy==1;
}
int main(){
    int cases=0,failures=0;
    for(int hz:{20,24,30,36,40,45,48,50,60,72,80,90,100,120,144,165,180,240})
      for(float u:{.01f,1.f,2.f})
        for(int m=0;m<count;m++)for(int p=0;p<(m>=pushWide?8:1);p++){
            ++cases;
            if(!run(hz,u,Trial(m),p)){
                if(failures<5)printf("failure %d Hz scale %g mode %d plane %d\n",hz,u,m,p);
                ++failures;
            }
        }
    printf("%d/%d guided hip cases passed\n",cases-failures,cases);
    return failures!=0;
}
