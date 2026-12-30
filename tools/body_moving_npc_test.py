"""Replay missing early body tracking during contact with a moving NPC without launching GoT."""
from pathlib import Path
import argparse,ast,subprocess,sys
ap=argparse.ArgumentParser()
root=Path(__file__).resolve().parents[1]
if not (root/'mod/src').is_dir():root=Path.cwd()
ap.add_argument('--source',type=Path,default=root/'mod/src/gotvr.cpp')
ap.add_argument('--out',type=Path,default=root/'build/moving-npc-body-check')
ap.add_argument('--compiler',type=Path,required=True)
args=ap.parse_args()
m=root/'mod/src'; src=args.source.read_text()
helper=ast.parse((root/'tools/body_eye_anchor_test.py').read_text())
pre=next(ast.literal_eval(i.value) for i in helper.body if isinstance(i,ast.Assign) and isinstance(i.targets[0],ast.Name) and i.targets[0].id=='prelude')
def function(name):
 i=src.index('static bool '+name+'(');begin=src.index('{',i); balance=1;j=begin+1
 while balance:
  balance+=(src[j]=='{')-(src[j]=='}');j+=1
 return src[i:j]
h=(m/'render_tracking.h').read_text()
struct=src[src.index('struct BodyView {'):src.index('struct ArmPub {')]
read=function('currentBodyEye')
capture=src[src.index('                        ap.bodyView.owner='):src.index('\n                    }',src.index('                        ap.bodyView.owner='))]
block=src[src.index('        if (!copied) { static body_policy::DeltaClock torsoClock;'):src.index('        if (!copied && g_ctOn) {',src.index('        if (!copied) { static body_policy::DeltaClock torsoClock;'))]
pre=pre[:pre.index('static bool currentBodyEye(')]+pre[pre.index('static bool torsoUnderEnabled()'):]
code=pre+r'''
#include "fingers.h"
#include <algorithm>
using u32=uint32_t;using u8=uint8_t;
alignas(16) static u8 rigMem[0x240]{};
static float *model=(float*)(rigMem+0x150);
static bool walkingOwner=true;
static bool walkingEyeOwner(){return walkingOwner;}
static bool mountedEyeOwner(){return false;}
namespace fp { static u8 *node=rigMem;static int nJ=4;using ::rigOwner;using ::walkingEyeOwner;using ::mountedEyeOwner;}
static bool readable(const void*,size_t){return true;}
static std::atomic<int>g_afwAnchorHold{0},apubIdx{0};
static int apubLock;
static void AcquireSRWLockShared(int*){}
static void ReleaseSRWLockShared(int*){}
namespace render_tracking {
'''+h[h.index('inline float anchorHold'):h.index('// One render')]+ '}\n'+struct+'''
struct ArmStub{BodyView bodyView;};static ArmStub apub[1]{};
'''+read+r'''
static void publish(const float *center,const float *gm,float hdSnap,float turnSnap,const float *earlyRoot,bool earlyPaired){
 struct{unsigned epoch;} pk{(unsigned)poseEpoch};
 ArmStub &ap=apub[0];ap.bodyView={};
 const u64 nowMs=now;
'''+capture+'}\n'+function('torsoStep')+'\n'+function('soCenterStep')+'\n'+function('bodyCenterStep')+r'''
static void place(float*pose,int cnt,const float H0[3],const float sh[2],float bY,float a){
 const bool copied=false;const float s=1;void*nd=rigMem;bool underMoved=false,centeredOnPublishedEye=false;
'''+block+'''}
'''
code+=r'''
static void setRoot(float x,float y,float yaw) {
 const float c=std::cos(yaw),s=std::sin(yaw);memset(model,0,64);
 model[0]=c;model[1]=s;model[4]=-s;model[5]=c;model[10]=1;model[15]=1;model[12]=x;model[13]=y;
}
static int controls=0;
static void require(bool ok,const char *msg){if(!ok){std::printf("FAIL %s\n",msg);++controls;}}
int main(){
 const float D=57.2957795f;float largest=0.f,maxHealthy=0.f,totalLegit=0.f,blockedDistance=0.f;
 int wrong=0,missing=0,healthy=0;
 bodyEyeReference.valid=true;bodyEyeReference.behind=6;vrin::stickMag=1;
 for(int mode=0;mode<2;++mode){
  g_zPhase=mode==0?0:-1;g_pairPhase=0;
  ++poseEpoch; float npc=20.f,jin=0.f,lateral=0.f,npcStart=npc,turn=0.f;
  for(int f=0;f<180;++f){
   now+=22;vrin::stickAt=now;g_simTicks++;
   const float last=jin,lastY=lateral,oldTurn=turn;
   const float oldYaw=.76f*std::sin(f*.133f);
   setRoot(last,lastY,oldYaw);const float lastRoot[3]={last,lastY,0};
   float camera[16]{},head[16]{};
   camera[12]=last+3.f;camera[13]=lastY-4.f;
   const float physical=.5f*std::sin(f*.037f)+oldTurn/D;
   head[12]=camera[12]+12.f*std::cos(physical);head[13]=camera[13]+12.f*std::sin(physical);head[14]=165;
   // A late render and an early AER/native packet can both be the last fully composed eye.
   const bool oldLate=((f/3+mode)&1)!=0;
   const bool nativePair=g_zPhase.load()==0;
   const bool alternatePair=!nativePair && g_pairPhase==0 && !g_afw.load();
   const bool publishBeforeAnimation=(f%5==mode);
   if(!publishBeforeAnimation)g_simTicks--;
   publish(head,camera,oldTurn-oldYaw*D,oldTurn,oldLate?nullptr:lastRoot,!oldLate&&(nativePair||alternatePair));
   if(!publishBeforeAnimation)g_simTicks++;
   // Independent NPC motion: cross, hold, gradually yield, then clear the path suddenly.
   const float desired=(f>=145?-4.f:5.4f);
   if(f<25)npc+=.35f;else if(f<52)npc+=0.f;else if(f<83)npc+=1.6f;
   else if(f==83)npc+=65.f;else if(f<110)npc+=.5f;else npc+=1.7f;
   jin=desired<0?jin+desired:std::min(jin+desired,npc-11.f);
   if(f>=90&&f<128)lateral+=.95f;
   if(f==63||f==118)turn+=30.f;
   const float native=oldYaw+.34f*std::sin(f*.119f);
   const float face=.45f*std::sin(f*.027f)+turn/D;
   setRoot(jin,lateral,native);jobViewTurn.turn=turn;jobViewTurn.hold=turn-native*D;
   const float actualX=jin-last,actualY=lateral-lastY;totalLegit+=std::hypot(actualX,actualY);
   if(desired>0)blockedDistance+=std::max(0.f,desired-actualX);
   // Reconstruct the exact reference frame that both retained-eye modes draw.
   const bool currentLate=oldLate && publishBeforeAnimation;
   const float angle=currentLate?0.f:(turn-oldTurn)/D;
   const float px=head[12]-camera[12],py=head[13]-camera[13];
   const float targetX=camera[12]+std::cos(angle)*px-std::sin(angle)*py+(currentLate?0:actualX);
   const float targetY=camera[13]+std::sin(angle)*px+std::cos(angle)*py+(currentLate?0:actualY);
   float lookup[2]{};if(!currentBodyEye(rigMem,rigOwner(nullptr,4),poseEpoch,jobViewTurn.hold,jobViewTurn.turn,lookup))missing++;
   // The authored forward and lateral effort continue while Jin's horizontal motion is blocked.
   const float push=(f>=15&&f<82)?std::min(float(f-15)*1.3f,62.f):(f>=83&&f<100?float(100-f)*2.f:0.f);
   const float rawL=9.f*std::sin(f*.082f);float H[3]={push,rawL,169},sh[2]{},p[64]{};
   hzOut[0]=H[0];hzOut[1]=H[1];speedMs=std::hypot(actualX,actualY)/2.2f;
   for(int j=0;j<4;++j){p[16*j+12]=push-(j<2?6:11);p[16*j+13]=rawL+(j&1?-1:1)*(j<2?18.f:10.f);p[16*j+14]=j<2?145.f:91.f;}
   place(p,4,H,sh,face-native,face-native);
   const float dx=.5f*(p[12]+p[28]),dy=.5f*(p[13]+p[29]);
   const float worldX=jin+model[0]*dx+model[4]*dy,worldY=lateral+model[1]*dx+model[5]*dy;
   const float error=std::hypot(worldX-targetX+9.f*std::cos(face),worldY-targetY+9.f*std::sin(face));
   if(publishBeforeAnimation){maxHealthy=std::max(maxHealthy,error);healthy++;}else{largest=std::max(largest,error);wrong+=error>.003f;}
  }
  require(npc>npcStart&&jin>0,"both characters moved independently");
 }
 bool safe=true;
 float xy[2]{},zero[16]{};setRoot(0,0,0);walkingOwner=true;now+=20;++g_simTicks;
 publish(zero,zero,0,0,nullptr,false);const auto owner=rigOwner(nullptr,4);++g_simTicks;
 if(currentBodyEye(rigMem,owner,poseEpoch+1,0,0,xy))safe=false;
 if(currentBodyEye(rigMem,rigOwner(nullptr,6),poseEpoch,0,0,xy))safe=false;
 ++session.theaterRecenter;if(currentBodyEye(rigMem,owner,poseEpoch,0,0,xy))safe=false;--session.theaterRecenter;
 setRoot(101,0,0);if(currentBodyEye(rigMem,owner,poseEpoch,0,0,xy))safe=false;setRoot(0,0,0);
 walkingOwner=false;if(currentBodyEye(rigMem,owner,poseEpoch,0,0,xy))safe=false;walkingOwner=true;
 now+=101;if(currentBodyEye(rigMem,owner,poseEpoch,0,0,xy))safe=false;now-=101;
 ++g_simTicks;if(currentBodyEye(rigMem,owner,poseEpoch,0,0,xy))safe=false;
 require(safe,"rig/scene/owner/recenter/warp/stale safeguards");
 require(healthy==72&&maxHealthy<.003f,"current early/late published head and genuine root travel");
 std::printf("Moving NPC, 360 simulated renders, %d current-packet controls: max baseline error %.5f cm; %d/288 delayed frame placement misses, %d unpublished eye reads, max shoulder offset error %.4f cm; valid travel %.1f cm, pressure rejected %.1f cm; safeguards %s.\n",healthy,maxHealthy,wrong,missing,largest,totalLegit,blockedDistance,safe?"pass":"fail");
 return wrong||controls?1:0;
}
'''
args.out.mkdir(parents=True,exist_ok=True)
cpp=args.out/'moving.cpp';exe=args.out/'moving.exe';cpp.write_text(code)
subprocess.run([args.compiler/'clang++.exe','-O2','-std=c++17','-static','-I'+str(m),cpp,'-o',exe],check=True)
r=subprocess.run([exe],capture_output=True,text=True);print(r.stdout,end='');(args.out/'moving.log').write_text(r.stdout+r.stderr);sys.exit(r.returncode)
