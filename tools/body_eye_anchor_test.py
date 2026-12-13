"""Replay moving/stopping/standoff poses through the production placement block.

--source accepts the pre-repair gotvr.cpp as a negative control. No game launch.
"""
from pathlib import Path
import argparse, subprocess

root=Path(__file__).resolve().parents[1]
ap=argparse.ArgumentParser()
ap.add_argument('--compiler',type=Path,required=True)
ap.add_argument('--source',type=Path,default=root/'mod/src/gotvr.cpp')
args=ap.parse_args()
src=args.source.read_text()

def function(name):
    start=src.index('static bool '+name+'(')
    # Skip an earlier forward declaration, if present.
    while src.index(';',start)<src.index('{',start):
        start=src.index('static bool '+name+'(',start+1)
    brace=src.index('{',start); level=1; end=brace+1
    while level:
        level+=(src[end]=='{')-(src[end]=='}');end+=1
    return src[start:end]

start=src.index('        if (!copied) { static body_policy::DeltaClock torsoClock;')
end=src.index('        if (!copied && g_ctOn) {',start)
block=src[start:end]
copyStart=src.find('        if(copied && walk && tickSimulated(')
copyBlock=src[copyStart:start] if copyStart>=0 else ''
prelude=r'''
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <initializer_list>
#include "body_eye_anchor.h"
using u64=uint64_t;using LONG=int32_t;
struct Fp {int shouldersUnderEyes=1;float eyeFwdCm=3,lean=1;};static Fp g_fp;
struct Cfg {float unitsPerM=100;};static Cfg g_cfg;
static u64 now=10000;static u64 GetTickCount64(){return now;}
static void logf(const char*,...){}
namespace body_policy{struct DeltaClock{};static float blend(float dt,float tau){return 1-std::exp(-dt/tau);}}
static float poseDelta(body_policy::DeltaClock&){return 1.f/90;}
namespace avatar_rig{struct Owner{int id=0;bool matches(Owner o)const{return id==o.id;}};}
static avatar_rig::Owner rigOwner(void*,int cnt){return {cnt};}
namespace vrin{static std::atomic<int> bowHeld{0};static std::atomic<float> stickMag{0};static std::atomic<u64>stickAt{0};static u64 nowMs(){return now;}}
struct Arm{int sh;};static Arm armsD[2]={{0},{1}};
struct Leg{int hip;};static Leg legsD[2]={{2},{3}};static std::atomic<int>legsReady{1};
static struct Session{int theaterRecenter=0;} session;static Session *S=&session;
static std::atomic<int> armsReady{1},rigKind{655},ridingNow{0},g_jinMode{1},gameDrawn{1};
static std::atomic<float>gateW{0},speedMs{0},eyeLatUnits{-6},hzOut[2];
static std::atomic<u64>g_mythAnimUntil{0};
static float torsoRef[2]{},torsoWT=0;static int torsoRefN=0;static bool torsoEnabled=true;
static std::atomic<float>torsoW{0},torsoRefCm[2],torsoFwdCm{0},torsoLeftCm{0},soShiftCm{0},soEyeOffCm{0};
static std::atomic<u64>nTorso{0},nTorsoClamped{0},nSoCenter{0},nLatCenter{0},nShoulderFwd{0};
static body_eye_anchor::Reference bodyEyeReference;
static float publishedXY[2];static bool published=false;
static bool activityBody(){return false;}
static bool node=true,joints=true;
static int hero=0;
static std::atomic<int>g_trainingSwordEpoch{0},rigEpoch{1},g_vrKatanaDrawn{0};
namespace vrin{static bool manualThird(){return false;}static bool trainingCinematic(){return false;}}
namespace cbt::trainingNative{static bool cameraStroke(int){return false;}}
static int poseEpoch=0;static struct {float hold=0,turn=0;}jobViewTurn;
static bool currentBodyEye(const void*,const avatar_rig::Owner&,int,float,float,float xy[2],LONG *origin=nullptr,float *nodeYaw=nullptr){
    if(published&&origin)*origin=S->theaterRecenter;
    if(published&&nodeYaw)*nodeYaw=0.f;
    if(published){xy[0]=publishedXY[0];xy[1]=publishedXY[1];}return published;
}
static bool torsoUnderEnabled(){return torsoEnabled;}
static bool headRigidEnabled(){return true;}
static bool soWide(){return g_jinMode==21;}
static int g_pairPhase=0,g_rgWorldTick=0;
static std::atomic<int>g_afw{0},g_zPhase{-1},g_simTicks{7};
static bool tickSimulated(int phase,bool afw,int z){return phase==0 || (afw && z<0);}
static int publishes=0;
static void worldFromPose(void*,float*,int,int,int,int,int){++publishes;}
'''
functions=function('torsoStep')+'\n'+function('soCenterStep')
if 'static bool walkingEyeOwner(' in src: functions=function('walkingEyeOwner')+'\n'+functions
if 'static bool bodyCenterStep(' in src: functions+='\n'+function('bodyCenterStep')
main=r'''
static int failures=0;
static void check(bool b,const char* why){if(!b){if(failures<12)std::printf("FAIL %s\n",why);++failures;}}
int main(){
  {float pose[64]{},eye[2]={50,70};
   for(int k=0;k<4;++k){pose[16*k+12]=50+(k&1?18:-18);pose[16*k+13]=70+(k<2?34:28);pose[16*k+14]=100+k;}
   const float yaw=1.57079632679f;
   check(std::fabs(body_eye_anchor::limitForward(pose,4,0,1,2,3,eye,yaw,1)-22)<.001f,"stopped camera, running pose moves 22 cm back in its real heading");
   check(pose[14]==100&&pose[62]==103&&std::fabs(pose[13]-82)<.001f,"head height and torso lean preserved");
   check(body_eye_anchor::limitForward(pose,4,0,1,2,3,eye,yaw,1)<.001f,"same completed pose cannot drift");
   pose[45]=30;pose[61]=30;check(body_eye_anchor::limitForward(pose,4,0,1,2,3,eye,yaw,1)==0,"trailing pelvis is not a forward runaway");}
  float h[3]={8,3,170},l[3]={2,18,145},r[3]={2,-18,145};
  check(bodyEyeReference.measure(h,l,r,1),"valid bind reference");
  check(std::fabs(bodyEyeReference.behind-6)<.001f,"neutral anatomical depth");
  float bad[3]={NAN,3,170};check(!bodyEyeReference.measure(bad,l,r,1),"bad bind rejected");
  bodyEyeReference.measure(h,l,r,1);
  {
    body_eye_anchor::RootRelativeEye retained;
    int node=0,rig=0,otherRig=0;float root[3]={30,50,4},eye[3]={35,48,171},sample[3]{};
    retained.remember(&node,&rig,8,root,eye);
    const float input[]={.2f,.6f,2.f,4.f,0,0,0,.1f,.3f,0,-.4f,-.3f,0};
    for(float dx:input){
      root[0]+=dx;root[1]+=dx*.1f;
      for(int render=0;render<2;++render){
        check(retained.restore(&node,&rig,8,root,sample),"occluded head recovers relative to current root");
        check(std::fabs(sample[0]-root[0]-5)<.0001f&&std::fabs(sample[1]-root[1]+2)<.0001f&&sample[2]==171,
              "camera and body follow a running, blocked, stopped or slowly restarting root once per pair");
      }
    }
    check(!retained.restore(&node,&otherRig,8,root,sample)&&!retained.restore(&node,&rig,9,root,sample),"cannot inherit another rig or load");
    check(!retained.restore(&node,&rig,8,root,sample,1),"reused skeleton address cannot inherit a different rig generation");
    float matrix[16]{};matrix[1]=matrix[10]=matrix[15]=1;matrix[4]=-1; // native actor turns left 90 degrees
    const float forward[]={1.f,0.f,0.f},left[]={0.f,1.f,0.f},lean[]={6.f,-2.f,0.f};
    const float fractions[]={0.f,.25f,1.f};
    for(float fraction:fractions){
        retained.heading.capture(forward,left,0,3,-3,lean,1);
        float view[]={9.f,-5.f,171.f};
        retained.heading.followHeading(matrix,0,fraction,view);
        check(std::fabs(view[0]-(9-4*fraction))<.001f&&std::fabs(view[1]-(1+8*fraction))<.001f&&view[2]==171,
              "missing head uses the current facing and only the filtered amount of native lean");
    }
    retained.heading.capture(forward,left,0,9,-5,nullptr,1);
    float steady[]={9,-5,171};
    retained.heading.followHeading(matrix,-1.57079632679f,1,steady);
    check(std::fabs(steady[0]-9)<.001f&&std::fabs(steady[1]+5)<.001f&&steady[2]==171,
          "turning the model under a stationary drawn heading cannot move the cached eyes");
    matrix[1]=NAN;retained.heading.followHeading(matrix,0,1,steady);
    check(std::fabs(steady[0]-9)<.001f&&std::fabs(steady[1]+5)<.001f&&steady[2]==171,
          "unusable native basis leaves the root-relative position intact");
  }
  for(int scenario=0;scenario<4;scenario++) {
    const float yaw=scenario*.7f;const float c=cosf(yaw),sn=sinf(yaw);
    for(int frame=0;frame<360;frame++) {
      now+=11;g_jinMode=scenario==3?21:1;
      speedMs=frame<90?2.f:frame<180?.2f:0.f;
      vrin::stickMag=frame<180?.5f:0.f;vrin::stickAt=now;
      // At the stop animation settles, then idle hold captures a different
      // pose a second later. The eye/shoulder relation must not jump with it.
      const float sway=frame<180?5*std::sin(frame*.17f):frame<270?3.f:-7.f;
      const float fwd=frame<180?-25.f:frame<270?-18.f:-4.f;
      const float side=scenario==3?23.f:12.f;
      const float head[3]={12,4,170},shift[2]={c*12-sn*4-12,sn*12+c*4-4};
      hzOut[0]=12;hzOut[1]=4;
      float p[3*16]{};
      for(int j=0;j<3;j++){
        p[j*16]=p[j*16+5]=p[j*16+10]=p[j*16+15]=1;
        const float x=fwd,y=side+sway+(j==0?18:j==1?-18:0);
        p[j*16+12]=c*x-sn*y;p[j*16+13]=sn*x+c*y;
        p[j*16+14]=j<2?145.f+std::sin(frame*.1f):90.f;
      }
      float original[48];memcpy(original,p,sizeof p);
      place(p,3,head,shift,yaw,yaw+.58f);
      // Independently derive the camera from its rigid-head offset + trims.
      const float eye[2]={c*(12+3)-sn*(4-6),sn*(12+3)+c*(4-6)};
      const float dx=.5f*(p[12]+p[28])-eye[0],dy=.5f*(p[13]+p[29])-eye[1];
      check(std::fabs(-sn*dx+c*dy)<.002f,"shoulders centered sideways during movement/stop/standoff");
      check(std::fabs(c*dx+sn*dy+9)<.002f,"fixed anatomical fore/aft offset across idle capture");
      for(int j=0;j<3;j++) {
        for(int k=0;k<12;k++)check(p[j*16+k]==original[j*16+k],"joint rotation/scale unchanged");
        check(p[j*16+14]==original[j*16+14],"vertical gait/crouch unchanged");
        check(std::fabs((p[j*16+12]-p[12])-(original[j*16+12]-original[12]))<.002f,"bone lengths unchanged");
      }
    }
  }
'''
if 'static bool bodyCenterStep(' in src:
    main+=r'''
  // Replay actual placement as the game blocks a step. The authored skeleton can
  // slide sideways, backwards or forwards with the tracked view stationary.
  published=true;publishedXY[0]=19;publishedXY[1]=-17;
  for(int i=0;i<90;++i){
    float pose[48]{},head[3]={0,0,170},shift[2]={};float yaw=.35f;
    for(int j=0;j<3;++j){
      pose[16*j+12]=12.f*std::sin(i*.17f);
      pose[16*j+13]=15.f*std::cos(i*.21f)+(j==0?18:j==1?-18:0);
      pose[16*j+14]=145.f+i*.01f;
    }
    g_jinMode=1;place(pose,3,head,shift,yaw,yaw);
    check(std::fabs(.5f*(pose[12]+pose[28])-publishedXY[0]+9*std::cos(yaw))<.0002f &&
          std::fabs(.5f*(pose[13]+pose[29])-publishedXY[1]+9*std::sin(yaw))<.0002f,
          "blocked movement stays registered laterally and forward to the published head");
    check(std::fabs(pose[14]-145.f-i*.01f)<.0001f,"native vertical motion survives the bump");
  }
  // A native side step can rotate the node after movement was evaluated.
  // Keep the 25 cm camera lever and the drawn torso in one world frame while
  // the actor repeatedly steers left and right against a stationary blocker.
  {
    body_eye_anchor::WalkingHeading heading{.35f,100};
    float root[16]{},pose[48]{};
    for(int j=0;j<3;j++){pose[16*j+13]=j==0?18.f:j==1?-18.f:0.f;pose[16*j+14]=j==2?89:145;}
    for(float delta:{.2f,-.65f,1.1f,-1.1f,.7f,0.f}){
      const float model=.35f+delta;
      const float c=std::cos(model),s=std::sin(model);
      root[0]=c;root[1]=s;root[4]=-s;root[5]=c;
      const float yaw=heading.relative(root,102,0.f);
      publishedXY[0]=25*std::cos(yaw);publishedXY[1]=25*std::sin(yaw);
      check(std::hypot(c*publishedXY[0]-s*publishedXY[1]-25*std::cos(.35f),
                       s*publishedXY[0]+c*publishedXY[1]-25*std::sin(.35f))<.0002f,
            "native steering must not orbit the view while the stick is held");
      const int before=publishes;
      copiedWalk(pose,3,yaw,true);
      const float x=.5f*(pose[12]+pose[28]),y=.5f*(pose[13]+pose[29]);
      check(std::hypot(c*x-s*y-16*std::cos(.35f),s*x+c*y-16*std::sin(.35f))<.0002f &&
            publishes==before+1 && pose[14]==145 && pose[46]==89,
            "the copied pose and attachments follow the same world heading");
      float saved[48];memcpy(saved,pose,sizeof pose);
      g_pairPhase=1;publishedXY[0]+=5;copiedWalk(pose,3,yaw,true);g_pairPhase=0;
      copiedWalk(pose,3,yaw,false);
      check(!memcmp(saved,pose,sizeof pose) && publishes==before+1,"frozen eye and excluded owners cannot reapply the correction");
    }
    check(heading.relative(root,103,.92f)==.92f,"a stale heading cannot steer a new pose");
    root[0]=NAN;check(heading.relative(root,101,.77f)==.77f,"invalid model direction uses the original body yaw");
  }
  {
    body_eye_anchor::WalkingHeading h{.2f,10};
    for(unsigned frame=11;frame<65;++frame) {
      const float playerTurn=frame==23?.5f:0.f;
      // Root yaw can change on either side of the old 0.8 m/s boundary.
      // The original relative/native fallback is deliberately a different angle.
      const float target=frame<23?.2f:.7f;
      h=h.follow(target,frame%2?-2.1f:1.1f,playerTurn,.3f,frame);
      check(std::fabs(h.world-target)<.0001f,"one world heading across contact speeds, including intentional turns");
    }
    h=h.follow(1.7f,1.f,0.f,.15f,65);
    check(std::fabs(h.world-.85f)<.0001f,"normal body turn rate remains bounded");
    h=h.follow(1.7f,1.f,0.f,.15f,76);
    check(std::fabs(h.world-1.f)<.0001f,"a new walking owner starts from its own body");
  }
  {
    body_eye_anchor::WalkingRegistration gate;
    float pose[64]{},center[3]{};
    for(int i=0;i<12;++i) {
      const float angle=(i%2?.95f:-.95f);
      const float c=std::cos(angle),s=std::sin(angle);
      center[0]=25*c;center[1]=-25*s;
      for(int j=0;j<4;++j) {
        const float side=(j%2?-1:1)*(j<2?18.f:10.f);
        pose[16*j+12]=10*c+side*s;pose[16*j+13]=-10*s+side*c;pose[16*j+14]=j<2?145.f:89.f;
      }
      const bool continuous=gate.observe(pose,4,0,1,2,3,center,1,now+i*10,1,7,angle);
      check(continuous==(i>0),"native steering retains registration while the world-space headset is stationary");
    }
  }
  // Cross the old 70 cm cutoff and walk back across it, with a stopped native
  // actor and a body that keeps moving in the animation. Rereading the other
  // stereo buffer must produce the same placement on either side of the cutoff.
  for(float angle:{0.f,1.57f,3.14f,4.71f}){
    ++poseEpoch;
    publishedXY[0]=9;publishedXY[1]=0;
    for(int frame=0;frame<300;++frame){
      const float travel=frame<150?float(frame):float(299-frame);
      for(int buffer=0;buffer<2;++buffer){
        float body[64]{},head[3]={0,0,170},shift[2]={};
        for(int j=0;j<4;++j){
          body[j*16+12]=travel*std::cos(angle);
          body[j*16+13]=travel*std::sin(angle)+(j%2?-1:1)*(j<2?18:9);
          body[j*16+14]=j<2?145.f:89.f;
        }
        place(body,4,head,shift,0,0);
        check(std::hypot(.5f*(body[12]+body[28]),.5f*(body[13]+body[29]))<.001f,
              "the complete placement stays under the current eyes across a blocked stride");
      }
      now+=11;
    }
  }
  {
    // Enter a new tracking origin far from the model. Rejection must persist on
    // repeated callbacks until an ordinary close pose re-establishes ownership.
    auto lateral=[&](float travel){
      float body[64]{},head[3]={0,0,170},shift[2]={};
      for(int j=0;j<4;++j){body[16*j+13]=travel+(j%2?-1:1)*(j<2?18:9);body[16*j+14]=j<2?145:89;}
      place(body,4,head,shift,0,0);return .5f*(body[13]+body[29]);
    };
    ++session.theaterRecenter;
    check(std::fabs(lateral(120.f))>1.f && std::fabs(lateral(120.f))>1.f,
          "two remote samples cannot acquire a new origin");
    check(std::fabs(lateral(50.f))<.001f && std::fabs(lateral(120.f))<.001f,
          "a close trusted pose permits the next coherent blocked step");
    ++poseEpoch;check(std::fabs(lateral(120.f))>1.f,"a load drops the prior walk");
  }
  {
    body_eye_anchor::WalkingRegistration gate;
    float body[64]{},eye[3]={};
    for(int j=0;j<4;++j){body[16*j+13]=(j%2?-1:1)*(j<2?18:10);body[16*j+14]=j<2?146:88;}
    auto seen=[&](unsigned scene,int origin){return gate.observe(body,4,0,1,2,3,eye,1,now,scene,origin);};
    check(!seen(1,0)&&seen(1,0),"a matching prior accepted torso is required");
    check(!seen(2,0)&&!seen(2,1),"scene and recenter invalidate large-step continuation");
    now+=151;check(!seen(2,1),"a stale pose cannot continue after a loading stall");
    eye[0]=100;check(!seen(2,1),"a discontinuous tracking origin cannot move the body");
    body[12]+=25;body[28]+=25;check(!seen(2,1),"isolated shoulder motion is not whole-body travel");
    body[12]=NAN;check(!seen(2,1)&&!gate.valid,"invalid joints discard continuity");
  }
  published=false;
  float p[48]{};p[13]=18;p[29]=-18;float before[48];memcpy(before,p,sizeof p);float eye[3]={10,0,170};
  rigKind=634;check(!bodyCenterStep(p,3,eye,0,true),"young Jin unchanged");rigKind=655;
  check(!bodyCenterStep(p,3,eye,0,false),"native animation ownership unchanged");
  vrin::bowHeld=1;check(!bodyCenterStep(p,3,eye,0,true),"bow behavior unchanged");vrin::bowHeld=0;
  g_fp.shouldersUnderEyes=0;check(!bodyCenterStep(p,3,eye,0,true),"existing opt out honored");
  check(!memcmp(p,before,sizeof p),"excluded owners untouched");
  check(body_eye_anchor::standoff(true,false,21),"story-started standoff recognized without trigger");
  check(!body_eye_anchor::standoff(false,true,21),"standoff setting honored");
'''
main+='std::printf("body placement: %d failure(s)\\n",failures);return failures?1:0;}\n'
out=root/'build/gpt-repair-20261123/body-check';out.mkdir(parents=True,exist_ok=True)
cpp=out/'check.cpp';exe=out/'check.exe'
# The body and collision paths now publish one final copied palette together.
# Include the real final publication in this body-only replay.
copyPublish=''
if 'copiedMoved=true;' in copyBlock:
    begin=src.index('if(copiedMoved){worldFromPose',start)
    copyPublish=src[begin:src.index('}',begin)+1]
copiedWalk='\nstatic void copiedWalk(float* pose,int cnt,float bY,bool walk){void*nd=nullptr;bool copied=true,copiedMoved=false;int p=0,poseFrame=102;\n'+copyBlock+copyPublish+'}\n'
cpp.write_text(prelude+functions+copiedWalk+'\nstatic void place(float*pose,int cnt,const float H0[3],const float sh[2],float bY,float a){\nconst bool copied=false;const float s=1;void*nd=nullptr;bool underMoved=false, centeredOnPublishedEye=false;\n'+block+'}\n'+main)
subprocess.run([str(args.compiler/'clang++.exe'),'-std=c++17','-O2','-static','-I'+str(root/'mod/src'),str(cpp),'-o',str(exe)],check=True)
subprocess.run([str(exe)],check=True)
